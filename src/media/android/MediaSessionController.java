// SPDX-License-Identifier: BSD-3-Clause
package nativeextras.media;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Bitmap;
import android.graphics.drawable.Icon;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;

/**
 * The Android side of NativeExtras.Media: the system's media session, the media notification,
 * the audio focus and the "becoming noisy" event. It plays nothing. Only the platform's own
 * classes are used, so an app needs no library for it.
 *
 * The static methods are called from mediasession_android.cpp on Qt's thread. Everything
 * else runs on Android's main thread, and the native methods are called there.
 */
public final class MediaSessionController {
    // as MediaSession::PlaybackState
    private static final int STOPPED = 0;
    private static final int PLAYING = 1;

    // as the switch in mediasession_android.cpp
    private static final int COMMAND_PLAY = 0;
    private static final int COMMAND_PAUSE = 1;
    private static final int COMMAND_NEXT = 2;
    private static final int COMMAND_PREVIOUS = 3;
    private static final int COMMAND_SEEK = 4;

    private static final String TAG = "NativeExtras.Media";
    static final int NOTIFICATION_ID = 0x4e454d; // "NEM"
    static final String CHANNEL_ID = "nativeextras.media";
    private static final String ACTION_COMMAND = "nativeextras.media.COMMAND";
    private static final String EXTRA_COMMAND = "command";

    private static final Handler sMain = new Handler(Looper.getMainLooper());
    private static MediaSessionController sInstance;
    // the newest artwork asked for; an older one that arrives late is dropped
    private static int sArtworkGeneration;

    private final Context mContext;
    private final MediaSession mSession;
    private final AudioManager mAudioManager;
    private final AudioFocusRequest mFocusRequest;
    private final NotificationManager mNotifications;
    private final boolean mHasService;

    private String mTitle = "";
    private String mArtist = "";
    private String mAlbum = "";
    private long mDuration;
    private Bitmap mArtwork;
    private int mState = STOPPED;
    private long mPosition;
    // SystemClock.elapsedRealtime() at which mPosition held
    private long mPositionTime;
    private boolean mNext;
    private boolean mPrevious;
    private boolean mSeek;

    private boolean mHasFocus;
    // the focus is away for a while and comes back by itself
    private boolean mFocusLostTransient;
    private boolean mNoisyRegistered;
    private boolean mCommandsRegistered;
    private MediaSessionService mService;
    // setCommands() comes without setPlayback() when only the commands changed: the
    // playback state, which carries them, is then sent again after the calls
    private boolean mPendingActions;
    private boolean mUpdateScheduled;
    private boolean mReleased;

    // What the system asks for, on Android's main thread; mediasession_android.cpp hands
    // it over to Qt's thread.
    private static native void command(int command, long position);

    private static native void interrupted();

    private static native void interruptionEnded(boolean shouldResume);

    private static native void outputDisconnected();

    public static void start(final Context context) {
        final Context app = context.getApplicationContext();
        sMain.post(() -> {
            if (sInstance == null) {
                sInstance = new MediaSessionController(app);
            }
        });
    }

    public static void stop() {
        sMain.post(() -> {
            if (sInstance != null) {
                sInstance.release();
                sInstance = null;
            }
        });
    }

    public static void setMetadata(final String title, final String artist, final String album,
            final long duration) {
        sMain.post(() -> {
            if (sInstance != null) {
                sInstance.mTitle = title;
                sInstance.mArtist = artist;
                sInstance.mAlbum = album;
                sInstance.mDuration = duration;
                sInstance.updateMetadata();
            }
        });
    }

    /** Called when the artwork changes, before its image is loaded. */
    public static void expectArtwork(final int generation) {
        sMain.post(() -> sArtworkGeneration = generation);
    }

    /** From a worker thread; null for no artwork. */
    public static void setArtwork(final Bitmap artwork, final int generation) {
        sMain.post(() -> {
            if (sInstance != null && generation == sArtworkGeneration) {
                sInstance.mArtwork = artwork;
                sInstance.updateMetadata();
            }
        });
    }

    public static void setPlayback(final int state, final long position) {
        // the position holds now, not when the main thread gets to it
        final long time = SystemClock.elapsedRealtime();
        sMain.post(() -> {
            if (sInstance != null) {
                sInstance.updatePlayback(state, position, time);
            }
        });
    }

    public static void setCommands(final boolean next, final boolean previous,
            final boolean seek) {
        sMain.post(() -> {
            if (sInstance != null) {
                sInstance.mNext = next;
                sInstance.mPrevious = previous;
                sInstance.mSeek = seek;
                sInstance.mPendingActions = true;
                sInstance.changed();
            }
        });
    }

    private MediaSessionController(Context context) {
        mContext = context;
        mAudioManager = context.getSystemService(AudioManager.class);
        mNotifications = context.getSystemService(NotificationManager.class);
        mHasService = context.getPackageManager().resolveService(
                new Intent(context, MediaSessionService.class), 0) != null;

        mFocusRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_MEDIA)
                        .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                        .build())
                .setOnAudioFocusChangeListener(this::focusChanged, sMain)
                .build();

        mSession = new MediaSession(context, "NativeExtras.Media");
        mSession.setCallback(new MediaSession.Callback() {
            @Override
            public void onPlay() {
                command(COMMAND_PLAY, 0);
            }

            @Override
            public void onPause() {
                command(COMMAND_PAUSE, 0);
            }

            @Override
            public void onStop() {
                // as on iOS: the session cannot end the app's playback for good
                command(COMMAND_PAUSE, 0);
            }

            @Override
            public void onSkipToNext() {
                command(COMMAND_NEXT, 0);
            }

            @Override
            public void onSkipToPrevious() {
                command(COMMAND_PREVIOUS, 0);
            }

            @Override
            public void onSeekTo(long position) {
                command(COMMAND_SEEK, position);
            }
        }, sMain);
        final Intent launch = context.getPackageManager()
                .getLaunchIntentForPackage(context.getPackageName());
        if (launch != null) {
            mSession.setSessionActivity(PendingIntent.getActivity(context, 0, launch,
                    PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
        }

        mNotifications.createNotificationChannel(new NotificationChannel(CHANNEL_ID,
                "Playback", NotificationManager.IMPORTANCE_LOW));

        mPositionTime = SystemClock.elapsedRealtime();
        sendPlaybackState();
        updateMetadata();
        mSession.setActive(true);
        changed();
    }

    private void release() {
        mReleased = true;
        setNoisyReceiver(false);
        if (mCommandsRegistered) {
            mContext.unregisterReceiver(mCommandReceiver);
        }
        mAudioManager.abandonAudioFocusRequest(mFocusRequest);
        mSession.setActive(false);
        mSession.release();
        if (mService != null) {
            mService.stopForeground(Service.STOP_FOREGROUND_REMOVE);
            mService.stopSelf();
            mService = null;
        }
        mNotifications.cancel(NOTIFICATION_ID);
    }

    // Several calls arrive in a row (metadata, playback, commands): the notification and
    // the service follow once, after them.
    private void changed() {
        if (!mUpdateScheduled) {
            mUpdateScheduled = true;
            sMain.post(this::afterChanges);
        }
    }

    private void afterChanges() {
        mUpdateScheduled = false;
        if (mReleased) {
            return;
        }
        if (mPendingActions) {
            sendPlaybackState();
        }
        updateForeground();
    }

    private void updateMetadata() {
        final MediaMetadata.Builder builder = new MediaMetadata.Builder()
                .putString(MediaMetadata.METADATA_KEY_TITLE, mTitle)
                .putString(MediaMetadata.METADATA_KEY_ARTIST, mArtist)
                .putString(MediaMetadata.METADATA_KEY_ALBUM, mAlbum);
        if (mDuration > 0) {
            builder.putLong(MediaMetadata.METADATA_KEY_DURATION, mDuration);
        }
        if (mArtwork != null) {
            builder.putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, mArtwork);
        }
        mSession.setMetadata(builder.build());
        changed();
    }

    private void updatePlayback(int state, long position, long time) {
        final boolean wasPlaying = mState == PLAYING;
        mState = state;
        mPosition = position;
        mPositionTime = time;
        final boolean playing = state == PLAYING;
        if (playing && (!mHasFocus || mFocusLostTransient)) {
            requestFocus();
        }
        if (playing != wasPlaying) {
            setNoisyReceiver(playing);
        }
        sendPlaybackState();
        changed();
    }

    private void sendPlaybackState() {
        mPendingActions = false;
        long actions = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE
                | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_STOP;
        if (mNext) {
            actions |= PlaybackState.ACTION_SKIP_TO_NEXT;
        }
        if (mPrevious) {
            actions |= PlaybackState.ACTION_SKIP_TO_PREVIOUS;
        }
        if (mSeek) {
            actions |= PlaybackState.ACTION_SEEK_TO;
        }
        final int state = mState == PLAYING ? PlaybackState.STATE_PLAYING
                : mState == STOPPED ? PlaybackState.STATE_STOPPED : PlaybackState.STATE_PAUSED;
        mSession.setPlaybackState(new PlaybackState.Builder()
                .setActions(actions)
                .setState(state, mPosition, mState == PLAYING ? 1f : 0f, mPositionTime)
                .build());
    }

    // ---- audio focus ----

    private void requestFocus() {
        final int result = mAudioManager.requestAudioFocus(mFocusRequest);
        if (result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
            mHasFocus = true;
            mFocusLostTransient = false;
        } else {
            // a phone call, for example: the app must not play now
            mHasFocus = false;
            interrupted();
        }
    }

    private void focusChanged(int change) {
        if (mReleased) {
            return;
        }
        switch (change) {
            case AudioManager.AUDIOFOCUS_LOSS:
                mHasFocus = false;
                mFocusLostTransient = false;
                interrupted();
                break;
            case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT:
                mFocusLostTransient = true;
                interrupted();
                break;
            case AudioManager.AUDIOFOCUS_GAIN:
                if (mFocusLostTransient) {
                    mFocusLostTransient = false;
                    interruptionEnded(true);
                }
                break;
            default:
                // AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK: the system lowers the volume itself
                break;
        }
    }

    // ---- output gone ----

    private final BroadcastReceiver mNoisyReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (!mReleased) {
                outputDisconnected();
            }
        }
    };

    private void setNoisyReceiver(boolean registered) {
        if (registered == mNoisyRegistered) {
            return;
        }
        mNoisyRegistered = registered;
        if (registered) {
            register(mNoisyReceiver, new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY));
        } else {
            mContext.unregisterReceiver(mNoisyReceiver);
        }
    }

    private void register(BroadcastReceiver receiver, IntentFilter filter) {
        if (Build.VERSION.SDK_INT >= 33) {
            mContext.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            mContext.registerReceiver(receiver, filter);
        }
    }

    // ---- notification and foreground service ----

    // Before Android 13 the system's media controls show the buttons of the notification;
    // from 13 on they follow the session's playback state and ignore these.
    private final BroadcastReceiver mCommandReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (!mReleased) {
                command(intent.getIntExtra(EXTRA_COMMAND, COMMAND_PAUSE), 0);
            }
        }
    };

    private Notification.Action action(int icon, String title, int command) {
        final Intent intent = new Intent(ACTION_COMMAND)
                .setPackage(mContext.getPackageName())
                .putExtra(EXTRA_COMMAND, command);
        final PendingIntent pending = PendingIntent.getBroadcast(mContext, command, intent,
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        return new Notification.Action.Builder(
                Icon.createWithResource(mContext, icon), title, pending).build();
    }

    Notification buildNotification() {
        final Notification.Builder builder = new Notification.Builder(mContext, CHANNEL_ID)
                .setSmallIcon(android.R.drawable.ic_media_play)
                .setContentTitle(mTitle)
                .setContentText(mArtist)
                .setLargeIcon(mArtwork)
                .setContentIntent(mSession.getController().getSessionActivity())
                .setVisibility(Notification.VISIBILITY_PUBLIC)
                .setOngoing(mState == PLAYING)
                .setShowWhen(false);
        final Notification.MediaStyle style = new Notification.MediaStyle()
                .setMediaSession(mSession.getSessionToken());
        if (Build.VERSION.SDK_INT < 33) {
            if (!mCommandsRegistered) {
                mCommandsRegistered = true;
                register(mCommandReceiver, new IntentFilter(ACTION_COMMAND));
            }
            int count = 0;
            if (mPrevious) {
                builder.addAction(action(android.R.drawable.ic_media_previous, "Previous",
                        COMMAND_PREVIOUS));
                ++count;
            }
            final int playPause = count++;
            if (mState == PLAYING) {
                builder.addAction(action(android.R.drawable.ic_media_pause, "Pause",
                        COMMAND_PAUSE));
            } else {
                builder.addAction(action(android.R.drawable.ic_media_play, "Play",
                        COMMAND_PLAY));
            }
            if (mNext) {
                builder.addAction(action(android.R.drawable.ic_media_next, "Next",
                        COMMAND_NEXT));
                ++count;
            }
            if (count == 3) {
                style.setShowActionsInCompactView(0, 1, 2);
            } else if (count == 2) {
                style.setShowActionsInCompactView(0, 1);
            } else {
                style.setShowActionsInCompactView(playPause);
            }
        }
        return builder.setStyle(style).build();
    }

    // While the app plays, the notification belongs to a foreground service, which keeps
    // the app's process running in the background. The service is the app's to declare
    // (see docs/media.md); without it the notification is a plain one.
    private void updateForeground() {
        final Notification notification = buildNotification();
        if (mState == PLAYING && mHasService) {
            if (mService != null) {
                mService.foreground(notification);
                return;
            }
            try {
                mContext.startForegroundService(new Intent(mContext, MediaSessionService.class));
                // the service comes to serviceStarted(); until then the notification is
                // shown as a plain one
            } catch (IllegalStateException e) {
                // the system does not let the app start it from the background now
                Log.w(TAG, "No foreground service: " + e);
            }
        } else if (mService != null) {
            // the notification stays, the service goes
            mService.stopForeground(Service.STOP_FOREGROUND_DETACH);
            mService.stopSelf();
            mService = null;
        }
        try {
            mNotifications.notify(NOTIFICATION_ID, notification);
        } catch (RuntimeException e) {
            Log.w(TAG, "No notification: " + e);
        }
    }

    /**
     * The service was started. It has to go to the foreground in any case; it leaves again
     * at once when playback has stopped meanwhile. False: there is no session, the service
     * ends itself.
     */
    static boolean serviceStarted(MediaSessionService service) {
        final MediaSessionController controller = sInstance;
        if (controller == null) {
            return false;
        }
        controller.mService = service;
        service.foreground(controller.buildNotification());
        if (controller.mState != PLAYING) {
            controller.updateForeground();
        }
        return true;
    }

    static void serviceDestroyed(MediaSessionService service) {
        if (sInstance != null && sInstance.mService == service) {
            sInstance.mService = null;
        }
    }
}

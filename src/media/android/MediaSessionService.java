// SPDX-License-Identifier: BSD-3-Clause
package nativeextras.media;

import android.app.Notification;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

/**
 * The foreground service that holds the media notification while the app plays, so that the
 * system keeps the app's process running in the background. It does nothing else: the app
 * plays, in the same process. An app that wants to play in the background declares it in
 * its manifest (see docs/media.md); MediaSessionController starts and stops it.
 */
public final class MediaSessionService extends Service {
    private static final String TAG = "NativeExtras.Media";

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (!MediaSessionController.serviceStarted(this)) {
            // The session ended before the service came up. A service started for the
            // foreground has to go there once, or the system ends the app.
            foreground(new Notification.Builder(this, MediaSessionController.CHANNEL_ID)
                    .setSmallIcon(android.R.drawable.ic_media_play)
                    .build());
            stopForeground(STOP_FOREGROUND_REMOVE);
            stopSelf();
        }
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        MediaSessionController.serviceDestroyed(this);
        super.onDestroy();
    }

    void foreground(Notification notification) {
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                startForeground(MediaSessionController.NOTIFICATION_ID, notification,
                        ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
            } else {
                startForeground(MediaSessionController.NOTIFICATION_ID, notification);
            }
        } catch (RuntimeException e) {
            // a permission of the manifest is missing, or the system does not allow it
            // from the background now
            Log.w(TAG, "The service cannot go to the foreground: " + e);
        }
    }
}

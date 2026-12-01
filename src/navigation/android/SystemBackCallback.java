// SPDX-License-Identifier: BSD-3-Clause
package nativeextras.navigation;

import android.app.Activity;
import android.content.res.XmlResourceParser;
import android.os.Build;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import org.xmlpull.v1.XmlPullParser;

// The system's back for systemback_android.cpp: registers a callback with the activity's
// OnBackInvokedDispatcher while the C++ side has a page to pop, and passes what the system
// reports on to it. The system calls on Android's main thread; the native methods hand
// over to Qt's thread.
//
// The system has these callbacks from Android 13 on and its preview of the gesture from
// Android 14 on, and only for an app that enables them in its manifest
// (android:enableOnBackInvokedCallback): available() says whether it does. Everywhere else
// setEnabled() does nothing, and the back key through Qt is all there is.
public final class SystemBackCallback
{
    private SystemBackCallback() { }

    // touchY: BackEvent.getTouchY(), in pixels (NaN for a back that is not a touch)
    private static native void started(float touchY, boolean fromRightEdge);
    private static native void progressed(float progress, float touchY);
    private static native void cancelled();
    private static native void invoked();

    // Whether the system reports its back to a callback of this activity. From any thread.
    public static boolean available(Activity activity)
    {
        // the classes below exist from Android 13 on and must not be loaded before
        return Build.VERSION.SDK_INT >= 33 && Registration.enabledForApp(activity);
    }

    // from any thread
    public static void setEnabled(final Activity activity, final boolean enabled)
    {
        if (available(activity))
            activity.runOnUiThread(() -> Registration.apply(activity, enabled));
    }

    // Android 13: the back as one event
    private static class Invoked implements OnBackInvokedCallback
    {
        @Override
        public void onBackInvoked()
        {
            invoked();
        }
    }

    // Android 14: the gesture with its progress
    private static final class Animated extends Invoked implements OnBackAnimationCallback
    {
        @Override
        public void onBackStarted(BackEvent event)
        {
            started(touchY(event), event.getSwipeEdge() == BackEvent.EDGE_RIGHT);
        }

        @Override
        public void onBackProgressed(BackEvent event)
        {
            progressed(event.getProgress(), touchY(event));
        }

        private static float touchY(BackEvent event)
        {
            final float y = event.getTouchY();
            return Float.isNaN(y) ? 0 : y;
        }

        @Override
        public void onBackCancelled()
        {
            cancelled();
        }
    }

    // apply() on the main thread only
    private static final class Registration
    {
        private static final String ANDROID = "http://schemas.android.com/apk/res/android";
        private static final String ATTRIBUTE = "enableOnBackInvokedCallback";

        private static OnBackInvokedCallback callback;
        private static OnBackInvokedDispatcher dispatcher; // where the callback is registered
        private static Boolean enabledForApp;

        // The system ignores a callback of an app that did not enable them, with a warning
        // in the log for each attempt: asked once, before any.
        static synchronized boolean enabledForApp(Activity activity)
        {
            if (enabledForApp == null)
                enabledForApp = readManifest(activity);
            return enabledForApp;
        }

        static void apply(Activity activity, boolean enabled)
        {
            if (enabled == (dispatcher != null))
                return;
            if (!enabled) {
                dispatcher.unregisterOnBackInvokedCallback(callback);
                dispatcher = null;
                return;
            }
            if (callback == null)
                callback = Build.VERSION.SDK_INT >= 34 ? new Animated() : new Invoked();
            dispatcher = activity.getOnBackInvokedDispatcher();
            dispatcher.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT,
                                                     callback);
        }

        // Whether the manifest enables the callbacks for this activity. The system knows,
        // but has no public API to ask, so this reads the package's manifest: the
        // attribute of the activity (Android 14) before the application's, and without
        // either the system's default, which is on for apps that target Android 16.
        // True if the manifest cannot be read: then the system decides (and warns).
        private static boolean readManifest(Activity activity)
        {
            final boolean byDefault = Build.VERSION.SDK_INT >= 36
                    && activity.getApplicationInfo().targetSdkVersion >= 36;
            final String packageName = activity.getPackageName();
            final String activityName = activity.getClass().getName();
            // The manifests of all loaded packages have the same file name: the system's
            // own, the app's, its splits'. The cookies count them from 1.
            for (int cookie = 1; cookie < 64; ++cookie) {
                try (XmlResourceParser parser = activity.getAssets().openXmlResourceParser(
                             cookie, "AndroidManifest.xml")) {
                    Boolean application = null;
                    Boolean ofActivity = null;
                    boolean ours = false;
                    for (int type = parser.next(); type != XmlPullParser.END_DOCUMENT;
                         type = parser.next()) {
                        if (type != XmlPullParser.START_TAG)
                            continue;
                        final String tag = parser.getName();
                        if (tag.equals("manifest")) {
                            // the base package, not a split of it
                            ours = packageName.equals(parser.getAttributeValue(null, "package"))
                                    && parser.getAttributeValue(null, "split") == null;
                            if (!ours)
                                break;
                        } else if (tag.equals("application")) {
                            application = attribute(parser);
                        } else if (tag.equals("activity")) {
                            String name = parser.getAttributeValue(ANDROID, "name");
                            if (name != null && name.startsWith("."))
                                name = packageName + name;
                            if (activityName.equals(name) && Build.VERSION.SDK_INT >= 34)
                                ofActivity = attribute(parser);
                        }
                    }
                    if (!ours)
                        continue;
                    if (ofActivity != null)
                        return ofActivity;
                    return application != null ? application : byDefault;
                } catch (Exception e) {
                    // no manifest under this cookie (the cookies of other assets, and the
                    // end of the list): go on
                }
            }
            return true;
        }

        private static Boolean attribute(XmlResourceParser parser)
        {
            if (parser.getAttributeValue(ANDROID, ATTRIBUTE) == null)
                return null;
            return parser.getAttributeBooleanValue(ANDROID, ATTRIBUTE, false);
        }
    }
}

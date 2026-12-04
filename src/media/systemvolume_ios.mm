// SPDX-License-Identifier: BSD-3-Clause
// iOS: the system's volume through the slider of an MPVolumeView. Not a documented
// interface (see systemvolume.h). Compiled with ARC (see CMakeLists.txt).
#include "systemvolume.h"

#include <QtGlobal>

#import <MediaPlayer/MediaPlayer.h>
#import <UIKit/UIKit.h>

namespace NativeExtras {

namespace {

UIWindow *appWindow()
{
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]])
            continue;
        UIWindowScene *windowScene = static_cast<UIWindowScene *>(scene);
        if (UIWindow *key = windowScene.keyWindow)
            return key;
        if (UIWindow *first = windowScene.windows.firstObject)
            return first;
    }
    return nil;
}

UISlider *sliderOf(MPVolumeView *view)
{
    for (UIView *subview in view.subviews) {
        if ([subview isKindOfClass:[UISlider class]])
            return static_cast<UISlider *>(subview);
    }
    return nil;
}

void move(UISlider *slider, float volume)
{
    [slider setValue:volume animated:NO];
    [slider sendActionsForControlEvents:UIControlEventValueChanged];
}

} // namespace

bool SystemVolume::set(double volume)
{
    // kept in the window for the life of the process; while it is there the system does
    // not show its own volume overlay
    static MPVolumeView *view = nil;
    // While the first move waits for the view, there is one value to apply: the one asked
    // for last. Without this a value set during the wait was overwritten by the older one
    // the wait had started with.
    static bool moveScheduled = false;
    static float scheduledValue = 0;
    const float value = float(qBound(0.0, volume, 1.0));

    if (moveScheduled) {
        scheduledValue = value;
        return true;
    }

    if (view.window) {
        UISlider *slider = sliderOf(view);
        if (!slider)
            return false;
        move(slider, value);
        return true;
    }

    UIWindow *window = appWindow();
    if (!window)
        return false;
    if (!view) {
        // in the window but outside of it: a hidden view gets no slider
        view = [[MPVolumeView alloc] initWithFrame:CGRectMake(-2000, -2000, 100, 40)];
        view.userInteractionEnabled = NO;
    }
    [window addSubview:view];
    // The slider takes the system's volume only after the view came into the window; a
    // value set before that is overwritten.
    moveScheduled = true;
    scheduledValue = value;
    MPVolumeView *added = view;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(0.1 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
                       moveScheduled = false;
                       if (UISlider *slider = sliderOf(added))
                           move(slider, scheduledValue);
                   });
    return true;
}

} // namespace NativeExtras

// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private, iOS, for the module's Objective-C++ files only: where a dialog of the system is
// presented from, and how the module's containers come and go while UIKit's own transitions
// run.

#import <UIKit/UIKit.h>

// A container of the module that is presented over another one implements this: UIKit
// takes it along when what presented it is dismissed, and does not promise to tell it in a
// way it can tell from being covered.
@protocol NativeExtrasPresented <NSObject>
// what presented this controller goes now, and this one with it
- (void)presenterGoes;
// The app has asked for it to close: it is on its way out, also while UIKit does not say
// so yet (a close that came while it was still coming up waits for that to be through)
@property (nonatomic) BOOL leaving;
@end

namespace NativeExtras {

// whether `controller` is on its way out: UIKit dismisses it, or the app has closed it
inline BOOL goesFromTheScreen(UIViewController *controller)
{
    return controller.beingDismissed
            || ([controller conformsToProtocol:@protocol(NativeExtrasPresented)]
                && ((id<NativeExtrasPresented>)controller).leaving);
}

// What presents a dialog over `view`: the top of what the root of the view's window
// presents, below whatever is on its way out. (Presented over a sheet that the app has
// just closed, a dialog would go with it.)
inline UIViewController *presenterOf(UIView *view)
{
    UIViewController *presenter = view.window.rootViewController;
    while (presenter.presentedViewController
           && !goesFromTheScreen(presenter.presentedViewController)) {
        presenter = presenter.presentedViewController;
    }
    return presenter;
}

// tells the containers of the module that are presented over `controller`, the uppermost
// first, that they go with it
inline void tellPresentedOf(UIViewController *controller)
{
    NSMutableArray<UIViewController *> *above = [NSMutableArray array];
    for (UIViewController *upper = controller.presentedViewController; upper;
         upper = upper.presentedViewController) {
        [above insertObject:upper atIndex:0];
    }
    for (UIViewController *upper in above) {
        if ([upper conformsToProtocol:@protocol(NativeExtrasPresented)])
            [(id<NativeExtrasPresented>)upper presenterGoes];
    }
}

// Calls `then` when no transition of UIKit's runs on `controller` (its way in, a swipe that
// follows a finger, the way out of what it presents): at once, or when that transition is
// through, also if it was taken back. UIKit drops a dismissal and may refuse a presentation
// that come while a transition runs.
inline void whenNoTransitionRuns(UIViewController *controller, void (^then)(void))
{
    id<UIViewControllerTransitionCoordinator> running = controller.transitionCoordinator;
    if (!running && controller.presentedViewController.beingDismissed)
        running = controller.presentedViewController.transitionCoordinator;
    void (^through)(id<UIViewControllerTransitionCoordinatorContext>) =
            ^(id<UIViewControllerTransitionCoordinatorContext>) { then(); };
    const BOOL waits = running && [running animateAlongsideTransition:nil completion:through];
    if (!waits)
        then();
}

// Calls `then` when `presenter` can present: no transition runs on it, and what it
// presented and is on its way out has gone. Looked at again when a transition is through,
// else twenty times a second, for three seconds at most.
inline void whenClearToPresent(UIViewController *presenter, void (^then)(void), int looks = 60)
{
    UIViewController *upper = presenter.presentedViewController;
    const BOOL going = upper && goesFromTheScreen(upper);
    id<UIViewControllerTransitionCoordinator> running = presenter.transitionCoordinator;
    if (!running && going)
        running = upper.transitionCoordinator;
    if ((!going && !running) || looks <= 0) {
        then();
        return;
    }
    void (^again)(void) = ^{ whenClearToPresent(presenter, then, looks - 1); };
    void (^through)(id<UIViewControllerTransitionCoordinatorContext>) =
            ^(id<UIViewControllerTransitionCoordinatorContext>) { again(); };
    if (!(running && [running animateAlongsideTransition:nil completion:through])) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(0.05 * NSEC_PER_SEC)),
                       dispatch_get_main_queue(), again);
    }
}

// Takes `controller` from the screen without an animation, through its presenter (that
// takes whatever is presented over it too). UIKit drops a dismissal that comes while a
// transition runs, and shows a controller later whose presentation it has put off: looked
// at again when the transition is through, and a few times after.
inline void dismissForSure(UIViewController *controller, int looks = 3)
{
    if (UIViewController *presenter = controller.presentingViewController) {
        if (!controller.beingDismissed)
            [presenter dismissViewControllerAnimated:NO completion:nil];
    } else {
        // its presentation was put off, or it has gone already
        [controller dismissViewControllerAnimated:NO completion:nil];
    }
    if (looks <= 0)
        return;
    void (^again)(void) = ^{
        if (controller.presentingViewController || controller.viewIfLoaded.window)
            dismissForSure(controller, looks - 1);
    };
    id<UIViewControllerTransitionCoordinator> running = controller.transitionCoordinator;
    void (^through)(id<UIViewControllerTransitionCoordinatorContext>) =
            ^(id<UIViewControllerTransitionCoordinatorContext>) { again(); };
    const BOOL waits = running && [running animateAlongsideTransition:nil completion:through];
    if (!waits) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(0.3 * NSEC_PER_SEC)),
                       dispatch_get_main_queue(), again);
    }
}

} // namespace NativeExtras

// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private, iOS, for the module's Objective-C++ files only: where a dialog of the system is
// presented from.

#import <UIKit/UIKit.h>

namespace NativeExtras {

// what presents a dialog over `view`: the top of what the root of the view's window presents
inline UIViewController *presenterOf(UIView *view)
{
    UIViewController *presenter = view.window.rootViewController;
    while (presenter.presentedViewController && !presenter.presentedViewController.beingDismissed)
        presenter = presenter.presentedViewController;
    return presenter;
}

} // namespace NativeExtras

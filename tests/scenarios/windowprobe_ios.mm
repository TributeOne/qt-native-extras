// SPDX-License-Identifier: BSD-3-Clause
// Compiled with ARC (see CMakeLists.txt).
#include "windowprobe.h"

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

bool WindowProbe::windowMoved(QWindow *window) const
{
    if (!window || !window->handle())
        return false;
    UIView *view = (__bridge UIView *)reinterpret_cast<void *>(window->winId());
    UIView *root = view.window.rootViewController.view;
    // the model value: Qt sets it at the start of its animation, so a move shows at once
    return root && !CATransform3DIsIdentity(root.layer.sublayerTransform);
}

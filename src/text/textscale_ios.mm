// SPDX-License-Identifier: BSD-3-Clause
// iOS: TextScale from Dynamic Type, UIApplication.preferredContentSizeCategory, followed through
// UIContentSizeCategoryDidChangeNotification. Compiled with ARC (see CMakeLists.txt). Everything
// runs on the main thread, which is also Qt's GUI thread. No UIKit type leaves this file.
//
// Derived from the Flutter engine (https://github.com/flutter/flutter), version 3.41.7: the
// steps it knows, as FlutterViewController.mm:2288-2345 (textScaleFactor) compares them, and how
// it tells an app extension (FlutterSharedApplication.mm:16-31). Copyright 2013 The Flutter
// Authors. All rights reserved. Used under the BSD 3-Clause License, see
// THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this project
// (BSD-3-Clause, see LICENSE).
#include "textscale_p.h"

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>

namespace NativeExtras {

namespace {

bool s_observing = false;

// An app extension has no UIApplication.sharedApplication (NS_EXTENSION_UNAVAILABLE); its
// bundle declares the NSExtension key (FlutterSharedApplication.mm:16-19). There TextScale
// stays at "" and 1.0, as Flutter's factor stays at 1.0.
bool isAppExtension()
{
    id extension = [NSBundle.mainBundle objectForInfoDictionaryKey:@"NSExtension"];
    return [extension isKindOfClass:[NSDictionary class]];
}

UIApplication *sharedApplication() NS_EXTENSION_UNAVAILABLE_IOS("Not called in an extension")
{
    return UIApplication.sharedApplication;
}

// UIKit's step as a name of the table; "" for one it does not have (Unspecified, or a later
// system's)
QString categoryName(UIContentSizeCategory category)
{
    static NSDictionary<UIContentSizeCategory, NSString *> *const names = @{
        UIContentSizeCategoryExtraSmall: @"extraSmall",
        UIContentSizeCategorySmall: @"small",
        UIContentSizeCategoryMedium: @"medium",
        UIContentSizeCategoryLarge: @"large",
        UIContentSizeCategoryExtraLarge: @"extraLarge",
        UIContentSizeCategoryExtraExtraLarge: @"extraExtraLarge",
        UIContentSizeCategoryExtraExtraExtraLarge: @"extraExtraExtraLarge",
        UIContentSizeCategoryAccessibilityMedium: @"accessibilityMedium",
        UIContentSizeCategoryAccessibilityLarge: @"accessibilityLarge",
        UIContentSizeCategoryAccessibilityExtraLarge: @"accessibilityExtraLarge",
        UIContentSizeCategoryAccessibilityExtraExtraLarge: @"accessibilityExtraExtraLarge",
        UIContentSizeCategoryAccessibilityExtraExtraExtraLarge:
                @"accessibilityExtraExtraExtraLarge",
    };
    NSString *name = category ? names[category] : nil;
    return name ? QString::fromNSString(name) : QString();
}

QString currentCategory()
{
    return categoryName(sharedApplication().preferredContentSizeCategory);
}

} // namespace

void TextScaleBackend::observePlatform()
{
    if (isAppExtension())
        return;
    // at every attach, so that a new instance starts with the system's step
    apply(currentCategory());
    if (s_observing)
        return;
    s_observing = true;
    // Registered once for the process's life and never removed: every TextScale (one per QML
    // engine) follows through apply(), which reaches only the attached ones, so there is no
    // owner to remove it with. On the main queue, Qt's GUI thread. The property is read again
    // rather than the notification's UIContentSizeCategoryNewValueKey, so that the value is the
    // one UIKit reports from now on.
    [NSNotificationCenter.defaultCenter
            addObserverForName:UIContentSizeCategoryDidChangeNotification
                        object:nil
                         queue:NSOperationQueue.mainQueue
                    usingBlock:^(NSNotification *) { apply(currentCategory()); }];
}

} // namespace NativeExtras

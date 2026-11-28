// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private, Objective-C++ only (iOS): where FrameLog gets the app's CADisplayLinks from.
//
// iOS has no API to list display links. An app (or a later module of this repo) that sees
// them, e.g. by swizzling -[CADisplayLink addToRunLoop:forMode:], registers a provider here;
// FrameLog then logs their preferredFrameRateRange and the period iOS granted (link=,
// mainLate=). Without a provider those values are left out.

#import <QuartzCore/QuartzCore.h>

namespace NativeExtras {

using DisplayLinkProvider = NSArray<CADisplayLink *> *(^)(void);

// call on the main thread; nil removes the provider. The block is called on the main
// thread and must be safe against links being added from other threads meanwhile.
void setFrameLogDisplayLinkProvider(DisplayLinkProvider provider);

} // namespace NativeExtras

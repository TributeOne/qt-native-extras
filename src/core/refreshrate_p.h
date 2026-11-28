// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Objective-C++ only (refreshrate_ios.mm, framelog_ios.mm).
#import <QuartzCore/QuartzCore.h>

namespace NativeExtras {

// The frame rate range asked for while the high refresh rate is enabled.
inline CAFrameRateRange highRefreshRateRange() { return CAFrameRateRangeMake(80, 120, 120); }

// The display links added to a run loop since the high refresh rate was first enabled that
// still exist; empty if it never was. For reading only (FrameLog). Any thread.
NSArray<CADisplayLink *> *knownDisplayLinks();

} // namespace NativeExtras

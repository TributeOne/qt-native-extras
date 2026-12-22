// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Objective-C++ only (refreshrate_ios.mm, framelog_ios.mm, frameclock_ios.mm).
#import <QuartzCore/QuartzCore.h>

namespace NativeExtras {

// The frame rate range asked for while the high refresh rate is enabled.
inline CAFrameRateRange highRefreshRateRange() { return CAFrameRateRangeMake(80, 120, 120); }

// The display links added to a run loop since the high refresh rate was first enabled that
// still exist; empty if it never was. For reading only (FrameLog). Any thread.
NSArray<CADisplayLink *> *knownDisplayLinks();

// Qt's display link: the first one added to a run loop on the main thread after the high
// refresh rate was enabled before the application object existed (QIOSScreen adds its link
// while the QGuiApplication is constructed). nil when none was recorded (never enabled, or
// enabled late) or it is gone; *onMainRunLoop tells whether it was added to the main run
// loop. For reading only (FrameClock). Main thread.
CADisplayLink *recordedDisplayLink(bool *onMainRunLoop);

} // namespace NativeExtras

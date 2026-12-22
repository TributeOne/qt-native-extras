// SPDX-License-Identifier: BSD-3-Clause
#pragma once

namespace NativeExtras {

// The platform part of FrameClock (frameclock_ios.mm; elsewhere frameclock_stub.cpp). All
// times in ms on one monotonic base (iOS: CACurrentMediaTime); GUI thread.

// Qt's display link as the clock reads it
struct FrameClockLink
{
    double timestamp = 0; // the vsync it fired for last; 0: never fired
    double duration = 0; // from one of its frames to the next
    double target = 0; // when the frame being made will be shown
    bool paused = true;
    bool onMainRunLoop = false; // added to the main run loop, where Qt's runs
};

// the wall clock
double frameClockNowMs();

// Qt's display link, false where none is known: other platforms, and iOS unless the high
// refresh rate was enabled before the application object (refreshrate.h)
bool frameClockLink(FrameClockLink *link);

} // namespace NativeExtras

// SPDX-License-Identifier: BSD-3-Clause
// iOS part of FrameClock: Qt's display link, recorded by the high refresh rate's method swap
// (refreshrate_ios.mm) when it is added to the run loop. Its target time is when the frame
// being made will be shown, the time Flutter's iOS engine gives its animations
// (vsync_waiter_ios.mm). Compiled with ARC (see CMakeLists.txt).
#include "frameclock_p.h"

#include "refreshrate_p.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>

namespace NativeExtras {

// CADisplayLink's times are on CACurrentMediaTime's clock, in seconds
double frameClockNowMs()
{
    return CACurrentMediaTime() * 1000.0;
}

bool frameClockLink(FrameClockLink *out)
{
    bool onMainRunLoop = false;
    CADisplayLink *link = recordedDisplayLink(&onMainRunLoop);
    if (!link)
        return false;
    out->timestamp = link.timestamp * 1000.0;
    // duration is the display's refresh; at a lower rate asked of the link its frames are
    // further apart (target minus time stamp)
    out->duration = std::max(link.duration, link.targetTimestamp - link.timestamp) * 1000.0;
    out->target = link.targetTimestamp * 1000.0;
    out->paused = link.paused;
    out->onMainRunLoop = onMainRunLoop;
    return true;
}

} // namespace NativeExtras

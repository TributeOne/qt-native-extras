// SPDX-License-Identifier: BSD-3-Clause
// Platforms without a display link to read: FrameClock follows the wall clock.
#include "frameclock_p.h"

#include <QElapsedTimer>

namespace NativeExtras {

double frameClockNowMs()
{
    static const QElapsedTimer timer = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return timer.nsecsElapsed() / 1e6;
}

bool frameClockLink(FrameClockLink *)
{
    return false;
}

} // namespace NativeExtras

// SPDX-License-Identifier: BSD-3-Clause
// Platforms where Qt renders at the display's rate without being asked.
#include "refreshrate.h"

#include <QScreen>

namespace NativeExtras {

void setHighRefreshRateEnabled(bool) {}
bool isHighRefreshRateEnabled() { return false; }

double frameInterval(const QScreen *screen)
{
    const double rate = screen ? screen->refreshRate() : 0.0;
    return 1000.0 / (rate > 1.0 ? rate : 60.0);
}

} // namespace NativeExtras

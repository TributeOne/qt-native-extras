// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QString>

namespace NativeExtras {

// The platform part of FrameLog (framelog_ios.mm; no-ops elsewhere, framelog_stub.cpp).

// at the window's first frame: thermal state, Low Power Mode, the screen's maximum frame
// rate, the Info.plist key and the known display links' preferredFrameRateRange; then
// thermal and power state changes
void frameLogPlatformStart();
// period (ms) of the CADisplayLink that fired last, NaN where none is known
double frameLogLinkPeriodMs();
// on the GUI thread: ms since that link's vsync time stamp, NaN where none is known
double frameLogLinkLatenessMs();

} // namespace NativeExtras

// SPDX-License-Identifier: BSD-3-Clause
// Platforms without display links to inspect: the platform part of FrameLog does nothing.
#include "framelog_p.h"

#include <QtNumeric>

namespace NativeExtras {

void frameLogPlatformStart() {}
double frameLogLinkPeriodMs() { return qQNaN(); }
double frameLogLinkLatenessMs() { return qQNaN(); }

} // namespace NativeExtras

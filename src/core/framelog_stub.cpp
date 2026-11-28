// SPDX-License-Identifier: BSD-3-Clause
// Platforms without display links to inspect: the platform part of FrameLog does nothing.
#include "framelog.h"

namespace NativeExtras {

void frameLogPlatformStart(const QString &) {}
void frameLogLogLinks(const QString &) {}
double frameLogLinkPeriodMs() { return qQNaN(); }
double frameLogLinkLatenessMs() { return qQNaN(); }

} // namespace NativeExtras

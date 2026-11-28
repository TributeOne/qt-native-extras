// SPDX-License-Identifier: BSD-3-Clause
// Platforms where Qt renders at the display's rate without being asked.
#include "refreshrate.h"

namespace NativeExtras {

void setHighRefreshRateEnabled(bool) {}
bool isHighRefreshRateEnabled() { return false; }

} // namespace NativeExtras

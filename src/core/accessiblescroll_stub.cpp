// SPDX-License-Identifier: BSD-3-Clause
// Platforms where Qt's accessibility bridge needs no help with a scroll gesture, or has
// none: Android's and the desktops' ask Qt Quick's items in their own ways.
#include "accessiblescroll.h"
#include "accessiblescroll_p.h"

namespace NativeExtras {

void setAccessibleScrollEnabled(bool) {}
bool isAccessibleScrollEnabled() { return false; }
void AccessibleScroll::setActiveForShell(bool) {}

} // namespace NativeExtras

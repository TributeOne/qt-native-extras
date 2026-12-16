// SPDX-License-Identifier: BSD-3-Clause
// macOS: Qt shows a Menu with popupType Popup.Native as an NSMenu (popupmenu.cpp).
#include "popupmenu_p.h"

namespace NativeExtras {

bool platformPopupMenuAvailable()
{
    return true;
}

} // namespace NativeExtras

// SPDX-License-Identifier: BSD-3-Clause
// macOS: Qt shows a Menu with popupType Popup.Native as an NSMenu (popupmenu.cpp).
#include "popupmenu_p.h"

namespace NativeExtras {

bool platformPopupMenuAvailable()
{
    return true;
}

// the Native backend is Qt's own NSMenu (popupmenu.cpp)
std::unique_ptr<PopupMenuBackend> createPlatformPopupMenuBackend()
{
    return nullptr;
}

} // namespace NativeExtras

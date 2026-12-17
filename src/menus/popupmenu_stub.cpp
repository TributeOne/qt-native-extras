// SPDX-License-Identifier: BSD-3-Clause
// Platforms without the system's menus for PopupMenu: nativeAvailable is false, and every menu
// opens as the Menu of Qt Quick Controls.
#include "popupmenu_p.h"

namespace NativeExtras {

bool platformPopupMenuAvailable()
{
    return false;
}

std::unique_ptr<PopupMenuBackend> createPlatformPopupMenuBackend()
{
    return nullptr;
}

void hideHiddenQtNativeItems(QObject *) { }

void dropQtNativeMenu(QObject *) { }

} // namespace NativeExtras

// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: whether this platform has the system's menus for PopupMenu (popupmenu_macos.cpp;
// none elsewhere, popupmenu_stub.cpp)

namespace NativeExtras {

bool platformPopupMenuAvailable();

} // namespace NativeExtras

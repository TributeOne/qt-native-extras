// SPDX-License-Identifier: BSD-3-Clause
// Platforms without an edit menu of the system for text drawn by Qt, macOS among them (an app
// there shows a context menu, PopupMenu of NativeExtras.Menus): TextEditMenu.supported is
// false.
#include "texteditmenu_p.h"

namespace NativeExtras {

bool platformTextEditMenuAvailable()
{
    return false;
}

std::unique_ptr<TextEditMenuBackend> createPlatformTextEditMenuBackend()
{
    return nullptr;
}

} // namespace NativeExtras

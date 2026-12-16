# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Menus: PopupMenu, which opens a Menu of Qt Quick Controls as the system's menu
# (NSMenu on macOS, through Qt's Popup.Native) or as itself, in the app's style. Nothing native
# on iOS yet. Standalone: no dependency on the other modules.
if(APPLE AND NOT IOS)
    set(platform_sources popupmenu_macos.cpp)
else()
    set(platform_sources popupmenu_stub.cpp)
endif()

nativeextras_add_module(Menus
    SOURCES popupmenu.h popupmenu.cpp popupmenu_p.h ${platform_sources}
)

# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Menus: PopupMenu, which opens a Menu of Qt Quick Controls as the system's menu
# (NSMenu on macOS, through Qt's Popup.Native; UIMenu on iOS 17.4 or later, popupmenu_ios.mm)
# or as itself, in the app's style. Standalone: no dependency on the other modules.
if(IOS)
    set(platform_sources popupmenu_ios.mm)
elseif(APPLE)
    set(platform_sources popupmenu_macos.cpp)
else()
    set(platform_sources popupmenu_stub.cpp)
endif()

# QQuickItemPrivate::explicitVisible tells which entries the app hid (popupmenu.cpp)
find_package(Qt6 REQUIRED COMPONENTS QuickPrivate)

nativeextras_add_module(Menus
    SOURCES popupmenu.h popupmenu.cpp popupmenu_p.h ${platform_sources}
    PRIVATE_LIBRARIES Qt6::QuickPrivate
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasMenus popupmenu_ios.mm)
    target_link_libraries(NativeExtrasMenus PRIVATE "-framework UIKit")
elseif(APPLE)
    # Qt's native menu items, whose visible PopupMenu sets (popupmenu_macos.cpp)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate QuickTemplates2Private)
    target_link_libraries(NativeExtrasMenus PRIVATE Qt6::GuiPrivate Qt6::QuickTemplates2Private)
endif()

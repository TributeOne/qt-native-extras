# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Text: the system's own parts for a text selection that the app draws itself in
# Qt Quick: TextEditMenu, the edit menu (UIEditMenuInteraction on iOS 16 or later). Nothing
# native elsewhere. Standalone: no dependency on the other modules.
if(IOS)
    set(platform_sources texteditmenu_ios.mm)
else()
    set(platform_sources texteditmenu_stub.cpp)
endif()

nativeextras_add_module(Text
    SOURCES texteditmenu.h texteditmenu.cpp texteditmenu_p.h ${platform_sources}
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasText texteditmenu_ios.mm)
    target_link_libraries(NativeExtrasText PRIVATE "-framework UIKit")
endif()

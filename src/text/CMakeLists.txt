# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Text: the system's own parts for a text selection that the app draws itself in
# Qt Quick: TextEditMenu, the edit menu (UIEditMenuInteraction on iOS 16 or later), and
# TextLoupe, the loupe (UITextLoupeSession on iOS 17 or later). Nothing native elsewhere.
# And the system's text size: TextScale, the factor of Dynamic Type on iOS while the app runs;
# 1.0 elsewhere.
# Standalone: no dependency on the other modules.
if(IOS)
    set(platform_sources texteditmenu_ios.mm textloupe_ios.mm textscale_ios.mm)
else()
    set(platform_sources texteditmenu_stub.cpp textloupe_stub.cpp textscale_stub.cpp)
endif()

nativeextras_add_module(Text
    SOURCES texteditmenu.h texteditmenu.cpp texteditmenu_p.h
        textloupe.h textloupe.cpp textloupe_p.h
        textscale.h textscale.cpp textscale_p.h ${platform_sources}
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasText texteditmenu_ios.mm textloupe_ios.mm
        textscale_ios.mm)
    target_link_libraries(NativeExtrasText PRIVATE "-framework UIKit")
endif()

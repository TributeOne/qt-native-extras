# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Physics: iOS-style bouncing and Android-style clamping scroll physics and
# scroll gestures for a Flickable.
if(IOS)
    set(platform_sources editmenu_ios.mm)
else()
    set(platform_sources editmenu_stub.cpp)
endif()

nativeextras_add_module(Physics
    SOURCES flutterphysics.h flutterphysics.cpp platformscroller.h platformscroller.cpp
        pagescroller.h pagescroller.cpp pressrival_p.h editmenu_p.h editmenu.cpp
        texttaps_p.h texttaps.cpp ${platform_sources}
    PRIVATE_LIBRARIES NativeExtrasCore
    IMPORT_MODULES Core
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasPhysics editmenu_ios.mm)
    target_link_libraries(NativeExtrasPhysics PRIVATE "-framework UIKit")
endif()

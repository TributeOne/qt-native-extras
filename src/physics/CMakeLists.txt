# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Physics: iOS-style bouncing and Android-style clamping scroll physics and
# scroll gestures for a Flickable.
if(IOS)
    set(platform_sources editmenu_ios.mm)
else()
    set(platform_sources editmenu_stub.cpp)
endif()

# QQuickFlickablePrivate: a scroller tells the Flickable the velocity of its moves, so that a list
# builds its rows ahead on the side it moves to (flickablevelocity.cpp)
find_package(Qt6 REQUIRED COMPONENTS QuickPrivate)

nativeextras_add_module(Physics
    SOURCES flutterphysics.h flutterphysics.cpp platformscroller.h platformscroller.cpp
        pagescroller.h pagescroller.cpp pressrival_p.h editmenu_p.h editmenu.cpp
        texttaps_p.h texttaps.cpp flickablevelocity_p.h flickablevelocity.cpp
        ${platform_sources}
    PRIVATE_LIBRARIES NativeExtrasCore Qt6::QuickPrivate
    IMPORT_MODULES Core
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasPhysics editmenu_ios.mm)
    target_link_libraries(NativeExtrasPhysics PRIVATE "-framework UIKit")
endif()

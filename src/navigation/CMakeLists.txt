# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Navigation: a page stack with the iOS page transition and back swipe or the
# Android page transition and its predictive back transition.
# pagenavigator.h uses the ported math of the physics module (flutterroute.h includes
# flutterphysics.h), so that one is a public dependency.
# The system's back (systemback_p.h): Android's callbacks through a Java class that goes
# into the app's package (nativeextras_add_android_classes), nothing elsewhere.
if(ANDROID)
    set(platform_sources systemback_android.cpp)
else()
    set(platform_sources systemback_stub.cpp)
endif()

# QQuickItemPrivate::isTabFence: a covered page is no stop of the tab chain (pagenavigator.cpp)
find_package(Qt6 REQUIRED COMPONENTS QuickPrivate)

nativeextras_add_module(Navigation
    SOURCES flutterroute.h flutterroute.cpp pagenavigator.h pagenavigator.cpp
        heldpresses_p.h heldpresses.cpp paintoffset_p.h paintoffset.cpp
        systemback_p.h systemback.cpp ${platform_sources}
    QML_FILES RouteFrame.qml
    PUBLIC_LIBRARIES NativeExtrasPhysics
    PRIVATE_LIBRARIES NativeExtrasCore Qt6::QuickPrivate
    IMPORT_MODULES Physics
)

if(ANDROID)
    nativeextras_android_backend(NativeExtrasNavigation android/SystemBackCallback.java)
endif()

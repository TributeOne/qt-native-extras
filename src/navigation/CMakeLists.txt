# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Navigation: a page stack with iOS-style page transitions and back swipe.
# pagenavigator.h uses the ported math of the physics module (flutterroute.h includes
# flutterphysics.h), so that one is a public dependency.
nativeextras_add_module(Navigation
    SOURCES flutterroute.h flutterroute.cpp pagenavigator.h pagenavigator.cpp
    QML_FILES RouteFrame.qml
    PUBLIC_LIBRARIES NativeExtrasPhysics
    PRIVATE_LIBRARIES NativeExtrasCore
    IMPORT_MODULES Physics
)

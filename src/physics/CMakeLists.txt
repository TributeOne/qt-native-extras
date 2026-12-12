# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Physics: iOS-style bouncing and Android-style clamping scroll physics and
# scroll gestures for a Flickable.
nativeextras_add_module(Physics
    SOURCES flutterphysics.h flutterphysics.cpp platformscroller.h platformscroller.cpp
        pressrival_p.h
    PRIVATE_LIBRARIES NativeExtrasCore
    IMPORT_MODULES Core
)

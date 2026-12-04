# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Media: MediaSession, the app's entry in the system's media controls (lock
# screen, Control Center, headphone buttons) with the audio session on iOS, and the media
# notification with the audio focus on Android (Java classes that go into the app's package,
# nativeextras_add_android_classes), and Now Playing with the media keys on macOS; no backend
# elsewhere yet. It never plays audio. AudioSession (C++ only) lets an app with an audio
# engine of its own lead the audio session on iOS; SystemVolume (C++ only) sets the system's
# volume there, through a view of the system and without a documented interface.
# Standalone: no dependency on the other modules.
if(IOS)
    set(platform_sources mediasession_ios.mm ios/MediaSessionController.swift
        audiosession_ios.mm systemvolume_ios.mm)
elseif(APPLE)
    set(platform_sources mediasession_macos.mm audiosession_stub.cpp systemvolume_stub.cpp)
elseif(ANDROID)
    set(platform_sources mediasession_android.cpp audiosession_stub.cpp systemvolume_stub.cpp)
else()
    set(platform_sources mediasession_stub.cpp audiosession_stub.cpp systemvolume_stub.cpp)
endif()

nativeextras_add_module(Media
    SOURCES mediasession.h mediasession.cpp mediametadata.h mediametadata.cpp
        mediasessionbackend_p.h mediasessionhub_p.h mediasessionhub.cpp
        audiosession.h audiosession.cpp audiosession_p.h systemvolume.h ${platform_sources}
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasMedia mediasession_ios.mm audiosession_ios.mm
        systemvolume_ios.mm)
    # mediasession_ios.mm reads the Swift classes through the generated NativeExtrasMedia-Swift.h
    set_target_properties(NativeExtrasMedia PROPERTIES
        XCODE_ATTRIBUTE_SWIFT_VERSION 5.0
        XCODE_ATTRIBUTE_SWIFT_OBJC_INTERFACE_HEADER_NAME NativeExtrasMedia-Swift.h
        XCODE_ATTRIBUTE_DEFINES_MODULE YES
        XCODE_ATTRIBUTE_PRODUCT_MODULE_NAME NativeExtrasMedia
        Swift_LANGUAGE_VERSION 5
    )
    target_link_libraries(NativeExtrasMedia PRIVATE
        "-framework UIKit" "-framework AVFoundation" "-framework MediaPlayer")
endif()

if(APPLE AND NOT IOS)
    # ARC, which no generator turns on for CMake targets
    set_source_files_properties(mediasession_macos.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_link_libraries(NativeExtrasMedia PRIVATE
        "-framework AppKit" "-framework MediaPlayer")
endif()

if(ANDROID)
    nativeextras_android_backend(NativeExtrasMedia
        android/MediaSessionController.java android/MediaSessionService.java)
endif()

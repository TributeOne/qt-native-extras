# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Media: lock screen and Control Center controls and the audio session (iOS);
# a stub elsewhere. Standalone: no dependency on the other modules.
if(IOS)
    set(platform_sources systemmedia_ios.mm ios/SystemMedia.swift)
else()
    set(platform_sources systemmedia_stub.cpp)
endif()

nativeextras_add_module(Media
    SOURCES systemmedia.h ${platform_sources}
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasMedia systemmedia_ios.mm)
    # systemmedia_ios.mm reads the Swift classes through the generated NativeExtrasMedia-Swift.h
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

# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Shell: the app shell (tab bar, navigation bar per tab, search tab, accessory
# bar) behind one QML interface, with the system's bars on iOS 26 or later and Qt Quick
# Controls everywhere. It follows the PageNavigator of each tab, so Navigation is a
# dependency; Core has the frame clock both run on. The Qt Quick backend (QtQuickBars.qml)
# imports QtQuick.Controls and QtQuick.Layouts: an app needs Qt Quick Controls at run time
# (statically linked apps get it through the import scan of this module's QML file). The
# scroll edge effect drawn by the shell (ScrollEdgeBlur.qml) has its own shaders
# (scrolledge*.frag), compiled by Qt Shader Tools when the module is built. Keyboard gives
# the software keyboard as an inset of the window (keyboard_ios.mm on iOS, keyboard_stub.cpp
# with QInputMethod elsewhere).

if(IOS)
    set(platform_sources
        shellbackend_ios.mm shellaccessibility_ios.mm shellaccessibility_p.h
        ios/ShellController.swift ios/NavigationBarController.swift
        ios/AccessoryBarView.swift ios/PassthroughHostView.swift
        ios/ShellAccessibility.swift systembars_stub.cpp keyboard_ios.mm)
elseif(ANDROID)
    set(platform_sources shellbackend_stub.cpp systembars_android.cpp keyboard_stub.cpp)
else()
    set(platform_sources shellbackend_stub.cpp systembars_stub.cpp keyboard_stub.cpp)
endif()

# the Qt Quick backend's bars and the drawn scroll edge effect: created by
# quickshellbackend.cpp and appshell.cpp, not types for apps
set_source_files_properties(QtQuickBars.qml ScrollEdgeBlur.qml
    PROPERTIES QT_QML_INTERNAL_TYPE TRUE)

nativeextras_add_module(Shell
    SOURCES appshell.h appshell.cpp shelltab.h shelltab.cpp
        shellaction.h shellaction.cpp shellicon.h shellicon.cpp
        shellaccessory.h shellaccessory.cpp navigationbar.h navigationbar.cpp
        scrolledgetracker_p.h scrolledgetracker.cpp
        shellbackend_p.h quickshellbackend.cpp systembars_p.h
        keyboard.h keyboard.cpp keyboard_p.h keyboardinset_p.h keyboardinset.cpp
        ${platform_sources}
    QML_FILES QtQuickBars.qml ScrollEdgeBlur.qml
    QML_DEPENDENCIES NativeExtras.Navigation
    PRIVATE_LIBRARIES NativeExtrasNavigation NativeExtrasCore
    IMPORT_MODULES Navigation
)

# next to ScrollEdgeBlur.qml in the resources, which names them without a path
qt_add_shaders(NativeExtrasShell "nativeextras_shell_shaders"
    PREFIX "/qt/qml/NativeExtras/Shell"
    FILES scrolledgereduce.frag scrolledgeblur.frag scrolledgeband.frag
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasShell shellbackend_ios.mm shellaccessibility_ios.mm
        keyboard_ios.mm)
    # shellbackend_ios.mm reads the Swift classes through the generated NativeExtrasShell-Swift.h
    set_target_properties(NativeExtrasShell PROPERTIES
        XCODE_ATTRIBUTE_SWIFT_VERSION 5.0
        XCODE_ATTRIBUTE_SWIFT_OBJC_INTERFACE_HEADER_NAME NativeExtrasShell-Swift.h
        XCODE_ATTRIBUTE_DEFINES_MODULE YES
        XCODE_ATTRIBUTE_PRODUCT_MODULE_NAME NativeExtrasShell
        Swift_LANGUAGE_VERSION 5
    )
    target_link_libraries(NativeExtrasShell PRIVATE "-framework UIKit" "-framework QuartzCore")
endif()

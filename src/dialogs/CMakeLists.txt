# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Dialogs: Alert, a question or notice with a few buttons, shown by the system
# (UIAlertController on iOS, NSAlert on macOS) or by Qt Quick Controls in the app's style;
# GlassBox, a box in the middle of the screen that shows an item of the app, of the system's
# glass on iOS 26 or later or a pane of Qt Quick Controls; and Sheet, the same for a sheet
# from the lower edge, the system's on iOS 26 or later. The Qt Quick backends
# (QtQuickAlert.qml, QtQuickContainer.qml) import QtQuick.Controls, the alert's also
# QtQuick.Layouts: an app needs Qt Quick Controls at run time. Core is a private dependency:
# it has what makes Qt's iOS plugin forget a hosted window's accessibility elements
# (accessibleplugin_p.h).
if(IOS)
    set(platform_sources alert_ios.mm glassbox_ios.mm hostedcontent_ios.mm presenter_ios_p.h
        sheet_ios.mm sheetmotion_p.h
        keysaftercontainer_p.h keysaftercontainer_ios.mm)
elseif(APPLE)
    set(platform_sources alert_macos.mm glassbox_stub.cpp sheet_stub.cpp)
else()
    set(platform_sources alert_stub.cpp glassbox_stub.cpp sheet_stub.cpp)
endif()

# the Qt Quick backends' items, created by quickalertbackend.cpp and quickcontainer.cpp; not
# types for apps
set_source_files_properties(QtQuickAlert.qml QtQuickContainer.qml
    PROPERTIES QT_QML_INTERNAL_TYPE TRUE)

nativeextras_add_module(Dialogs
    SOURCES alert.h alert.cpp alertbackend_p.h quickalertbackend.cpp
        glassbox.h glassbox.cpp glassboxbackend_p.h quickglassboxbackend.cpp
        declared_p.h declared.cpp hostedcontent_p.h hostedcontent.cpp
        sheet.h sheet.cpp sheetbackend_p.h quicksheetbackend.cpp
        quickcontainer_p.h quickcontainer.cpp
        ${platform_sources}
    QML_FILES QtQuickAlert.qml QtQuickContainer.qml
    PRIVATE_LIBRARIES NativeExtrasCore
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasDialogs alert_ios.mm glassbox_ios.mm
        hostedcontent_ios.mm sheet_ios.mm keysaftercontainer_ios.mm)
    target_link_libraries(NativeExtrasDialogs PRIVATE "-framework UIKit"
        "-framework QuartzCore")
elseif(APPLE)
    # ARC, which no generator turns on for CMake targets
    set_source_files_properties(alert_macos.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_link_libraries(NativeExtrasDialogs PRIVATE "-framework AppKit")
endif()

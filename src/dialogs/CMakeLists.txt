# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Dialogs: Alert, a question or notice with a few buttons, shown by the system
# (UIAlertController on iOS, NSAlert on macOS) or by Qt Quick Controls in the app's style. The
# Qt Quick backend (QtQuickAlert.qml) imports QtQuick.Controls and QtQuick.Layouts: an app
# needs Qt Quick Controls at run time. Standalone: no dependency on the other modules.
if(IOS)
    set(platform_sources alert_ios.mm)
elseif(APPLE)
    set(platform_sources alert_macos.mm)
else()
    set(platform_sources alert_stub.cpp)
endif()

# the Qt Quick backend's dialog, created by quickalertbackend.cpp; not a type for apps
set_source_files_properties(QtQuickAlert.qml PROPERTIES QT_QML_INTERNAL_TYPE TRUE)

nativeextras_add_module(Dialogs
    SOURCES alert.h alert.cpp alertbackend_p.h quickalertbackend.cpp ${platform_sources}
    QML_FILES QtQuickAlert.qml
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasDialogs alert_ios.mm)
    target_link_libraries(NativeExtrasDialogs PRIVATE "-framework UIKit")
elseif(APPLE)
    # ARC, which no generator turns on for CMake targets
    set_source_files_properties(alert_macos.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_link_libraries(NativeExtrasDialogs PRIVATE "-framework AppKit")
endif()

# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Core: the frame clock the other modules animate on, frame measurement, the
# opt-in request for the display's high refresh rate, the opt-in interactive render thread,
# the opt-in scroll gesture of VoiceOver for what scrolls in Qt Quick and the opt-in repair
# of an item view's rows for assistive technology. accessibleplugin_ios.mm holds what the
# modules lean on in the accessibility code of Qt's iOS plugin; Dialogs uses it too.
# touchactivity.cpp and composedlayers.cpp have no user but refreshrate_ios.mm and their
# tests.
if(IOS)
    set(platform_sources frameclock_ios.mm framelog_ios.mm refreshrate_ios.mm refreshrate_p.h
        touchprecision_ios.mm accessiblescroll_ios.mm accessiblerows_ios.mm
        accessibleplugin_p.h accessibleplugin_ios.mm)
else()
    set(platform_sources frameclock_stub.cpp framelog_stub.cpp refreshrate_stub.cpp
        touchprecision_stub.cpp accessiblescroll_stub.cpp accessiblerows_stub.cpp)
endif()
# Qt's QThread::setServiceLevel() reaches the scheduling class on iOS and macOS; on Windows it
# means something else (renderthread_stub.cpp)
if(APPLE)
    list(APPEND platform_sources renderthread_apple.cpp)
else()
    list(APPEND platform_sources renderthread_stub.cpp)
endif()

# QMutableEventPoint and QPointingDevicePrivate: TouchPrecision corrects the points of the
# touch events (touchprecision.cpp)
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)

nativeextras_add_module(Core
    SOURCES frameclock.h frameclock_p.h frameclock.cpp framelog.h framelog.cpp framelog_p.h
        refreshrate.h
        renderthread.h renderthread_p.h renderthread.cpp
        composedlayers_p.h composedlayers.cpp
        keyboardfirst_p.h keyboardfirst.cpp
        touchactivity_p.h touchactivity.cpp
        touchprecision_p.h touchprecision.cpp
        accessiblescroll.h accessiblescroll_p.h accessiblescroll.cpp
        accessiblerows.h accessiblerows_p.h accessiblerows.cpp
        ${platform_sources}
    PRIVATE_LIBRARIES Qt6::GuiPrivate
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasCore frameclock_ios.mm framelog_ios.mm
        refreshrate_ios.mm touchprecision_ios.mm accessiblescroll_ios.mm accessiblerows_ios.mm
        accessibleplugin_ios.mm)
    target_link_libraries(NativeExtrasCore PRIVATE "-framework UIKit" "-framework QuartzCore")
endif()

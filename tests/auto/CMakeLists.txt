# SPDX-License-Identifier: BSD-3-Clause
# The automated tests: the host app of the comparison tests, and the Qt Test programs of
# the media session, the audio session, the background task, the scroller's presses, its
# trackpad scrolling, its edges under a ListView's own fixups and its end in mid-work, the
# frame clock, the render thread's class, the keyboard's inset, alerts, the glass box, the
# sheet, the guards on Qt's iOS accessibility code, VoiceOver's scroll, an item view's rows
# for assistive technology, and the system's text size.
# The host's test code (physicstest.cpp, routetest.cpp) is compiled into this app only; it
# reaches into the modules' classes as a friend.
if(ANDROID)
    # The host's package is a debug package in every build type, as the packages of Qt's
    # own tests are: Qt for Android passes command-line arguments from the start intent
    # only to a debuggable app, and adb reads an app's files (run-as) only when it is
    # debuggable. tools/android_host.py needs both. The code inside is compiled as the
    # build type says.
    set(QT_ANDROID_DEPLOYMENT_TYPE Debug)
endif()

qt_add_executable(NativeExtrasTestHost main.cpp)

qt_add_qml_module(NativeExtrasTestHost
    URI NativeExtrasTestHost
    # not the default, <binary dir>/NativeExtrasTestHost: on Linux that is where the program
    # itself goes
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/NativeExtrasTestHost"
    QML_FILES Main.qml
    SOURCES testdriver.h testdriver.cpp physicstest.h physicstest.cpp routetest.h routetest.cpp
        testshellbackend.h
    IMPORT_PATH "${NATIVEEXTRAS_QML_IMPORT_PATH}"
)

# routetest.cpp reports touches like a platform plugin does (QWindowSystemInterface), as
# Qt's own tests do; that interface is private API of Qt Gui
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)

target_link_libraries(NativeExtrasTestHost PRIVATE
    Qt6::Quick
    Qt6::GuiPrivate
    NativeExtras::Core
    NativeExtras::Physics
    NativeExtras::Navigation
    NativeExtras::Shell
)

# Pass your own on the command line: -DNATIVEEXTRAS_TEST_BUNDLE_ID=com.yourdomain.testhost
set(NATIVEEXTRAS_TEST_BUNDLE_ID "com.example.nativeextras.testhost" CACHE STRING
    "Bundle identifier of the test host app")
set_target_properties(NativeExtrasTestHost PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER ${NATIVEEXTRAS_TEST_BUNDLE_ID}
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${NATIVEEXTRAS_TEST_BUNDLE_ID}
    WIN32_EXECUTABLE TRUE
)

if(IOS)
    # NATIVEEXTRAS_DEVELOPMENT_TEAM: see the top-level CMakeLists.txt
    if(NATIVEEXTRAS_DEVELOPMENT_TEAM)
        set_target_properties(NativeExtrasTestHost PROPERTIES
            XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ${NATIVEEXTRAS_DEVELOPMENT_TEAM})
    endif()
    set_target_properties(NativeExtrasTestHost PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET 17.0
        # Qt's template plus CADisableMinimumFrameDurationOnPhone (120 Hz on ProMotion)
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in
    )
endif()

# MediaSession's platform-independent part against a recording backend
# (testmediasessionbackend.h): a plain Qt Test program, run by CTest. Not built for iOS,
# where the module has its real backend and the hand test (tests/manual/media.md), nor for
# Android, where a console program would have to be packaged as an app of its own and tests
# nothing the desktop run does not.
if(NOT IOS AND NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(NativeExtrasMediaTest mediasessiontest.cpp testmediasessionbackend.h)
    target_link_libraries(NativeExtrasMediaTest PRIVATE Qt6::Test NativeExtras::Media)
    add_test(NAME mediasession COMMAND NativeExtrasMediaTest)

    # What AudioSession and BackgroundTask do by themselves, on a platform without an audio
    # session and without background tasks; their iOS backends are proven on a device.
    qt_add_executable(NativeExtrasAudioSessionTest audiosessiontest.cpp)
    target_link_libraries(NativeExtrasAudioSessionTest PRIVATE Qt6::Test NativeExtras::Media)
    add_test(NAME audiosession COMMAND NativeExtrasAudioSessionTest)

    qt_add_executable(NativeExtrasBackgroundTaskTest backgroundtasktest.cpp)
    target_link_libraries(NativeExtrasBackgroundTaskTest PRIVATE
        Qt6::Test NativeExtras::Background)
    add_test(NAME backgroundtask COMMAND NativeExtrasBackgroundTaskTest)

    # PlatformScroller's pressThrough mode under real touch and mouse events in a window,
    # with Qt Quick Controls as rows; runs on the offscreen platform.
    qt_add_executable(NativeExtrasPressThroughTest pressthroughtest.cpp)
    target_link_libraries(NativeExtrasPressThroughTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick NativeExtras::Physics NativeExtras::Navigation
        NativeExtras::Core)
    add_test(NAME pressthrough COMMAND NativeExtrasPressThroughTest -platform offscreen)

    # PlatformScroller's trackpad scrolling under wheel events with phases, as Qt's macOS
    # backend reports them; runs on the offscreen platform.
    qt_add_executable(NativeExtrasTrackpadTest trackpadtest.cpp)
    target_link_libraries(NativeExtrasTrackpadTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics)
    add_test(NAME trackpad COMMAND NativeExtrasTrackpadTest -platform offscreen)

    # PlatformScroller against a ListView that re-estimates its bounds and puts an
    # overscrolled content back onto them itself; runs on the offscreen platform.
    qt_add_executable(NativeExtrasTopEdgeTest topedgetest.cpp)
    target_link_libraries(NativeExtrasTopEdgeTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics)
    add_test(NAME topedge COMMAND NativeExtrasTopEdgeTest -platform offscreen)

    # PlatformScroller when it or its list is deleted in the middle of its work; runs on
    # the offscreen platform.
    qt_add_executable(NativeExtrasScrollerLifetimeTest scrollerlifetimetest.cpp)
    target_link_libraries(NativeExtrasScrollerLifetimeTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics)
    add_test(NAME scrollerlifetime
        COMMAND NativeExtrasScrollerLifetimeTest -platform offscreen)

    # The system's edit menu while a list scrolls; runs on the offscreen platform.
    qt_add_executable(NativeExtrasEditMenuTest editmenutest.cpp)
    target_link_libraries(NativeExtrasEditMenuTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics)
    add_test(NAME editmenu COMMAND NativeExtrasEditMenuTest -platform offscreen)

    # Two and three taps of a finger in a text field; runs on the offscreen platform.
    qt_add_executable(NativeExtrasTextTapsTest texttapstest.cpp)
    target_link_libraries(NativeExtrasTextTapsTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics)
    add_test(NAME texttaps COMMAND NativeExtrasTextTapsTest -platform offscreen)

    # PlatformScroller on content that fits into its list (alwaysScrollable); runs on the
    # offscreen platform.
    qt_add_executable(NativeExtrasShortContentTest shortcontenttest.cpp)
    target_link_libraries(NativeExtrasShortContentTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics)
    add_test(NAME shortcontent COMMAND NativeExtrasShortContentTest -platform offscreen)

    # What a pull to refresh reads from PlatformScroller, with Flutter's numbers; runs on the
    # offscreen platform.
    qt_add_executable(NativeExtrasPullTest pulltest.cpp)
    target_link_libraries(NativeExtrasPullTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics)
    add_test(NAME pull COMMAND NativeExtrasPullTest -platform offscreen)

    # Pages side by side with a vertical list in each; runs on the offscreen platform.
    qt_add_executable(NativeExtrasPageScrollerTest pagescrollertest.cpp)
    target_link_libraries(NativeExtrasPageScrollerTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Physics NativeExtras::Navigation)
    add_test(NAME pagescroller COMMAND NativeExtrasPageScrollerTest -platform offscreen)

    # The order in which the keyboard closes and the focus leaves a text field, with an input
    # context that stands in for iOS's; runs on the offscreen platform.
    qt_add_executable(NativeExtrasKeyboardFirstTest keyboardfirsttest.cpp)
    target_link_libraries(NativeExtrasKeyboardFirstTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick NativeExtras::Navigation NativeExtras::Physics
        NativeExtras::Core NativeExtras::Shell)
    add_test(NAME keyboardfirst COMMAND NativeExtrasKeyboardFirstTest -platform offscreen)

    # The finger's exact position and time behind Qt's rounded touches, and the scroller by
    # them; runs on the offscreen platform.
    qt_add_executable(NativeExtrasExactTouchTest exacttouchtest.cpp)
    target_link_libraries(NativeExtrasExactTouchTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick NativeExtras::Physics NativeExtras::Core)
    add_test(NAME exacttouch COMMAND NativeExtrasExactTouchTest -platform offscreen)

    # The finger's exact position, press position and velocity put into the touch events
    # before Qt Quick delivers them; runs on the offscreen platform.
    qt_add_executable(NativeExtrasTouchCorrectionTest touchcorrectiontest.cpp)
    target_link_libraries(NativeExtrasTouchCorrectionTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick NativeExtras::Core)
    add_test(NAME touchcorrection COMMAND NativeExtrasTouchCorrectionTest -platform offscreen)
    # the same under an application made again in the same process
    add_test(NAME touchcorrection-newapp
        COMMAND NativeExtrasTouchCorrectionTest --recreate-application)

    # The frames around the lift of a finger: a fling, the stretch at an edge and a page go on
    # without a standing frame; runs on the offscreen platform.
    qt_add_executable(NativeExtrasFlingStartTest flingstarttest.cpp)
    target_link_libraries(NativeExtrasFlingStartTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick NativeExtras::Navigation NativeExtras::Physics
        NativeExtras::Core)
    add_test(NAME flingstart COMMAND NativeExtrasFlingStartTest -platform offscreen)

    # Presses while pages move: a popped page lets them through; runs on the offscreen platform.
    qt_add_executable(NativeExtrasLeavingPageTest leavingpagetest.cpp)
    target_link_libraries(NativeExtrasLeavingPageTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Navigation NativeExtras::Physics)
    add_test(NAME leavingpage COMMAND NativeExtrasLeavingPageTest -platform offscreen)

    # A covered page keeps its layout and is offstage; a hidden list keeps its place; runs on
    # the offscreen platform.
    find_package(Qt6 REQUIRED COMPONENTS QuickControls2)
    qt_add_executable(NativeExtrasOffstageTest offstagetest.cpp)
    target_link_libraries(NativeExtrasOffstageTest PRIVATE
        Qt6::Test Qt6::Quick Qt6::QuickControls2 NativeExtras::Navigation NativeExtras::Physics)
    add_test(NAME offstage COMMAND NativeExtrasOffstageTest -platform offscreen)

    # A page that says no to going back (PageNavigator.canPop); runs on the offscreen platform.
    qt_add_executable(NativeExtrasPopVetoTest popvetotest.cpp)
    target_link_libraries(NativeExtrasPopVetoTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Navigation NativeExtras::Physics)
    add_test(NAME popveto COMMAND NativeExtrasPopVetoTest -platform offscreen)

    # Several pages at once, pages without motion, and the order in which they are deleted; runs
    # on the offscreen platform.
    qt_add_executable(NativeExtrasPageStackTest pagestacktest.cpp)
    target_link_libraries(NativeExtrasPageStackTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Navigation)
    add_test(NAME pagestack COMMAND NativeExtrasPageStackTest -platform offscreen)

    # A PageNavigator in a page of another one; runs on the offscreen platform.
    qt_add_executable(NativeExtrasNestedTest nestedtest.cpp)
    target_link_libraries(NativeExtrasNestedTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Navigation NativeExtras::Physics)
    add_test(NAME nested COMMAND NativeExtrasNestedTest -platform offscreen)

    # Alert against a recording backend, and its Qt Quick backend in a window; runs on the
    # offscreen platform.
    find_package(Qt6 REQUIRED COMPONENTS QuickControls2)
    qt_add_executable(NativeExtrasAlertTest alerttest.cpp testalertbackend.h)
    target_link_libraries(NativeExtrasAlertTest PRIVATE
        Qt6::Test Qt6::Quick Qt6::QuickControls2 NativeExtras::Dialogs)
    add_test(NAME alert COMMAND NativeExtrasAlertTest -platform offscreen)

    # GlassBox against a recording backend, its Qt Quick backend in a window, and the hosting
    # of an item in a window of its own; runs on the offscreen platform.
    qt_add_executable(NativeExtrasGlassBoxTest glassboxtest.cpp testglassboxbackend.h)
    target_link_libraries(NativeExtrasGlassBoxTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick Qt6::QuickControls2 NativeExtras::Dialogs)
    add_test(NAME glassbox COMMAND NativeExtrasGlassBoxTest -platform offscreen)

    # Sheet against a recording backend, its Qt Quick backend in a window, and what it added
    # to the hosting core (the scale, what a drag would scroll); runs on the offscreen
    # platform.
    qt_add_executable(NativeExtrasSheetTest sheettest.cpp testsheetbackend.h
        testglassboxbackend.h)
    target_link_libraries(NativeExtrasSheetTest PRIVATE
        Qt6::Test Qt6::Quick Qt6::QuickControls2 NativeExtras::Dialogs)
    add_test(NAME sheet COMMAND NativeExtrasSheetTest -platform offscreen)

    # What the modules lean on in the accessibility code of Qt's iOS plugin
    # (src/core/accessibleplugin_p.h): the guards. The file is part of the iOS library only;
    # it needs nothing but Foundation and is compiled into this test, which runs on a Mac.
    if(APPLE AND NOT IOS)
        qt_add_executable(NativeExtrasAccessiblePluginTest accessibleplugintest.mm
            ${PROJECT_SOURCE_DIR}/src/core/accessibleplugin_ios.mm)
        set_source_files_properties(accessibleplugintest.mm
            ${PROJECT_SOURCE_DIR}/src/core/accessibleplugin_ios.mm
            PROPERTIES COMPILE_OPTIONS -fobjc-arc)
        target_include_directories(NativeExtrasAccessiblePluginTest PRIVATE
            ${PROJECT_SOURCE_DIR}/src/core)
        target_link_libraries(NativeExtrasAccessiblePluginTest PRIVATE
            Qt6::Test "-framework Foundation")
        add_test(NAME accessibleplugin COMMAND NativeExtrasAccessiblePluginTest)
    endif()

    # What VoiceOver's scroll gesture moves and how far (src/core/accessiblescroll_p.h): the
    # rule on Flickables in a window; runs on the offscreen platform.
    qt_add_executable(NativeExtrasAccessibleScrollTest accessiblescrolltest.cpp)
    target_link_libraries(NativeExtrasAccessibleScrollTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Core)
    add_test(NAME accessiblescroll COMMAND NativeExtrasAccessibleScrollTest -platform offscreen)

    # Which delegates of an item view are told to assistive technology after it has moved
    # (src/core/accessiblerows_p.h): Qt's fault shown, then the repair; offscreen.
    qt_add_executable(NativeExtrasAccessibleRowsTest accessiblerowstest.cpp)
    target_link_libraries(NativeExtrasAccessibleRowsTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Core)
    add_test(NAME accessiblerows COMMAND NativeExtrasAccessibleRowsTest -platform offscreen)

    # Where the native sheet puts Qt's view (src/dialogs/sheetmotion_p.h): the function its
    # alignment calls; a header, the same on every platform.
    qt_add_executable(NativeExtrasSheetMotionTest sheetmotiontest.cpp)
    target_include_directories(NativeExtrasSheetMotionTest PRIVATE
        ${PROJECT_SOURCE_DIR}/src/dialogs)
    target_link_libraries(NativeExtrasSheetMotionTest PRIVATE Qt6::Test)
    add_test(NAME sheetmotion COMMAND NativeExtrasSheetMotionTest)

    # The rule for the system's first responder after a container has gone
    # (src/dialogs/keysaftercontainer_p.h): a header, the same on every platform.
    qt_add_executable(NativeExtrasKeysAfterContainerTest keysaftercontainertest.cpp)
    target_include_directories(NativeExtrasKeysAfterContainerTest PRIVATE
        ${PROJECT_SOURCE_DIR}/src/dialogs)
    target_link_libraries(NativeExtrasKeysAfterContainerTest PRIVATE Qt6::Test)
    add_test(NAME keysaftercontainer COMMAND NativeExtrasKeysAfterContainerTest)

    # PopupMenu with a Menu of Qt Quick Controls, against a recording backend of the system's
    # menu, and through Qt's own native menus into recording ones of Qt's platform interface
    # (testplatformmenus.h, private API of Qt Gui); runs on the offscreen platform.
    qt_add_executable(NativeExtrasPopupMenuTest popupmenutest.cpp testpopupmenubackend.h
        testplatformmenus.h)
    target_link_libraries(NativeExtrasPopupMenuTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick Qt6::QuickControls2 NativeExtras::Menus)
    add_test(NAME popupmenu COMMAND NativeExtrasPopupMenuTest -platform offscreen)

    # TextEditMenu against a recording backend of the system's edit menu; runs on the
    # offscreen platform.
    qt_add_executable(NativeExtrasTextEditMenuTest texteditmenutest.cpp
        testtexteditmenubackend.h)
    target_link_libraries(NativeExtrasTextEditMenuTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Text)
    add_test(NAME texteditmenu COMMAND NativeExtrasTextEditMenuTest -platform offscreen)

    # TextLoupe against a recording backend of the system's loupe; runs on the offscreen
    # platform.
    qt_add_executable(NativeExtrasTextLoupeTest textloupetest.cpp testtextloupebackend.h)
    target_link_libraries(NativeExtrasTextLoupeTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Text)
    add_test(NAME textloupe COMMAND NativeExtrasTextLoupeTest -platform offscreen)

    # The back swipe that begins beside the scroller a page declares; runs on the offscreen
    # platform.
    qt_add_executable(NativeExtrasBarSwipeTest barswipetest.cpp)
    target_link_libraries(NativeExtrasBarSwipeTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Navigation NativeExtras::Physics)
    add_test(NAME barswipe COMMAND NativeExtrasBarSwipeTest -platform offscreen)

    # Rows swiped sideways in a pressThrough list on a page with a back swipe strip: who
    # gets the touch, recorded for two rules of keeping the grab; runs on the offscreen
    # platform.
    qt_add_executable(NativeExtrasSwipeRowTest swiperowtest.cpp)
    target_link_libraries(NativeExtrasSwipeRowTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick NativeExtras::Navigation NativeExtras::Physics
        NativeExtras::Core)
    add_test(NAME swiperow COMMAND NativeExtrasSwipeRowTest -platform offscreen)
    # the contract of sidewaysDrag with Qt Quick's touch compression on (its default): the
    # rows see the moves merged per frame
    add_test(NAME swiperow-compressed COMMAND NativeExtrasSwipeRowTest -platform offscreen
        sidewaysContract sidewaysSlowSwipeWithDrift_rowKeepsTouch
        sidewaysFastSwipeWithDrift_rowKeepsTouch sidewaysVerticalDrag_listScrolls)
    set_tests_properties(swiperow-compressed PROPERTIES ENVIRONMENT SWIPEROW_TOUCH_COMPRESSION=1)

    # When a finger is down, for the touch rate of the high refresh rate; runs on the
    # offscreen platform.
    qt_add_executable(NativeExtrasTouchActivityTest touchactivitytest.cpp)
    target_link_libraries(NativeExtrasTouchActivityTest PRIVATE
        Qt6::Test Qt6::Gui NativeExtras::Core)
    add_test(NAME touchactivity COMMAND NativeExtrasTouchActivityTest -platform offscreen)

    # Which page of a PageNavigator gets the keys; runs on the offscreen platform.
    qt_add_executable(NativeExtrasFocusTest focustest.cpp)
    target_link_libraries(NativeExtrasFocusTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Navigation)
    add_test(NAME focus COMMAND NativeExtrasFocusTest -platform offscreen)

    # When Qt's layers are not opaque, for the first pictures after an activation; runs on
    # the offscreen platform.
    qt_add_executable(NativeExtrasComposedLayersTest composedlayerstest.cpp)
    target_link_libraries(NativeExtrasComposedLayersTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Core)
    add_test(NAME composedlayers COMMAND NativeExtrasComposedLayersTest -platform offscreen)

    # FrameClock's frame time from a fake display link and wall clock, and a fling's positions
    # on tick times measured on an iPhone; runs on the offscreen platform.
    qt_add_executable(NativeExtrasFrameClockTest frameclocktest.cpp)
    target_link_libraries(NativeExtrasFrameClockTest PRIVATE
        Qt6::Test Qt6::Gui NativeExtras::Core NativeExtras::Physics)
    add_test(NAME frameclock COMMAND NativeExtrasFrameClockTest -platform offscreen)

    # The interactive render thread: the hook's rule on threads of the test's own, which
    # windows it reaches, and on iOS and macOS the class Qt's High gives a thread; runs on the
    # offscreen platform.
    qt_add_executable(NativeExtrasRenderThreadTest renderthreadtest.cpp)
    target_link_libraries(NativeExtrasRenderThreadTest PRIVATE
        Qt6::Test Qt6::Quick NativeExtras::Core)
    add_test(NAME renderthread COMMAND NativeExtrasRenderThreadTest -platform offscreen)
    # a real window on a render thread: the offscreen platform renders with Qt Quick's
    # software backend, on the main thread unless the threaded loop is asked for
    add_test(NAME renderthread-threaded
        COMMAND NativeExtrasRenderThreadTest -platform offscreen realWindow)
    set_tests_properties(renderthread-threaded PROPERTIES ENVIRONMENT QSG_RENDER_LOOP=threaded)
    # the same with the switch turned on before the application object, as an app does
    add_test(NAME renderthread-threaded-early
        COMMAND NativeExtrasRenderThreadTest -platform offscreen realWindow:on)
    set_tests_properties(renderthread-threaded-early
        PROPERTIES ENVIRONMENT "QSG_RENDER_LOOP=threaded;RENDERTHREAD_ENABLE_FIRST=1")

    # Keyboard's inset: the port of Flutter's iOS keyboard following against
    # tools/keyboard_ref.py, the singleton on the frame clock, and whose keyboard is an inset,
    # with an input context that stands in for a system's keyboard; runs on the offscreen
    # platform.
    qt_add_executable(NativeExtrasKeyboardTest keyboardtest.cpp)
    target_link_libraries(NativeExtrasKeyboardTest PRIVATE
        Qt6::Test Qt6::GuiPrivate Qt6::Quick NativeExtras::Shell NativeExtras::Core)
    add_test(NAME keyboard COMMAND NativeExtrasKeyboardTest -platform offscreen)

    # TextScale: the table of the system's text sizes against the Flutter engine's numbers,
    # and the singleton's change signals, in C++ and through QML; runs on the offscreen
    # platform.
    qt_add_executable(NativeExtrasTextScaleTest textscaletest.cpp)
    target_link_libraries(NativeExtrasTextScaleTest PRIVATE
        Qt6::Test Qt6::Qml NativeExtras::Text)
    add_test(NAME textscale COMMAND NativeExtrasTextScaleTest -platform offscreen)

    # A test that does not end (a window that never shows, a program that hangs as it
    # leaves) is ended and counted as failed
    get_property(all_tests DIRECTORY PROPERTY TESTS)
    set_tests_properties(${all_tests} PROPERTIES TIMEOUT 600)
endif()

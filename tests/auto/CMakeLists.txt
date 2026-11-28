# SPDX-License-Identifier: BSD-3-Clause
# The host app of the automated tests. The test code (physicstest.cpp, routetest.cpp) is
# compiled into this app only; it reaches into the modules' classes as a friend.
qt_add_executable(NativeExtrasTestHost main.cpp)

qt_add_qml_module(NativeExtrasTestHost
    URI NativeExtrasTestHost
    QML_FILES Main.qml
    SOURCES testdriver.h testdriver.cpp physicstest.h physicstest.cpp routetest.h routetest.cpp
        testshellbackend.h
    IMPORT_PATH "${NATIVEEXTRAS_QML_IMPORT_PATH}"
)

# routetest.cpp reports touches like a platform plugin does (QWindowSystemInterface), as
# Qt's own tests do; that interface is private API of Qt Gui
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.10)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()

target_link_libraries(NativeExtrasTestHost PRIVATE
    Qt6::Quick
    Qt6::GuiPrivate
    NativeExtras::Core
    NativeExtras::Physics
    NativeExtras::Navigation
    NativeExtras::Media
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
        # Qt's template plus CADisableMinimumFrameDurationOnPhone (120 Hz on ProMotion) and
        # the audio background mode (NativeExtras.Media)
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in
    )

    # Test tones for SystemMedia's placeholder player, as bundle files (AVAudioPlayer reads
    # URLs, not qrc). tools/make_tones.py (standard library only) generates them at
    # configure time instead of them being checked in.
    set(tone_dir ${CMAKE_CURRENT_BINARY_DIR}/audio)
    set(tones ${tone_dir}/tone0.wav ${tone_dir}/tone1.wav ${tone_dir}/tone2.wav)
    if(NOT EXISTS ${tone_dir}/tone2.wav)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        message(STATUS "Generating test tones in ${tone_dir}")
        execute_process(
            COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/make_tones.py ${tone_dir}
            RESULT_VARIABLE tones_result OUTPUT_QUIET)
        if(NOT tones_result EQUAL 0)
            message(FATAL_ERROR "tools/make_tones.py failed (${tones_result})")
        endif()
    endif()
    target_sources(NativeExtrasTestHost PRIVATE ${tones})
    set_target_properties(NativeExtrasTestHost PROPERTIES RESOURCE "${tones}")
endif()

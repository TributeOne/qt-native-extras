# SPDX-License-Identifier: BSD-3-Clause
# The gallery's scenarios: Qt Quick Test drives the gallery's pages through ordered
# scenarios and writes a step log and a picture per step (docs/decisions/0023). The harness
# is qt-quick-uitest, fetched at the commit QuickUiTestPin.cmake names; nothing of it is
# copied into this repo.
#
#   NativeExtrasGalleryScenarios   the scenario program: it links the gallery's pages
#                                  (NativeExtrasGalleryQml) and runs tst_scenarios.qml
#
# tools/run-scenarios.sh builds and runs it on the Mac, tools/run-scenarios-ios.sh on an
# iPhone on a cable.
include(FetchContent)
include(QuickUiTestPin.cmake)
FetchContent_Declare(quickuitest
    GIT_REPOSITORY ${QUICKUITEST_REPOSITORY}
    GIT_TAG ${QUICKUITEST_COMMIT})
FetchContent_MakeAvailable(quickuitest)

# Pass your own on the command line:
# -DNATIVEEXTRAS_SCENARIOS_BUNDLE_ID=com.yourdomain.gallery.scenarios
set(NATIVEEXTRAS_SCENARIOS_BUNDLE_ID "com.example.nativeextras.gallery.scenarios" CACHE STRING
    "Bundle identifier of the gallery's scenario program on an iPhone")

quickuitest_add_scenarios(NativeExtrasGalleryScenarios
    SOURCES main.cpp
    SCENARIO_DIR ${CMAKE_CURRENT_SOURCE_DIR}
    QML_IMPORT_ROOTS ${PROJECT_SOURCE_DIR}/examples/gallery ${PROJECT_SOURCE_DIR}/src
    BUNDLE_ID ${NATIVEEXTRAS_SCENARIOS_BUNDLE_ID}
    # the gallery's own: 120 Hz on ProMotion and the audio background mode
    INFO_PLIST ${PROJECT_SOURCE_DIR}/examples/gallery/ios/Info.plist.in)

# What a scenario file reads from the run (the singleton ScenarioRun) and from the platform
# (the singleton WindowProbe), as a QML module, so that qmllint knows them.
if(IOS)
    set(probe_sources windowprobe_ios.mm)
    set_source_files_properties(windowprobe_ios.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
else()
    set(probe_sources windowprobe_stub.cpp)
endif()
qt_add_qml_module(NativeExtrasGalleryScenarios
    URI NativeExtrasGalleryScenarios
    # not the default, <binary dir>/NativeExtrasGalleryScenarios: on a desktop that is where
    # the program itself goes
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/NativeExtrasGalleryScenarios"
    SOURCES scenariorun.h windowprobe.h ${probe_sources}
    IMPORT_PATH "${NATIVEEXTRAS_QML_IMPORT_PATH}"
)
target_include_directories(NativeExtrasGalleryScenarios PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# the plugin target registers the gallery's types in the program
target_link_libraries(NativeExtrasGalleryScenarios PRIVATE
    NativeExtrasGalleryQml NativeExtrasGalleryQmlplugin)

if(IOS)
    # NATIVEEXTRAS_DEVELOPMENT_TEAM: see the top-level CMakeLists.txt
    if(NATIVEEXTRAS_DEVELOPMENT_TEAM)
        set_target_properties(NativeExtrasGalleryScenarios PROPERTIES
            XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ${NATIVEEXTRAS_DEVELOPMENT_TEAM})
    endif()
    set_target_properties(NativeExtrasGalleryScenarios PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET 17.0
    )
    target_link_libraries(NativeExtrasGalleryScenarios PRIVATE
        "-framework UIKit" "-framework QuartzCore")
endif()

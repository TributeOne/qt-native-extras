# SPDX-License-Identifier: BSD-3-Clause
# The gallery's scenarios: Qt Quick Test drives the gallery's pages through ordered
# scenarios and writes a step log and a picture per step (docs/decisions/0023). The harness
# is qt-quick-uitest, fetched at a pinned commit; nothing of it is copied into this repo.
#
#   NativeExtrasGalleryScenarios   the scenario program: it links the gallery's pages
#                                  (NativeExtrasGalleryQml) and runs tst_scenarios.qml
#
# tools/run-scenarios.sh builds and runs it on the Mac, tools/run-scenarios-ios.sh on an
# iPhone on a cable.
include(FetchContent)
FetchContent_Declare(quickuitest
    GIT_REPOSITORY https://github.com/TributeOne/qt-quick-uitest.git
    GIT_TAG e38b7ea675a51de5d71ef655e62c2cc4563e468b)
FetchContent_MakeAvailable(quickuitest)

# The harness finds Qt Quick Test in its own directory, and an imported target is known only
# below the directory that found it; its function links the target here.
find_package(Qt6 6.8 REQUIRED COMPONENTS QuickTest)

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

# What a scenario file reads from the run (the singleton ScenarioRun), as a QML module, so
# that qmllint knows it.
qt_add_qml_module(NativeExtrasGalleryScenarios
    URI NativeExtrasGalleryScenarios
    # not the default, <binary dir>/NativeExtrasGalleryScenarios: on a desktop that is where
    # the program itself goes
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/NativeExtrasGalleryScenarios"
    SOURCES scenariorun.h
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
endif()

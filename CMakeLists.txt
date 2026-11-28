# SPDX-License-Identifier: BSD-3-Clause
cmake_minimum_required(VERSION 3.21)
project(NativeExtras VERSION 0.1 LANGUAGES CXX)

# Works on its own and inside another project:
#
#   add_subdirectory(qt-native-extras)
#   target_link_libraries(myapp PRIVATE NativeExtras::Navigation)   # only what you use
#
# Each module is a static library with a static QML plugin. The NativeExtras::<Module>
# targets link both, which also registers the plugin, on every platform.

if(PROJECT_IS_TOP_LEVEL)
    set(nativeextras_default_dev ON)
else()
    set(nativeextras_default_dev OFF)
endif()
option(NATIVEEXTRAS_BUILD_TESTS "Build the automated tests (tests/auto)" ${nativeextras_default_dev})
option(NATIVEEXTRAS_BUILD_EXAMPLES "Build the gallery app (examples/gallery)" ${nativeextras_default_dev})

# ShaderTools: a build tool only (qt_add_shaders in src/shell), nothing an app links
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick ShaderTools)
qt_standard_project_setup(REQUIRES 6.8)

if(IOS)
    # The iOS backends are Objective-C++ and Swift. CMake wants a language enabled in the
    # highest directory that has targets using it, also through linking: a project that
    # adds this one with add_subdirectory() calls enable_language(OBJCXX Swift) itself.
    enable_language(OBJCXX Swift)
endif()

# All modules end up below one directory laid out like their URIs (NativeExtras/Core, ...),
# so that qmllint, the QML language server and qmlimportscanner find them with one path.
if(QT_QML_OUTPUT_DIRECTORY)
    set(NATIVEEXTRAS_QML_IMPORT_PATH "${QT_QML_OUTPUT_DIRECTORY}")
else()
    set(NATIVEEXTRAS_QML_IMPORT_PATH "${CMAKE_CURRENT_BINARY_DIR}/qml")
endif()
set(NATIVEEXTRAS_QML_IMPORT_PATH "${NATIVEEXTRAS_QML_IMPORT_PATH}" CACHE INTERNAL
    "Import path of the NativeExtras QML modules in the build directory (for tooling)")

# nativeextras_add_module(<Name> SOURCES ... [QML_FILES ...] [QML_DEPENDENCIES ...]
#                         [PUBLIC_LIBRARIES ...] [PRIVATE_LIBRARIES ...] [IMPORT_MODULES ...])
# Creates the static library NativeExtras<Name> with the QML module NativeExtras.<Name>, its
# plugin NativeExtras<Name>plugin and the target to link, NativeExtras::<Name>.
# QML_DEPENDENCIES: QML modules whose types the C++ types refer to (besides QtQuick).
# IMPORT_MODULES: other modules of this repo (their names) whose plugins come along.
function(nativeextras_add_module name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" ""
        "SOURCES;QML_FILES;QML_DEPENDENCIES;PUBLIC_LIBRARIES;PRIVATE_LIBRARIES;IMPORT_MODULES")
    set(target NativeExtras${name})
    qt_add_qml_module(${target}
        STATIC
        URI NativeExtras.${name}
        VERSION 1.0
        OUTPUT_DIRECTORY "${NATIVEEXTRAS_QML_IMPORT_PATH}/NativeExtras/${name}"
        DEPENDENCIES QtQuick ${arg_QML_DEPENDENCIES}
        SOURCES ${arg_SOURCES}
        QML_FILES ${arg_QML_FILES}
    )
    target_include_directories(${target} PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>")
    target_link_libraries(${target} PUBLIC Qt6::Quick ${arg_PUBLIC_LIBRARIES}
                                    PRIVATE ${arg_PRIVATE_LIBRARIES})

    add_library(${target}Module INTERFACE)
    target_link_libraries(${target}Module INTERFACE ${target} ${target}plugin)
    foreach(module IN LISTS arg_IMPORT_MODULES)
        target_link_libraries(${target}Module INTERFACE NativeExtras::${module})
    endforeach()
    add_library(NativeExtras::${name} ALIAS ${target}Module)
endfunction()

# ARC and the Swift settings of a module's iOS backend (Xcode does not turn ARC on for CMake
# targets). Pass the module's Objective-C++ files.
function(nativeextras_ios_backend target)
    set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    set_target_properties(${target} PROPERTIES
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET 17.0
        XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES
    )
endfunction()

add_subdirectory(src/core)
add_subdirectory(src/physics)
add_subdirectory(src/navigation)
add_subdirectory(src/media)
add_subdirectory(src/shell)

if(NATIVEEXTRAS_BUILD_EXAMPLES)
    find_package(Qt6 6.8 REQUIRED COMPONENTS QuickControls2) # the gallery's own pages
endif()

if(IOS AND (NATIVEEXTRAS_BUILD_TESTS OR NATIVEEXTRAS_BUILD_EXAMPLES))
    # Apple Development team ID (10 characters), the OU field of your signing certificate.
    # Leave empty to pick the team in Xcode (Signing & Capabilities) instead.
    set(NATIVEEXTRAS_DEVELOPMENT_TEAM "" CACHE STRING "Apple Development team ID for code signing")
endif()

if(NATIVEEXTRAS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/auto)
endif()
if(NATIVEEXTRAS_BUILD_EXAMPLES)
    add_subdirectory(examples/gallery)
endif()

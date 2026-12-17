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
# Fetches qt-quick-uitest from GitHub when configuring (docs/decisions/0023). On by default
# only where that harness was run: macOS and iOS.
if(APPLE)
    set(nativeextras_default_scenarios ${nativeextras_default_dev})
else()
    set(nativeextras_default_scenarios OFF)
endif()
option(NATIVEEXTRAS_BUILD_SCENARIOS "Build the gallery's scenario program (tests/scenarios)"
    ${nativeextras_default_scenarios})
if(NATIVEEXTRAS_BUILD_SCENARIOS AND NOT NATIVEEXTRAS_BUILD_EXAMPLES)
    message(FATAL_ERROR "NATIVEEXTRAS_BUILD_SCENARIOS needs NATIVEEXTRAS_BUILD_EXAMPLES: "
        "the scenarios drive the gallery's pages.")
endif()

# ShaderTools: a build tool only (qt_add_shaders in src/shell), nothing an app links
find_package(Qt6 6.11 REQUIRED COMPONENTS Quick ShaderTools)
qt_standard_project_setup(REQUIRES 6.11)

if(IOS)
    # The iOS backends are Objective-C++ and Swift. CMake wants a language enabled in the
    # highest directory that has targets using it, also through linking: a project that
    # adds this one with add_subdirectory() calls enable_language(OBJCXX Swift) itself.
    enable_language(OBJCXX Swift)
elseif(APPLE)
    # The macOS backends are Objective-C++; the same holds for a project that adds this one.
    enable_language(OBJCXX)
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

# The Java classes of a module's Android backend (src/<module>/android/), compiled into
# NativeExtras<Module>.jar. Pass the module's Java files. A static library cannot carry
# Java code into an app: nativeextras_add_android_classes() puts the jar into the app's
# package.
function(nativeextras_android_backend target)
    find_package(Java REQUIRED COMPONENTS Development)
    include(UseJava)
    # The Android API to compile against: the newest platform of the SDK, which is also
    # the one Qt's deployment tool builds the app's package with. The classes check at run
    # time what the device has.
    file(GLOB platform_jars "${ANDROID_SDK_ROOT}/platforms/android-*/android.jar")
    if(NOT platform_jars)
        message(FATAL_ERROR "No Android platform in '${ANDROID_SDK_ROOT}/platforms' "
            "(ANDROID_SDK_ROOT) to compile the Java classes of ${target} against.")
    endif()
    list(SORT platform_jars COMPARE NATURAL ORDER DESCENDING)
    list(GET platform_jars 0 platform_jar)
    # Java 17 as Qt's Gradle template compiles the app's own Java code
    set(CMAKE_JAVA_COMPILE_FLAGS --release 17 -Xlint:all -Werror)
    add_jar(${target}Classes
        SOURCES ${ARGN}
        INCLUDE_JARS "${platform_jar}"
        OUTPUT_NAME ${target}
        OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}"
    )
    set_property(GLOBAL APPEND PROPERTY NATIVEEXTRAS_ANDROID_JAR_TARGETS ${target}Classes)
endfunction()

# nativeextras_add_android_classes(<app target>)
# Adds the Java classes of the modules' Android backends to the package of an app. Call it
# once for the app's executable target, after add_subdirectory() of this project; it does
# nothing on other platforms. Without it the modules work, minus what needs the classes
# (the system's back callbacks of NativeExtras.Navigation, the media session of
# NativeExtras.Media).
#
# The jars go into the libs directory of the app's Android build directory, where Qt puts
# its own jars and from where the Gradle build of Qt's package template takes every jar.
function(nativeextras_add_android_classes target)
    if(NOT ANDROID)
        return()
    endif()
    get_property(jar_targets GLOBAL PROPERTY NATIVEEXTRAS_ANDROID_JAR_TARGETS)
    # as Qt names the directory (QT_USE_TARGET_ANDROID_BUILD_DIR is Qt's variable)
    get_target_property(binary_dir ${target} BINARY_DIR)
    if(QT_USE_TARGET_ANDROID_BUILD_DIR)
        set(libs_dir "${binary_dir}/android-build-${target}/libs")
    else()
        set(libs_dir "${binary_dir}/android-build/libs")
    endif()
    set(copies "")
    foreach(jar_target IN LISTS jar_targets)
        get_target_property(jar ${jar_target} JAR_FILE)
        get_filename_component(jar_name "${jar}" NAME)
        add_custom_command(
            OUTPUT "${libs_dir}/${jar_name}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${jar}" "${libs_dir}/${jar_name}"
            DEPENDS "${jar}" ${jar_target}
            COMMENT "Copying ${jar_name} into the Android package of ${target}"
            VERBATIM
        )
        list(APPEND copies "${libs_dir}/${jar_name}")
    endforeach()
    # the package is made after the app's library is built
    add_custom_target(${target}_nativeextras_classes DEPENDS ${copies})
    add_dependencies(${target} ${target}_nativeextras_classes)
endfunction()

add_subdirectory(src/core)
add_subdirectory(src/physics)
add_subdirectory(src/navigation)
add_subdirectory(src/media)
add_subdirectory(src/background)
add_subdirectory(src/shell)
add_subdirectory(src/dialogs)
add_subdirectory(src/menus)
add_subdirectory(src/text)

if(NATIVEEXTRAS_BUILD_EXAMPLES)
    find_package(Qt6 6.11 REQUIRED COMPONENTS QuickControls2) # the gallery's own pages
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
if(NATIVEEXTRAS_BUILD_SCENARIOS)
    add_subdirectory(tests/scenarios)
endif()

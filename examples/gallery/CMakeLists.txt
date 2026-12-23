# SPDX-License-Identifier: BSD-3-Clause
# The gallery: one page per feature of the modules, hosted in an AppShell. Plain on purpose
# (docs/decisions/0011): system colors, the default Qt Quick Controls style, no switches.
#
#   NativeExtrasGalleryQml   the gallery's pages as the QML module NativeExtrasGallery, a
#                            static library: the app links it, and so does the scenario
#                            program of tests/scenarios, which drives the same pages
#   NativeExtrasGallery      the app as a person starts it

# The Media page's player (it belongs to the gallery; NativeExtras.Media plays nothing):
# AVAudioPlayer on iOS and macOS, MediaPlayer on Android, a silent stand-in elsewhere.
if(APPLE)
    set(toneplayer_sources toneplayer_darwin.mm)
elseif(ANDROID)
    set(toneplayer_sources toneplayer_android.cpp)
else()
    set(toneplayer_sources toneplayer_stub.cpp)
endif()

qt_add_library(NativeExtrasGalleryQml STATIC)
qt_add_qml_module(NativeExtrasGalleryQml
    URI NativeExtrasGallery
    # not the default, <binary dir>/NativeExtrasGallery: on Linux that is where the program
    # itself goes
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/NativeExtrasGallery"
    QML_FILES
        Main.qml
        PageEntry.qml
        StartPage.qml
        ScrollPhysicsPage.qml
        TrackListPage.qml
        NavigationPage.qml
        BarsPage.qml
        SearchPage.qml
        AccessoryPage.qml
        MediaPage.qml
        KeyboardPage.qml
        AlertPage.qml
        GlassBoxPage.qml
        SheetPage.qml
        MenuPage.qml
        TextPage.qml
        SidePagesPage.qml
    SOURCES toneplayer.h toneplayer.cpp ${toneplayer_sources}
    IMPORT_PATH "${NATIVEEXTRAS_QML_IMPORT_PATH}"
)
# the generated type registration includes toneplayer.h by its name
target_include_directories(NativeExtrasGalleryQml PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(NativeExtrasGalleryQml PUBLIC
    Qt6::Quick
    Qt6::QuickControls2
    NativeExtras::Core
    NativeExtras::Physics
    NativeExtras::Navigation
    NativeExtras::Media
    NativeExtras::Shell
    NativeExtras::Dialogs
    NativeExtras::Menus
    NativeExtras::Text
)

qt_add_executable(NativeExtrasGallery main.cpp)
# the plugin target registers the module's types in the app
target_link_libraries(NativeExtrasGallery PRIVATE
    NativeExtrasGalleryQml NativeExtrasGalleryQmlplugin)
# Where the app's deployment tools find the QML modules it imports (Android's package tool
# reads this from the app's target, not from the library that has the QML files).
set_target_properties(NativeExtrasGallery PROPERTIES
    QT_QML_IMPORT_PATH "${NATIVEEXTRAS_QML_IMPORT_PATH};${CMAKE_CURRENT_BINARY_DIR}/qml")

# Pass your own on the command line: -DNATIVEEXTRAS_GALLERY_BUNDLE_ID=com.yourdomain.gallery
set(NATIVEEXTRAS_GALLERY_BUNDLE_ID "com.example.nativeextras.gallery" CACHE STRING
    "Bundle identifier of the gallery app")
set_target_properties(NativeExtrasGallery PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER ${NATIVEEXTRAS_GALLERY_BUNDLE_ID}
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${NATIVEEXTRAS_GALLERY_BUNDLE_ID}
    WIN32_EXECUTABLE TRUE
)

if(APPLE OR ANDROID)
    # The test tones of the Media page's player. tools/make_tones.py generates them at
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
endif()

if(APPLE)
    # as bundle files: AVAudioPlayer reads URLs, not qrc
    target_sources(NativeExtrasGallery PRIVATE ${tones})
    set_target_properties(NativeExtrasGallery PROPERTIES RESOURCE "${tones}")
    target_link_libraries(NativeExtrasGalleryQml PRIVATE "-framework AVFoundation")
endif()

if(IOS)
    # NATIVEEXTRAS_DEVELOPMENT_TEAM: see the top-level CMakeLists.txt
    if(NATIVEEXTRAS_DEVELOPMENT_TEAM)
        set_target_properties(NativeExtrasGallery PROPERTIES
            XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ${NATIVEEXTRAS_DEVELOPMENT_TEAM})
    endif()
    set_target_properties(NativeExtrasGallery PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET 17.0
        # Qt's template plus CADisableMinimumFrameDurationOnPhone (120 Hz on ProMotion) and
        # the audio background mode (NativeExtras.Media)
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in
    )

    nativeextras_ios_backend(NativeExtrasGalleryQml toneplayer_darwin.mm)
elseif(APPLE)
    # ARC, which no generator turns on for CMake targets
    set_source_files_properties(toneplayer_darwin.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
endif()

if(ANDROID)
    # Qt's manifest with the system's back callbacks enabled and what the media session
    # needs to play in the background (android/AndroidManifest.xml), and the Java classes
    # of NativeExtras.Navigation and NativeExtras.Media
    set_target_properties(NativeExtrasGallery PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/android)
    nativeextras_add_android_classes(NativeExtrasGallery)
    # as Qt resources (:/audio/tone<n>.wav); toneplayer_android.cpp copies them to files
    qt_add_resources(NativeExtrasGalleryQml "audio"
        PREFIX "/audio"
        BASE ${tone_dir}
        FILES ${tones}
    )
endif()

# Placeholder cover images for the Media page, as Qt resources (qrc:/artwork/artwork<n>.png).
# tools/make_artwork.py generates them at configure time instead of them being checked in.
set(artwork_dir ${CMAKE_CURRENT_BINARY_DIR}/artwork)
set(artwork ${artwork_dir}/artwork0.png ${artwork_dir}/artwork1.png ${artwork_dir}/artwork2.png)
if(NOT EXISTS ${artwork_dir}/artwork2.png)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    message(STATUS "Generating placeholder artwork in ${artwork_dir}")
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/make_artwork.py ${artwork_dir}
        RESULT_VARIABLE artwork_result OUTPUT_QUIET)
    if(NOT artwork_result EQUAL 0)
        message(FATAL_ERROR "tools/make_artwork.py failed (${artwork_result})")
    endif()
endif()
qt_add_resources(NativeExtrasGalleryQml "artwork"
    PREFIX "/artwork"
    BASE ${artwork_dir}
    FILES ${artwork}
)

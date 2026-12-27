# OpenAM-08: the plugin (VST3, AU on the Mac, LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# JUCE comes from GitHub (or -DOPENAM08_JUCE_DIR=/path/to/JUCE).
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# the version: the release's own number (VERSION), also the one the DAW shows in the plugin's info
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PLUGIN_VERSION LIMIT_COUNT 1)
string(STRIP "${PLUGIN_VERSION}" PLUGIN_VERSION)
project(OpenAM08 VERSION ${PLUGIN_VERSION} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/Zc:lambda)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/cmake/OpenAMSuite.cmake)

set(OPENAM08_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
if(OPENAM08_JUCE_DIR)
    add_subdirectory(${OPENAM08_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

set(OPENAM08_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND OPENAM08_FORMATS AU)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND OPENAM08_FORMATS LV2)
endif()

juce_add_plugin(OpenAm08
    PRODUCT_NAME "OpenAM-08"
    COMPANY_NAME "Alan Marcero"
    BUNDLE_ID "com.alanmarcero.openam08"
    LV2URI "https://github.com/alanmarcero/OpenAM-08"
    PLUGIN_MANUFACTURER_CODE Amrc
    PLUGIN_CODE Oam8
    FORMATS ${OPENAM08_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
    MICROPHONE_PERMISSION_ENABLED FALSE)

juce_add_binary_data(OpenAm08Data SOURCES
    fonts/ArchivoCondensed-Bold.ttf
    fonts/ArchivoSemiCondensed-Bold.ttf
    fonts/Michroma-Regular.ttf)

set(OPENAM08_SOURCES
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/Look.cpp
    dsp/Engine.cpp
    dsp/Params.cpp
    dsp/Presets.cpp
    dsp/Prm.cpp)

target_sources(OpenAm08 PRIVATE ${OPENAM08_SOURCES})
target_include_directories(OpenAm08 PRIVATE dsp src)

target_compile_definitions(OpenAm08 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(OpenAm08 PRIVATE
    OpenAm08Data
    juce::juce_audio_utils
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

openam_configure_audio_drivers(OpenAm08)
openam_attach_low_latency_standalone(OpenAm08 "${CMAKE_CURRENT_SOURCE_DIR}/src/suite/LowLatencyStandaloneApp.cpp")
openam_add_clap_target(OpenAm08 "com.alanmarcero.openam08" instrument synthesizer poly)
openam_sign_macos_bundles(OpenAm08)

# The snapshot tool and its checks (tools/snapshot.cpp): -DOPENAM08_SNAPSHOT=ON
option(OPENAM08_SNAPSHOT "build OpenAm08Shot, the editor's picture" OFF)
if(OPENAM08_SNAPSHOT)
    juce_add_console_app(OpenAm08Shot PRODUCT_NAME "OpenAm08Shot")
    target_sources(OpenAm08Shot PRIVATE tools/snapshot.cpp ${OPENAM08_SOURCES})
    target_include_directories(OpenAm08Shot PRIVATE dsp src)
    target_compile_definitions(OpenAm08Shot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        AM_PATCH_DIR="${CMAKE_CURRENT_SOURCE_DIR}/patches"
        JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${PLUGIN_VERSION}" JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(OpenAm08Shot PRIVATE OpenAm08Data juce::juce_audio_utils juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(OpenAm08Shot PRIVATE /STACK:16777216)
    endif()
endif()

enable_testing()
add_executable(openam08_engine_tests tests/engine_tests.cpp dsp/Engine.cpp dsp/Params.cpp dsp/Presets.cpp dsp/Prm.cpp)
target_include_directories(openam08_engine_tests PRIVATE dsp)
target_compile_definitions(openam08_engine_tests PRIVATE _USE_MATH_DEFINES AM_PATCH_DIR="${CMAKE_CURRENT_SOURCE_DIR}/patches")
if(MSVC)
    target_link_options(openam08_engine_tests PRIVATE /STACK:16777216)
endif()
add_test(NAME openam08_engine_tests COMMAND openam08_engine_tests)
if(OPENAM08_SNAPSHOT)
    add_test(NAME openam08_host_shot COMMAND OpenAm08Shot "${CMAKE_CURRENT_BINARY_DIR}/ctest_shot.png" 0.75 0)
endif()

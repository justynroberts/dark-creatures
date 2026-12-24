cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Dusky VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# JUCE: use a local checkout if DUSKY_JUCE_PATH is given, otherwise fetch the pinned release.
set(DUSKY_JUCE_PATH "" CACHE PATH "Path to an existing JUCE checkout (optional)")
if(DUSKY_JUCE_PATH)
    add_subdirectory(${DUSKY_JUCE_PATH} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

if(APPLE)
    set(DUSKY_FORMATS VST3 AU Standalone)
else()
    set(DUSKY_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Dusky
    PRODUCT_NAME "Dusky"
    COMPANY_NAME "Fintonlabs"
    BUNDLE_ID com.fintonlabs.dusky
    PLUGIN_MANUFACTURER_CODE Fnln
    PLUGIN_CODE Dsky
    FORMATS ${DUSKY_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD TRUE)

juce_add_binary_data(DuskyAssets SOURCES
    assets/BarlowCondensed-Medium.ttf
    assets/BarlowCondensed-SemiBold.ttf
    assets/power.svg
    assets/plugs.svg)
set_target_properties(DuskyAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Dusky PRIVATE
    plugin/PluginProcessor.cpp
    plugin/PluginEditor.cpp)

target_include_directories(Dusky PRIVATE core plugin)

target_compile_definitions(Dusky PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Dusky
    PRIVATE
        DuskyAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# DSP core tests and the offline demo renderer: plain C++, no JUCE.
add_executable(dusky_core_tests tests/core_tests.cpp)
target_include_directories(dusky_core_tests PRIVATE core)
add_executable(dusky_render_demo tools/render_demo.cpp)
target_include_directories(dusky_render_demo PRIVATE core)
enable_testing()
add_test(NAME core COMMAND dusky_core_tests)

# Plugin-level test: MIDI notes, CC control, MIDI learn and state save/restore through the real processor.
juce_add_console_app(dusky_plugin_tests PRODUCT_NAME "dusky_plugin_tests")
target_sources(dusky_plugin_tests PRIVATE tests/plugin_tests.cpp)
# Reuse the plugin's already-compiled code and its JUCE settings rather than compiling JUCE twice.
target_include_directories(dusky_plugin_tests PRIVATE $<TARGET_PROPERTY:Dusky,INCLUDE_DIRECTORIES>)
target_compile_definitions(dusky_plugin_tests PRIVATE $<TARGET_PROPERTY:Dusky,COMPILE_DEFINITIONS>)
target_link_libraries(dusky_plugin_tests PRIVATE Dusky)
add_test(NAME plugin COMMAND dusky_plugin_tests)

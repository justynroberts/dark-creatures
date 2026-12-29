cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

option(DARKCREATURES_INSTALL "Copy the plugins to ~/Library after a build" ON)

project(DarkCreatures VERSION 0.8.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# JUCE: use a local checkout if DARKCREATURES_JUCE_PATH is given, otherwise fetch the pinned release.
set(DARKCREATURES_JUCE_PATH "" CACHE PATH "Path to an existing JUCE checkout (optional)")
if(DARKCREATURES_JUCE_PATH)
    add_subdirectory(${DARKCREATURES_JUCE_PATH} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

if(APPLE)
    set(DARKCREATURES_FORMATS VST3 AU Standalone)
else()
    set(DARKCREATURES_FORMATS VST3 Standalone)
endif()

juce_add_plugin(DarkCreatures
    PRODUCT_NAME "Dark Creatures"
    COMPANY_NAME "Fintonlabs"
    BUNDLE_ID com.fintonlabs.darkcreatures
    PLUGIN_MANUFACTURER_CODE Fnln
    PLUGIN_CODE DkCr
    FORMATS ${DARKCREATURES_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${DARKCREATURES_INSTALL})

# CLAP, through clap-juce-extensions: a local checkout with -DDARKCREATURES_CLAP_PATH, otherwise the pinned commit is fetched.
# CLAP_ID never changes: hosts find the plug-in by it.
set(DARKCREATURES_CLAP_PATH "" CACHE PATH "Path to a clap-juce-extensions checkout (optional)")
if(DARKCREATURES_CLAP_PATH)
    add_subdirectory("${DARKCREATURES_CLAP_PATH}" clap-juce-extensions EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(clap-juce-extensions GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git GIT_TAG 7adee3a1bd4684d4caa5601100e364abccff4b4d)
    FetchContent_MakeAvailable(clap-juce-extensions)
endif()
clap_juce_extensions_plugin(TARGET DarkCreatures CLAP_ID "com.fintonlabs.darkcreatures" CLAP_FEATURES instrument synthesizer)

juce_add_binary_data(DarkCreaturesAssets SOURCES
    assets/BarlowCondensed-Medium.ttf
    assets/BarlowCondensed-SemiBold.ttf
    assets/power.svg
    assets/caretleft.svg
    assets/caretright.svg
    assets/plugs.svg)
set_target_properties(DarkCreaturesAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(DarkCreatures PRIVATE
    plugin/PluginProcessor.cpp
    plugin/PluginEditor.cpp)

target_include_directories(DarkCreatures PRIVATE core plugin)

target_compile_definitions(DarkCreatures PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(DarkCreatures
    PRIVATE
        DarkCreaturesAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# DSP core tests and the offline demo renderer: plain C++, no JUCE.
add_executable(darkcreatures_core_tests tests/core_tests.cpp)
target_include_directories(darkcreatures_core_tests PRIVATE core)
add_executable(darkcreatures_render_demo tools/render_demo.cpp)
target_include_directories(darkcreatures_render_demo PRIVATE core)
add_executable(darkcreatures_render_tour tools/render_tour.cpp)
target_include_directories(darkcreatures_render_tour PRIVATE core)
enable_testing()
add_test(NAME core COMMAND darkcreatures_core_tests)

# Plugin-level test: MIDI notes, CC control, MIDI learn and state save/restore through the real processor.
juce_add_console_app(darkcreatures_plugin_tests PRODUCT_NAME "darkcreatures_plugin_tests")
target_sources(darkcreatures_plugin_tests PRIVATE tests/plugin_tests.cpp)
# Reuse the plugin's already-compiled code and its JUCE settings rather than compiling JUCE twice.
target_include_directories(darkcreatures_plugin_tests PRIVATE $<TARGET_PROPERTY:DarkCreatures,INCLUDE_DIRECTORIES>)
target_compile_definitions(darkcreatures_plugin_tests PRIVATE $<TARGET_PROPERTY:DarkCreatures,COMPILE_DEFINITIONS>)
target_link_libraries(darkcreatures_plugin_tests PRIVATE DarkCreatures)
add_test(NAME plugin COMMAND darkcreatures_plugin_tests)

# Renders the panel to PNG in both themes (used for the README images).
juce_add_console_app(darkcreatures_snapshot PRODUCT_NAME "darkcreatures_snapshot")
target_sources(darkcreatures_snapshot PRIVATE tools/snapshot.cpp)
target_include_directories(darkcreatures_snapshot PRIVATE $<TARGET_PROPERTY:DarkCreatures,INCLUDE_DIRECTORIES>)
target_compile_definitions(darkcreatures_snapshot PRIVATE $<TARGET_PROPERTY:DarkCreatures,COMPILE_DEFINITIONS>)
target_link_libraries(darkcreatures_snapshot PRIVATE DarkCreatures)

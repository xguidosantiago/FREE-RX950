cmake_minimum_required(VERSION 3.22)

project(RX950 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

option(RX950_BUILD_TESTS "Compilar los tests offline del DSP" OFF)

# --- JUCE ---------------------------------------------------------------------
# Usa una copia local con -DJUCE_DIR=/ruta/a/JUCE, o la descarga automáticamente.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# --- Plugin -------------------------------------------------------------------
juce_add_plugin(RX950
    COMPANY_NAME "RX Audio"
    COMPANY_WEBSITE ""
    BUNDLE_ID "com.rxaudio.rx950"
    PLUGIN_MANUFACTURER_CODE Rxau
    PLUGIN_CODE Rx95
    FORMATS VST3 AU Standalone           # AU solo se genera en macOS
    PRODUCT_NAME "RX950"
    DESCRIPTION "Classic AD/DA converter emulation"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion)

set(RX950_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PresetManager.cpp
    Source/dsp/Engine.cpp
    Source/gui/RX950LookAndFeel.cpp)

target_sources(RX950 PRIVATE ${RX950_SOURCES})
target_include_directories(RX950 PRIVATE Source)

target_compile_definitions(RX950 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(RX950
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- Tests offline (no forman parte del plugin) -------------------------------
if(RX950_BUILD_TESTS)
    juce_add_console_app(RX950Tests PRODUCT_NAME "RX950Tests")
    target_sources(RX950Tests PRIVATE Tests/EngineTests.cpp ${RX950_SOURCES})
    target_include_directories(RX950Tests PRIVATE Source)
    target_compile_definitions(RX950Tests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(RX950Tests PRIVATE
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

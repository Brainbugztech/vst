cmake_minimum_required(VERSION 3.22)
project(Highalyzer VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: entweder lokal (-DJUCE_DIR=C:/JUCE) oder automatisch von GitHub laden
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(HZ_FORMATS VST3 AU)
else()
    set(HZ_FORMATS VST3)
endif()

juce_add_plugin(Highalyzer
    VERSION 1.0.0
    COMPANY_NAME "Psytohigh"
    BUNDLE_ID "com.psytohigh.highalyzer"
    PLUGIN_MANUFACTURER_CODE Psyh
    PLUGIN_CODE Hlyz
    FORMATS ${HZ_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_Effect
    PRODUCT_NAME "Highalyzer"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    HARDENED_RUNTIME_ENABLED FALSE)

juce_generate_juce_header(Highalyzer)

# Grafiken (PSYTOHIGH-Logo, Titel) + Schrift (Orbitron, SIL Open Font License)
juce_add_binary_data(HighalyzerData SOURCES
    Resources/head.png
    Resources/title.png
    Resources/emblem.png
    Resources/Orbitron-Black.ttf)

target_sources(Highalyzer PRIVATE
    Source/Analysis.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Highalyzer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Highalyzer
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        HighalyzerData
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

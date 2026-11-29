# Windows: VST3, Mac: VST3 + AU (Universal, siehe mac/)
if(APPLE)
    set(SEQUENCE_FORMATS VST3 AU)
else()
    set(SEQUENCE_FORMATS VST3)
endif()

juce_add_plugin(BrainbugzSequence
    COMPANY_NAME "Brain Bugz"
    BUNDLE_ID com.brainbugz.sequence
    PLUGIN_MANUFACTURER_CODE Bbgz
    PLUGIN_CODE Bsqn
    FORMATS ${SEQUENCE_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    PRODUCT_NAME "Brainbugz Sequence"
    VERSION 0.2.0
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Sampler
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Skin nach Benetts freigegebener Vorlage (Hintergrund, Knopfkörper, Schriften) - nur fuer dieses Plugin
file(GLOB SEQ_ASSETS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Skin/*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/Skin/*.ttf")
juce_add_binary_data(SeqAssets
    HEADER_NAME SeqAssets.h
    NAMESPACE SeqAssets
    SOURCES ${SEQ_ASSETS})
set_target_properties(SeqAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(BrainbugzSequence PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(BrainbugzSequence PRIVATE Source)

target_compile_definitions(BrainbugzSequence PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(BrainbugzSequence
    PRIVATE
        SeqAssets
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Lizenz + Auto-Update ueber das Brain Bugz Center (ID "sequence").
# BB_CENTER_ENABLED kommt aus Shared/CMakeLists.txt (Windows-Gesamtbuild) bzw. mac/CMakeLists.txt.
if(BB_CENTER_ENABLED)
    target_link_libraries(BrainbugzSequence PRIVATE bb_center juce::juce_cryptography)
    target_compile_definitions(BrainbugzSequence PRIVATE BUGZ_LICENSE=1)
    message(STATUS "Brainbugz Sequence: MIT Lizenzsystem")
else()
    target_compile_definitions(BrainbugzSequence PRIVATE BUGZ_LICENSE=0)
    message(STATUS "Brainbugz Sequence: OHNE Lizenzsystem")
endif()

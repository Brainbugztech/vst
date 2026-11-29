#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "dsp/SequenceEngine.h"
#include "Presets.h"

// Brain Bugz Center (Lizenz + Auto-Update). Wird von CMake auf 1 gesetzt, wenn bb_center_keys.h ausgefuellt ist.
#ifndef BUGZ_LICENSE
 #define BUGZ_LICENSE 0
#endif
#if BUGZ_LICENSE
 #include <bb_center/bb_center.h>
#endif

namespace ParamIDs
{
    // Sequenz
    inline constexpr const char* rate    = "rate";
    inline constexpr const char* lenMin  = "lenMin";
    inline constexpr const char* lenMax  = "lenMax";
    inline constexpr const char* start   = "start";
    inline constexpr const char* density = "density";
    inline constexpr const char* reverse = "reverse";
    inline constexpr const char* gate    = "gate";
    inline constexpr const char* seed    = "seed";
    inline constexpr const char* lock    = "lock";
    inline constexpr const char* pattern = "pattern";   // Lock-Länge (1/2/4 Takte)
    inline constexpr const char* patSlot = "patSlot";   // Pattern A..D
    inline constexpr const char* snap    = "snap";      // Startpunkte auf Transienten
    inline constexpr const char* warp    = "warp";      // OFF / REPITCH / STRETCH
    // Repeat
    inline constexpr const char* repOn     = "repOn";
    inline constexpr const char* repZone   = "repZone";
    inline constexpr const char* repEvery  = "repEvery";
    inline constexpr const char* repRate   = "repRate";
    inline constexpr const char* repChance = "repChance";
    inline constexpr const char* repLevel  = "repLevel";
    inline constexpr const char* repDecay  = "repDecay";
    // Grain
    inline constexpr const char* grOn    = "grOn";
    inline constexpr const char* grSize  = "grSize";
    inline constexpr const char* grSpray = "grSpray";
    inline constexpr const char* grDens  = "grDens";
    inline constexpr const char* grPitch = "grPitch";
    inline constexpr const char* grMix   = "grMix";
    inline constexpr const char* grSync  = "grSync";
    // Ausgang
    inline constexpr const char* out     = "out";

    // Slots: "s1On", "s1Lvl", "s1Tune" ... "s6Tune"
    inline juce::String slotOn (int s)   { return "s" + juce::String (s + 1) + "On"; }
    inline juce::String slotLvl (int s)  { return "s" + juce::String (s + 1) + "Lvl"; }
    inline juce::String slotTune (int s) { return "s" + juce::String (s + 1) + "Tune"; }
    inline juce::String slotStart (int s) { return "s" + juce::String (s + 1) + "Start"; }
}

// Ein geladenes Sample. Referenzgezählt: der Audio-Thread hält nur Kopien des Zeigers,
// gelöscht wird ausschließlich auf dem Message-Thread (siehe purgeOld).
struct SampleSlot : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<SampleSlot>;

    juce::AudioBuffer<float> audio;     // 1 oder 2 Kanäle
    double sampleRate = 48000.0;
    juce::String path, name;
    std::vector<float> peakMin, peakMax; // für die Wellenform-Anzeige
    std::vector<int> onsets;             // erkannte Transienten (für SNAP)
    double detectedBpm = 0.0;            // erkanntes Tempo (0 = 1-SHOT)
};

class SequenceProcessor : public juce::AudioProcessor,
                          private juce::Timer
{
public:
    SequenceProcessor();
    ~SequenceProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Brainbugz Sequence"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return sqpresets::kNumPresets; }
    int getCurrentProgram() override { return getPresetIndex(); }
    void setCurrentProgram (int index) override { applyPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    bsq::EngineParams readParams() const;

    void applyPreset (int index);
    int  getPresetIndex() const;
    void setParam (const juce::String& id, float plainValue);
    void rollSeed();

    // eigene Presets (Dateien .bbseq im Ordner Dokumente/Brain Bugz/Sequence Presets)
    static juce::File getUserPresetFolder();
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::File& file);
    bool loadUserPreset (const juce::File& file);
    juce::String currentUserPreset;   // Name des zuletzt geladenen/gespeicherten eigenen Presets (leer = Werkspreset)

    // Samples (nur Message-Thread)
    bool loadSample (int slot, const juce::File& file);
    void clearSample (int slot);
    SampleSlot::Ptr getSlot (int slot) const;
    juce::String getMissingPath (int slot) const { return missing[(size_t) slot]; }
    bool isAudioFile (const juce::File& f) const;

    // Tempo pro Slot: 0 = automatisch (erkannt), -1 = 1-SHOT (kein Warp), > 0 = von Hand gesetzt
    void setBpmMode (int slot, double mode);
    double getBpmMode (int slot) const { return bpmMode[(size_t) slot].load(); }
    double getEffectiveBpm (int slot) const;
    juce::String getWildcard() const { return formats.getWildcardForAllFormats(); }
    std::atomic<int> sampleChanges { 0 };   // Oberfläche zeichnet neu, wenn sich das ändert

    juce::AudioProcessorValueTreeState apvts;
    bsq::SequenceEngine engine;

   #if BUGZ_LICENSE
    // Lizenz, Demo-Stummschaltung (alle 60 s kurz) und Updates, ID im Center: "sequence"
    bbcenter::Kit bb { "sequence" };
   #endif

private:
    void timerCallback() override { purgeOld(); }
    void purgeOld();
    void setSlot (int slot, SampleSlot::Ptr p);

    double sr = 48000.0;

    juce::AudioFormatManager formats;
    std::array<SampleSlot::Ptr, bsq::kNumSlots> slots;        // Message-Thread
    std::array<SampleSlot::Ptr, bsq::kNumSlots> audioSlots;   // Kopie für den Audio-Thread
    std::array<juce::String, bsq::kNumSlots> missing;         // gespeicherter Pfad, der nicht mehr gefunden wurde
    std::array<std::atomic<double>, bsq::kNumSlots> bpmMode {};
    juce::ReferenceCountedArray<SampleSlot, juce::CriticalSection> graveyard;
    juce::SpinLock slotLock;

    std::array<bsq::NoteEvent, 512> noteEvents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SequenceProcessor)
};

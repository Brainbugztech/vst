#pragma once
#include <JuceHeader.h>
#include "LoudnessCore.h"
#include "Analysis.h"

// =============================================================================
//  HIGHALYZER by PSYTOHIGH – Mix-/Master-Analyzer
//  Misst nur, das Audio geht unveraendert durch.
// =============================================================================

/** Freischaltung (Key 666), gespeichert pro Benutzer auf dem Rechner */
struct HighalyzerLicense
{
    static bool isUnlocked();
    static void setUnlocked (bool);
    static bool check (const juce::String& key) { return key.trim() == "666"; }
};

class HighalyzerProcessor : public juce::AudioProcessor
{
public:
    HighalyzerProcessor();
    ~HighalyzerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Highalyzer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- Bedienung
    void requestReset() { resetRequest.store (true); }

    // ---- Einstellungen (werden im Projekt gespeichert)
    struct Target { const char* name; float lufs; };
    static const std::vector<Target>& targets();
    static constexpr int kNumGenres = 7;      // + 1 Eintrag "Referenz-Track"
    std::atomic<int> targetIndex { 0 }, genreIndex { 0 }, vuRefIndex { 1 }, waveSecIndex { 1 },
                     tabIndex { 0 }, scalePercent { 100 }, colourIndex { 0 };
    std::atomic<bool> autoReset { true }, showMarkers { true };
    static const std::vector<float>& vuRefs()     { static const std::vector<float> v { -14.0f, -18.0f, -20.0f }; return v; }
    static const std::vector<int>& waveSeconds()  { static const std::vector<int> v { 5, 10, 20, 30 }; return v; }

    // ---- Messwerte (Audio-Thread schreibt, GUI liest)
    std::atomic<float> momentary { -200 }, shortTerm { -200 }, integrated { -200 }, lra { -1 },
                       tpMax { 0 }, samplePeakMax { 0 }, momentaryMax { -200 }, shortTermMax { -200 };
    std::atomic<int> overs { 0 };
    std::atomic<double> measuredSeconds { 0 }, hostBpm { 0 }, currentSampleRate { 0 };
    std::atomic<int> numInputChannels { 2 };
    std::atomic<bool> hostPlaying { false };

    hz::AnalysisEngine engine;

    // ---- Referenz-Track
    void loadReference (const juce::File& f);
    void clearReference();
    std::shared_ptr<const hz::ReferenceResult> getReference() const
    {
        const juce::SpinLock::ScopedLockType sl (refLock);
        return reference;
    }
    std::atomic<bool> referenceBusy { false };
    juce::String referencePath;

private:
    void doReset();

    hz::LoudnessMeter meter;
    double sr = 44100.0;
    juce::int64 measuredSamples = 0;
    bool wasPlaying = false;
    std::atomic<bool> resetRequest { false };

    mutable juce::SpinLock refLock;
    std::shared_ptr<const hz::ReferenceResult> reference;
    juce::ThreadPool refPool { 1 };
    std::atomic<int> refJobId { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HighalyzerProcessor)
};

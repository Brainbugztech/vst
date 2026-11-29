#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/Look.h"
#include "ui/Widgets.h"

// Die komplette Oberfläche in Referenzkoordinaten (1448 x 1086). Der Editor skaliert sie nur.
class SequenceContent : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
{
public:
    explicit SequenceContent (SequenceProcessor&);
    ~SequenceContent() override;

    void paint (juce::Graphics&) override;
    void resized() override {}

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    void tickAll();   // Anzeige aktualisieren (Timer; auch für Tests)

private:
    void timerCallback() override { tickAll(); }
    void openLoader (int slot);
    int slotAt (int x, int y) const;
    void rebuildPresetBox();
    void presetChosen();
    void stepPreset (int delta);
    void layout();

    // Brain Bugz Center: Lizenz, Updates, VST-Ordner, Version
    void refreshCorner();
    void showCenterMenu();
    void showLicense();

    SequenceProcessor& proc;
    squi::Look look;
    juce::Image bg;

    // Kopf
    juce::ComboBox presetBox;
    squi::HotButton prevBtn { "prev" }, nextBtn { "next" };
    squi::ParamCombo patternBox, lockLenBox;
    squi::HotButton diceBtn { "dice" };
    squi::SkinToggle lockBtn;

    // Samples
    std::array<std::unique_ptr<squi::SampleRow>, bsq::kNumSlots> rows;

    // Sequence
    squi::ParamCombo rateBox, lenMinBox, lenMaxBox, warpBox;
    squi::SkinToggle snapBtn;
    squi::KnobGroup startKnob, densityKnob, reverseKnob, gateKnob;

    // Repeat
    squi::SkinToggle repeatBtn;
    squi::ParamCombo zoneBox, everyBox, repRateBox;
    squi::KnobGroup chanceKnob, levelKnob, decayKnob;

    // Grain
    squi::KnobGroup grSizeKnob, grSprayKnob, grDensKnob, grPitchKnob, grMixKnob;
    squi::SkinToggle grainSync;
    squi::DrawnToggle grainOn;

    // Scope
    squi::ScopeView scope;
    squi::ScopeModeButton waveBtn { squi::ScopeModeButton::Wave }, listBtn { squi::ScopeModeButton::List },
                          expandBtn { squi::ScopeModeButton::Expand };

    // Master
    squi::Spectrum spectrum;
    squi::KnobGroup outKnob;
    squi::Meter meter;

    // Fußleiste (Brain Bugz Center)
    squi::FooterTag licBtn { squi::FooterTag::Plaque }, corner { squi::FooterTag::Pill };
   #if BUGZ_LICENSE
    std::unique_ptr<bbcenter::CenterBar> centerBar;   // unsichtbar: liefert Dialoge + Updater-Logik
   #endif

    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastDir;
    int lastSampleChanges = -1, lastPresetIdx = -1;
    juce::String lastUserPreset;
    juce::Array<juce::File> userPresets;
    float repActivity = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SequenceContent)
};

class SequenceEditor : public juce::AudioProcessorEditor
{
public:
    explicit SequenceEditor (SequenceProcessor&);
    ~SequenceEditor() override = default;

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;

    SequenceContent& getContent() { return content; }

private:
    SequenceProcessor& proc;
    SequenceContent content;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SequenceEditor)
};

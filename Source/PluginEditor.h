#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// =============================================================================
//  HIGHALYZER – Mech-GUI (logische Groesse 1280 x 800, wird skaliert)
// =============================================================================
namespace hzui
{
constexpr int kW = 1280, kH = 800;
constexpr int kSgCols = 600;                        // Spektrogramm: 15 s bei 40 Spalten/s
constexpr int kWaveCap = 30 * hz::kWaveColsPerSec;  // 30 s Wellenform

enum Module { mLoud, mSpec, mStereo, mLevels, mWave, mSgram, mTonal, mMix, mRef, mWidth };

struct MixItem { int level; juce::String title, detail; };   // level: 0 ok, 1 Hinweis, 2 Warnung

class MechLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MechLookAndFeel();
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (15.0f)); }
};

class View;

/** Freischalt-Fenster (Key 666) */
class LicenseOverlay : public juce::Component, private juce::Timer
{
public:
    LicenseOverlay (View& v, juce::Image emblem, juce::Typeface::Ptr tf);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onClose, onUnlocked;

private:
    void timerCallback() override;
    void tryKey();
    View& view;
    juce::Image emblem;
    juce::Typeface::Ptr typeface;
    juce::TextEditor keyField;
    juce::TextButton unlockButton { "FREISCHALTEN" };
    juce::String message;
    juce::Colour messageColour;
    double anim = -1.0;          // >= 0: Freischalt-Animation laeuft
    juce::Rectangle<float> panel, closeBox;
};

/** Der eigentliche Inhalt in logischer Groesse */
class View : public juce::Component, private juce::Timer
{
public:
    explicit View (HighalyzerProcessor&);
    ~View() override;

    void paint (juce::Graphics&) override;
    void resized() override {}
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void (int)> onScaleChosen;
    void triggerUnlockFlash() { unlockFlash = 1.0f; }
    juce::Typeface::Ptr typeface;

private:
    void timerCallback() override;
    void pullData();
    void clearHistories();

    // Layout
    struct Panel { Module m; juce::Rectangle<float> r; };
    std::vector<Panel> layoutFor (int tab) const;
    struct Hit { juce::Rectangle<float> r; int id; };
    std::vector<Hit> hits;
    void buildHits();
    int hitAt (juce::Point<float>) const;
    void handleClick (int id, juce::Rectangle<float> area);

    // Zeichnen
    void renderStatic (juce::Graphics&);
    void drawHeader (juce::Graphics&);
    void drawFooter (juce::Graphics&);
    void drawModule (juce::Graphics&, const Panel&);
    void drawLoudness (juce::Graphics&, juce::Rectangle<float> panel);
    void drawSpectrum (juce::Graphics&, juce::Rectangle<float> panel);
    void drawStereo (juce::Graphics&, juce::Rectangle<float> panel);
    void drawLevels (juce::Graphics&, juce::Rectangle<float> panel);
    void drawWave (juce::Graphics&, juce::Rectangle<float> panel);
    void drawSgram (juce::Graphics&, juce::Rectangle<float> panel);
    void drawTonal (juce::Graphics&, juce::Rectangle<float> panel);
    void drawMix (juce::Graphics&, juce::Rectangle<float> panel, bool withWidth);
    void drawRef (juce::Graphics&, juce::Rectangle<float> panel);
    void drawWidthRows (juce::Graphics&, juce::Rectangle<float> area, bool big);
    void drawLogo (juce::Graphics&);
    void drawGrids (juce::Graphics&, const Panel&);

    std::vector<MixItem> computeMixChecks() const;
    float vocalClarity() const;
    bool targetCurve (std::array<float, hz::kTonalBands>& tgt, std::array<float, hz::kTonalBands>& tol, juce::String& name) const;

    juce::Font font (float h, bool orbitron = false) const;
    juce::String headerRight (Module m) const;

    HighalyzerProcessor& proc;
    MechLookAndFeel lnf;
    hz::Snapshot snap;
    int lastReset = -1;
    bool paused = false;
    bool unlocked = false;
    int hover = -1;

    // Verlauf
    std::vector<hz::WaveCol> wave;
    int wavePos = 0, waveCount = 0;
    juce::Image sgImg;
    int sgPos = 0, sgCount = 0;
    std::array<juce::uint32, 256> lutGlut {}, lutGold {};

    // Anzeige-Ballistik
    float peakDb[2] { -100, -100 }, holdDb[2] { -100, -100 }, holdT[2] { 0, 0 };
    float clipT = 0, vuPos = -20, eyes = 0, eyesRed = 0, rings = 0, scopeAmp = 0.3f, unlockFlash = 0;
    double animTime = 0;

    // Grafiken + Cache
    juce::Image head, title, emblem, bgCache, headScaled, titleScaled;
    float bgScale = 0;
    int bgTab = -1;
    juce::Rectangle<float> headRect, titleRect;

    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<LicenseOverlay> overlay;
public:
    void openLicense();
private:

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (View)
};
} // namespace hzui

class HighalyzerEditor : public juce::AudioProcessorEditor
{
public:
    explicit HighalyzerEditor (HighalyzerProcessor&);
    ~HighalyzerEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    HighalyzerProcessor& proc;
    hzui::View view;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HighalyzerEditor)
};

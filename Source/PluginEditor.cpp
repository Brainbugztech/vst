#include "PluginEditor.h"

using namespace hzui;

namespace
{
juce::String T (const char* s) { return juce::String::fromUTF8 (s); }

// ---- Farben (aus dem PSYTOHIGH-Logo)
const juce::Colour cBg        (0xff070708);
const juce::Colour cPanelTop  (0xff18181b);
const juce::Colour cPanelBot  (0xff0c0c0e);
const juce::Colour cChromeHi  (0xffeeeef2);
const juce::Colour cChromeMid (0xff8e8e98);
const juce::Colour cChromeLo  (0xff3b3b42);
const juce::Colour cYellow    (0xffffc400);
const juce::Colour cYellowHi  (0xffffe66a);
const juce::Colour cRed       (0xffe3161c);
const juce::Colour cRedHi     (0xffff3d33);
const juce::Colour cOrange    (0xffff7a12);
const juce::Colour cText      (0xffe9e9ee);
const juce::Colour cDim       (0xff8d8d97);
const juce::Colour cGrid      (0x16ffffff);

enum HitId { hTarget = 1, hGenre, hRef, hReset, hPause, hSettings, hSize, hLicense, hRefLoad, hRefAsTarget, hRefClear, hTab0 = 100 };

const char* const kTabNames[7] = { "OVERVIEW", "LOUDNESS", "SPECTRUM", "STEREO", "WAVEFORM", "MIX CHECK", "REFERENCE" };

juce::Path chamfer (juce::Rectangle<float> r, float c)
{
    c = std::min (c, std::min (r.getWidth(), r.getHeight()) * 0.4f);
    juce::Path p;
    p.startNewSubPath (r.getX() + c, r.getY());
    p.lineTo (r.getRight() - c, r.getY());
    p.lineTo (r.getRight(), r.getY() + c);
    p.lineTo (r.getRight(), r.getBottom() - c);
    p.lineTo (r.getRight() - c, r.getBottom());
    p.lineTo (r.getX() + c, r.getBottom());
    p.lineTo (r.getX(), r.getBottom() - c);
    p.lineTo (r.getX(), r.getY() + c);
    p.closeSubPath();
    return p;
}

void drawBolt (juce::Graphics& g, juce::Point<float> c, float rad)
{
    g.setGradientFill (juce::ColourGradient (cChromeHi, c.x - rad, c.y - rad, cChromeLo.darker (0.5f), c.x + rad, c.y + rad, false));
    g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c));
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c), 0.8f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawLine (c.x - rad * 0.6f, c.y + rad * 0.6f, c.x + rad * 0.6f, c.y - rad * 0.6f, 1.0f);
}

void drawHazard (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());
    g.setColour (cYellow);
    g.fillRect (r);
    g.setColour (juce::Colours::black);
    for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 7.0f)
    {
        juce::Path p;
        p.startNewSubPath (x, r.getBottom());
        p.lineTo (x + 3.5f, r.getBottom());
        p.lineTo (x + 3.5f + r.getHeight(), r.getY());
        p.lineTo (x + r.getHeight(), r.getY());
        p.closeSubPath();
        g.fillPath (p);
    }
}

void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float glow)
{
    for (int i = 2; i >= 1; --i)
    {
        g.setColour (c.withAlpha (glow * 0.16f * (3 - i)));
        g.strokePath (p, juce::PathStrokeType (width + i * 3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void drawPlateButton (juce::Graphics& g, juce::Rectangle<float> r, bool active, bool hover)
{
    auto p = chamfer (r, 6.0f);
    if (active)
    {
        g.setColour (cYellow.withAlpha (0.25f));
        g.strokePath (chamfer (r.expanded (2.0f), 7.0f), juce::PathStrokeType (3.0f));
        g.setGradientFill (juce::ColourGradient (cYellowHi, r.getX(), r.getY(), cYellow.darker (0.25f), r.getX(), r.getBottom(), false));
        g.fillPath (p);
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (hover ? juce::Colour (0xff2a2a30) : juce::Colour (0xff1c1c20), r.getX(), r.getY(),
                                                 juce::Colour (0xff0c0c0e), r.getX(), r.getBottom(), false));
        g.fillPath (p);
        g.setGradientFill (juce::ColourGradient (hover ? cYellow : cChromeMid, r.getX(), r.getY(), cChromeLo, r.getRight(), r.getBottom(), false));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }
}

juce::String fmt1 (float v)              { return v <= -199.0f ? T ("–") : juce::String (v, 1); }
juce::String fmtSigned (float v, int d)  { return (v >= 0 ? "+" : "") + (d <= 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, d)); }
float dbOf (float lin)                   { return lin > 1.0e-9f ? 20.0f * std::log10 (lin) : -180.0f; }

float freqX (float f, juce::Rectangle<float> a)
{
    return a.getX() + a.getWidth() * std::log (f / hz::kMinFreq) / std::log (hz::kMaxFreq / hz::kMinFreq);
}

// ---- Teilbereiche der Module (statisch und dynamisch identisch)
juce::Rectangle<float> contentOf (juce::Rectangle<float> panel) { return panel.withTrimmedTop (32.0f).reduced (12.0f, 8.0f); }
juce::Rectangle<float> plotOf (juce::Rectangle<float> c)        { return c.withTrimmedLeft (30.0f).withTrimmedBottom (16.0f).withTrimmedTop (4.0f); }
bool isBig (juce::Rectangle<float> panel)                       { return panel.getHeight() > 300.0f; }
juce::Rectangle<float> loudGraphOf (juce::Rectangle<float> c, bool big) { return c.withTrimmedTop (big ? 150.0f : 96.0f).withTrimmedLeft (28.0f).withTrimmedBottom (2.0f); }
juce::Rectangle<float> levelsMetersOf (juce::Rectangle<float> c, bool big) { return c.withWidth (big ? 170.0f : 100.0f); }
juce::Rectangle<float> levelsVuOf (juce::Rectangle<float> c, bool big)     { return c.withTrimmedLeft (big ? 190.0f : 110.0f); }
juce::Rectangle<float> stereoDomeOf (juce::Rectangle<float> c)  { return c.withTrimmedBottom (44.0f); }

constexpr float kSpecTop = -6.0f, kSpecBottom = -96.0f;
constexpr float kTonalTop = 18.0f, kTonalBottom = -30.0f;
constexpr float kLoudTop = -3.0f, kLoudBottom = -36.0f;
constexpr float kMeterTop = 3.0f, kMeterBottom = -60.0f;

float vuFrac (float vuDb)
{
    const float v = std::pow (10.0f, juce::jlimit (-20.0f, 3.0f, vuDb) / 20.0f);
    return (v - 0.1f) / (1.41254f - 0.1f);
}
} // namespace

// =============================================================================
MechLookAndFeel::MechLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff111114));
    setColour (juce::PopupMenu::textColourId, cText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, cYellow);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
    setColour (juce::PopupMenu::headerTextColourId, cYellow);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0b0b0d));
    setColour (juce::TextEditor::textColourId, cYellowHi);
    setColour (juce::TextEditor::outlineColourId, cChromeLo);
    setColour (juce::TextEditor::focusedOutlineColourId, cYellow);
    setColour (juce::TextEditor::highlightColourId, cRed.withAlpha (0.5f));
    setColour (juce::CaretComponent::caretColourId, cYellow);
    setColour (juce::TextButton::buttonColourId, cYellow);
    setColour (juce::TextButton::buttonOnColourId, cYellowHi);
    setColour (juce::TextButton::textColourOffId, juce::Colours::black);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
}

void MechLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (juce::Colour (0xff101013));
    g.setColour (cChromeLo);
    g.drawRect (0, 0, w, h, 1);
    g.setColour (cRed.withAlpha (0.6f));
    g.fillRect (0, 0, 3, h);
}

// =============================================================================
//  View
// =============================================================================
View::View (HighalyzerProcessor& p) : proc (p)
{
    setOpaque (true);
    setSize (kW, kH);
    setLookAndFeel (&lnf);

    typeface = juce::Typeface::createSystemTypefaceFor (BinaryData::OrbitronBlack_ttf, BinaryData::OrbitronBlack_ttfSize);
    head   = juce::ImageCache::getFromMemory (BinaryData::head_png, BinaryData::head_pngSize);
    title  = juce::ImageCache::getFromMemory (BinaryData::title_png, BinaryData::title_pngSize);
    emblem = juce::ImageCache::getFromMemory (BinaryData::emblem_png, BinaryData::emblem_pngSize);

    const float hh = 58.0f;
    headRect = { 10.0f, 2.0f, head.isValid() ? hh * head.getWidth() / (float) head.getHeight() : hh, hh };
    const float th = 34.0f;
    titleRect = { headRect.getRight() + 10.0f, 9.0f, title.isValid() ? th * title.getWidth() / (float) title.getHeight() : 140.0f, th };

    wave.resize ((size_t) kWaveCap);
    sgImg = juce::Image (juce::Image::RGB, kSgCols, hz::kSgRows, true);

    auto buildLut = [] (std::array<juce::uint32, 256>& lut, const std::vector<std::pair<float, juce::Colour>>& stops)
    {
        for (int i = 0; i < 256; ++i)
        {
            const float t = i / 255.0f;
            size_t k = 0;
            while (k + 2 < stops.size() && t > stops[k + 1].first) ++k;
            const float u = juce::jlimit (0.0f, 1.0f, (t - stops[k].first) / (stops[k + 1].first - stops[k].first));
            lut[(size_t) i] = stops[k].second.interpolatedWith (stops[k + 1].second, u).getARGB();
        }
    };
    // "Glut": Schwarz -> Blutrot -> Rot/Orange -> Goldgelb -> heisses Chrom
    buildLut (lutGlut, { { 0.00f, juce::Colour (0xff000000) }, { 0.22f, juce::Colour (0xff3a0204) },
                         { 0.42f, juce::Colour (0xff9e0a0e) }, { 0.60f, juce::Colour (0xffe6280f) },
                         { 0.76f, juce::Colour (0xffff8a0c) }, { 0.90f, juce::Colour (0xffffd21e) },
                         { 1.00f, juce::Colour (0xfffff6d8) } });
    buildLut (lutGold, { { 0.00f, juce::Colour (0xff000000) }, { 0.35f, juce::Colour (0xff2b2100) },
                         { 0.65f, juce::Colour (0xffa67c00) }, { 0.88f, juce::Colour (0xffffc400) },
                         { 1.00f, juce::Colour (0xffffffff) } });
    sgImg.clear (sgImg.getBounds(), juce::Colour (lutGlut[0]));

    unlocked = HighalyzerLicense::isUnlocked();
    proc.engine.setGuiActive (true);
    proc.engine.copySnapshot (snap);
    lastReset = snap.resetCounter;
    startTimerHz (30);
}

View::~View()
{
    stopTimer();
    proc.engine.setGuiActive (false);
    overlay.reset();
    setLookAndFeel (nullptr);
}

juce::Font View::font (float h, bool orbitron) const
{
    if (orbitron && typeface != nullptr) return juce::Font (juce::FontOptions (typeface).withHeight (h));
    return juce::Font (juce::FontOptions (h));
}

void View::clearHistories()
{
    wavePos = waveCount = 0;
    sgPos = sgCount = 0;
    sgImg.clear (sgImg.getBounds(), juce::Colour (lutGlut[0]));
    peakDb[0] = peakDb[1] = holdDb[0] = holdDb[1] = -100.0f;
    clipT = 0;
}

void View::pullData()
{
    auto& e = proc.engine;
    // FIFOs immer leeren (bei Pause verwerfen)
    {
        int s1, n1, s2, n2;
        const int ready = e.waveFifo.getNumReady();
        e.waveFifo.prepareToRead (ready, s1, n1, s2, n2);
        auto take = [&] (int start, int num)
        {
            if (paused) return;
            for (int i = 0; i < num; ++i)
            {
                wave[(size_t) wavePos] = e.waveBuf[(size_t) (start + i)];
                wavePos = (wavePos + 1) % kWaveCap;
                waveCount = std::min (waveCount + 1, kWaveCap);
            }
        };
        take (s1, n1); take (s2, n2);
        e.waveFifo.finishedRead (n1 + n2);
    }
    {
        int s1, n1, s2, n2;
        const int ready = e.sgFifo.getNumReady();
        e.sgFifo.prepareToRead (ready, s1, n1, s2, n2);
        const auto& lut = proc.colourIndex.load() == 1 ? lutGold : lutGlut;
        auto take = [&] (int start, int num)
        {
            if (paused) return;
            juce::Image::BitmapData bd (sgImg, juce::Image::BitmapData::writeOnly);
            for (int i = 0; i < num; ++i)
            {
                const auto& col = e.sgBuf[(size_t) (start + i)];
                for (int r = 0; r < hz::kSgRows; ++r)
                {
                    const float norm = juce::jlimit (0.0f, 1.0f, (col.db[(size_t) r] + 100.0f) / 88.0f);
                    bd.setPixelColour (sgPos, hz::kSgRows - 1 - r, juce::Colour (lut[(size_t) juce::roundToInt (norm * 255.0f)]));
                }
                sgPos = (sgPos + 1) % kSgCols;
                sgCount = std::min (sgCount + 1, kSgCols);
            }
        };
        take (s1, n1); take (s2, n2);
        e.sgFifo.finishedRead (n1 + n2);
    }
    if (paused) return;

    e.copySnapshot (snap);
    if (snap.resetCounter != lastReset)
    {
        lastReset = snap.resetCounter;
        clearHistories();
    }
}

void View::timerCallback()
{
    const float dt = 1.0f / 30.0f;
    animTime += dt;
    pullData();

    if (! paused)
    {
        const float pk[2] = { dbOf (snap.peakL), dbOf (snap.peakR) };
        for (int c = 0; c < 2; ++c)
        {
            peakDb[c] = std::max (pk[c], peakDb[c] - 24.0f * dt);
            if (pk[c] >= holdDb[c]) { holdDb[c] = pk[c]; holdT[c] = 1.5f; }
            else if ((holdT[c] -= dt) <= 0) holdDb[c] -= 30.0f * dt;
            peakDb[c] = std::max (peakDb[c], -100.0f);
            holdDb[c] = std::max (holdDb[c], -100.0f);
        }
        if (snap.clipped) clipT = 2.5f;

        const float vuDb = dbOf (snap.vuRms) + 3.01f - HighalyzerProcessor::vuRefs()[(size_t) proc.vuRefIndex.load()];
        vuPos += 0.35f * (juce::jlimit (-22.0f, 4.0f, vuDb) - vuPos);

        const float mom = proc.momentary.load();
        const float eyeTarget = juce::jlimit (0.0f, 1.0f, (mom + 40.0f) / 34.0f);
        eyes += (eyeTarget > eyes ? 0.5f : 0.12f) * (eyeTarget - eyes);
        if (snap.clipped || peakDb[0] > 0.0f || peakDb[1] > 0.0f) eyesRed = 1.0f;
        const float ringTarget = juce::jlimit (0.0f, 1.0f, (snap.subDb + 48.0f) / 36.0f);
        rings += (ringTarget > rings ? 0.7f : 0.2f) * (ringTarget - rings);

        float amp = 0.0f;
        for (int i = 0; i < snap.scopeN; ++i) amp = std::max (amp, std::max (std::abs (snap.scopeL[(size_t) i]), std::abs (snap.scopeR[(size_t) i])));
        scopeAmp += (amp > scopeAmp ? 0.4f : 0.05f) * (amp - scopeAmp);
    }
    clipT = std::max (0.0f, clipT - dt);
    eyesRed = std::max (0.0f, eyesRed - dt * 1.6f);
    unlockFlash = std::max (0.0f, unlockFlash - dt * 0.6f);
    repaint();
}

// -----------------------------------------------------------------------------
std::vector<View::Panel> View::layoutFor (int tab) const
{
    const float x0 = 12, y0 = 100, x1 = kW - 12, y1 = 762, gap = 10;
    const float W = x1 - x0, H = y1 - y0;
    std::vector<Panel> p;
    auto R = [] (float x, float y, float w, float h) { return juce::Rectangle<float> (x, y, w, h); };
    switch (tab)
    {
        case 1:   // Loudness
            p.push_back ({ mLoud,   R (x0, y0, 830, H) });
            p.push_back ({ mLevels, R (x0 + 840, y0, W - 840, H) });
            break;
        case 2:   // Spectrum
            p.push_back ({ mSpec,  R (x0, y0, W, 400) });
            p.push_back ({ mSgram, R (x0, y0 + 410, W, H - 410) });
            break;
        case 3:   // Stereo
            p.push_back ({ mStereo, R (x0, y0, 640, H) });
            p.push_back ({ mWidth,  R (x0 + 650, y0, W - 650, 400) });
            p.push_back ({ mLevels, R (x0 + 650, y0 + 410, W - 650, H - 410) });
            break;
        case 4:   // Waveform
            p.push_back ({ mWave, R (x0, y0, W, 400) });
            p.push_back ({ mLoud, R (x0, y0 + 410, W, H - 410) });
            break;
        case 5:   // Mix Check
            p.push_back ({ mMix,   R (x0, y0, 520, H) });
            p.push_back ({ mTonal, R (x0 + 530, y0, W - 530, 400) });
            p.push_back ({ mWidth, R (x0 + 530, y0 + 410, W - 530, H - 410) });
            break;
        case 6:   // Reference
            p.push_back ({ mRef,   R (x0, y0, 520, H) });
            p.push_back ({ mTonal, R (x0 + 530, y0, W - 530, 400) });
            p.push_back ({ mWidth, R (x0 + 530, y0 + 410, W - 530, H - 410) });
            break;
        default:  // Overview
        {
            const float c1 = 370, c2 = 540, c3 = W - c1 - c2 - 2 * gap;
            const float rh = (H - 2 * gap) / 3.0f;
            const float xa = x0, xb = x0 + c1 + gap, xc = xb + c2 + gap;
            const float ya = y0, yb = y0 + rh + gap, yc = yb + rh + gap;
            p.push_back ({ mLoud,   R (xa, ya, c1, rh) });
            p.push_back ({ mSpec,   R (xb, ya, c2, rh) });
            p.push_back ({ mStereo, R (xc, ya, c3, rh) });
            p.push_back ({ mLevels, R (xa, yb, c1, rh) });
            p.push_back ({ mWave,   R (xb, yb, c2, rh) });
            p.push_back ({ mMix,    R (xc, yb, c3, rh * 2 + gap) });
            p.push_back ({ mTonal,  R (xa, yc, c1, rh) });
            p.push_back ({ mSgram,  R (xb, yc, c2, rh) });
            break;
        }
    }
    return p;
}

static juce::Rectangle<float> refButton (juce::Rectangle<float> panel, int i)
{
    auto c = contentOf (panel);
    return { c.getX() + i * 160.0f, c.getBottom() - 34.0f, 150.0f, 30.0f };
}

void View::buildHits()
{
    hits.clear();
    // Kopfzeile rechts
    hits.push_back ({ { 1234, 14, 34, 32 }, hSettings });
    hits.push_back ({ { 1196, 14, 34, 32 }, hPause });
    hits.push_back ({ { 1158, 14, 34, 32 }, hReset });
    hits.push_back ({ { 1036, 14, 114, 32 }, hRef });
    hits.push_back ({ { 878, 14, 150, 32 }, hGenre });
    hits.push_back ({ { 690, 14, 180, 32 }, hTarget });
    float x = 12;
    for (int i = 0; i < 7; ++i)
    {
        const float w = 112;
        hits.push_back ({ { x, 66, w, 26 }, hTab0 + i });
        x += w + 6;
    }
    hits.push_back ({ { 250, 773, 96, 22 }, hSize });
    hits.push_back ({ { 1092, 773, 176, 22 }, hLicense });
    if (! unlocked) hits.push_back ({ { 840, 773, 246, 22 }, hLicense });
    for (auto& p : layoutFor (proc.tabIndex.load()))
        if (p.m == mRef)
        {
            hits.push_back ({ refButton (p.r, 0), hRefLoad });
            hits.push_back ({ refButton (p.r, 1), hRefAsTarget });
            hits.push_back ({ refButton (p.r, 2), hRefClear });
        }
}

int View::hitAt (juce::Point<float> pt) const
{
    for (auto& h : hits) if (h.r.contains (pt)) return h.id;
    return -1;
}

// -----------------------------------------------------------------------------
void View::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitAt (e.position);
    if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
}

void View::mouseExit (const juce::MouseEvent&) { hover = -1; setMouseCursor (juce::MouseCursor::NormalCursor); }

void View::mouseDown (const juce::MouseEvent& e)
{
    const int id = hitAt (e.position);
    if (id < 0) return;
    for (auto& h : hits)
        if (h.id == id && h.r.contains (e.position)) { handleClick (id, h.r); return; }
}

void View::openLicense()
{
    overlay = std::make_unique<LicenseOverlay> (*this, emblem, typeface);
    juce::Component::SafePointer<View> sp (this);
    overlay->onClose = [sp]
    {
        if (sp == nullptr) return;
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) { sp->overlay.reset(); sp->repaint(); } });
    };
    overlay->onUnlocked = [sp]
    {
        if (sp == nullptr) return;
        sp->unlocked = true;
        sp->unlockFlash = 1.0f;
        sp->bgTab = -1;           // Hit-Bereiche neu
    };
    addAndMakeVisible (*overlay);
    overlay->setBounds (getLocalBounds());
}

void View::handleClick (int id, juce::Rectangle<float> area)
{
    juce::Component::SafePointer<View> sp (this);
    auto opts = juce::PopupMenu::Options().withTargetComponent (this)
                    .withTargetScreenArea (localAreaToGlobal (area.toNearestInt()))
                    .withStandardItemHeight (24);
    auto& P = proc;

    if (id >= hTab0 && id < hTab0 + 7)
    {
        proc.tabIndex.store (id - hTab0);
        bgTab = -1;
        return;
    }
    switch (id)
    {
        case hTarget:
        {
            juce::PopupMenu m;
            m.addSectionHeader (T ("LAUTHEITS-ZIEL"));
            const auto& t = HighalyzerProcessor::targets();
            for (int i = 0; i < (int) t.size(); ++i)
                m.addItem (i + 1, t[(size_t) i].lufs > -199 ? juce::String (t[(size_t) i].name) + "  " + juce::String ((int) t[(size_t) i].lufs) + " LUFS"
                                                            : juce::String (t[(size_t) i].name),
                           true, P.targetIndex.load() == i);
            m.showMenuAsync (opts, [sp, &P] (int r) { if (sp != nullptr && r > 0) P.targetIndex.store (r - 1); });
            break;
        }
        case hGenre:
        {
            juce::PopupMenu m;
            m.addSectionHeader (T ("GENRE / ZIELKURVE"));
            const auto& g = hz::genreProfiles();
            for (int i = 0; i < (int) g.size(); ++i) m.addItem (i + 1, g[(size_t) i].name, true, P.genreIndex.load() == i);
            m.addSeparator();
            auto ref = P.getReference();
            m.addItem (100, T ("Referenz-Track als Ziel"), ref != nullptr && ref->valid, P.genreIndex.load() == HighalyzerProcessor::kNumGenres);
            m.showMenuAsync (opts, [sp, &P] (int r)
            {
                if (sp == nullptr || r <= 0) return;
                P.genreIndex.store (r == 100 ? HighalyzerProcessor::kNumGenres : r - 1);
            });
            break;
        }
        case hRef:
        case hRefLoad:
        case hRefAsTarget:
        case hRefClear:
        {
            auto ref = P.getReference();
            auto launch = [sp]
            {
                if (sp == nullptr) return;
                sp->chooser = std::make_unique<juce::FileChooser> (T ("Referenz-Track wählen"), juce::File(),
                                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
                sp->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                          [sp] (const juce::FileChooser& fc)
                                          {
                                              if (sp == nullptr) return;
                                              const auto f = fc.getResult();
                                              if (f.existsAsFile()) { sp->proc.loadReference (f); sp->proc.tabIndex.store (6); sp->bgTab = -1; }
                                          });
            };
            if (id == hRefLoad || (id == hRef && ref == nullptr && ! P.referenceBusy.load())) { launch(); break; }
            if (id == hRefAsTarget) { if (ref != nullptr && ref->valid) P.genreIndex.store (HighalyzerProcessor::kNumGenres); break; }
            if (id == hRefClear)
            {
                P.clearReference();
                if (P.genreIndex.load() == HighalyzerProcessor::kNumGenres) P.genreIndex.store (0);
                break;
            }
            juce::PopupMenu m;
            m.addSectionHeader (T ("REFERENZ"));
            m.addItem (1, T ("Neuen Referenz-Track laden …"));
            m.addItem (2, T ("Als Tonal-Balance-Ziel nutzen"), ref != nullptr && ref->valid);
            m.addItem (3, T ("Referenz-Ansicht öffnen"));
            m.addItem (4, T ("Referenz entfernen"));
            m.showMenuAsync (opts, [sp, &P, launch] (int r)
            {
                if (sp == nullptr) return;
                if (r == 1) launch();
                if (r == 2) P.genreIndex.store (HighalyzerProcessor::kNumGenres);
                if (r == 3) { P.tabIndex.store (6); sp->bgTab = -1; }
                if (r == 4) { P.clearReference(); if (P.genreIndex.load() == HighalyzerProcessor::kNumGenres) P.genreIndex.store (0); }
            });
            break;
        }
        case hReset:
            proc.requestReset();
            break;
        case hPause:
            paused = ! paused;
            break;
        case hSettings:
        {
            juce::PopupMenu m, smooth, vu, ws, cols;
            const int si = P.engine.smoothingIndex.load();
            smooth.addItem (10, T ("1/3 Oktave"), true, si == 0);
            smooth.addItem (11, T ("1/6 Oktave"), true, si == 1);
            smooth.addItem (12, T ("1/12 Oktave"), true, si == 2);
            for (int i = 0; i < (int) HighalyzerProcessor::vuRefs().size(); ++i)
                vu.addItem (20 + i, "0 VU = " + juce::String ((int) HighalyzerProcessor::vuRefs()[(size_t) i]) + " dBFS", true, P.vuRefIndex.load() == i);
            for (int i = 0; i < (int) HighalyzerProcessor::waveSeconds().size(); ++i)
                ws.addItem (30 + i, juce::String (HighalyzerProcessor::waveSeconds()[(size_t) i]) + " s", true, P.waveSecIndex.load() == i);
            cols.addItem (40, T ("Glut (Rot → Gelb)"), true, P.colourIndex.load() == 0);
            cols.addItem (41, T ("Gold"), true, P.colourIndex.load() == 1);
            m.addSectionHeader (T ("EINSTELLUNGEN"));
            m.addSubMenu (T ("Spektrum-Glättung"), smooth);
            m.addSubMenu (T ("VU-Referenz"), vu);
            m.addSubMenu (T ("Waveform-Zeitfenster"), ws);
            m.addSubMenu (T ("Spektrogramm-Farben"), cols);
            m.addItem (50, T ("Peak-Marker im Spektrum"), true, P.showMarkers.load());
            m.addItem (51, T ("Auto-Reset bei Play"), true, P.autoReset.load());
            m.addSeparator();
            m.addItem (60, unlocked ? T ("Freigeschaltet ✓") : T ("Key eingeben …"), ! unlocked);
            m.showMenuAsync (opts, [sp, &P] (int r)
            {
                if (sp == nullptr || r <= 0) return;
                if (r >= 10 && r <= 12) P.engine.smoothingIndex.store (r - 10);
                if (r >= 20 && r < 30) P.vuRefIndex.store (r - 20);
                if (r >= 30 && r < 40) P.waveSecIndex.store (r - 30);
                if (r == 40 || r == 41) P.colourIndex.store (r - 40);
                if (r == 50) P.showMarkers.store (! P.showMarkers.load());
                if (r == 51) P.autoReset.store (! P.autoReset.load());
                if (r == 60) sp->openLicense();
                sp->bgTab = -1;
            });
            break;
        }
        case hSize:
        {
            juce::PopupMenu m;
            m.addSectionHeader (T ("FENSTERGRÖSSE"));
            const int sizes[] = { 70, 80, 90, 100, 110, 125, 150 };
            for (int s : sizes) m.addItem (s, juce::String (s) + " %", true, P.scalePercent.load() == s);
            m.showMenuAsync (opts, [sp] (int r) { if (sp != nullptr && r > 0 && sp->onScaleChosen) sp->onScaleChosen (r); });
            break;
        }
        case hLicense:
            if (! unlocked) openLicense();
            break;
        default: break;
    }
}

// -----------------------------------------------------------------------------
void View::paint (juce::Graphics& g)
{
    const int tab = proc.tabIndex.load();
    const float px = juce::jlimit (0.5f, 2.5f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! bgCache.isValid() || std::abs (px - bgScale) > 0.01f || bgTab != tab)
    {
        bgCache = juce::Image (juce::Image::RGB, juce::roundToInt (kW * px), juce::roundToInt (kH * px), true);
        juce::Graphics gi (bgCache);
        gi.addTransform (juce::AffineTransform::scale (px));
        renderStatic (gi);
        bgScale = px;
        bgTab = tab;
        if (head.isValid())
            headScaled = head.rescaled (juce::roundToInt (headRect.getWidth() * px), juce::roundToInt (headRect.getHeight() * px), juce::Graphics::highResamplingQuality);
        if (title.isValid())
            titleScaled = title.rescaled (juce::roundToInt (titleRect.getWidth() * px), juce::roundToInt (titleRect.getHeight() * px), juce::Graphics::highResamplingQuality);
        unlocked = HighalyzerLicense::isUnlocked();
        buildHits();
    }
    g.drawImageTransformed (bgCache, juce::AffineTransform::scale (1.0f / bgScale));

   #if HZ_PROFILE
    static double acc[12] {}; static int frames = 0;
    auto t0 = juce::Time::getHighResolutionTicks();
    auto lap = [&] (int i) { auto t1 = juce::Time::getHighResolutionTicks(); acc[i] += juce::Time::highResolutionTicksToSeconds (t1 - t0) * 1000.0; t0 = t1; };
    lap (11);
    drawLogo (g); lap (10);
    drawHeader (g); lap (10);
    for (auto& p : layoutFor (tab)) { drawModule (g, p); lap ((int) p.m); }
    drawFooter (g); lap (10);
    if (++frames % 60 == 0) { for (int i = 0; i < 12; ++i) std::printf ("m%d %.2f  ", i, acc[i] / 60); std::printf ("\n"); std::fill (acc, acc + 12, 0.0); }
   #else
    drawLogo (g);
    drawHeader (g);
    for (auto& p : layoutFor (tab)) drawModule (g, p);
    drawFooter (g);
   #endif

    if (paused)
    {
        g.setColour (cRed.withAlpha (0.9f));
        g.setFont (font (11, true));
        g.drawText (T ("■ ANGEHALTEN"), juce::Rectangle<float> (1100, 66, 168, 26), juce::Justification::centredRight);
    }
}

void View::renderStatic (juce::Graphics& g)
{
    g.fillAll (cBg);
    // Rauch
    juce::Random rnd (666);
    for (int i = 0; i < 40; ++i)
    {
        const float x = rnd.nextFloat() * kW, y = rnd.nextFloat() * kH, r = 80 + rnd.nextFloat() * 260;
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.018f + rnd.nextFloat() * 0.02f), x, y,
                                                 juce::Colours::transparentWhite, x + r, y, true));
        g.fillEllipse (x - r, y - r, r * 2, r * 2);
    }
    // roter Schein hinter dem Logo
    {
        const auto c = headRect.getCentre();
        g.setGradientFill (juce::ColourGradient (cRed.withAlpha (0.35f), c.x, c.y, juce::Colours::transparentBlack, c.x + 120, c.y, true));
        g.fillEllipse (c.x - 120, c.y - 120, 240, 240);
    }
    // Kopfplatte
    {
        juce::Path p;
        p.startNewSubPath (0, 0); p.lineTo ((float) kW, 0); p.lineTo ((float) kW, 54); p.lineTo (kW - 24.0f, 60);
        p.lineTo (24.0f, 60); p.lineTo (0, 54); p.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xd01c1c20), 0, 0, juce::Colour (0xd00a0a0c), 0, 60, false));
        g.fillPath (p);
        juce::Path edge;
        edge.startNewSubPath (0, 54); edge.lineTo (24.0f, 60); edge.lineTo (kW - 24.0f, 60); edge.lineTo ((float) kW, 54);
        glowStroke (g, edge, cRed.withAlpha (0.85f), 1.2f, 0.8f);
        for (float bx : { 160.0f, 640.0f, 1120.0f }) drawBolt (g, { bx, 52.0f }, 2.6f);
    }
    // Fussplatte
    {
        juce::Path p;
        p.startNewSubPath (0, (float) kH); p.lineTo (0, 772); p.lineTo (18, 768); p.lineTo (kW - 18.0f, 768);
        p.lineTo ((float) kW, 772); p.lineTo ((float) kW, (float) kH); p.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141417), 0, 768, juce::Colour (0xff09090b), 0, (float) kH, false));
        g.fillPath (p);
        juce::Path edge;
        edge.startNewSubPath (0, 772); edge.lineTo (18, 768); edge.lineTo (kW - 18.0f, 768); edge.lineTo ((float) kW, 772);
        g.setColour (cChromeLo);
        g.strokePath (edge, juce::PathStrokeType (1.0f));
    }
    // Untertitel
    g.setColour (cDim);
    g.setFont (font (8.5f, true));
    g.drawText ("MIX ANALYZER  //  BY PSYTOHIGH", juce::Rectangle<float> (titleRect.getX() + 2, titleRect.getBottom() + 1, 260, 12),
                juce::Justification::centredLeft);

    // Panels
    for (auto& p : layoutFor (proc.tabIndex.load()))
    {
        const auto r = p.r;
        auto path = chamfer (r, 12.0f);
        // Schatten
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillPath (chamfer (r.translated (0, 3), 12.0f));
        g.setGradientFill (juce::ColourGradient (cPanelTop, r.getX(), r.getY(), cPanelBot, r.getX(), r.getBottom(), false));
        g.fillPath (path);
        // feine Panel-Linien
        g.setColour (juce::Colours::white.withAlpha (0.025f));
        for (float y = r.getY() + 34; y < r.getBottom() - 4; y += 3.0f) g.drawHorizontalLine ((int) y, r.getX() + 4, r.getRight() - 4);
        // Chromrahmen
        g.setGradientFill (juce::ColourGradient (cChromeHi, r.getX(), r.getY(), cChromeLo, r.getRight(), r.getBottom(), false));
        g.strokePath (path, juce::PathStrokeType (1.6f));
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.strokePath (chamfer (r.reduced (3.0f), 10.0f), juce::PathStrokeType (1.0f));
        // rote Leuchtfuge unten
        juce::Path rl;
        rl.startNewSubPath (r.getX() + 24, r.getBottom() - 1.5f);
        rl.lineTo (r.getRight() - 24, r.getBottom() - 1.5f);
        glowStroke (g, rl, cRed.withAlpha (0.7f), 0.8f, 0.5f);
        // Schrauben
        const float b = 9.0f;
        drawBolt (g, { r.getX() + b + 4, r.getY() + b }, 2.8f);
        drawBolt (g, { r.getRight() - b - 4, r.getY() + b }, 2.8f);
        drawBolt (g, { r.getX() + b, r.getBottom() - b - 2 }, 2.8f);
        drawBolt (g, { r.getRight() - b, r.getBottom() - b - 2 }, 2.8f);
        // Titel
        drawHazard (g, { r.getX() + 24, r.getY() + 10, 20, 10 });
        static const char* titles[] = { "LOUDNESS", "SPECTRUM", "STEREO", "LEVELS", "WAVEFORM", "SPECTROGRAM",
                                        "TONAL BALANCE", "MIX CHECK", "REFERENCE", "WIDTH  /  MONO PRO BAND" };
        g.setColour (cChromeHi);
        g.setFont (font (11.5f, true));
        g.drawText (titles[(int) p.m], juce::Rectangle<float> (r.getX() + 52, r.getY() + 6, 260, 18), juce::Justification::centredLeft);
        g.setColour (cChromeLo);
        g.drawHorizontalLine ((int) (r.getY() + 29), r.getX() + 14, r.getRight() - 14);

        drawGrids (g, p);
    }
}

void View::drawGrids (juce::Graphics& g, const Panel& p)
{
    const auto c = contentOf (p.r);
    const bool big = isBig (p.r);
    g.setFont (font (9.5f));
    switch (p.m)
    {
        case mSpec:
        case mTonal:
        {
            const auto a = plotOf (c);
            const float top = p.m == mSpec ? kSpecTop : kTonalTop, bot = p.m == mSpec ? kSpecBottom : kTonalBottom;
            const float step = p.m == mSpec ? 12.0f : 6.0f;
            for (float d = std::ceil (bot / step) * step; d <= top; d += step)
            {
                const float y = juce::jmap (d, bot, top, a.getBottom(), a.getY());
                g.setColour (std::abs (d) < 0.01f && p.m == mTonal ? cChromeLo : cGrid);
                g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
                if (p.m == mSpec || std::fmod (std::abs (d), 12.0f) < 0.01f)
                {
                    g.setColour (cDim);
                    g.drawText (juce::String ((int) d), juce::Rectangle<float> (c.getX(), y - 6, 26, 12), juce::Justification::centredRight);
                }
            }
            const float fr[] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
            const char* fl[] = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
            for (int i = 0; i < 8; ++i)
            {
                const float x = freqX (fr[i], a);
                g.setColour (cGrid);
                g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
                g.setColour (cDim);
                g.drawText (fl[i], juce::Rectangle<float> (x - 20, a.getBottom() + 2, 40, 12), juce::Justification::centred);
            }
            g.setColour (cChromeLo);
            g.drawRect (a, 1.0f);
            break;
        }
        case mSgram:
        {
            const auto a = c.withTrimmedLeft (34.0f);
            const float fr[] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
            const char* fl[] = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
            for (int i = 0; i < 8; ++i)
            {
                const float y = a.getBottom() - a.getHeight() * std::log (fr[i] / hz::kMinFreq) / std::log (hz::kMaxFreq / hz::kMinFreq);
                g.setColour (cDim);
                g.drawText (fl[i], juce::Rectangle<float> (c.getX(), y - 6, 30, 12), juce::Justification::centredRight);
            }
            g.setColour (cChromeLo);
            g.drawRect (a.expanded (1.0f), 1.0f);
            break;
        }
        case mLoud:
        {
            const auto a = loudGraphOf (c, big);
            for (float d = -6; d >= kLoudBottom; d -= 6)
            {
                const float y = juce::jmap (d, kLoudBottom, kLoudTop, a.getBottom(), a.getY());
                g.setColour (cGrid);
                g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
                g.setColour (cDim);
                g.drawText (juce::String ((int) d), juce::Rectangle<float> (c.getX(), y - 6, 24, 12), juce::Justification::centredRight);
            }
            g.setColour (cChromeLo);
            g.drawRect (a, 1.0f);
            break;
        }
        case mLevels:
        {
            const auto m = levelsMetersOf (c, big);
            const auto bars = m.withTrimmedLeft (30.0f).withTrimmedBottom (16.0f).withTrimmedTop (22.0f);
            for (float d : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f })
            {
                const float y = juce::jmap (d, kMeterBottom, kMeterTop, bars.getBottom(), bars.getY());
                g.setColour (d == -18.0f ? cYellow.withAlpha (0.8f) : cDim);
                g.drawText (juce::String ((int) d), juce::Rectangle<float> (m.getX(), y - 6, 24, 12), juce::Justification::centredRight);
                g.setColour (cGrid);
                g.drawHorizontalLine ((int) y, bars.getX(), bars.getRight());
            }
            g.setColour (cDim);
            const float bw = (bars.getWidth() - 10) / 2;
            g.drawText ("L", juce::Rectangle<float> (bars.getX(), bars.getBottom() + 2, bw, 12), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (bars.getX() + bw + 10, bars.getBottom() + 2, bw, 12), juce::Justification::centred);

            // VU-Skala
            const auto v = levelsVuOf (c, big);
            const juce::Point<float> pivot (v.getCentreX(), v.getBottom() - 46);
            const float R = std::min (v.getWidth() * 0.46f, pivot.y - v.getY() - 6);
            auto angle = [] (float db) { return -0.87f + vuFrac (db) * 1.74f; };
            juce::Path arc;
            arc.addCentredArc (pivot.x, pivot.y, R, R, 0, angle (-20), angle (0), true);
            g.setColour (cChromeMid);
            g.strokePath (arc, juce::PathStrokeType (1.5f));
            juce::Path red;
            red.addCentredArc (pivot.x, pivot.y, R, R, 0, angle (0), angle (3), true);
            glowStroke (g, red, cRed, 3.0f, 0.8f);
            for (float d : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
            {
                const float a = angle (d);
                const float s = std::sin (a), co = -std::cos (a);
                const bool lab = d == -20 || d == -10 || d == -7 || d == -5 || d == -3 || d == 0 || d == 3;
                g.setColour (d > 0 ? cRedHi : cChromeHi);
                g.drawLine (pivot.x + s * R, pivot.y + co * R, pivot.x + s * (R - (lab ? 9.0f : 5.0f)), pivot.y + co * (R - (lab ? 9.0f : 5.0f)), 1.2f);
                if (lab)
                {
                    g.setColour (d > 0 ? cRedHi : cDim);
                    g.drawText (d > 0 ? "+" + juce::String ((int) d) : juce::String ((int) d),
                                juce::Rectangle<float> (pivot.x + s * (R + 11) - 14, pivot.y + co * (R + 11) - 6, 28, 12), juce::Justification::centred);
                }
            }
            break;
        }
        case mStereo:
        {
            const auto d = stereoDomeOf (c);
            const juce::Point<float> ctr (d.getCentreX(), d.getBottom() - 4);
            const float R = std::min (d.getWidth() * 0.5f - 16, d.getHeight() - 14);
            g.setColour (cGrid.withAlpha (0.18f));
            for (float k : { 0.33f, 0.66f })
            {
                juce::Path a; a.addCentredArc (ctr.x, ctr.y, R * k, R * k, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.strokePath (a, juce::PathStrokeType (1.0f));
            }
            g.setColour (cChromeLo);
            for (float ang : { -0.785f, 0.0f, 0.785f })
                g.drawLine (ctr.x, ctr.y, ctr.x + std::sin (ang) * R, ctr.y - std::cos (ang) * R, 1.0f);
            g.drawLine (ctr.x - R, ctr.y, ctr.x + R, ctr.y, 1.0f);
            juce::Path ring;
            ring.addCentredArc (ctr.x, ctr.y, R, R, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            glowStroke (g, ring, cRed, 1.6f, 1.0f);
            g.setColour (cDim);
            g.setFont (font (10, true));
            g.drawText ("M", juce::Rectangle<float> (ctr.x - 10, ctr.y - R - 16, 20, 12), juce::Justification::centred);
            g.drawText ("L", juce::Rectangle<float> (ctr.x - R * 0.707f - 18, ctr.y - R * 0.707f - 14, 14, 12), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (ctr.x + R * 0.707f + 4, ctr.y - R * 0.707f - 14, 14, 12), juce::Justification::centred);
            g.drawText ("+S", juce::Rectangle<float> (ctr.x - R - 22, ctr.y - 12, 20, 12), juce::Justification::centredRight);
            g.drawText ("-S", juce::Rectangle<float> (ctr.x + R + 2, ctr.y - 12, 20, 12), juce::Justification::centredLeft);
            break;
        }
        case mWave:
        {
            const auto a = c.withTrimmedLeft (16.0f);
            const float lh = (a.getHeight() - 8) / 2;
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto lane = a.withY (a.getY() + ch * (lh + 8)).withHeight (lh);
                g.setColour (cGrid);
                g.drawHorizontalLine ((int) lane.getCentreY(), lane.getX(), lane.getRight());
                g.setColour (cRed.withAlpha (0.35f));
                g.drawHorizontalLine ((int) lane.getY(), lane.getX(), lane.getRight());
                g.drawHorizontalLine ((int) lane.getBottom(), lane.getX(), lane.getRight());
                g.setColour (cDim);
                g.setFont (font (10, true));
                g.drawText (ch == 0 ? "L" : "R", juce::Rectangle<float> (c.getX(), lane.getCentreY() - 6, 12, 12), juce::Justification::centred);
            }
            break;
        }
        default: break;
    }
}

// -----------------------------------------------------------------------------
void View::drawLogo (juce::Graphics& g)
{
    if (unlockFlash > 0)
    {
        const auto c = headRect.getCentre();
        const float r = 60 + 200 * (1.0f - unlockFlash);
        g.setGradientFill (juce::ColourGradient (cRedHi.withAlpha (0.7f * unlockFlash), c.x, c.y, juce::Colours::transparentBlack, c.x + r, c.y, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    }
    if (headScaled.isValid())
        g.drawImage (headScaled, headRect, juce::RectanglePlacement::stretchToFit);

    auto glow = [&] (float nx, float ny, float radius, juce::Colour col, float amount)
    {
        if (amount <= 0.01f) return;
        const float x = headRect.getX() + nx * headRect.getWidth(), y = headRect.getY() + ny * headRect.getHeight();
        g.setGradientFill (juce::ColourGradient (col.withAlpha (juce::jlimit (0.0f, 1.0f, amount)), x, y,
                                                 col.withAlpha (0.0f), x + radius, y, true));
        g.fillEllipse (x - radius, y - radius * 0.75f, radius * 2, radius * 1.5f);
    };
    const float eyeAmt = 0.15f + 0.85f * std::max (eyes, unlockFlash);
    const auto eyeCol = eyesRed > 0.0f || unlockFlash > 0.3f ? cRedHi : cYellowHi;
    for (float nx : { 0.407f, 0.593f }) glow (nx, 0.674f, headRect.getWidth() * 0.11f, eyeCol, eyeAmt);
    for (float nx : { 0.141f, 0.856f }) glow (nx, 0.667f, headRect.getWidth() * 0.09f, cYellow, rings * 0.9f);

    if (titleScaled.isValid())
        g.drawImage (titleScaled, titleRect, juce::RectanglePlacement::stretchToFit);
}

void View::drawHeader (juce::Graphics& g)
{
    const auto& t = HighalyzerProcessor::targets()[(size_t) proc.targetIndex.load()];
    const auto& gp = hz::genreProfiles();
    const int gi = proc.genreIndex.load();
    auto ref = proc.getReference();
    for (auto& h : hits)
    {
        const bool hov = hover == h.id;
        if (h.id >= hTab0)
        {
            const int i = h.id - hTab0;
            const bool act = proc.tabIndex.load() == i;
            drawPlateButton (g, h.r, act, hov);
            g.setColour (act ? juce::Colours::black : (hov ? cText : cDim));
            g.setFont (font (10.0f, true));
            g.drawText (kTabNames[i], h.r, juce::Justification::centred);
            continue;
        }
        juce::String label;
        switch (h.id)
        {
            case hTarget: label = T ("ZIEL  ") + juce::String (t.name) + (t.lufs > -199 ? "  " + juce::String ((int) t.lufs) : juce::String()) + T ("  ▾"); break;
            case hGenre:  label = T ("GENRE  ") + (gi < (int) gp.size() ? juce::String (gp[(size_t) gi].name) : T ("Referenz")) + T ("  ▾"); break;
            case hRef:    label = proc.referenceBusy.load() ? T ("ANALYSIERE …") : (ref != nullptr && ref->valid ? T ("REFERENZ ✓") : T ("+ REFERENZ")); break;
            case hReset: case hPause: case hSettings: break;
            default: continue;
        }
        drawPlateButton (g, h.r, h.id == hPause && paused, hov);
        if (label.isNotEmpty())
        {
            g.setColour (hov ? cYellowHi : cText);
            g.setFont (font (11.0f));
            g.drawText (label, h.r.reduced (8, 0), juce::Justification::centred);
            continue;
        }
        // Icons
        const auto c = h.r.getCentre();
        const auto ic = (h.id == hPause && paused) ? juce::Colours::black : (hov ? cYellowHi : cChromeHi);
        g.setColour (ic);
        if (h.id == hReset)
        {
            juce::Path p;
            p.addCentredArc (c.x, c.y, 7, 7, 0, 0.6f, 5.6f, true);
            g.strokePath (p, juce::PathStrokeType (1.8f));
            juce::Path a;
            const float ax = c.x + 7 * std::sin (0.6f), ay = c.y - 7 * std::cos (0.6f);
            a.addTriangle (ax - 4, ay - 3, ax + 3, ay - 4, ax + 1, ay + 3);
            g.fillPath (a);
        }
        else if (h.id == hPause)
        {
            if (paused)
            {
                juce::Path p; p.addTriangle (c.x - 4, c.y - 6, c.x - 4, c.y + 6, c.x + 6, c.y);
                g.fillPath (p);
            }
            else
            {
                g.fillRect (c.x - 5, c.y - 6, 3.5f, 12.0f);
                g.fillRect (c.x + 1.5f, c.y - 6, 3.5f, 12.0f);
            }
        }
        else
        {
            juce::Path p;
            for (int k = 0; k < 8; ++k)
            {
                const float a0 = k * juce::MathConstants<float>::twoPi / 8;
                p.addRectangle (-1.6f, -8.5f, 3.2f, 4.0f);
                p.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi / 8));
                juce::ignoreUnused (a0);
            }
            p.addEllipse (-5.5f, -5.5f, 11, 11);
            p.applyTransform (juce::AffineTransform::translation (c.x, c.y));
            g.fillPath (p);
            g.setColour (juce::Colour (0xff111114));
            g.fillEllipse (c.x - 2.5f, c.y - 2.5f, 5, 5);
        }
    }
}

void View::drawFooter (juce::Graphics& g)
{
    const auto r = juce::Rectangle<float> (12, 773, kW - 24, 22);
    g.setFont (font (9.5f, true));
    g.setColour (cDim);
    g.drawText ("HIGHALYZER  v1.0.0   //   PSYTOHIGH", r.withWidth (230), juce::Justification::centredLeft);

    for (auto& h : hits)
    {
        if (h.id == hSize)
        {
            drawPlateButton (g, h.r, false, hover == hSize);
            g.setColour (hover == hSize ? cYellowHi : cText);
            g.setFont (font (10.5f));
            g.drawText (T ("Größe ") + juce::String (proc.scalePercent.load()) + T (" % ▾"), h.r, juce::Justification::centred);
        }
    }

    const double srv = proc.currentSampleRate.load();
    const int secs = (int) proc.measuredSeconds.load();
    const juce::String info = (srv > 0 ? juce::String (srv / 1000.0, 1) + " kHz" : T ("– kHz")) + T ("  ·  ")
                            + (proc.numInputChannels.load() >= 2 ? "Stereo" : "Mono") + T ("  ·  ")
                            + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2) + T (" gemessen");
    g.setColour (cDim);
    g.setFont (font (10.5f));
    g.drawText (info, juce::Rectangle<float> (400, 773, 420, 22), juce::Justification::centred);

    const juce::Rectangle<float> lic (1092, 773, 176, 22);
    if (unlocked)
    {
        drawPlateButton (g, lic, false, false);
        g.setColour (cYellow);
        g.setFont (font (9.5f, true));
        g.drawText (T ("FREIGESCHALTET ✓"), lic, juce::Justification::centred);
    }
    else
    {
        const float pulse = 0.55f + 0.45f * std::sin ((float) animTime * 4.0f);
        g.setColour (cRed.withAlpha (0.2f + 0.25f * pulse));
        g.fillPath (chamfer (lic, 6));
        g.setColour (cRedHi.withAlpha (0.6f + 0.4f * pulse));
        g.strokePath (chamfer (lic, 6), juce::PathStrokeType (1.4f));
        g.setColour (cText);
        g.setFont (font (9.5f, true));
        g.drawText ("KEY EINGEBEN", lic, juce::Justification::centred);
        g.setColour (cRedHi.withAlpha (0.85f));
        g.setFont (font (10.5f));
        g.drawText (T ("Nicht freigeschaltet – hier klicken"), juce::Rectangle<float> (840, 773, 246, 22), juce::Justification::centredRight);
    }
}

juce::String View::headerRight (Module m) const
{
    switch (m)
    {
        case mLoud:
        {
            const auto& t = HighalyzerProcessor::targets()[(size_t) proc.targetIndex.load()];
            return t.lufs > -199 ? T ("Ziel ") + t.name + " " + juce::String ((int) t.lufs) + " LUFS" : T ("kein Ziel");
        }
        case mSpec:
        {
            const int s = proc.engine.smoothingIndex.load();
            return T ("Mid / Side  ·  1/") + juce::String (s == 0 ? 3 : (s == 1 ? 6 : 12)) + " Okt";
        }
        case mStereo: return snap.stereoSilent ? T ("Korrelation –") : T ("Korrelation ") + fmtSigned (snap.corr, 2);
        case mLevels: return "0 VU = " + juce::String ((int) HighalyzerProcessor::vuRefs()[(size_t) proc.vuRefIndex.load()]) + " dBFS";
        case mWave:   return T ("L / R  ·  ") + juce::String (HighalyzerProcessor::waveSeconds()[(size_t) proc.waveSecIndex.load()]) + " s";
        case mSgram:  return T ("20 Hz – 20 kHz");
        case mTonal:
        {
            std::array<float, hz::kTonalBands> a, b; juce::String n;
            targetCurve (a, b, n);
            return n;
        }
        case mMix:
        {
            juce::String k = snap.keyIndex >= 0 && snap.keyConfidence > 0.3f ? juce::String (hz::kKeyNames[snap.keyIndex]) : T ("–");
            const double bpm = proc.hostBpm.load();
            return "Key " + k + T ("  ·  ") + (bpm > 0 ? (std::abs (bpm - std::round (bpm)) < 0.01 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1)) : T ("–")) + " BPM";
        }
        case mRef:
        {
            auto ref = proc.getReference();
            return ref != nullptr && ref->valid ? ref->name : juce::String();
        }
        case mWidth: return snap.stereoSilent ? juce::String() : T ("Korrelation Ø ") + fmtSigned (snap.corrLong, 2);
        default: return {};
    }
}

void View::drawModule (juce::Graphics& g, const Panel& p)
{
    const auto hr = headerRight (p.m);
    if (hr.isNotEmpty())
    {
        g.setColour (cDim);
        g.setFont (font (10.5f));
        g.drawText (hr, juce::Rectangle<float> (p.r.getRight() - 330, p.r.getY() + 6, 310, 18), juce::Justification::centredRight);
    }
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (p.r.reduced (2.0f).toNearestInt());
    switch (p.m)
    {
        case mLoud:   drawLoudness (g, p.r); break;
        case mSpec:   drawSpectrum (g, p.r); break;
        case mStereo: drawStereo (g, p.r); break;
        case mLevels: drawLevels (g, p.r); break;
        case mWave:   drawWave (g, p.r); break;
        case mSgram:  drawSgram (g, p.r); break;
        case mTonal:  drawTonal (g, p.r); break;
        case mMix:    drawMix (g, p.r, proc.tabIndex.load() == 0); break;
        case mRef:    drawRef (g, p.r); break;
        case mWidth:  drawWidthRows (g, contentOf (p.r), true); break;
        default: break;
    }
}

// -----------------------------------------------------------------------------
void View::drawLoudness (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    const bool big = isBig (panel);
    const float I = proc.integrated.load();
    const auto& t = HighalyzerProcessor::targets()[(size_t) proc.targetIndex.load()];

    // grosse Zahl
    g.setColour (cChromeHi);
    g.setFont (font (big ? 64.0f : 40.0f, true));
    const auto numR = juce::Rectangle<float> (c.getX(), c.getY(), big ? 260.0f : 160.0f, big ? 74.0f : 46.0f);
    g.drawText (fmt1 (I), numR, juce::Justification::centredLeft);
    const float numW = juce::GlyphArrangement::getStringWidth (font (big ? 64.0f : 40.0f, true), fmt1 (I));
    g.setColour (cDim);
    g.setFont (font (11.0f));
    g.drawText ("LUFS integriert", juce::Rectangle<float> (numR.getX() + numW + 10, numR.getBottom() - 20, 120, 16), juce::Justification::centredLeft);

    // Badge
    {
        juce::String txt; juce::Colour col = cDim;
        if (I <= -199) { txt = T ("misst …"); col = cDim; }
        else if (t.lufs <= -199) { txt = T ("kein Ziel"); col = cDim; }
        else
        {
            const float d = I - t.lufs;
            if (std::abs (d) <= 1.0f) { txt = T ("im Ziel ✓"); col = cYellow; }
            else if (d < 0) { txt = juce::String (-d, 1) + T (" LU zu leise"); col = cOrange; }
            else { txt = juce::String (d, 1) + T (" LU zu laut"); col = cRedHi; }
        }
        const auto b = juce::Rectangle<float> (c.getRight() - 140, c.getY() + 4, 140, 24);
        g.setColour (col.withAlpha (0.14f));
        g.fillPath (chamfer (b, 6));
        g.setColour (col);
        g.strokePath (chamfer (b, 6), juce::PathStrokeType (1.3f));
        g.setFont (font (11.5f));
        g.drawText (txt, b, juce::Justification::centred);
    }

    // Werte-Zeile
    {
        const float y = c.getY() + (big ? 84.0f : 50.0f);
        const float w = c.getWidth() / 4.0f;
        const float tp = dbOf (proc.tpMax.load());
        const float lraV = proc.lra.load();
        struct Cell { juce::String lab, val, sub; juce::Colour col; };
        const Cell cells[4] = {
            { "Momentary", fmt1 (proc.momentary.load()), "max " + fmt1 (proc.momentaryMax.load()), cText },
            { "Short-term", fmt1 (proc.shortTerm.load()), "max " + fmt1 (proc.shortTermMax.load()), cText },
            { "Range (LRA)", lraV < 0 ? T ("–") : juce::String (lraV, 1) + " LU", juce::String(), cText },
            { "True Peak max", proc.tpMax.load() <= 0 ? T ("–") : fmtSigned (tp, 1), "dBTP" + (proc.overs.load() > 0 ? T ("  ·  ") + juce::String (proc.overs.load()) + " Overs" : juce::String()),
              tp > 0 ? cRedHi : (tp > -1 ? cOrange : cText) } };
        for (int i = 0; i < 4; ++i)
        {
            const float x = c.getX() + i * w;
            g.setColour (cDim); g.setFont (font (10.0f));
            g.drawText (cells[i].lab, juce::Rectangle<float> (x, y, w, 12), juce::Justification::centredLeft);
            g.setColour (cells[i].col); g.setFont (font (big ? 22.0f : 15.0f, true));
            g.drawText (cells[i].val, juce::Rectangle<float> (x, y + 12, w, big ? 26.0f : 18.0f), juce::Justification::centredLeft);
            g.setColour (cDim.withAlpha (0.8f)); g.setFont (font (9.0f));
            g.drawText (cells[i].sub, juce::Rectangle<float> (x, y + (big ? 38.0f : 30.0f), w, 11), juce::Justification::centredLeft);
        }
    }

    // Verlauf
    const auto a = loudGraphOf (c, big);
    auto yOf = [&] (float l) { return juce::jmap (juce::jlimit (kLoudBottom, kLoudTop, l), kLoudBottom, kLoudTop, a.getBottom(), a.getY()); };
    if (t.lufs > -199)
    {
        juce::Path tl; tl.startNewSubPath (a.getX(), yOf (t.lufs)); tl.lineTo (a.getRight(), yOf (t.lufs));
        juce::Path dashed; const float dl[] = { 5, 4 };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, tl, dl, 2);
        g.setColour (cRed.withAlpha (0.9f)); g.fillPath (dashed);
    }
    if (I > -199)
    {
        juce::Path il; il.startNewSubPath (a.getX(), yOf (I)); il.lineTo (a.getRight(), yOf (I));
        juce::Path dashed; const float dl[] = { 2, 3 };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, il, dl, 2);
        g.setColour (cChromeMid); g.fillPath (dashed);
    }
    const int show = std::min (snap.histCount, big ? hz::kLoudHist : 600);
    const int span = big ? hz::kLoudHist : 600;
    if (show > 1)
    {
        juce::Path st, mo;
        bool stStarted = false, moStarted = false;
        for (int i = show - 1; i >= 0; --i)
        {
            const int idx = (snap.histPos - 1 - i + 2 * hz::kLoudHist) % hz::kLoudHist;
            const float x = a.getRight() - (float) i / (float) (span - 1) * a.getWidth();
            const float s = snap.stHist[(size_t) idx], m = snap.momHist[(size_t) idx];
            if (s > -199) { if (! stStarted) { st.startNewSubPath (x, yOf (s)); stStarted = true; } else st.lineTo (x, yOf (s)); }
            if (m > -199) { if (! moStarted) { mo.startNewSubPath (x, yOf (m)); moStarted = true; } else mo.lineTo (x, yOf (m)); }
        }
        g.setColour (cRed.withAlpha (0.45f));
        g.strokePath (mo, juce::PathStrokeType (0.9f));
        glowStroke (g, st, cYellow, 1.6f, 0.6f);
    }
    g.setColour (cDim); g.setFont (font (9.0f));
    g.drawText (big ? T ("Short-term (gelb) · Momentary (rot) · letzte 120 s") : T ("Short-term · 60 s"),
                a.reduced (6, 3), juce::Justification::topLeft);
}

void View::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    const auto a = plotOf (c);
    auto yOf = [&] (float d) { return juce::jmap (juce::jlimit (kSpecBottom, kSpecTop, d), kSpecBottom, kSpecTop, a.getBottom(), a.getY()); };
    auto xOf = [&] (int p) { return a.getX() + a.getWidth() * (float) p / (hz::kSpecPts - 1); };

    juce::Path mid, side;
    for (int p = 0; p < hz::kSpecPts; ++p)
    {
        const float xm = xOf (p);
        if (p == 0) { mid.startNewSubPath (xm, yOf (snap.mid[0])); side.startNewSubPath (xm, yOf (snap.side[0])); }
        else { mid.lineTo (xm, yOf (snap.mid[(size_t) p])); side.lineTo (xm, yOf (snap.side[(size_t) p])); }
    }
    juce::Path fill (mid);
    fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (cYellow.withAlpha (0.32f), 0, a.getY(), cRed.withAlpha (0.05f), 0, a.getBottom(), false));
    g.fillPath (fill);
    g.setColour (cRedHi.withAlpha (0.9f));
    g.strokePath (side, juce::PathStrokeType (1.2f));
    glowStroke (g, mid, cYellow, 1.6f, 0.5f);

    // Legende
    g.setFont (font (10.0f));
    g.setColour (cYellow); g.fillEllipse (a.getRight() - 96, a.getY() + 7, 6, 6);
    g.setColour (cText); g.drawText ("Mid", juce::Rectangle<float> (a.getRight() - 86, a.getY() + 3, 30, 14), juce::Justification::centredLeft);
    g.setColour (cRedHi); g.fillEllipse (a.getRight() - 52, a.getY() + 7, 6, 6);
    g.setColour (cText); g.drawText ("Side", juce::Rectangle<float> (a.getRight() - 42, a.getY() + 3, 36, 14), juce::Justification::centredLeft);

    std::vector<juce::Rectangle<float>> placed;
    if (proc.showMarkers.load())
        for (int i = 0; i < snap.numMarkers; ++i)
        {
            const auto& mk = snap.markers[(size_t) i];
            if (mk.freq < hz::kMinFreq || mk.freq > hz::kMaxFreq) continue;
            const float x = freqX (mk.freq, a), y = yOf (mk.db);
            g.setColour (cChromeHi);
            g.fillEllipse (x - 3.5f, y - 3.5f, 7, 7);
            g.setColour (juce::Colours::black);
            g.drawEllipse (x - 3.5f, y - 3.5f, 7, 7, 1.0f);
            int cents = 0;
            const auto nn = hz::noteName (mk.freq, &cents);
            const juce::String txt = (mk.freq < 1000 ? juce::String (mk.freq, 1) : juce::String (juce::roundToInt (mk.freq))) + T (" Hz – ") + nn + " " + fmtSigned ((float) cents, 0) + " ct";
            const auto f = font (10.0f);
            const float tw = juce::GlyphArrangement::getStringWidth (f, txt) + 10;
            auto box = juce::Rectangle<float> (x - tw * 0.5f, y - 22, tw, 15);
            box = box.withX (juce::jlimit (a.getX() + 2, a.getRight() - tw - 2, box.getX())).withY (std::max (a.getY() + 18, box.getY()));
            if (box.getBottom() > y - 4) box = box.withY (y + 8);             // Punkt nicht verdecken
            for (auto& pb : placed)
                if (box.intersects (pb)) box = box.withY (pb.getBottom() + 3);
            placed.push_back (box);
            g.setColour (cChromeMid.withAlpha (0.6f));
            g.drawLine (x, y, box.getCentreX(), box.getY() < y ? box.getBottom() : box.getY(), 0.8f);
            g.setColour (juce::Colour (0xdd0b0b0d)); g.fillRoundedRectangle (box, 3);
            g.setColour (cChromeLo); g.drawRoundedRectangle (box, 3, 0.8f);
            g.setColour (cText); g.setFont (f); g.drawText (txt, box, juce::Justification::centred);
        }
}

void View::drawStereo (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    const auto d = stereoDomeOf (c);
    const juce::Point<float> ctr (d.getCentreX(), d.getBottom() - 4);
    const float R = std::min (d.getWidth() * 0.5f - 16, d.getHeight() - 14);

    const float k = R * 0.92f / std::max (0.06f, scopeAmp);
    g.setColour (cYellow.withAlpha (0.55f));
    for (int i = 0; i < snap.scopeN; ++i)
    {
        const float l = snap.scopeL[(size_t) i], r = snap.scopeR[(size_t) i];
        float m = (l + r) * 0.70710678f, s = (l - r) * 0.70710678f;
        if (m < 0) { m = -m; s = -s; }
        float x = -s * k, y = m * k;
        const float len = std::sqrt (x * x + y * y);
        if (len > R) { x *= R / len; y *= R / len; }
        g.fillRect (ctr.x + x - 0.8f, ctr.y - y - 0.8f, 1.6f, 1.6f);
    }

    // Korrelation + Balance
    auto bar = [&] (float y, float v, const juce::String& lo, const juce::String& hi, bool corr)
    {
        const auto tr = juce::Rectangle<float> (c.getX() + 22, y, c.getWidth() - 44, 8);
        g.setColour (juce::Colour (0xff0a0a0c)); g.fillRect (tr);
        g.setColour (cChromeLo); g.drawRect (tr, 1.0f);
        g.drawVerticalLine ((int) tr.getCentreX(), tr.getY() - 2, tr.getBottom() + 2);
        const float x = tr.getCentreX() + v * tr.getWidth() * 0.5f;
        if (corr)
        {
            const auto col = v < 0 ? cRedHi : (v < 0.3f ? cOrange : cYellow);
            g.setColour (col);
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::min (x, tr.getCentreX()), tr.getY() + 1, std::max (x, tr.getCentreX()), tr.getBottom() - 1));
        }
        else
        {
            g.setColour (cChromeHi);
            g.fillRect (x - 1.5f, tr.getY() - 2, 3.0f, tr.getHeight() + 4);
        }
        g.setColour (cDim); g.setFont (font (9.5f, true));
        g.drawText (lo, juce::Rectangle<float> (c.getX(), y - 3, 20, 14), juce::Justification::centred);
        g.drawText (hi, juce::Rectangle<float> (c.getRight() - 20, y - 3, 20, 14), juce::Justification::centred);
    };
    bar (c.getBottom() - 34, snap.stereoSilent ? 0.0f : snap.corr, "-1", "+1", true);
    bar (c.getBottom() - 14, snap.stereoSilent ? 0.0f : snap.balance, "L", "R", false);
}

void View::drawLevels (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    const bool big = isBig (panel);
    const auto m = levelsMetersOf (c, big);
    const auto bars = m.withTrimmedLeft (30.0f).withTrimmedBottom (16.0f).withTrimmedTop (22.0f);
    const float bw = (bars.getWidth() - 10) / 2;
    auto yOf = [&] (float d) { return juce::jmap (juce::jlimit (kMeterBottom, kMeterTop, d), kMeterBottom, kMeterTop, bars.getBottom(), bars.getY()); };
    const float rms[2] = { dbOf (snap.rmsL), dbOf (snap.rmsR) };
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto b = juce::Rectangle<float> (bars.getX() + ch * (bw + 10), bars.getY(), bw, bars.getHeight());
        g.setColour (juce::Colour (0xff09090b)); g.fillRect (b);
        const float yp = yOf (peakDb[ch]);
        juce::ColourGradient cg (cYellow, 0, b.getBottom(), cRedHi, 0, b.getY(), false);
        cg.addColour (juce::jmap (-12.0f, kMeterBottom, kMeterTop, 0.0f, 1.0f), cYellow);
        cg.addColour (juce::jmap (-4.0f, kMeterBottom, kMeterTop, 0.0f, 1.0f), cOrange);
        cg.addColour (juce::jmap (0.0f, kMeterBottom, kMeterTop, 0.0f, 1.0f), cRed);
        g.setGradientFill (cg);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (b.getX() + 2, yp, b.getRight() - 2, b.getBottom()));
        // Segment-Fugen
        g.setColour (juce::Colour (0x99000000));
        for (float y = b.getBottom() - 3; y > b.getY(); y -= 4) g.drawHorizontalLine ((int) y, b.getX(), b.getRight());
        // RMS
        g.setColour (cChromeHi);
        g.fillRect (b.getX() + 1, yOf (rms[ch]) - 1, b.getWidth() - 2, 2.0f);
        // Hold
        g.setColour (holdDb[ch] > 0 ? cRedHi : cYellowHi);
        g.fillRect (b.getX(), yOf (holdDb[ch]) - 1, b.getWidth(), 2.0f);
        g.setColour (cChromeLo); g.drawRect (b, 1.0f);
    }
    // Clip-Lampe
    {
        const auto cl = juce::Rectangle<float> (bars.getX(), bars.getY() - 7, bars.getWidth(), 4);
        g.setColour (clipT > 0 ? cRedHi : juce::Colour (0xff2a0a0b));
        g.fillRect (cl);
    }
    // Hold-Werte
    g.setFont (font (9.5f, true));
    g.setColour (cDim);
    for (int ch = 0; ch < 2; ++ch)
        g.drawText (holdDb[ch] < -99 ? T ("–") : juce::String (holdDb[ch], 1),
                    juce::Rectangle<float> (bars.getX() + ch * (bw + 10) - 6, m.getY(), bw + 12, 11), juce::Justification::centred);

    // VU
    const auto v = levelsVuOf (c, big);
    const juce::Point<float> pivot (v.getCentreX(), v.getBottom() - 46);
    const float R = std::min (v.getWidth() * 0.46f, pivot.y - v.getY() - 6);
    const float ang = -0.87f + vuFrac (vuPos) * 1.74f;
    juce::Path needle;
    needle.startNewSubPath (pivot.x, pivot.y);
    needle.lineTo (pivot.x + std::sin (ang) * (R - 2), pivot.y - std::cos (ang) * (R - 2));
    glowStroke (g, needle, vuPos > 0 ? cRedHi : cYellowHi, 1.6f, 0.6f);
    drawBolt (g, pivot, 5.0f);

    g.setColour (cChromeHi);
    g.setFont (font (big ? 26.0f : 19.0f, true));
    g.drawText (snap.vuRms > 1.0e-6f ? fmtSigned (vuPos, 1) + " VU" : T ("– VU"),
                juce::Rectangle<float> (v.getX(), pivot.y + 6, v.getWidth(), big ? 28.0f : 22.0f), juce::Justification::centred);
    const float I = proc.integrated.load();
    const float crest = snap.rms3s > 1.0e-6f ? dbOf (snap.peak3s) - dbOf (snap.rms3s) : 0.0f;
    const float plr = (I > -199 && proc.tpMax.load() > 0) ? dbOf (proc.tpMax.load()) - I : -1.0f;
    const float st = proc.shortTerm.load();
    const float psr = (st > -199 && snap.peak3s > 0) ? dbOf (snap.peak3s) - st : -1.0f;
    g.setColour (cDim);
    g.setFont (font (10.0f));
    g.drawText ("Crest " + (snap.rms3s > 1.0e-6f ? juce::String (crest, 1) + " dB" : T ("–"))
                + T ("   PLR ") + (plr >= 0 ? juce::String (plr, 1) : T ("–"))
                + T ("   PSR ") + (psr >= 0 ? juce::String (psr, 1) : T ("–")),
                juce::Rectangle<float> (v.getX() - 10, v.getBottom() - 14, v.getWidth() + 20, 14), juce::Justification::centred);
}

void View::drawWave (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    const auto a = c.withTrimmedLeft (16.0f);
    const float lh = (a.getHeight() - 8) / 2;
    const int n = HighalyzerProcessor::waveSeconds()[(size_t) proc.waveSecIndex.load()] * hz::kWaveColsPerSec;
    const int W = std::max (1, (int) a.getWidth());
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto lane = a.withY (a.getY() + ch * (lh + 8)).withHeight (lh);
        const float cy = lane.getCentreY(), half = lh * 0.5f;
        for (int px = 0; px < W; ++px)
        {
            const int c0 = (int) ((long long) px * n / W), c1 = std::max (c0 + 1, (int) ((long long) (px + 1) * n / W));
            float mn = 2, mx = -2; bool clip = false, any = false;
            for (int col = c0; col < c1; ++col)
            {
                const int age = n - 1 - col;
                if (age >= waveCount) continue;
                const auto& w = wave[(size_t) ((wavePos - 1 - age + 2 * kWaveCap) % kWaveCap)];
                mn = std::min (mn, ch == 0 ? w.minL : w.minR);
                mx = std::max (mx, ch == 0 ? w.maxL : w.maxR);
                clip = clip || w.clip;
                any = true;
            }
            if (! any) continue;
            const float top = cy - juce::jlimit (-1.0f, 1.0f, mx) * half, bot = cy - juce::jlimit (-1.0f, 1.0f, mn) * half;
            const float amp = std::max (std::abs (mn), std::abs (mx));
            g.setColour (clip ? cRedHi : cYellow.interpolatedWith (cOrange, juce::jlimit (0.0f, 1.0f, (amp - 0.5f) * 2.0f)));
            g.fillRect (a.getX() + (float) px, top, 1.0f, std::max (1.0f, bot - top));
        }
    }
}

void View::drawSgram (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    const auto a = c.withTrimmedLeft (34.0f);
    g.setColour (juce::Colours::black); g.fillRect (a);
    if (sgCount <= 0) return;
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    const float colW = a.getWidth() / (float) kSgCols;
    const int start = (sgPos - sgCount + kSgCols) % kSgCols;
    const int firstLen = std::min (sgCount, kSgCols - start);
    auto seg = [&] (int srcX, int len, int offset)
    {
        if (len <= 0) return;
        const float x = a.getRight() - (float) (sgCount - offset) * colW;
        const auto dest = juce::Rectangle<float> (x, a.getY(), len * colW, a.getHeight());
        g.drawImage (sgImg.getClippedImage ({ srcX, 0, len, hz::kSgRows }), dest, juce::RectanglePlacement::stretchToFit);
    };
    seg (start, firstLen, 0);
    seg (0, sgCount - firstLen, firstLen);
}

bool View::targetCurve (std::array<float, hz::kTonalBands>& tgt, std::array<float, hz::kTonalBands>& tol, juce::String& name) const
{
    const auto& gp = hz::genreProfiles();
    const int gi = proc.genreIndex.load();
    if (gi >= (int) gp.size())
    {
        auto ref = proc.getReference();
        if (ref != nullptr && ref->valid)
        {
            tgt = ref->tonal;
            for (int b = 0; b < hz::kTonalBands; ++b)
            {
                const float f = hz::kTonalFreqs[b];
                tol[(size_t) b] = 2.0f + (f < 40 ? 2.0f : 0.0f) + (f >= 12500 ? 2.5f : 0.0f);
            }
            name = T ("Referenz: ") + ref->name;
            return true;
        }
        tgt = gp[0].target; tol = gp[0].tolerance;
        name = T ("Psytrance (keine Referenz)");
        return true;
    }
    tgt = gp[(size_t) gi].target; tol = gp[(size_t) gi].tolerance;
    name = gp[(size_t) gi].name;
    return true;
}

void View::drawTonal (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    const auto a = plotOf (c);
    auto yOf = [&] (float d) { return juce::jmap (juce::jlimit (kTonalBottom, kTonalTop, d), kTonalBottom, kTonalTop, a.getBottom(), a.getY()); };
    std::array<float, hz::kTonalBands> tgt, tol; juce::String name;
    targetCurve (tgt, tol, name);

    juce::Path band, centre;
    for (int b = 0; b < hz::kTonalBands; ++b)
    {
        const float x = freqX (hz::kTonalFreqs[b], a), y = yOf (tgt[(size_t) b] + tol[(size_t) b]);
        if (b == 0) band.startNewSubPath (x, y); else band.lineTo (x, y);
        if (b == 0) centre.startNewSubPath (x, yOf (tgt[(size_t) b])); else centre.lineTo (x, yOf (tgt[(size_t) b]));
    }
    for (int b = hz::kTonalBands - 1; b >= 0; --b) band.lineTo (freqX (hz::kTonalFreqs[b], a), yOf (tgt[(size_t) b] - tol[(size_t) b]));
    band.closeSubPath();
    g.setColour (cChromeMid.withAlpha (0.16f)); g.fillPath (band);
    g.setColour (cChromeMid.withAlpha (0.35f)); g.strokePath (band, juce::PathStrokeType (0.8f));
    {
        juce::Path dashed; const float dl[] = { 3, 3 };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, centre, dl, 2);
        g.setColour (cChromeMid.withAlpha (0.5f)); g.fillPath (dashed);
    }

    // Referenz-Overlay
    auto ref = proc.getReference();
    if (ref != nullptr && ref->valid && proc.genreIndex.load() != HighalyzerProcessor::kNumGenres)
    {
        juce::Path rp;
        for (int b = 0; b < hz::kTonalBands; ++b)
        {
            const float x = freqX (hz::kTonalFreqs[b], a), y = yOf (ref->tonal[(size_t) b]);
            if (b == 0) rp.startNewSubPath (x, y); else rp.lineTo (x, y);
        }
        juce::Path dashed; const float dl[] = { 6, 3 };
        juce::PathStrokeType (1.4f).createDashedStroke (dashed, rp, dl, 2);
        g.setColour (cChromeHi.withAlpha (0.75f)); g.fillPath (dashed);
        g.setFont (font (9.5f));
        g.drawText (T ("- - Referenz"), juce::Rectangle<float> (a.getX() + 6, a.getBottom() - 16, 120, 12), juce::Justification::centredLeft);
    }

    if (! snap.tonalValid)
    {
        g.setColour (cDim); g.setFont (font (11.0f));
        g.drawText (T ("sammelt Daten …"), a, juce::Justification::centred);
        return;
    }
    juce::Path cur;
    for (int b = 0; b < hz::kTonalBands; ++b)
    {
        const float x = freqX (hz::kTonalFreqs[b], a), y = yOf (snap.tonal[(size_t) b]);
        if (b == 0) cur.startNewSubPath (x, y); else cur.lineTo (x, y);
    }
    glowStroke (g, cur, cYellow, 1.8f, 0.5f);
    const float rad = isBig (panel) ? 4.0f : 3.0f;
    for (int b = 0; b < hz::kTonalBands; ++b)
    {
        const float dev = std::abs (snap.tonal[(size_t) b] - tgt[(size_t) b]) - tol[(size_t) b];
        const auto col = dev <= 0 ? cYellowHi : (dev < 3 ? cOrange : cRedHi);
        const float x = freqX (hz::kTonalFreqs[b], a), y = yOf (snap.tonal[(size_t) b]);
        g.setColour (col); g.fillEllipse (x - rad, y - rad, rad * 2, rad * 2);
        g.setColour (juce::Colours::black); g.drawEllipse (x - rad, y - rad, rad * 2, rad * 2, 0.8f);
    }
}

// -----------------------------------------------------------------------------
std::vector<MixItem> View::computeMixChecks() const
{
    std::vector<MixItem> out;
    if (snap.analysedSeconds < 5.0f || ! snap.tonalValid)
    {
        out.push_back ({ 1, T ("Messung läuft …"), juce::String ((int) snap.analysedSeconds) + T (" s Signal – Mix Check startet nach 5 s") });
        return out;
    }
    std::array<float, hz::kTonalBands> tgt, tol; juce::String name;
    targetCurve (tgt, tol, name);
    auto dev = [&] (float lo, float hi)
    {
        double s = 0; int n = 0;
        for (int b = 0; b < hz::kTonalBands; ++b)
            if (hz::kTonalFreqs[b] >= lo && hz::kTonalFreqs[b] <= hi) { s += snap.tonal[(size_t) b] - tgt[(size_t) b]; ++n; }
        return n ? (float) (s / n) : 0.0f;
    };
    auto db1 = [] (float v) { return juce::String (std::abs (v), 1) + " dB"; };

    { const float d = dev (2000, 5000);
      if (d > 2.0f)       out.push_back ({ 2, T ("Harsh 2–5 kHz"), T ("2–5 kHz ist ") + db1 (d) + T (" zu stark") });
      else if (d < -3.0f) out.push_back ({ 1, T ("Präsenz fehlt"), T ("2–5 kHz ist ") + db1 (d) + T (" unter Ziel") });
      else                out.push_back ({ 0, T ("Präsenz 2–5 kHz ok"), {} }); }
    { const float d = dev (5000, 10000);
      if (d > 2.0f)       out.push_back ({ 2, T ("Sibilance 5–10 kHz"), T ("5–10 kHz ") + db1 (d) + T (" zu stark – De-Essing checken") });
      else if (d < -4.0f) out.push_back ({ 1, T ("Wenig Air"), T ("5–10 kHz ") + db1 (d) + T (" unter Ziel") });
      else                out.push_back ({ 0, T ("Höhen 5–10 kHz ok"), {} }); }
    { const float d = dev (250, 500);
      if (d > 2.5f) out.push_back ({ 2, T ("Matsch 250–500 Hz"), T ("Low Mids ") + db1 (d) + T (" zu stark") });
      else          out.push_back ({ 0, T ("Low Mids sauber"), {} }); }
    {
        const auto& t = HighalyzerProcessor::targets()[(size_t) proc.targetIndex.load()];
        const float I = proc.integrated.load();
        if (t.lufs > -199 && I > -199)
        {
            const float d = I - t.lufs;
            if (std::abs (d) <= 1.0f) out.push_back ({ 0, T ("Lautheit im Ziel"), {} });
            else if (d < 0)           out.push_back ({ 1, T ("Leiser als Ziel"), juce::String (-d, 1) + T (" LU unter ") + t.name });
            else                      out.push_back ({ 1, T ("Lauter als Ziel"), juce::String (d, 1) + T (" LU drüber – ") + t.name + T (" regelt runter") });
        }
    }
    { const float d = dev (25, 50);
      if (d > 3.0f)       out.push_back ({ 2, T ("Sub zu stark"), T ("25–50 Hz ") + db1 (d) + T (" über Ziel") });
      else if (d < -3.0f) out.push_back ({ 1, T ("Sub zu schwach"), T ("25–50 Hz ") + db1 (d) + T (" unter Ziel") });
      else                out.push_back ({ 0, T ("Sub im Rahmen"), {} }); }
    {
        const float d = dev (63, 200);
        const float ws = snap.width[0], wb = snap.width[1];
        if (snap.widthValid && (ws > 25.0f || wb > 35.0f))
            out.push_back ({ 2, T ("Low End zu breit"), T ("nicht mono – Sub ") + juce::String ((int) ws) + T (" %, Bass ") + juce::String ((int) wb) + " %" });
        else if (d > 3.0f)  out.push_back ({ 1, T ("Low End zu fett"), T ("63–200 Hz ") + db1 (d) + T (" über Ziel") });
        else if (d < -3.0f) out.push_back ({ 1, T ("Low End zu dünn"), T ("63–200 Hz ") + db1 (d) + T (" unter Ziel") });
        else                out.push_back ({ 0, T ("Low End solide"), {} });
    }
    {
        const float tp = dbOf (proc.tpMax.load());
        if (proc.tpMax.load() > 0 && tp > 0.0f)       out.push_back ({ 2, T ("True Peak über 0 dBTP"), fmtSigned (tp, 1) + T (" dBTP – verzerrt beim Streaming") });
        else if (proc.tpMax.load() > 0 && tp > -1.0f) out.push_back ({ 1, T ("True Peak über -1 dBTP"), fmtSigned (tp, 1) + T (" dBTP – Limiter-Ceiling auf -1") });
        else                                          out.push_back ({ 0, T ("True Peak sicher"), {} });
    }
    {
        const float k = snap.corrLong;
        if (k < 0.0f)       out.push_back ({ 2, T ("Phasenproblem"), T ("Korrelation ") + fmtSigned (k, 2) + T (" – in Mono checken!") });
        else if (k < 0.3f)  out.push_back ({ 1, T ("Sehr breit"), T ("Korrelation ") + fmtSigned (k, 2) + T (" – Mono-Kompatibilität prüfen") });
        else                out.push_back ({ 0, T ("Mono-kompatibel"), {} });
    }
    std::stable_sort (out.begin(), out.end(), [] (const MixItem& a, const MixItem& b) { return a.level > b.level; });
    return out;
}

float View::vocalClarity() const
{
    std::array<float, hz::kTonalBands> tgt, tol; juce::String name;
    targetCurve (tgt, tol, name);
    auto dev = [&] (float lo, float hi)
    {
        double s = 0; int n = 0;
        for (int b = 0; b < hz::kTonalBands; ++b)
            if (hz::kTonalFreqs[b] >= lo && hz::kTonalFreqs[b] <= hi) { s += snap.tonal[(size_t) b] - tgt[(size_t) b]; ++n; }
        return n ? (float) (s / n) : 0.0f;
    };
    float score = 100.0f;
    score -= 9.0f * std::max (0.0f, dev (250, 500));
    score -= 7.0f * std::max (0.0f, -dev (1000, 4000));
    score -= 5.0f * std::max (0.0f, dev (2000, 5000) - 1.0f);
    score -= 4.0f * std::max (0.0f, dev (5000, 10000) - 1.5f);
    score -= 3.0f * std::max (0.0f, dev (125, 250) - 2.0f);
    return juce::jlimit (0.0f, 100.0f, score);
}

void View::drawMix (juce::Graphics& g, juce::Rectangle<float> panel, bool withWidth)
{
    auto c = contentOf (panel);
    const auto items = computeMixChecks();
    const bool big = proc.tabIndex.load() == 5;
    const float rowH = big ? 44.0f : 32.0f;
    const float reserved = withWidth ? 190.0f : 60.0f;
    const int maxRows = std::max (1, (int) ((c.getHeight() - reserved) / (rowH + 4)));
    int shown = 0;
    float y = c.getY();
    for (auto& it : items)
    {
        if (shown >= maxRows) break;
        const auto r = juce::Rectangle<float> (c.getX(), y, c.getWidth(), rowH);
        const auto col = it.level == 2 ? cRedHi : (it.level == 1 ? cOrange : cYellow);
        g.setColour (juce::Colour (0xff141417)); g.fillRect (r);
        g.setColour (col); g.fillRect (r.withWidth (3.0f));
        g.setColour (cText); g.setFont (font (big ? 14.0f : 12.0f, false).boldened());
        if (it.detail.isEmpty())
            g.drawText (it.title, r.withTrimmedLeft (12).withTrimmedRight (28), juce::Justification::centredLeft);
        else
        {
            g.drawText (it.title, r.withTrimmedLeft (12).withHeight (rowH * 0.55f), juce::Justification::bottomLeft);
            g.setColour (cDim); g.setFont (font (big ? 11.5f : 9.5f));
            g.drawText (it.detail, r.withTrimmedLeft (12).withTrimmedTop (rowH * 0.55f).withTrimmedRight (8), juce::Justification::topLeft);
        }
        if (it.level == 0)
        {
            g.setColour (cYellow);
            juce::Path ck;
            const float cx = r.getRight() - 16, cy = r.getCentreY();
            ck.startNewSubPath (cx - 5, cy); ck.lineTo (cx - 1.5f, cy + 4); ck.lineTo (cx + 5, cy - 4);
            g.strokePath (ck, juce::PathStrokeType (1.8f));
        }
        y += rowH + 4;
        ++shown;
    }
    if ((int) items.size() > shown)
    {
        g.setColour (cDim); g.setFont (font (9.5f));
        g.drawText ("+" + juce::String ((int) items.size() - shown) + T (" weitere – Tab MIX CHECK"), juce::Rectangle<float> (c.getX(), y - 2, c.getWidth(), 12), juce::Justification::centredRight);
        y += 10;
    }

    // Vocal Clarity
    y += 8;
    const bool valid = snap.tonalValid && snap.analysedSeconds >= 5.0f;
    const float vc = valid ? vocalClarity() : 0.0f;
    g.setColour (cChromeHi); g.setFont (font (10.0f, true));
    g.drawText ("VOCAL CLARITY", juce::Rectangle<float> (c.getX(), y, 200, 14), juce::Justification::centredLeft);
    g.drawText (valid ? juce::String ((int) std::round (vc)) + " / 100" : T ("–"), juce::Rectangle<float> (c.getRight() - 100, y, 100, 14), juce::Justification::centredRight);
    y += 18;
    {
        const auto tr = juce::Rectangle<float> (c.getX(), y, c.getWidth(), 7);
        g.setColour (juce::Colour (0xff09090b)); g.fillRect (tr);
        juce::ColourGradient cg (cRed, tr.getX(), 0, cYellowHi, tr.getRight(), 0, false);
        g.setGradientFill (cg);
        g.fillRect (tr.withWidth (tr.getWidth() * vc / 100.0f));
        g.setColour (cChromeLo); g.drawRect (tr, 1.0f);
    }
    y += 16;
    if (withWidth)
        drawWidthRows (g, juce::Rectangle<float> (c.getX(), y, c.getWidth(), c.getBottom() - y), false);
}

void View::drawWidthRows (juce::Graphics& g, juce::Rectangle<float> area, bool big)
{
    float y = area.getY();
    g.setColour (cChromeHi); g.setFont (font (10.0f, true));
    if (! big)
    {
        g.drawText (T ("WIDTH – MONO PRO BAND"), juce::Rectangle<float> (area.getX(), y, area.getWidth(), 14), juce::Justification::centredLeft);
        y += 18;
    }
    const float rowH = big ? std::min (46.0f, (area.getHeight() - 30) / hz::kWidthBands) : std::min (19.0f, (area.getBottom() - y) / hz::kWidthBands);
    const float limits[hz::kWidthBands] = { 20, 35, 70, 120, 140, 160 };
    for (int b = 0; b < hz::kWidthBands; ++b)
    {
        const auto r = juce::Rectangle<float> (area.getX(), y, area.getWidth(), rowH);
        const float w = snap.widthValid ? snap.width[(size_t) b] : 0.0f;
        const bool ok = w <= limits[b];
        g.setColour (cDim); g.setFont (font (big ? 12.0f : 10.0f));
        const float labW = big ? 110.0f : 70.0f;
        g.drawText (juce::String (hz::kWidthNames[b]) + (big ? T ("  ") + juce::String ((int) hz::kWidthEdges[b]) + T ("–") + juce::String ((int) hz::kWidthEdges[b + 1]) : juce::String()),
                    r.withWidth (labW + (big ? 70 : 0)), juce::Justification::centredLeft);
        const auto tr = juce::Rectangle<float> (r.getX() + labW + (big ? 70 : 0), r.getCentreY() - (big ? 5.0f : 3.0f),
                                                r.getWidth() - labW - (big ? 70 : 0) - (big ? 90 : 62), big ? 10.0f : 6.0f);
        g.setColour (juce::Colour (0xff09090b)); g.fillRect (tr);
        g.setColour (ok ? cYellow : cRedHi);
        g.fillRect (tr.withWidth (tr.getWidth() * juce::jlimit (0.0f, 1.0f, w / 150.0f)));
        g.setColour (cChromeLo);
        g.drawVerticalLine ((int) (tr.getX() + tr.getWidth() * (100.0f / 150.0f)), tr.getY() - 2, tr.getBottom() + 2);
        g.setColour (cText); g.setFont (font (big ? 12.0f : 10.0f, true));
        g.drawText (snap.widthValid ? juce::String ((int) std::round (w)) + " %" : T ("–"), juce::Rectangle<float> (tr.getRight() + 6, r.getY(), big ? 60.0f : 40.0f, rowH), juce::Justification::centredRight);
        if (snap.widthValid)
        {
            g.setColour (ok ? cYellow : cRedHi);
            const float cx = r.getRight() - 8, cy = r.getCentreY();
            if (ok) { juce::Path ck; ck.startNewSubPath (cx - 5, cy); ck.lineTo (cx - 1.5f, cy + 4); ck.lineTo (cx + 5, cy - 4); g.strokePath (ck, juce::PathStrokeType (1.6f)); }
            else    { g.drawLine (cx - 4, cy - 4, cx + 4, cy + 4, 1.6f); g.drawLine (cx - 4, cy + 4, cx + 4, cy - 4, 1.6f); }
        }
        y += rowH;
    }
    if (big)
    {
        g.setColour (cDim); g.setFont (font (10.5f));
        g.drawText (T ("0 % = mono · 100 % = Seiten so laut wie die Mitte · über 100 % = Phasen-Gefahr"),
                    juce::Rectangle<float> (area.getX(), area.getBottom() - 18, area.getWidth(), 16), juce::Justification::centredLeft);
    }
}

void View::drawRef (juce::Graphics& g, juce::Rectangle<float> panel)
{
    const auto c = contentOf (panel);
    auto ref = proc.getReference();
    const bool busy = proc.referenceBusy.load();
    const char* btn[3] = { "LADEN", "ALS ZIEL", "ENTFERNEN" };
    const bool have = ref != nullptr && ref->valid;
    for (int i = 0; i < 3; ++i)
    {
        const auto b = refButton (panel, i);
        const bool enabled = i == 0 || have;
        drawPlateButton (g, b, i == 1 && proc.genreIndex.load() == HighalyzerProcessor::kNumGenres && have, enabled && hover == (i == 0 ? hRefLoad : (i == 1 ? hRefAsTarget : hRefClear)));
        g.setColour (enabled ? ((i == 1 && proc.genreIndex.load() == HighalyzerProcessor::kNumGenres && have) ? juce::Colours::black : cText) : cDim.withAlpha (0.5f));
        g.setFont (font (10.0f, true));
        g.drawText (btn[i], b, juce::Justification::centred);
    }
    const auto area = c.withTrimmedBottom (44.0f);
    if (busy || ref == nullptr || ! ref->valid)
    {
        g.setColour (busy ? cYellow : cDim);
        g.setFont (font (13.0f));
        juce::String msg = busy ? T ("Analysiere Referenz-Track …")
                         : (ref != nullptr && ! ref->valid ? T ("Fehler: ") + ref->error
                                                           : T ("Noch keine Referenz geladen.\nKlick auf LADEN oder + REFERENZ oben\n(WAV, AIFF, FLAC, MP3, OGG)."));
        g.drawFittedText (msg, area.toNearestInt(), juce::Justification::centred, 4);
        return;
    }
    g.setColour (cChromeHi); g.setFont (font (14.0f, true));
    g.drawText (ref->name, area.withHeight (20), juce::Justification::centredLeft);
    const int secs = (int) ref->seconds;
    g.setColour (cDim); g.setFont (font (10.5f));
    g.drawText (juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2) + T (" min  ·  komplett analysiert"),
                area.withTrimmedTop (20).withHeight (16), juce::Justification::centredLeft);

    float y = area.getY() + 48;
    const float cw[4] = { 0.40f, 0.20f, 0.20f, 0.20f };
    auto row = [&] (const juce::String& a, const juce::String& b, const juce::String& cc, const juce::String& d, juce::Colour dc, bool isHead)
    {
        float x = area.getX();
        const juce::String cols[4] = { a, b, cc, d };
        for (int i = 0; i < 4; ++i)
        {
            const float w = area.getWidth() * cw[i];
            g.setColour (isHead ? cDim : (i == 3 ? dc : (i == 0 ? cText : cChromeHi)));
            g.setFont (isHead ? font (9.5f, true) : font (12.0f, i > 0));
            g.drawText (cols[i], juce::Rectangle<float> (x, y, w - 4, 22), i == 0 ? juce::Justification::centredLeft : juce::Justification::centredRight);
            x += w;
        }
        g.setColour (cGrid); g.drawHorizontalLine ((int) (y + 23), area.getX(), area.getRight());
        y += 26;
    };
    auto diffCol = [] (float d, float warn) { return std::abs (d) <= warn ? cYellow : cOrange; };
    row (T ("WERT"), T ("DEIN MIX"), T ("REFERENZ"), T ("DIFFERENZ"), cDim, true);
    const float I = proc.integrated.load();
    row (T ("Lautheit integriert"), fmt1 (I), fmt1 (ref->integrated), I > -199 ? fmtSigned (I - ref->integrated, 1) + " LU" : T ("–"), diffCol (I - ref->integrated, 1.0f), false);
    const float sm = proc.shortTermMax.load();
    row (T ("Short-term max"), fmt1 (sm), fmt1 (ref->shortTermMax), sm > -199 ? fmtSigned (sm - ref->shortTermMax, 1) + " LU" : T ("–"), diffCol (sm - ref->shortTermMax, 1.0f), false);
    const float l = proc.lra.load();
    row (T ("Range (LRA)"), l >= 0 ? juce::String (l, 1) : T ("–"), ref->lra >= 0 ? juce::String (ref->lra, 1) : T ("–"),
         l >= 0 && ref->lra >= 0 ? fmtSigned (l - ref->lra, 1) + " LU" : T ("–"), diffCol (l - ref->lra, 2.0f), false);
    const float tp = dbOf (proc.tpMax.load());
    row (T ("True Peak max"), proc.tpMax.load() > 0 ? fmtSigned (tp, 1) : T ("–"), fmtSigned (ref->tpMax, 1),
         proc.tpMax.load() > 0 ? fmtSigned (tp - ref->tpMax, 1) + " dB" : T ("–"), diffCol (tp - ref->tpMax, 1.0f), false);
    row (T ("Korrelation"), snap.stereoSilent ? T ("–") : fmtSigned (snap.corrLong, 2), fmtSigned (ref->corr, 2),
         snap.stereoSilent ? T ("–") : fmtSigned (snap.corrLong - ref->corr, 2), diffCol (snap.corrLong - ref->corr, 0.15f), false);
    if (snap.tonalValid)
    {
        double s = 0; int n = 0;
        for (int b = 2; b < hz::kTonalBands - 2; ++b) { s += std::abs (snap.tonal[(size_t) b] - ref->tonal[(size_t) b]); ++n; }
        const float md = (float) (s / n);
        row (T ("Klangbalance Ø Abweichung"), T ("–"), T ("–"), juce::String (md, 1) + " dB", diffCol (md, 2.0f), false);
    }
    y += 10;
    row (T ("WIDTH PRO BAND"), T ("DEIN MIX"), T ("REFERENZ"), T ("DIFFERENZ"), cDim, true);
    for (int b = 0; b < hz::kWidthBands; ++b)
    {
        const float w = snap.width[(size_t) b], rw = ref->width[(size_t) b];
        if (y > area.getBottom() - 22) break;
        row (hz::kWidthNames[b], snap.widthValid ? juce::String ((int) std::round (w)) + " %" : T ("–"), juce::String ((int) std::round (rw)) + " %",
             snap.widthValid ? fmtSigned (w - rw, 0) + " %" : T ("–"), diffCol (w - rw, 15.0f), false);
    }
}

// =============================================================================
//  Lizenz-Fenster
// =============================================================================
LicenseOverlay::LicenseOverlay (View& v, juce::Image em, juce::Typeface::Ptr tf) : view (v), emblem (em), typeface (tf)
{
    setInterceptsMouseClicks (true, true);
    keyField.setJustification (juce::Justification::centred);
    if (tf != nullptr) keyField.setFont (juce::Font (juce::FontOptions (tf).withHeight (26.0f)));
    keyField.setInputRestrictions (16);
    keyField.setTextToShowWhenEmpty ("KEY", cDim);
    keyField.onReturnKey = [this] { tryKey(); };
    addAndMakeVisible (keyField);
    unlockButton.onClick = [this] { tryKey(); };
    addAndMakeVisible (unlockButton);
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<juce::TextEditor> (&keyField)] { if (sp != nullptr) sp->grabKeyboardFocus(); });
}

void LicenseOverlay::resized()
{
    panel = getLocalBounds().toFloat().withSizeKeepingCentre (460, 470);
    closeBox = { panel.getRight() - 34, panel.getY() + 10, 22, 22 };
    keyField.setBounds (juce::Rectangle<float> (panel.getCentreX() - 110, panel.getY() + 300, 220, 40).toNearestInt());
    unlockButton.setBounds (juce::Rectangle<float> (panel.getCentreX() - 110, panel.getY() + 350, 220, 34).toNearestInt());
}

void LicenseOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.78f));
    auto p = chamfer (panel, 16);
    g.setGradientFill (juce::ColourGradient (cPanelTop, panel.getX(), panel.getY(), cPanelBot, panel.getX(), panel.getBottom(), false));
    g.fillPath (p);
    glowStroke (g, p, cRed, 1.4f, 0.9f);
    drawBolt (g, { panel.getX() + 14, panel.getY() + 14 }, 3.2f);
    drawBolt (g, { panel.getX() + 14, panel.getBottom() - 14 }, 3.2f);
    drawBolt (g, { panel.getRight() - 14, panel.getBottom() - 14 }, 3.2f);

    const float a = anim >= 0 ? (float) anim : 0.0f;
    const auto er = juce::Rectangle<float> (panel.getCentreX() - 115, panel.getY() + 16, 230, 230 * emblem.getHeight() / (float) std::max (1, emblem.getWidth()))
                        .withHeight (std::min (230.0f, 230.0f * emblem.getHeight() / (float) std::max (1, emblem.getWidth())));
    if (anim >= 0)
    {
        const float pulse = 0.5f + 0.5f * std::sin (a * 18.0f);
        const auto c = er.getCentre();
        g.setGradientFill (juce::ColourGradient (cRedHi.withAlpha (0.8f * pulse), c.x, c.y, juce::Colours::transparentBlack, c.x + 180, c.y, true));
        g.fillEllipse (c.x - 180, c.y - 180, 360, 360);
    }
    if (emblem.isValid()) g.drawImage (emblem, er, juce::RectanglePlacement::centred);
    if (anim >= 0)
    {
        // Augen gluehen auf (Position im Emblem: ca. 41 % / 59 % Breite, 38 % Hoehe)
        const float iw = std::min (er.getWidth(), er.getHeight() * emblem.getWidth() / (float) std::max (1, emblem.getHeight()));
        const auto img = er.withSizeKeepingCentre (iw, er.getHeight());
        for (float nx : { 0.405f, 0.595f })
        {
            const float x = img.getX() + nx * img.getWidth(), y = img.getY() + 0.375f * img.getHeight();
            g.setGradientFill (juce::ColourGradient (cYellowHi.withAlpha (0.95f), x, y, cRedHi.withAlpha (0.0f), x + 26, y, true));
            g.fillEllipse (x - 26, y - 18, 52, 36);
        }
    }

    g.setColour (cChromeHi);
    g.setFont (juce::Font (juce::FontOptions (typeface).withHeight (18.0f)));
    g.drawText (anim >= 0 ? "ACCESS GRANTED" : "HIGHALYZER FREISCHALTEN", juce::Rectangle<float> (panel.getX(), panel.getY() + 252, panel.getWidth(), 24), juce::Justification::centred);
    g.setColour (messageColour);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawFittedText (message, juce::Rectangle<float> (panel.getX() + 20, panel.getY() + 392, panel.getWidth() - 40, 40).toNearestInt(), juce::Justification::centred, 2);
    if (anim < 0)
    {
        g.setColour (cDim);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawText (T ("Gib deinen Key ein"), juce::Rectangle<float> (panel.getX(), panel.getY() + 278, panel.getWidth(), 18), juce::Justification::centred);
    }
    // X
    g.setColour (cChromeMid);
    g.drawLine (closeBox.getX() + 5, closeBox.getY() + 5, closeBox.getRight() - 5, closeBox.getBottom() - 5, 2.0f);
    g.drawLine (closeBox.getX() + 5, closeBox.getBottom() - 5, closeBox.getRight() - 5, closeBox.getY() + 5, 2.0f);
}

void LicenseOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (anim >= 0) return;
    if (closeBox.contains (e.position) || ! panel.contains (e.position))
        if (onClose) onClose();
}

void LicenseOverlay::tryKey()
{
    if (anim >= 0) return;
    if (HighalyzerLicense::check (keyField.getText()))
    {
        HighalyzerLicense::setUnlocked (true);
        anim = 0.0;
        message = T ("Willkommen in der Maschine.");
        messageColour = cYellow;
        keyField.setVisible (false);
        unlockButton.setVisible (false);
        view.triggerUnlockFlash();
        if (onUnlocked) onUnlocked();
        startTimerHz (60);
    }
    else
    {
        static const char* lines[] = { "Falscher Key. Die Maschine lacht dich aus.",
                                       "Nope. Versuch's nochmal, Mensch.",
                                       "Zugriff verweigert. Der Mech ist nicht beeindruckt.",
                                       "Netter Versuch. Tipp: die Zahl des Biests." };
        static int n = 0;
        message = T (lines[n++ % 4]);
        messageColour = cRedHi;
        keyField.setText ({}, false);
        keyField.grabKeyboardFocus();
    }
    repaint();
}

void LicenseOverlay::timerCallback()
{
    anim += 1.0 / 60.0;
    repaint();
    if (anim > 1.8)
    {
        stopTimer();
        if (onClose) onClose();
    }
}

// =============================================================================
//  Editor
// =============================================================================
HighalyzerEditor::HighalyzerEditor (HighalyzerProcessor& p) : AudioProcessorEditor (&p), proc (p), view (p)
{
    // gespeicherte Groesse VOR setResizeLimits lesen (das ruft resized() und wuerde sie ueberschreiben)
    const int pct = juce::jlimit (60, 200, proc.scalePercent.load());
    addAndMakeVisible (view);
    view.onScaleChosen = [this] (int newPct) { setSize (kW * newPct / 100, kH * newPct / 100); };
    setResizable (true, true);
    setResizeLimits (kW * 6 / 10, kH * 6 / 10, kW * 2, kH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kW / (double) kH);
    setSize (kW * pct / 100, kH * pct / 100);
}

HighalyzerEditor::~HighalyzerEditor() = default;

void HighalyzerEditor::paint (juce::Graphics& g) { g.fillAll (cBg); }

void HighalyzerEditor::resized()
{
    const float s = getWidth() / (float) kW;
    view.setBounds (0, 0, kW, kH);
    view.setTransform (juce::AffineTransform::scale (s));
    proc.scalePercent.store (juce::roundToInt (s * 100.0f));
}

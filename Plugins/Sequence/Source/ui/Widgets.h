#pragma once

// Live-Bedienelemente über dem Skin-Hintergrund. Alles echte, automatisierbare JUCE-Komponenten:
// MetalKnob (gebürsteter Metallknopf mit Zeiger und Bogen), ValueCell/TuneCell (Werte in den Sample-Zeilen),
// SkinToggle (ON, SNAP, SYNC, LOCK, REPEAT-LCD), HotButton (Pfeile, Würfel), ParamCombo, ScopeModeButton,
// SampleRow, ScopeView, Spectrum, Meter.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Look.h"
#include "PluginProcessor.h"

namespace squi
{

using APVTS = juce::AudioProcessorValueTreeState;

// ---------------------------------------------------------------------------------------------
// Drehregler: dunkler Ring, Wertebogen (Gold/Cyan, optional), gebürsteter Metallkörper, goldener/cyanfarbener Zeiger
class MetalKnob : public juce::Slider
{
public:
    MetalKnob (APVTS& s, const juce::String& id, juce::Colour accentColour, bool showArc)
        : accent (accentColour), arc (showArc), body (img ("knob_body_png"))
    {
        setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setMouseDragSensitivity (240);
        setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, id, *this);
        if (auto* p = s.getParameter (id))
            setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        setTitle (id);
    }

    float bodyR = 31.0f;   // Radius des Metallkörpers in der Vorlage

    void paint (juce::Graphics& g) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float s = bodyR / 31.0f;
        const float ringR = 39.0f * s, trackR = 35.0f * s, bodyDrawR = 35.0f * s * (31.0f / 31.5f);
        const auto rp = getRotaryParameters();
        const float norm = (float) valueToProportionOfLength (getValue());
        const float ang = rp.startAngleRadians + norm * (rp.endAngleRadians - rp.startAngleRadians);

        // Ring (deckt den alten Bogen/Zeiger der Vorlage ab)
        juce::ColourGradient ring (juce::Colour (0xff2a2b2c), c.x, c.y - ringR, juce::Colour (0xff0a0b0c), c.x, c.y + ringR, false);
        g.setGradientFill (ring);
        g.fillEllipse (c.x - ringR, c.y - ringR, ringR * 2.0f, ringR * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawEllipse (c.x - ringR + 0.5f, c.y - ringR + 0.5f, ringR * 2.0f - 1.0f, ringR * 2.0f - 1.0f, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (c.x - ringR + 1.5f, c.y - ringR + 1.5f, ringR * 2.0f - 3.0f, ringR * 2.0f - 3.0f, 0.8f);

        if (arc && norm > 0.002f)
        {
            juce::Path p;
            p.addCentredArc (c.x, c.y, trackR, trackR, 0.0f, rp.startAngleRadians, ang, true);
            g.setColour (accent.withAlpha (0.25f));
            g.strokePath (p, juce::PathStrokeType (6.0f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (accent);
            g.strokePath (p, juce::PathStrokeType (3.2f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Metallkörper
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (isEnabled() ? 1.0f : 0.6f);
        g.drawImage (body, juce::Rectangle<float> (c.x - bodyDrawR, c.y - bodyDrawR, bodyDrawR * 2.0f, bodyDrawR * 2.0f));
        g.setOpacity (1.0f);

        // Zeiger: dunkle Kontur, farbiger Stab
        const float r0 = 5.0f * s, r1 = 31.5f * s;
        const juce::Point<float> a (c.x + r0 * std::sin (ang), c.y - r0 * std::cos (ang));
        const juce::Point<float> b (c.x + r1 * std::sin (ang), c.y - r1 * std::cos (ang));
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.drawLine ({ a, b }, 6.2f * s);
        g.setColour (accent);
        g.drawLine ({ a, b }, 3.6f * s);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawLine ({ a, b.translated (-0.6f, -0.6f) }, 1.0f * s);
    }

    bool hitTest (int x, int y) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        return c.getDistanceFrom ({ (float) x, (float) y }) <= 42.0f * bodyR / 31.0f;
    }

private:
    juce::Colour accent;
    bool arc;
    juce::Image body;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// Regler + Wert darunter (die Beschriftung steht im Hintergrund)
class KnobGroup : public juce::Component
{
public:
    KnobGroup (APVTS& s, const juce::String& id, juce::Colour accent, bool arc)
        : knob (s, id, accent, arc)
    {
        addAndMakeVisible (knob);
        knob.onValueChange = [this] { repaint(); };
        setInterceptsMouseClicks (false, true);
    }

    void place (float cx, float cy, float bodyR, float valueY)
    {
        const int half = 46;
        setBounds ((int) cx - half, (int) cy - half, half * 2, (int) (valueY - cy) + half + 14);
        knob.bodyR = bodyR;
        knob.setBounds (0, 0, half * 2, half * 2);
        knob.setTopLeftPosition (juce::roundToInt (cx - (float) half) - getX(), juce::roundToInt (cy - (float) half) - getY());
        vY = valueY - (float) getY();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (col::text);
        g.setFont (fonts::semi (21.0f));
        g.drawText (knob.getTextFromValue (knob.getValue()), juce::Rectangle<float> (0.0f, vY - 12.0f, (float) getWidth(), 24.0f),
                    juce::Justification::centred);
    }

    MetalKnob knob;

private:
    float vY = 0.0f;
};

// ---------------------------------------------------------------------------------------------
// Wert in einem Kasten der Sample-Zeile (Kasten liegt im Hintergrund). Senkrecht ziehen, Doppelklick = Standard.
class ValueCell : public juce::Slider
{
public:
    ValueCell (APVTS& s, const juce::String& id, juce::Colour barColour, bool withBar, float textRightInset)
        : bar (barColour), showBar (withBar), rightInset (textRightInset)
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setMouseDragSensitivity (180);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, id, *this);
        if (auto* p = s.getParameter (id))
            setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        onValueChange = [this] { repaint(); };
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (isMouseOverOrDragging())
        {
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (r.reduced (3.0f), 4.0f);
        }
        g.setColour (col::text);
        g.setFont (fonts::medium (22.0f));
        g.drawText (getTextFromValue (getValue()).replace (" %", "%"), r.withTrimmedRight (rightInset), juce::Justification::centredRight);
        if (showBar)
        {
            // kleiner senkrechter Pegelbalken rechts im Kasten
            auto b = juce::Rectangle<float> (r.getRight() - 11.0f, r.getY() + 6.0f, 6.0f, r.getHeight() - 12.0f);
            g.setColour (juce::Colour (0xff2b2d2f));
            g.fillRect (b);
            const float norm = (float) valueToProportionOfLength (getValue());
            g.setColour (bar);
            g.fillRect (b.withTop (b.getBottom() - b.getHeight() * norm));
        }
    }

private:
    juce::Colour bar;
    bool showBar;
    float rightInset;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// TUNE: wie ValueCell, dazu klickbare Pfeile (±1 Halbton), die rechts im Kasten der Vorlage sitzen
class TuneCell : public ValueCell
{
public:
    TuneCell (APVTS& s, const juce::String& id) : ValueCell (s, id, col::gold, false, 25.0f) {}

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x >= getWidth() - 22)
        {
            const double step = e.y < getHeight() / 2 ? 1.0 : -1.0;
            setValue (juce::jlimit (getMinimum(), getMaximum(), getValue() + step), juce::sendNotificationSync);
            return;
        }
        ValueCell::mouseDown (e);
    }
};

// ---------------------------------------------------------------------------------------------
// Schalter über einer Schalter-Grafik der Vorlage (dort im AN-Zustand). AUS = abgedunkelt.
// Variante glowWhenOn: Grafik ist neutral, AN bekommt einen leuchtenden Rahmen (LOCK).
class SkinToggle : public juce::Button
{
public:
    SkinToggle (APVTS& s, const juce::String& id, juce::Colour accentColour, float cornerRadius, bool glowWhenOn = false)
        : juce::Button (id), accent (accentColour), corner (cornerRadius), glowMode (glowWhenOn)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
    }

    float activity = 0.0f;   // zusätzliches Leuchten (z. B. wenn der Repeat gerade läuft)
    juce::Rectangle<float> inner;   // Fläche, die beim Ausschalten abgedunkelt wird (lokal); leer = ganze Fläche

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = inner.isEmpty() ? getLocalBounds().toFloat().reduced (1.0f) : inner;
        const bool on = getToggleState();
        if (glowMode)
        {
            if (on)
            {
                g.setColour (accent.withAlpha (0.18f));
                g.fillRoundedRectangle (r, corner);
                g.setColour (accent);
                g.drawRoundedRectangle (r, corner, 1.6f);
                g.setColour (accent.withAlpha (0.25f));
                g.drawRoundedRectangle (r.expanded (2.0f), corner + 2.0f, 3.0f);
            }
        }
        else if (! on)
        {
            g.setColour (juce::Colour (0xff0d0f10).withAlpha (0.72f));
            g.fillRoundedRectangle (r, corner);
        }
        if (activity > 0.01f && on)
        {
            g.setColour (accent.withAlpha (0.22f * activity));
            g.fillRoundedRectangle (r, corner);
        }
        if (over || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.06f));
            g.fillRoundedRectangle (r, corner);
        }
    }

private:
    juce::Colour accent;
    float corner;
    bool glowMode;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// Gezeichneter Schalter im Stil des SYNC-Knopfs der Vorlage (für GRAIN an/aus)
class DrawnToggle : public juce::Button
{
public:
    DrawnToggle (APVTS& s, const juce::String& id, juce::Colour accentColour, juce::String onText, juce::String offText)
        : juce::Button (id), accent (accentColour), textOn (std::move (onText)), textOff (std::move (offText))
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const bool on = getToggleState();
        juce::ColourGradient fill (juce::Colour (0xff23272a), 0, r.getY(), juce::Colour (0xff0e1012), 0, r.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (r, 7.0f);
        if (on)
        {
            g.setColour (accent.withAlpha (0.25f));
            g.drawRoundedRectangle (r.expanded (1.5f), 8.0f, 3.5f);
        }
        g.setColour (on ? accent : juce::Colour (0xff5c5f61));
        g.drawRoundedRectangle (r, 7.0f, on ? 2.0f : 1.3f);
        if (over || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.05f));
            g.fillRoundedRectangle (r, 7.0f);
        }
        g.setFont (fonts::bold (19.0f));
        g.setColour (on ? col::text : col::neutral);
        g.drawText (on ? textOn : textOff, r, juce::Justification::centred);
    }

private:
    juce::Colour accent;
    juce::String textOn, textOff;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// unsichtbarer Taster über einer Grafik (Pfeile, Würfel): nur Hover/Druck-Aufhellung
class HotButton : public juce::Button
{
public:
    explicit HotButton (const juce::String& name) : juce::Button (name) {}
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        if (over || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.12f : 0.07f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 5.0f);
        }
    }
};

// Auswahlfeld an einem Parameter (Kasten + Pfeil im Hintergrund, Text live)
class ParamCombo : public juce::ComboBox
{
public:
    ParamCombo (APVTS& s, const juce::String& id, const juce::String& title, int textLeft, int textRight, bool centred = false)
    {
        getProperties().set ("textLeft", textLeft);
        getProperties().set ("textRight", textRight);
        getProperties().set ("centred", centred);
        setTitle (title);
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
        {
            addItemList (p->choices, 1);
            attachment = std::make_unique<APVTS::ComboBoxAttachment> (s, id, *this);
        }
        else if (auto* pi = dynamic_cast<juce::AudioParameterInt*> (s.getParameter (id)))
        {
            intParam = pi;
            offset = pi->getRange().getStart();
            for (int v = pi->getRange().getStart(); v <= pi->getRange().getEnd(); ++v)
                addItem (juce::String (v), v - offset + 1);
            setSelectedId (pi->get() - offset + 1, juce::dontSendNotification);
            onChange = [this]
            {
                const int v = getSelectedId() - 1 + offset;
                if (intParam != nullptr && v != intParam->get())
                {
                    intParam->beginChangeGesture();
                    *intParam = v;
                    intParam->endChangeGesture();
                }
            };
        }
    }

    void sync()
    {
        if (intParam != nullptr && getSelectedId() != intParam->get() - offset + 1)
            setSelectedId (intParam->get() - offset + 1, juce::dontSendNotification);
    }

private:
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
    juce::AudioParameterInt* intParam = nullptr;
    int offset = 0;
};

// Scope-Ansichten: Wellenform / Liste / Expand (komplett gezeichnet, aktiv = Cyan-Rahmen)
class ScopeModeButton : public juce::Button
{
public:
    enum Icon { Wave, List, Expand };
    ScopeModeButton (Icon i) : juce::Button ("scope"), icon (i) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        const bool on = getToggleState();
        juce::ColourGradient fill (juce::Colour (0xff2b2e30), 0, r.getY(), juce::Colour (0xff101213), 0, r.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? col::cyan : juce::Colour (0xff5c5f61));
        g.drawRoundedRectangle (r, 5.0f, on ? 1.8f : 1.2f);
        if (on)
        {
            g.setColour (col::cyan.withAlpha (0.22f));
            g.drawRoundedRectangle (r.expanded (1.5f), 6.0f, 3.0f);
        }
        if (over || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.05f));
            g.fillRoundedRectangle (r, 5.0f);
        }
        const auto c = r.getCentre();
        g.setColour (on ? col::text : col::text.withAlpha (0.85f));
        juce::Path p;
        if (icon == Wave)
        {
            p.startNewSubPath (c.x - 13, c.y);
            p.lineTo (c.x - 6, c.y); p.lineTo (c.x - 3, c.y - 7); p.lineTo (c.x + 1, c.y + 7);
            p.lineTo (c.x + 4, c.y - 3); p.lineTo (c.x + 6, c.y); p.lineTo (c.x + 13, c.y);
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (icon == List)
        {
            for (int k = -1; k <= 1; ++k)
            {
                g.fillEllipse (c.x - 11.5f, c.y + (float) k * 6.0f - 1.5f, 3.0f, 3.0f);
                g.fillRect (c.x - 6.0f, c.y + (float) k * 6.0f - 1.0f, 17.0f, 2.0f);
            }
        }
        else
        {
            const float a = 10.0f, l = 5.0f;
            for (int sx : { -1, 1 })
                for (int sy : { -1, 1 })
                {
                    p.startNewSubPath (c.x + (float) sx * a, c.y + (float) sy * (a - l));
                    p.lineTo (c.x + (float) sx * a, c.y + (float) sy * a);
                    p.lineTo (c.x + (float) sx * (a - l), c.y + (float) sy * a);
                }
            g.strokePath (p, juce::PathStrokeType (1.8f));
        }
    }

private:
    Icon icon;
};

// ---------------------------------------------------------------------------------------------
// Eine Sample-Zeile (Vorlage: x 29..663, Höhe 60, Abstand 66). Rahmen, Nummer, Ordner, Beschriftungen und Kästen
// liegen im Hintergrund; live: Name, BPM-Schild, Wellenform, ON, LVL, TUNE, STRT.
class SampleRow : public juce::Component
{
public:
    static constexpr int kX = 29, kY = 182, kW = 636, kH = 61, kStep = 66;

    SampleRow (SequenceProcessor& p, int index, std::function<void (int)> requestLoad)
        : proc (p), idx (index), colour (col::slot (index)), onLoad (std::move (requestLoad)),
          onBtn (p.apvts, ParamIDs::slotOn (index), col::gold, 6.0f),
          level (p.apvts, ParamIDs::slotLvl (index), col::slot (index), true, 18.0f),
          tune (p.apvts, ParamIDs::slotTune (index)),
          start (p.apvts, ParamIDs::slotStart (index), col::gold, false, 7.0f)
    {
        addAndMakeVisible (onBtn);
        addAndMakeVisible (level);
        addAndMakeVisible (tune);
        addAndMakeVisible (start);
        onBtn.onClick = [this] { repaint(); };
        level.setTooltip ("Lautstärke (ziehen, Doppelklick = 100 %)");
        tune.setTooltip ("Tonhöhe in Halbtönen (ziehen oder Pfeile, Doppelklick = 0)");
        start.setTooltip ("Startbereich im Sample: ab hier streut START die Startpunkte");
    }

    void resized() override
    {
        // Koordinaten relativ zur Zeile (Vorlage minus x 29 / y 182)
        onBtn.setBounds (348 - kX, 197 - kY, 58, 33);
        onBtn.inner = { 1.5f, 1.5f, 55.0f, 30.0f };
        level.setBounds (420 - kX, 205 - kY, 72, 30);
        tune.setBounds (509 - kX, 205 - kY, 71, 30);
        start.setBounds (597 - kX, 205 - kY, 62, 30);
    }

    void setDragHover (bool h) { if (h != dragHover) { dragHover = h; repaint(); } }

    void tick()
    {
        const bool playing = proc.engine.vizSlot.load (std::memory_order_relaxed) == idx;
        const int count = proc.engine.vizChopCount.load (std::memory_order_acquire);
        if (count != lastCount && count > 0)
        {
            lastCount = count;
            const auto& c = proc.engine.vizChops[(size_t) ((count - 1) % bsq::SequenceEngine::kVizChops)];
            if (c.slot.load (std::memory_order_relaxed) == idx)
            {
                flash = 1.0f;
                regionA = c.start.load (std::memory_order_relaxed);
                regionB = c.end.load (std::memory_order_relaxed);
            }
        }
        if (playing)
            playPos = proc.engine.vizPos.load (std::memory_order_relaxed);
        const bool changed = playing != wasPlaying || flash > 0.01f || playing;
        wasPlaying = playing;
        flash *= 0.82f;
        if (changed) repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const bool on = onBtn.getToggleState();
        const auto slot = proc.getSlot (idx);
        const auto c = on ? colour : colour.withSaturation (0.1f).withMultipliedBrightness (0.55f);

        if (dragHover)
        {
            g.setColour (colour.withAlpha (0.15f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 8.0f);
            g.setColour (colour);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 8.0f, 1.6f);
        }
        if (flash > 0.02f || wasPlaying)
        {
            // dezentes Aufleuchten der Nummer-Fläche, wenn der Slot spielt
            g.setColour (colour.withAlpha (0.10f * std::max (flash, wasPlaying ? 0.6f : 0.0f)));
            g.fillRoundedRectangle (juce::Rectangle<float> (3.0f, 3.0f, 64.0f, (float) kH - 6.0f), 6.0f);
        }

        // Name (Großbuchstaben wie in der Vorlage)
        juce::String title;
        juce::Colour tc = col::text;
        if (slot != nullptr) title = slot->name.upToLastOccurrenceOf (".", false, false).toUpperCase();
        else if (proc.getMissingPath (idx).isNotEmpty())
        {
            title = "MISSING: " + juce::File (proc.getMissingPath (idx)).getFileName().toUpperCase();
            tc = col::gold;
        }
        else
        {
            title = dragHover ? "DROP HERE" : "DROP SAMPLE / CLICK TO LOAD";
            tc = dragHover ? colour : col::neutral;
        }
        g.setFont (fonts::semi (16.0f));
        g.setColour (tc);
        {
            juce::Graphics::ScopedSaveState ss (g);
            const int nameW = slot != nullptr ? 140 : 205;
            g.reduceClipRegion (128 - kX, 0, nameW, 30);
            g.drawFittedText (title, 128 - kX, 190 - kY, nameW, 18, juce::Justification::centredLeft, 1, 0.9f);
        }

        // BPM-Schild
        if (slot != nullptr)
        {
            const double bpm = proc.getEffectiveBpm (idx);
            auto tag = tagArea().toFloat();
            g.setColour (bpm > 0.0 ? c : juce::Colour (0xff6c6f70));
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawRoundedRectangle (tag, 3.0f, 1.0f);
            g.setFont (fonts::bold (13.5f));
            g.setColour (juce::Colour (0xff15130f));
            const juce::String txt = bpm > 0.0 ? juce::String (bpm, std::abs (bpm - std::round (bpm)) < 0.05 ? 0 : 1) + " BPM"
                                               : juce::String ("1-SHOT");
            g.drawFittedText (txt, tag.toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }

        // Wellenform
        auto w = waveArea().toFloat();
        if (slot == nullptr)
        {
            g.setColour (c.withAlpha (0.35f));
            g.fillRect (w.getX(), w.getCentreY(), w.getWidth(), 1.0f);
            return;
        }
        const auto& mn = slot->peakMin;
        const auto& mx = slot->peakMax;
        const int np = (int) mn.size();
        const float mid = w.getCentreY(), hh = w.getHeight() * 0.5f;
        const bool hot = wasPlaying || flash > 0.05f;
        if (hot)
        {
            const float xa = w.getX() + w.getWidth() * regionA;
            const float xb = w.getX() + w.getWidth() * std::max (regionB, regionA + 0.006f);
            g.setColour (colour.withAlpha (0.12f + 0.20f * flash));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xa, w.getY() - 2.0f, xb, w.getBottom() + 2.0f));
        }
        for (int x = 0; x < (int) w.getWidth(); ++x)
        {
            const int k = juce::jlimit (0, np - 1, (int) ((float) x / w.getWidth() * (float) np));
            const float hi = juce::jlimit (0.0f, 1.0f, mx[(size_t) k]), lo = juce::jlimit (-1.0f, 0.0f, mn[(size_t) k]);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRect (w.getX() + (float) x, mid - hi * hh - 1.0f, 1.0f, std::max (1.0f, (hi - lo) * hh) + 2.0f);
        }
        g.setColour (c);
        for (int x = 0; x < (int) w.getWidth(); ++x)
        {
            const int k = juce::jlimit (0, np - 1, (int) ((float) x / w.getWidth() * (float) np));
            const float hi = juce::jlimit (0.0f, 1.0f, mx[(size_t) k]), lo = juce::jlimit (-1.0f, 0.0f, mn[(size_t) k]);
            g.fillRect (w.getX() + (float) x, mid - hi * hh, 1.0f, std::max (1.0f, (hi - lo) * hh));
        }
        const float st = proc.apvts.getRawParameterValue (ParamIDs::slotStart (idx))->load();
        if (st > 0.001f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRect (w.withWidth (w.getWidth() * st).expanded (0.0f, 2.0f));
            g.setColour (col::text);
            g.fillRect (w.getX() + w.getWidth() * st - 0.5f, w.getY() - 2.0f, 1.0f, w.getHeight() + 4.0f);
        }
        if (wasPlaying)
        {
            const float x = w.getX() + w.getWidth() * juce::jlimit (0.0f, 1.0f, playPos);
            g.setColour (juce::Colours::white);
            g.fillRect (x - 0.75f, w.getY() - 3.0f, 1.5f, w.getHeight() + 6.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const bool loaded = proc.getSlot (idx) != nullptr;
        if (e.mods.isPopupMenu() || (loaded && tagArea().contains (e.getPosition())))
        {
            juce::PopupMenu m;
            const bool tagOnly = ! e.mods.isPopupMenu();
            if (! tagOnly)
            {
                m.addItem (1, "Load Sample...");
                m.addItem (2, "Clear", loaded || proc.getMissingPath (idx).isNotEmpty());
            }
            if (loaded)
            {
                if (! tagOnly) m.addSeparator();
                addTempoItems (m);
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int res)
            {
                if (res == 1 && onLoad) onLoad (idx);
                if (res == 2) { proc.clearSample (idx); repaint(); }
                if (res >= 10) handleTempo (res);
            });
            return;
        }
        if (e.x >= 95 - kX && e.x < 340 - kX && onLoad)
            onLoad (idx);
    }

private:
    void addTempoItems (juce::PopupMenu& m)
    {
        const auto slot = proc.getSlot (idx);
        const double mode = proc.getBpmMode (idx), eff = proc.getEffectiveBpm (idx);
        const double det = slot != nullptr ? slot->detectedBpm : 0.0;
        m.addSectionHeader ("WARP TEMPO");
        m.addItem (10, "Auto (" + (det > 0.0 ? juce::String (det, 1) + " BPM" : juce::String ("1-shot")) + ")", true, std::abs (mode) < 1.0e-9);
        m.addItem (11, "One-shot (no warp)", true, mode < 0.0);
        m.addItem (12, "Half tempo" + (eff > 0.0 ? " (" + juce::String (eff * 0.5, 1) + ")" : juce::String()), eff > 0.0);
        m.addItem (13, "Double tempo" + (eff > 0.0 ? " (" + juce::String (eff * 2.0, 1) + ")" : juce::String()), eff > 0.0);
        juce::PopupMenu set;
        static const int values[] { 70, 80, 85, 87, 90, 95, 100, 105, 110, 115, 120, 122, 124, 125, 126, 128, 130, 132,
                                    135, 138, 140, 142, 145, 148, 150, 155, 160, 165, 170, 172, 174, 175, 180 };
        for (int v : values)
            set.addItem (100 + v, juce::String (v) + " BPM", true, mode > 0.0 && std::abs (mode - v) < 0.01);
        m.addSubMenu ("Set tempo", set);
    }

    void handleTempo (int res)
    {
        const double eff = proc.getEffectiveBpm (idx);
        if (res == 10) proc.setBpmMode (idx, 0.0);
        else if (res == 11) proc.setBpmMode (idx, -1.0);
        else if (res == 12 && eff > 0.0) proc.setBpmMode (idx, eff * 0.5);
        else if (res == 13 && eff > 0.0) proc.setBpmMode (idx, eff * 2.0);
        else if (res >= 100) proc.setBpmMode (idx, (double) (res - 100));
        repaint();
    }

    juce::Rectangle<int> waveArea() const { return { 101 - kX, 217 - kY, 230, 16 }; }
    juce::Rectangle<int> tagArea() const { return { 276 - kX, 191 - kY, 56, 18 }; }

    SequenceProcessor& proc;
    int idx;
    juce::Colour colour;
    std::function<void (int)> onLoad;
    SkinToggle onBtn;
    ValueCell level;
    TuneCell tune;
    ValueCell start;

    bool dragHover = false, wasPlaying = false;
    int lastCount = 0;
    float flash = 0.0f, playPos = 0.0f, regionA = 0.0f, regionB = 0.0f;
};

// ---------------------------------------------------------------------------------------------
// SCOPE: Info-Leiste oben (Hinweis bzw. aktueller Schnipsel), darunter Petrol-Display mit Raster,
// laufender Wellenform (Cyan) und Grain-Fenstern. LIST = letzte Schnipsel, EXPAND = 4 s statt 2 s.
class ScopeView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ScopeView (SequenceProcessor& p) : proc (p) { setInterceptsMouseClicks (true, false); }

    bool listMode = false, expanded = false;
    juce::Rectangle<float> barR, waveR;   // lokal

    // Klick auf "GRAIN ON/OFF" links oben schaltet Grain
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (grainLabel.contains (e.position))
            if (auto* p = proc.apvts.getParameter (ParamIDs::grOn))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
                p->endChangeGesture();
            }
    }

    void paint (juce::Graphics& g) override
    {
        paintBar (g);
        if (listMode) paintList (g);
        else paintWave (g);
    }

private:
    void paintBar (juce::Graphics& g)
    {
        const auto& e = proc.engine;
        juce::String text = "HOLD A MIDI NOTE  -  C3 = ORIGINAL PITCH";
        juce::Colour dot;
        if (e.vizRunning.load (std::memory_order_relaxed))
        {
            const int count = e.vizChopCount.load (std::memory_order_acquire);
            if (count > 0)
            {
                const auto& c = e.vizChops[(size_t) ((count - 1) % bsq::SequenceEngine::kVizChops)];
                const int s = c.slot.load (std::memory_order_relaxed);
                const float len = c.len.load (std::memory_order_relaxed);
                const juce::String lenTxt = juce::String (len, std::abs (len - std::round (len)) < 0.01f ? 0 : 2) + " BEAT";
                if (s >= 0)
                {
                    text = "SLOT " + juce::String (s + 1) + "   -   " + lenTxt + "   -   START " + juce::String (juce::roundToInt (c.start.load() * 100.0f))
                           + " %   -   " + (c.rev.load() ? "REVERSE" : "FORWARD");
                    dot = col::slot (s);
                }
                else
                    text = "REST   -   " + lenTxt;
            }
            if (e.vizRepeat.load (std::memory_order_relaxed))
                text += "   -   REPEAT";
        }
        g.setFont (fonts::semi (19.0f));
        g.setColour (col::text);
        g.drawText (text, barR, juce::Justification::centred);
        if (! dot.isTransparent())
        {
            const float tw = juce::GlyphArrangement::getStringWidth (fonts::semi (19.0f), text);
            const float x = barR.getCentreX() - tw * 0.5f - 18.0f;
            g.setColour (dot);
            g.fillEllipse (x, barR.getCentreY() - 5.0f, 10.0f, 10.0f);
        }
    }

    void grid (juce::Graphics& g, juce::Rectangle<float> r)
    {
        for (int k = 1; k < 10; ++k)
        {
            g.setColour (col::cyan.withAlpha (k == 5 ? 0.10f : 0.06f));
            g.fillRect (r.getX() + r.getWidth() * (float) k / 10.0f, r.getY(), 1.0f, r.getHeight());
        }
        for (int k = 1; k < 8; ++k)
        {
            g.setColour (col::cyan.withAlpha (0.06f));
            g.fillRect (r.getX(), r.getY() + r.getHeight() * (float) k / 8.0f, r.getWidth(), 1.0f);
        }
    }

    void paintWave (juce::Graphics& g)
    {
        const auto& e = proc.engine;
        auto r = waveR;
        grid (g, r);
        const float mid = r.getCentreY(), hh = r.getHeight() * 0.42f;
        g.setColour (col::cyan.withAlpha (0.45f));
        g.fillRect (r.getX(), mid - 0.5f, r.getWidth(), 1.0f);

        const int N = bsq::SequenceEngine::kScopeCols;
        const int shown = expanded ? N : N / 2;
        const double secs = bsq::SequenceEngine::kScopeSeconds * (expanded ? 1.0 : 0.5);
        const int w = e.vizScopeWrite.load (std::memory_order_acquire);
        const float colW = r.getWidth() / (float) shown;
        for (int pass = 0; pass < 2; ++pass)
            for (int k = 0; k < shown; ++k)
            {
                const int i = w - shown + k;
                if (i < 0) continue;
                const auto& c = e.scope[(size_t) (i % N)];
                const float lo = juce::jlimit (-1.0f, 1.0f, c.lo.load (std::memory_order_relaxed));
                const float hi = juce::jlimit (-1.0f, 1.0f, c.hi.load (std::memory_order_relaxed));
                const float x = r.getX() + (float) k * colW;
                const float y0 = mid - hi * hh, y1 = mid - lo * hh;
                if (pass == 0)
                {
                    g.setColour (col::cyan.withAlpha (0.18f));   // weiches Leuchten
                    g.fillRect (x - 1.0f, y0 - 2.0f, colW + 2.0f, std::max (1.0f, y1 - y0) + 4.0f);
                }
                else
                {
                    g.setColour (col::cyan.interpolatedWith (juce::Colours::white, 0.35f * (hi - lo)));
                    g.fillRect (x, y0, std::max (1.0f, colW + 0.2f), std::max (1.0f, y1 - y0));
                }
            }

        // Grains
        int active = 0;
        for (int gi = 0; gi < bsq::GrainEngine::kMaxGrains; ++gi)
        {
            const float ago = e.grain.vizAgo[(size_t) gi].load (std::memory_order_relaxed);
            if (ago < 0.0f || ago > (float) secs) continue;
            ++active;
            const float len = e.grain.vizLen[(size_t) gi].load (std::memory_order_relaxed);
            const float ph = e.grain.vizPhase[(size_t) gi].load (std::memory_order_relaxed);
            const float win = 0.5f - 0.5f * std::cos (6.2831853f * ph);
            const float xr = r.getRight() - r.getWidth() * (ago / (float) secs);
            const float xl = std::max (r.getX(), xr - r.getWidth() * (len / (float) secs) * 0.5f);
            g.setColour (col::gold.withAlpha (0.06f + 0.16f * win));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xl, r.getY() + 6.0f, std::max (xl + 2.0f, xr), r.getBottom() - 6.0f));
            g.setColour (col::gold.withAlpha (0.35f + 0.5f * win));
            g.fillRect (xr - 1.0f, r.getY() + 6.0f, 1.2f, r.getHeight() - 12.0f);
        }

        // Jetzt-Kante rechts (wie in der Vorlage)
        g.setColour (col::cyan.withAlpha (0.25f));
        g.fillRect (r.getRight() - 6.0f, r.getY() + 30.0f, 5.0f, r.getHeight() - 60.0f);
        g.setColour (col::cyan);
        g.fillRect (r.getRight() - 3.5f, r.getY() + 30.0f, 2.0f, r.getHeight() - 60.0f);

        // Beschriftungen
        const bool grainOn = proc.apvts.getRawParameterValue (ParamIDs::grOn)->load() > 0.5f;
        g.setFont (fonts::semi (17.0f));
        g.setColour (col::gold);
        const juce::String gl = grainOn ? "GRAIN ON  " + juce::String (active) : juce::String ("GRAIN OFF");
        grainLabel = { r.getX() + 6.0f, r.getY() + 4.0f, juce::GlyphArrangement::getStringWidth (fonts::semi (17.0f), gl) + 8.0f, 20.0f };
        g.drawText (gl, grainLabel.reduced (2.0f, 0.0f), juce::Justification::centredLeft);
        g.setColour (col::text);
        g.setFont (fonts::semi (17.0f));
        g.drawText (expanded ? "-4 s" : "-2 s", (int) r.getX() + 9, (int) r.getBottom() - 24, 60, 18, juce::Justification::centredLeft);
        g.drawText ("0 s", (int) r.getRight() - 64, (int) r.getBottom() - 24, 40, 18, juce::Justification::centredRight);
    }

    void paintList (juce::Graphics& g)
    {
        const auto& e = proc.engine;
        auto in = waveR.reduced (18.0f, 14.0f);
        grid (g, waveR);
        g.setFont (fonts::bold (17.0f));
        g.setColour (col::gold);
        const float cw[5] { 0.10f, 0.18f, 0.24f, 0.24f, 0.24f };
        const char* hd[5] { "#", "SLOT", "START", "END", "DIR" };
        float x = in.getX();
        for (int k = 0; k < 5; ++k)
        {
            g.drawText (hd[k], (int) x, (int) in.getY(), (int) (in.getWidth() * cw[k]), 20, juce::Justification::centredLeft);
            x += in.getWidth() * cw[k];
        }
        const int count = e.vizChopCount.load (std::memory_order_acquire);
        const int rows = std::min (9, count);
        g.setFont (fonts::medium (19.0f));
        for (int j = 0; j < rows; ++j)
        {
            const int i = count - 1 - j;
            const auto& c = e.vizChops[(size_t) (i % bsq::SequenceEngine::kVizChops)];
            const int s = c.slot.load (std::memory_order_relaxed);
            const float y = in.getY() + 26.0f + (float) j * 22.0f;
            g.setColour (s >= 0 ? col::slot (s).withAlpha (j == 0 ? 1.0f : 0.75f) : col::neutral);
            juce::String cells[5] {
                juce::String (i + 1),
                s >= 0 ? juce::String (s + 1) : juce::String ("REST"),
                s >= 0 ? juce::String (juce::roundToInt (c.start.load() * 100.0f)) + " %" : "-",
                s >= 0 ? juce::String (juce::roundToInt (c.end.load() * 100.0f)) + " %" : "-",
                s >= 0 ? (c.rev.load() ? juce::String ("REV") : juce::String ("FWD")) : "-" };
            x = in.getX();
            for (int k = 0; k < 5; ++k)
            {
                g.drawText (cells[k], (int) x, (int) y, (int) (in.getWidth() * cw[k]), 20, juce::Justification::centredLeft);
                x += in.getWidth() * cw[k];
            }
        }
    }

    SequenceProcessor& proc;
    juce::Rectangle<float> grainLabel;
};

// ---------------------------------------------------------------------------------------------
// MASTER: Spektrum des Ausgangs (FFT 2048, logarithmische Frequenzachse 20 Hz..20 kHz, 0..-48 dB)
class Spectrum : public juce::Component
{
public:
    explicit Spectrum (SequenceProcessor& p) : proc (p), fft (12), window (kN, juce::dsp::WindowingFunction<float>::hann)
    {
        setInterceptsMouseClicks (false, false);
        smooth.assign (kCols, -100.0f);
    }

    // Plotfläche in Referenzkoordinaten: x 1083..1409, y 681..806; Achsen wie in der Vorlage
    static float xOfFreq (float f) { return 1084.0f + (std::log10 (std::max (f, 1.0f)) - 1.30103f) * 99.33f; }
    static float yOfDb (float db)
    {
        static const float pts[7][2] { { 0, 685 }, { -6, 700 }, { -12, 722 }, { -18, 736 }, { -24, 750 }, { -36, 776 }, { -48, 803 } };
        if (db >= 0.0f) return pts[0][1];
        for (int k = 1; k < 7; ++k)
            if (db >= pts[k][0])
            {
                const float t = (db - pts[k - 1][0]) / (pts[k][0] - pts[k - 1][0]);
                return pts[k - 1][1] + t * (pts[k][1] - pts[k - 1][1]);
            }
        return pts[6][1] + 4.0f;
    }

    void tick()
    {
        const auto& e = proc.engine;
        const int w = e.vizFftWrite.load (std::memory_order_acquire);
        for (int i = 0; i < kN; ++i)
            data[(size_t) i] = e.vizFft[(size_t) ((w - kN + i + bsq::SequenceEngine::kFftRing) & (bsq::SequenceEngine::kFftRing - 1))].load (std::memory_order_relaxed);
        std::fill (data.begin() + kN, data.end(), 0.0f);
        window.multiplyWithWindowingTable (data.data(), (size_t) kN);
        fft.performFrequencyOnlyForwardTransform (data.data());

        const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
        const float norm = 4.0f / (float) kN;   // Hann-Fenster: Sinus mit Pegel 1 ~ 0 dB
        for (int c = 0; c < kCols; ++c)
        {
            const float x0 = (float) c, x1 = (float) c + 1.0f;
            const float f0 = std::pow (10.0f, (x0 + kX0 - 1084.0f) / 99.33f + 1.30103f);
            const float f1 = std::pow (10.0f, (x1 + kX0 - 1084.0f) / 99.33f + 1.30103f);
            const double fb0 = f0 / sr * kN, fb1 = f1 / sr * kN;
            float m = 0.0f;
            if (fb1 - fb0 < 1.0)
            {
                // tiefe Frequenzen: zwischen den FFT-Bins interpolieren (keine Treppen)
                const double fc = juce::jlimit (1.0, (double) (kN / 2 - 2), 0.5 * (fb0 + fb1));
                const int bi = (int) fc;
                const float t = (float) (fc - bi);
                m = data[(size_t) bi] * (1.0f - t) + data[(size_t) bi + 1] * t;
            }
            else
            {
                const int b0 = juce::jlimit (1, kN / 2 - 1, (int) fb0), b1 = juce::jlimit (b0, kN / 2 - 1, (int) fb1);
                for (int b = b0; b <= b1; ++b) m = std::max (m, data[(size_t) b]);
            }
            const float db = juce::Decibels::gainToDecibels (m * norm, -100.0f) + 3.0f * std::log2 (std::max (f0, 20.0f) / 1000.0f);   // +3 dB/Okt Neigung wie Analyzer üblich
            auto& s = smooth[(size_t) c];
            s = db > s ? db : s + (db - s) * 0.18f;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto o = getPosition().toFloat();
        // Raster (dB-Linien und Frequenzen der Achsenbeschriftung)
        for (float db : { -6.0f, -12.0f, -18.0f, -24.0f, -36.0f })
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRect (0.0f, yOfDb (db) - o.y, (float) getWidth(), 1.0f);
        }
        for (float f : { 50.0f, 100.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRect (xOfFreq (f) - o.x, 0.0f, 1.0f, (float) getHeight());
        }

        juce::Path fill, line;
        const float bottom = (float) getHeight();
        fill.startNewSubPath (0.0f, bottom);
        bool any = false;
        for (int c = 0; c < kCols; ++c)
        {
            const float y = juce::jlimit (0.0f, bottom, yOfDb (smooth[(size_t) c]) - o.y);
            fill.lineTo ((float) c, y);
            if (c == 0) line.startNewSubPath ((float) c, y); else line.lineTo ((float) c, y);
            any = any || smooth[(size_t) c] > -50.0f;
        }
        fill.lineTo ((float) kCols, bottom);
        fill.closeSubPath();
        if (! any) return;

        juce::ColourGradient grad (col::gold.withAlpha (0.85f), 0, 0, col::goldDark.withAlpha (0.25f), 0, bottom, false);
        g.setGradientFill (grad);
        g.fillPath (fill);
        {
            // feine senkrechte Linien wie in der Vorlage
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (fill);
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            for (int x = 0; x < kCols; x += 3)
                g.fillRect ((float) x, 0.0f, 1.0f, bottom);
        }
        g.setColour (col::gold.withAlpha (0.3f));
        g.strokePath (line, juce::PathStrokeType (3.0f));
        g.setColour (juce::Colour (0xffffd98a));
        g.strokePath (line, juce::PathStrokeType (1.3f));
    }

    static constexpr int kX0 = 1083, kY0 = 681, kCols = 326, kRows = 125;

private:
    static constexpr int kN = 4096;
    SequenceProcessor& proc;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::array<float, kN * 2> data {};
    std::vector<float> smooth;
};

// L/R-Pegel in Gold-Segmenten (wie in der Vorlage), mit Peak-Hold und Clip
class Meter : public juce::Component
{
public:
    explicit Meter (SequenceProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }

    void tick()
    {
        update (ch[0], proc.engine.vizPeakL.load (std::memory_order_relaxed));
        update (ch[1], proc.engine.vizPeakR.load (std::memory_order_relaxed));
        repaint();
    }

    // Balken lokal: L y 0..18, R y 32..50 (Vorlage: x 1205..1412, y 868/900)
    void paint (juce::Graphics& g) override
    {
        for (int c = 0; c < 2; ++c)
        {
            auto bar = juce::Rectangle<float> (0.0f, c == 0 ? 0.0f : 32.0f, (float) getWidth(), 18.0f);
            g.setColour (juce::Colour (0xff0b0c0d));
            g.fillRoundedRectangle (bar, 2.0f);
            const int segs = 22;
            const float gap = 2.2f, sw = (bar.getWidth() - 6.0f - gap * (segs - 1)) / (float) segs;
            const float db = juce::Decibels::gainToDecibels (ch[c].level, -48.0f);
            const float t = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
            const float th = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (ch[c].hold, -48.0f) + 48.0f) / 48.0f);
            const int lit = (int) std::round (t * segs), holdSeg = (int) std::round (th * segs) - 1;
            for (int k = 0; k < segs; ++k)
            {
                auto s = juce::Rectangle<float> (bar.getX() + 3.0f + (float) k * (sw + gap), bar.getY() + 3.0f, sw, bar.getHeight() - 6.0f);
                const bool clipSeg = k >= segs - 2;
                if (k < lit || k == holdSeg)
                {
                    const auto onCol = clipSeg ? (ch[c].clip > 0 ? juce::Colour (0xffff5a3c) : juce::Colour (0xffffd27a)) : col::gold;
                    g.setColour (onCol);
                    g.fillRect (s);
                    g.setColour (juce::Colours::white.withAlpha (0.25f));
                    g.fillRect (s.withHeight (1.5f));
                }
                else
                {
                    g.setColour (juce::Colour (0xff2a2b2c));
                    g.fillRect (s);
                }
            }
        }
    }

private:
    struct Ch { float level = 0.0f, hold = 0.0f; int holdT = 0, clip = 0; };
    void update (Ch& c, float in)
    {
        c.level = std::max (in, c.level * 0.86f);
        if (in >= c.hold) { c.hold = in; c.holdT = 30; }
        else if (--c.holdT <= 0) c.hold *= 0.92f;
        if (in >= 0.98f) c.clip = 45; else if (c.clip > 0) --c.clip;
    }
    SequenceProcessor& proc;
    Ch ch[2];
};

// ---------------------------------------------------------------------------------------------
// Fußleiste: Brain Bugz Center. Versions-Pille (Version + Status-Punkt) und LIZENZ-Plakette,
// beide liegen genau über den Zierlinien der Metallplatte.
class FooterTag : public juce::Component,
                  public juce::SettableTooltipClient
{
public:
    enum Style { Pill, Plaque };
    explicit FooterTag (Style st) : style (st) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    std::function<void()> onClick;

    void setText (const juce::String& t)                     { if (t != text) { text = t; repaint(); } }
    void setStatus (const juce::String& st, juce::Colour c)  { if (st != status || c != dot) { status = st; dot = c; repaint(); } }
    const juce::String& getStatus() const noexcept           { return status; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float rad = r.getHeight() * 0.5f;
        const bool hot = isMouseOver (true), down = isMouseButtonDown();

        if (style == Plaque)
        {
            // goldene Plakette wie das OUTPUT-Schild
            juce::ColourGradient gr (juce::Colour (0xfff7dc9c), r.getX(), r.getY(), juce::Colour (0xffc09048), r.getX(), r.getBottom(), false);
            gr.addColour (0.5, juce::Colour (0xffe6bd6c));
            g.setGradientFill (gr);
            g.fillRoundedRectangle (r, 5.0f);
            if (hot) { g.setColour (juce::Colours::white.withAlpha (down ? 0.05f : 0.16f)); g.fillRoundedRectangle (r, 5.0f); }
            g.setColour (juce::Colour (0xff5c4520));
            g.drawRoundedRectangle (r, 5.0f, 1.2f);
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawHorizontalLine (1, r.getX() + 5.0f, r.getRight() - 5.0f);
            g.setColour (juce::Colour (0xff2a1f10));
            g.setFont (fonts::bold (18.0f).withExtraKerningFactor (0.08f));
            g.drawText (text, getLocalBounds().translated (0, down ? 1 : 0), juce::Justification::centred, false);
            return;
        }

        // dunkle, eingelassene Pille
        g.setColour (juce::Colour (0xff121416));
        g.fillRoundedRectangle (r, rad);
        juce::ColourGradient inner (juce::Colours::black.withAlpha (0.55f), r.getX(), r.getY(), juce::Colours::transparentBlack, r.getX(), r.getY() + 7.0f, false);
        g.setGradientFill (inner);
        g.fillRoundedRectangle (r, rad);
        g.setColour (hot ? col::gold.withAlpha (0.9f) : col::goldDark.withAlpha (0.55f));
        g.drawRoundedRectangle (r, rad, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.28f));
        g.drawHorizontalLine ((int) r.getBottom(), r.getX() + rad, r.getRight() - rad);

        // Status-Punkt mit leichtem Schein
        const float cx = r.getX() + rad + 2.0f, cy = r.getCentreY();
        if (! dot.isTransparent())
        {
            g.setColour (dot.withAlpha (0.25f));
            g.fillEllipse (cx - 7.0f, cy - 7.0f, 14.0f, 14.0f);
            g.setColour (dot);
            g.fillEllipse (cx - 4.0f, cy - 4.0f, 8.0f, 8.0f);
        }

        auto tr = getLocalBounds().withTrimmedLeft ((int) (rad + 12.0f)).withTrimmedRight ((int) (rad * 0.6f));
        g.setFont (fonts::semi (17.0f));
        const int verW = (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text));
        g.setColour (col::text.withAlpha (0.85f));
        g.drawText (text, tr, juce::Justification::centredLeft, false);
        if (status.isNotEmpty())
        {
            g.setFont (fonts::bold (16.0f).withExtraKerningFactor (0.05f));
            g.setColour (dot.isTransparent() ? col::neutral : dot);
            g.drawText (status, tr.withTrimmedLeft (verW + 8), juce::Justification::centredLeft, true);
        }
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDown (const juce::MouseEvent&) override  { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        repaint();
        if (getLocalBounds().contains (e.getPosition()) && onClick)
            onClick();
    }

private:
    Style style;
    juce::String text, status;
    juce::Colour dot { juce::Colours::transparentBlack };
};

} // namespace squi

#pragma once

// Brainbugz Sequence – Skin nach Benetts freigegebener Vorlage (1448 x 1086):
// gebürstetes Silber, Graphit, dezentes Gold (Sequence/Repeat/Master) und Cyan (Grain/Scope).
// Der Hintergrund ist das Referenzbild, aus dem alle Live-Stellen herausgerechnet wurden (tools/skin/build_skin.py).
// Alle Koordinaten der Oberfläche beziehen sich auf die Referenzgröße 1448 x 1086.

#include <juce_gui_basics/juce_gui_basics.h>
#include "SeqAssets.h"

namespace squi
{
inline constexpr int kRefW = 1448, kRefH = 1086;

namespace col
{
    inline const juce::Colour bg       { 0xff171a1b };
    inline const juce::Colour graphite { 0xff25282b };
    inline const juce::Colour silver   { 0xffe8e4dc };
    inline const juce::Colour brushed  { 0xffbfc0bd };
    inline const juce::Colour text     { 0xfff2efe7 };
    inline const juce::Colour gold     { 0xfff1bd59 };
    inline const juce::Colour goldDark { 0xffb88b44 };
    inline const juce::Colour cyan     { 0xff9de5ec };
    inline const juce::Colour petrol   { 0xff06161a };
    inline const juce::Colour neutral  { 0xff8d9291 };
    inline const juce::Colour boxFill  { 0xff111315 };

    // dezente Farben der sechs Sample-Zeilen (Gold, Cyan, Creme, Violettgrau, Orange, Salbei)
    inline juce::Colour slot (int i)
    {
        static const juce::Colour c[6] { juce::Colour (0xfff5c46e), juce::Colour (0xff96ecf4), juce::Colour (0xfff2e3d7),
                                         juce::Colour (0xffccbdd9), juce::Colour (0xffffc875), juce::Colour (0xffcaddb8) };
        return c[juce::jlimit (0, 5, i)];
    }
}

inline juce::Image img (const char* resourceName)
{
    int size = 0;
    if (auto* data = SeqAssets::getNamedResource (resourceName, size))
        return juce::ImageCache::getFromMemory (data, size);
    return {};
}

namespace fonts
{
    inline juce::Typeface::Ptr load (const char* name)
    {
        int size = 0;
        if (auto* data = SeqAssets::getNamedResource (name, size))
            return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
        return nullptr;
    }
    inline juce::Font make (juce::Typeface::Ptr tf, float h)
    {
        if (tf != nullptr) return juce::Font (juce::FontOptions (tf).withHeight (h));
        return juce::Font (juce::FontOptions (h));
    }
    // Barlow Condensed (OFL), wie in der Vorlage empfohlen
    inline juce::Font bold (float h)   { static auto tf = load ("BarlowCondensedBold_ttf"); return make (tf, h); }
    inline juce::Font semi (float h)   { static auto tf = load ("BarlowCondensedSemiBold_ttf"); return make (tf, h); }
    inline juce::Font medium (float h) { static auto tf = load ("BarlowCondensedMedium_ttf"); return make (tf, h); }
}

inline void setAccent (juce::Component& c, juce::Colour colour)
{
    c.getProperties().set ("acc", (juce::int64) colour.getARGB());
}

inline juce::Colour accentOf (const juce::Component& c, juce::Colour fallback = col::gold)
{
    const auto v = c.getProperties()["acc"];
    return v.isVoid() ? fallback : juce::Colour ((juce::uint32) (juce::int64) v);
}

// LookAndFeel: die Kästen der Auswahlfelder sind schon im Hintergrund, hier kommt nur der Text dazu
class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b1e20));
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::headerTextColourId, col::neutral);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a3122));
        setColour (juce::PopupMenu::highlightedTextColourId, col::gold);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff1b1e20));
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0xff4a4d50));
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) override
    {
        // Kasten und Pfeil liegen im Hintergrund; beim Überfahren leicht aufhellen
        if (box.isMouseOver (true) || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.07f : 0.04f));
            g.fillRoundedRectangle (juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (3.0f), 5.0f);
        }
    }

    juce::Font getComboBoxFont (juce::ComboBox& box) override { return fonts::semi (std::min (22.0f, (float) box.getHeight() * 0.68f)); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        const int left = (int) box.getProperties().getWithDefault ("textLeft", 14);
        const int right = (int) box.getProperties().getWithDefault ("textRight", 30);
        label.setBounds (left, 0, box.getWidth() - left - right, box.getHeight());
        label.setFont (getComboBoxFont (box));
        label.setColour (juce::Label::textColourId, col::text);
        label.setJustificationType ((bool) box.getProperties().getWithDefault ("centred", false) ? juce::Justification::centred
                                                                                                   : juce::Justification::centredLeft);
    }

    juce::Font getPopupMenuFont() override { return fonts::semi (20.0f); }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (juce::Colour (0xff1b1e20));
        g.setColour (juce::Colour (0xff4a4d50));
        g.drawRect (0, 0, w, h, 1);
    }
};

} // namespace squi

// UI-Test (Linux/Standalone): rendert 8 Takte, prüft Speichern/Laden, Presets, alle Bedienelemente (Wirkung + freie Klickziele)
// und speichert Screenshots (1448x1086 und 75 %). Braucht ein CMake-Ziel mit PluginProcessor.cpp + PluginEditor.cpp.
// Testprogramm: lädt 6 erzeugte Samples, spielt 8 Takte mit gehaltener Note (Repeat an),
// speichert das Ergebnis als WAV, prüft Speichern/Laden und macht ein Bild der Oberfläche.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 140.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (true);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

static juce::File makeSample (int kind, const juce::File& dir)
{
    const double sr = 44100.0;
    const int n = (int) (sr * (0.4 + 0.25 * kind));
    juce::AudioBuffer<float> b (2, n);
    juce::Random rnd (kind + 1);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        float v = 0.0f;
        switch (kind)
        {
            case 0: v = (float) (std::sin (2 * M_PI * (50 + 200 * std::exp (-t * 30)) * t) * std::exp (-t * 6)); break;   // Kick
            case 1: v = (float) ((rnd.nextFloat() * 2 - 1) * std::exp (-t * 14) * 0.7 + 0.3 * std::sin (2 * M_PI * 190 * t) * std::exp (-t * 20)); break;
            case 2: v = (float) ((rnd.nextFloat() * 2 - 1) * std::exp (-t * 40) * 0.5); break;   // Hat
            case 3: v = (float) (0.5 * std::sin (2 * M_PI * 880 * t * (1 + 0.5 * std::sin (t * 40))) * std::exp (-t * 3)); break;  // Bleep
            case 4: v = (float) (0.25 * (std::sin (2 * M_PI * 220 * t) + std::sin (2 * M_PI * 277 * t) + std::sin (2 * M_PI * 330 * t)) * std::exp (-t * 1.5)); break;
            default: v = (float) (0.5 * std::tanh (4 * std::sin (2 * M_PI * 110 * t)) * (0.6 + 0.4 * std::sin (t * 9)) * std::exp (-t)); break;
        }
        b.setSample (0, i, v);
        b.setSample (1, i, v * 0.9f);
    }
    const char* names[6] { "BB Kick 01", "BB Snare Noise", "BB Hat Tick", "BB Bleep Zap", "BB Chord Stab", "BB Reese Loop 128bpm" };
    auto f = dir.getChildFile (juce::String (names[kind]) + ".wav");
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
    if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, n); }
    return f;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? argv[1] : "/tmp/seqtest");
    outDir.createDirectory();

    SequenceProcessor proc;
    FakeHead head;
    proc.setPlayHead (&head);
    const double sr = 48000.0;
    const int bs = 512;
    proc.setPlayConfigDetails (0, 2, sr, bs);
    proc.prepareToPlay (sr, bs);

    for (int s = 0; s < 6; ++s)
        if (! proc.loadSample (s, makeSample (s, outDir)))
            { std::printf ("FEHLER: Sample %d nicht geladen\n", s); return 1; }

    proc.setParam (ParamIDs::repOn, 1.0f);
    proc.setParam (ParamIDs::grOn, 1.0f);
    proc.setParam (ParamIDs::grPitch, 3.0f);
    proc.setParam (ParamIDs::slotStart (1), 0.23f);
    proc.setParam (ParamIDs::slotLvl (1), 1.18f);

    // 8 Takte rendern, Note gehalten
    const int total = (int) (8 * 4 * 60.0 / head.bpm * sr);
    juce::AudioBuffer<float> all (2, total);
    juce::AudioBuffer<float> buf (2, bs);
    int stopForShot = (int) ((3 * 4 + 3.3) * 60.0 / head.bpm * sr);   // Takt 4, im Repeat
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    float peak = 0.0f;
    for (int pos = 0; pos < total; pos += bs)
    {
        const int n = std::min (bs, total - pos);
        buf.setSize (2, n, false, false, true);
        juce::MidiBuffer midi;
        if (pos == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 110), 0);
        proc.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, pos, buf, ch, 0, n);
        peak = std::max (peak, buf.getMagnitude (0, n));
        head.ppq += n * head.bpm / 60.0 / sr;

        if (pos <= stopForShot && pos + bs > stopForShot)
        {
            ed.reset (proc.createEditor());
            auto* se = dynamic_cast<SequenceEditor*> (ed.get());
            for (int k = 0; k < 3; ++k) se->getContent().tickAll();
            se->setSize (1448, 1086);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = outDir.getChildFile ("ui.png");
            f.deleteFile();
            juce::FileOutputStream fos (f);
            juce::PNGImageFormat().writeImageToStream (img, fos);
            std::printf ("Bild: %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
            se->setSize (1086, 815);   // 75 %
            auto img2 = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f2 = outDir.getChildFile ("ui_scaled.png"); f2.deleteFile();
            juce::FileOutputStream fos2 (f2);
            juce::PNGImageFormat().writeImageToStream (img2, fos2);
        }
    }
    std::printf ("Peak %.3f\n", peak);

    {
        auto f = outDir.getChildFile ("sequence_demo.wav");
        f.deleteFile();
        juce::WavAudioFormat wav;
        auto os = f.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (all, 0, total); }
    }

    // Speichern und in eine neue Instanz laden
    juce::MemoryBlock state;
    proc.setParam (ParamIDs::seed, 4242.0f);
    proc.setParam (ParamIDs::slotTune (3), 7.0f);
    proc.getStateInformation (state);
    SequenceProcessor p2;
    p2.setStateInformation (state.getData(), (int) state.getSize());
    int loaded = 0;
    for (int s = 0; s < 6; ++s) if (p2.getSlot (s) != nullptr) ++loaded;
    const int seed = (int) p2.apvts.getRawParameterValue (ParamIDs::seed)->load();
    const float tune = p2.apvts.getRawParameterValue (ParamIDs::slotTune (3))->load();
    std::printf ("Zustand: %d/6 Samples, Seed %d, Tune %.0f -> %s\n", loaded, seed, tune,
                 (loaded == 6 && seed == 4242 && std::abs (tune - 7.0f) < 0.01f) ? "ok" : "FEHLER");

    // fehlende Datei: Pfad bleibt erhalten
    auto moved = outDir.getChildFile ("BB Kick 01.wav");
    auto tmp = outDir.getChildFile ("kick_tmp.wav");
    moved.moveFileTo (tmp);
    SequenceProcessor p3;
    p3.setStateInformation (state.getData(), (int) state.getSize());
    juce::MemoryBlock state3;
    p3.getStateInformation (state3);
    auto xml3 = juce::AudioProcessor::getXmlFromBinary (state3.getData(), (int) state3.getSize());
    const bool keepsPath = p3.getMissingPath (0).isNotEmpty() && xml3 != nullptr && xml3->toString().contains ("Kick");
    tmp.moveFileTo (moved);
    std::printf ("Fehlende Datei: Pfad bleibt erhalten -> %s\n", keepsPath ? "ok" : "FEHLER");

    // Presets
    for (int i = 0; i < proc.getNumPrograms(); ++i) proc.setCurrentProgram (i);
    std::printf ("Presets: %d durchgeschaltet, aktuell %s\n", proc.getNumPrograms(), proc.getProgramName (proc.getCurrentProgram()).toRawUTF8());

    // Bedienelemente-Test: jedes Element verändert einen Parameter und ist an seiner Stelle anklickbar
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (proc.createEditor());
        auto& content = dynamic_cast<SequenceEditor*> (ed2.get())->getContent();
        auto snapshot = [&proc]
        {
            std::vector<float> v;
            for (auto* prm : proc.getParameters()) v.push_back (prm->getValue());
            return v;
        };
        int sliders = 0, sliderOk = 0, buttons = 0, buttonOk = 0, combos = 0, comboOk = 0, hitOk = 0, hitTotal = 0;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                auto centre = content.getLocalPoint (ch, ch->getLocalBounds().getCentre());
                auto hitCheck = [&]
                {
                    ++hitTotal;
                    auto* hit = content.getComponentAt (centre);
                    if (hit == ch || (hit != nullptr && ch->isParentOf (hit))) ++hitOk;
                    else std::printf ("   Klickziel verdeckt: %s bei %d,%d\n", ch->getTitle().toRawUTF8(), centre.x, centre.y);
                };
                if (auto* sl = dynamic_cast<juce::Slider*> (ch))
                {
                    ++sliders;
                    auto before = snapshot();
                    const double old = sl->getValue();
                    sl->setValue (sl->getValue() == sl->getMaximum() ? sl->getMinimum() : sl->getMaximum(), juce::sendNotificationSync);
                    if (snapshot() != before) ++sliderOk; else std::printf ("   Regler ohne Wirkung: %s\n", sl->getTitle().toRawUTF8());
                    sl->setValue (old, juce::sendNotificationSync);
                    hitCheck();
                }
                else if (auto* cb = dynamic_cast<juce::ComboBox*> (ch))
                {
                    ++combos;
                    auto before = snapshot();
                    const int old = cb->getSelectedId();
                    if (cb->getTitle() != "Preset")
                    {
                        cb->setSelectedItemIndex (cb->getSelectedItemIndex() == 0 ? 1 : 0, juce::sendNotificationSync);
                        if (snapshot() != before) ++comboOk; else std::printf ("   Auswahl ohne Wirkung: %s\n", cb->getTitle().toRawUTF8());
                        cb->setSelectedId (old, juce::sendNotificationSync);
                    }
                    else ++comboOk;
                    hitCheck();
                }
                else if (auto* bt = dynamic_cast<juce::Button*> (ch))
                {
                    ++buttons;
                    if (bt->getClickingTogglesState())
                    {
                        auto before = snapshot();
                        bt->setToggleState (! bt->getToggleState(), juce::sendNotificationSync);
                        if (snapshot() != before || bt->getName() == "scope") ++buttonOk;
                        else std::printf ("   Schalter ohne Wirkung: %s\n", bt->getName().toRawUTF8());
                        bt->setToggleState (! bt->getToggleState(), juce::sendNotificationSync);
                    }
                    else ++buttonOk;
                    hitCheck();
                }
                walk (*ch);
            }
        };
        walk (content);
        std::printf ("Bedienelemente: %d Regler (%d ok), %d Schalter/Taster (%d ok), %d Auswahlfelder (%d ok), Klickziele %d/%d frei\n",
                     sliders, sliderOk, buttons, buttonOk, combos, comboOk, hitOk, hitTotal);
    }

    // eigene Presets
    {
        auto f = juce::File ("/tmp/seqtest/test_preset.bbseq");
        proc.setParam (ParamIDs::density, 0.33f);
        proc.setParam (ParamIDs::patSlot, 2.0f);
        const bool saved = proc.saveUserPreset (f);
        proc.setParam (ParamIDs::density, 0.9f);
        proc.setParam (ParamIDs::patSlot, 0.0f);
        const bool loaded = proc.loadUserPreset (f);
        const float d = proc.apvts.getRawParameterValue (ParamIDs::density)->load();
        const int ps = (int) proc.apvts.getRawParameterValue (ParamIDs::patSlot)->load();
        std::printf ("Eigenes Preset: %s\n", (saved && loaded && std::abs (d - 0.33f) < 0.01f && ps == 2) ? "ok" : "FEHLER");
    }
    ed.reset();
    return 0;
}

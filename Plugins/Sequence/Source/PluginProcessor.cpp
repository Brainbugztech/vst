#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp/Onsets.h"
#include "dsp/TempoDetect.h"

SequenceProcessor::SequenceProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BrainbugzSequence", createLayout())
{
    formats.registerBasicFormats();
    apvts.state.setProperty ("preset", 0, nullptr);
    startTimer (500);
}

SequenceProcessor::~SequenceProcessor()
{
    stopTimer();
}

juce::AudioProcessorValueTreeState::ParameterLayout SequenceProcessor::createLayout()
{
    using namespace juce;
    using P = ParameterID;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
    {
        return String (roundToInt (v * 100.0f)) + " %";
    });
    auto floatP = [&] (const String& id, const String& name, float lo, float hi, float step, float def, AudioParameterFloatAttributes attr)
    {
        layout.add (std::make_unique<AudioParameterFloat> (P { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def, attr));
    };
    auto boolP = [&] (const String& id, const String& name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (P { id, 1 }, name, def));
    };
    auto choiceP = [&] (const String& id, const String& name, StringArray items, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (P { id, 1 }, name, items, def));
    };

    // Sequenz
    choiceP (ParamIDs::rate, "Rate", { "1/8", "1/16", "1/32", "1/8T", "1/16T" }, 1);
    layout.add (std::make_unique<AudioParameterInt> (P { ParamIDs::lenMin, 1 }, "Length Min", 1, 8, 1));
    layout.add (std::make_unique<AudioParameterInt> (P { ParamIDs::lenMax, 1 }, "Length Max", 1, 8, 4));
    floatP (ParamIDs::start, "Start Random", 0.0f, 1.0f, 0.001f, 0.6f, percent);
    floatP (ParamIDs::density, "Density", 0.0f, 1.0f, 0.001f, 0.9f, percent);
    floatP (ParamIDs::reverse, "Reverse", 0.0f, 1.0f, 0.001f, 0.1f, percent);
    floatP (ParamIDs::gate, "Gate", 0.1f, 1.0f, 0.001f, 0.85f, percent);
    layout.add (std::make_unique<AudioParameterInt> (P { ParamIDs::seed, 1 }, "Seed", 0, 9999, 1));
    boolP (ParamIDs::lock, "Lock", false);
    choiceP (ParamIDs::pattern, "Pattern Length", { "1 Bar", "2 Bars", "4 Bars" }, 0);
    choiceP (ParamIDs::patSlot, "Pattern", { "A", "B", "C", "D" }, 0);
    boolP (ParamIDs::snap, "Snap To Transients", true);
    choiceP (ParamIDs::warp, "Warp", { "OFF", "REPITCH", "STRETCH" }, 2);

    // Repeat
    boolP (ParamIDs::repOn, "Repeat", false);
    choiceP (ParamIDs::repZone, "Repeat Zone", { "Last 1/8", "Last 1/4", "Last 1/2" }, 1);
    choiceP (ParamIDs::repEvery, "Repeat Every", { "1 Bar", "2 Bars", "4 Bars" }, 0);
    choiceP (ParamIDs::repRate, "Repeat Rate", { "AUTO", "1/8", "1/16", "1/16T", "1/32" }, 2);
    floatP (ParamIDs::repChance, "Repeat Chance", 0.0f, 1.0f, 0.001f, 1.0f, percent);
    floatP (ParamIDs::repLevel, "Repeat Level", 0.0f, 1.0f, 0.001f, 0.8f, percent);
    floatP (ParamIDs::repDecay, "Repeat Decay", 0.0f, 1.0f, 0.001f, 0.25f, percent);

    // Grain
    boolP (ParamIDs::grOn, "Grain", false);
    floatP (ParamIDs::grSize, "Grain Size", 10.0f, 250.0f, 0.1f, 60.0f,
            AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
            {
                return String (roundToInt (v)) + " ms";
            }));
    floatP (ParamIDs::grSpray, "Grain Spray", 0.0f, 1.0f, 0.001f, 0.3f, percent);
    floatP (ParamIDs::grDens, "Grain Density", 1.0f, 8.0f, 0.01f, 4.0f,
            AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
            {
                return String (v, 1) + " x";
            }));
    floatP (ParamIDs::grPitch, "Grain Pitch", 0.0f, 12.0f, 0.01f, 0.0f,
            AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction ([] (float v, int)
            {
                return String::fromUTF8 ("\xc2\xb1") + String (v, 1) + " st";
            }));
    floatP (ParamIDs::grMix, "Grain Mix", 0.0f, 1.0f, 0.001f, 0.4f, percent);
    boolP (ParamIDs::grSync, "Grain Sync", true);

    // Slots
    for (int s = 0; s < bsq::kNumSlots; ++s)
    {
        const String n = "Slot " + String (s + 1);
        boolP (ParamIDs::slotOn (s), n + " On", true);
        floatP (ParamIDs::slotLvl (s), n + " Level", 0.0f, 1.5f, 0.001f, 1.0f, percent);
        floatP (ParamIDs::slotTune (s), n + " Tune", -24.0f, 24.0f, 1.0f, 0.0f,
                AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction ([] (float v, int)
                {
                    const int st = roundToInt (v);
                    return (st > 0 ? "+" : "") + String (st) + " st";
                }));
        floatP (ParamIDs::slotStart (s), n + " Start", 0.0f, 0.95f, 0.001f, 0.0f, percent);
    }

    // Ausgang
    floatP (ParamIDs::out, "Output", -24.0f, 12.0f, 0.01f, 0.0f,
            AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
            {
                return String (v, 1) + " dB";
            }));

    return layout;
}

bsq::EngineParams SequenceProcessor::readParams() const
{
    auto f = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    auto b = [&] (const juce::String& id) { return f (id) > 0.5f; };
    auto i = [&] (const juce::String& id) { return (int) std::lround (f (id)); };

    bsq::EngineParams p;
    p.seq.rateIdx    = i (ParamIDs::rate);
    p.seq.lenMin     = i (ParamIDs::lenMin);
    p.seq.lenMax     = i (ParamIDs::lenMax);
    p.seq.start      = f (ParamIDs::start);
    p.seq.density    = f (ParamIDs::density);
    p.seq.reverse    = f (ParamIDs::reverse);
    p.seq.gate       = f (ParamIDs::gate);
    p.seq.seed       = i (ParamIDs::seed);
    p.seq.lock       = b (ParamIDs::lock);
    p.seq.patternIdx = i (ParamIDs::pattern);
    p.seq.patternSlot = i (ParamIDs::patSlot);
    p.seq.snap       = b (ParamIDs::snap);
    p.seq.warp       = i (ParamIDs::warp);

    p.repeat.on       = b (ParamIDs::repOn);
    p.repeat.zoneIdx  = i (ParamIDs::repZone);
    p.repeat.everyIdx = i (ParamIDs::repEvery);
    p.repeat.rateIdx  = i (ParamIDs::repRate);
    p.repeat.chance   = f (ParamIDs::repChance);
    p.repeat.level    = f (ParamIDs::repLevel);
    p.repeat.decay    = f (ParamIDs::repDecay);

    p.grain.on      = b (ParamIDs::grOn);
    p.grain.sizeMs  = f (ParamIDs::grSize);
    p.grain.spray   = f (ParamIDs::grSpray);
    p.grain.density = f (ParamIDs::grDens);
    p.grain.pitch   = f (ParamIDs::grPitch);
    p.grain.mix     = f (ParamIDs::grMix);
    p.grain.sync    = b (ParamIDs::grSync);

    for (int s = 0; s < bsq::kNumSlots; ++s)
    {
        p.slot[s].on    = b (ParamIDs::slotOn (s));
        p.slot[s].level = f (ParamIDs::slotLvl (s));
        p.slot[s].tune  = f (ParamIDs::slotTune (s));
        p.slot[s].start = f (ParamIDs::slotStart (s));
    }

    p.outDb = f (ParamIDs::out);
    return p;
}

void SequenceProcessor::setParam (const juce::String& id, float plainValue)
{
    if (auto* prm = apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
        prm->endChangeGesture();
    }
}

void SequenceProcessor::rollSeed()
{
    setParam (ParamIDs::seed, (float) juce::Random::getSystemRandom().nextInt (10000));
}

const juce::String SequenceProcessor::getProgramName (int index)
{
    if (index < 0 || index >= sqpresets::kNumPresets)
        return {};
    return sqpresets::kPresets[index].name;
}

int SequenceProcessor::getPresetIndex() const
{
    return juce::jlimit (0, sqpresets::kNumPresets - 1, (int) apvts.state.getProperty ("preset", 0));
}

void SequenceProcessor::applyPreset (int index)
{
    if (index < 0 || index >= sqpresets::kNumPresets)
        return;
    const auto& s = sqpresets::kPresets[index];

    setParam (ParamIDs::rate, (float) s.rate);
    setParam (ParamIDs::lenMin, (float) s.lenMin);
    setParam (ParamIDs::lenMax, (float) s.lenMax);
    setParam (ParamIDs::start, s.start);
    setParam (ParamIDs::density, s.density);
    setParam (ParamIDs::reverse, s.reverse);
    setParam (ParamIDs::gate, s.gate);
    setParam (ParamIDs::seed, (float) s.seed);
    setParam (ParamIDs::lock, s.lock ? 1.0f : 0.0f);
    setParam (ParamIDs::pattern, (float) s.pattern);

    setParam (ParamIDs::repOn, s.repOn ? 1.0f : 0.0f);
    setParam (ParamIDs::repZone, (float) s.repZone);
    setParam (ParamIDs::repEvery, (float) s.repEvery);
    setParam (ParamIDs::repRate, (float) s.repRate);
    setParam (ParamIDs::repChance, s.repChance);
    setParam (ParamIDs::repLevel, s.repLevel);
    setParam (ParamIDs::repDecay, s.repDecay);

    setParam (ParamIDs::grOn, s.grOn ? 1.0f : 0.0f);
    setParam (ParamIDs::grSize, s.grSize);
    setParam (ParamIDs::grSpray, s.grSpray);
    setParam (ParamIDs::grDens, s.grDens);
    setParam (ParamIDs::grPitch, s.grPitch);
    setParam (ParamIDs::grMix, s.grMix);

    apvts.state.setProperty ("preset", index, nullptr);
    currentUserPreset = {};
}

juce::File SequenceProcessor::getUserPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("Brain Bugz").getChildFile ("Sequence Presets");
}

juce::Array<juce::File> SequenceProcessor::getUserPresets() const
{
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.bbseq");
    files.sort();
    return files;
}

bool SequenceProcessor::saveUserPreset (const juce::File& file)
{
    // nur Klang-Einstellungen, keine Sample-Pfade
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("SAMPLES"), nullptr);
    auto xml = state.createXml();
    if (xml == nullptr) return false;
    file.getParentDirectory().createDirectory();
    if (! xml->writeTo (file)) return false;
    currentUserPreset = file.getFileNameWithoutExtension();
    return true;
}

bool SequenceProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return false;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
    {
        const auto id = e->getStringAttribute ("id");
        if (apvts.getParameter (id) != nullptr)
            setParam (id, (float) e->getDoubleAttribute ("value"));
    }
    currentUserPreset = file.getFileNameWithoutExtension();
    return true;
}

// ---------------- Samples ----------------

bool SequenceProcessor::isAudioFile (const juce::File& f) const
{
    return f.existsAsFile() && formats.findFormatForFileExtension (f.getFileExtension()) != nullptr;
}

bool SequenceProcessor::loadSample (int slot, const juce::File& file)
{
    if (slot < 0 || slot >= bsq::kNumSlots)
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 16 || reader->sampleRate <= 0.0)
        return false;

    // höchstens 60 Sekunden: gedacht sind kurze Oneshots
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));
    const int numCh = reader->numChannels >= 2 ? 2 : 1;

    SampleSlot::Ptr s = new SampleSlot();
    s->audio.setSize (numCh, len);
    reader->read (&s->audio, 0, len, 0, true, numCh > 1);
    s->sampleRate = reader->sampleRate;
    s->path = file.getFullPathName();
    s->name = file.getFileName();

    // Wellenform-Übersicht
    constexpr int kPeaks = 240;
    s->peakMin.assign (kPeaks, 0.0f);
    s->peakMax.assign (kPeaks, 0.0f);
    for (int k = 0; k < kPeaks; ++k)
    {
        const int a = (int) ((juce::int64) k * len / kPeaks);
        const int b = std::max (a + 1, (int) ((juce::int64) (k + 1) * len / kPeaks));
        float lo = 0.0f, hi = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto range = juce::FloatVectorOperations::findMinAndMax (s->audio.getReadPointer (ch, a), b - a);
            lo = std::min (lo, range.getStart());
            hi = std::max (hi, range.getEnd());
        }
        s->peakMin[(size_t) k] = lo;
        s->peakMax[(size_t) k] = hi;
    }

    s->onsets = bsq::detectOnsets (s->audio.getReadPointer (0), numCh > 1 ? s->audio.getReadPointer (1) : nullptr, len, s->sampleRate);
    s->detectedBpm = bsq::detectBpm (file.getFileNameWithoutExtension().toStdString(), s->onsets, len, s->sampleRate);
    bpmMode[(size_t) slot].store (0.0);   // neues Sample: Tempo wieder automatisch

    setSlot (slot, s);
    missing[(size_t) slot] = {};
    return true;
}

void SequenceProcessor::setBpmMode (int slot, double mode)
{
    if (slot < 0 || slot >= bsq::kNumSlots) return;
    bpmMode[(size_t) slot].store (mode);
    sampleChanges.fetch_add (1);
}

double SequenceProcessor::getEffectiveBpm (int slot) const
{
    const double m = bpmMode[(size_t) slot].load();
    if (m < 0.0) return 0.0;
    if (m > 0.0) return m;
    const auto sp = slots[(size_t) slot];
    return sp != nullptr ? sp->detectedBpm : 0.0;
}

void SequenceProcessor::clearSample (int slot)
{
    if (slot < 0 || slot >= bsq::kNumSlots)
        return;
    setSlot (slot, nullptr);
    missing[(size_t) slot] = {};
}

void SequenceProcessor::setSlot (int slot, SampleSlot::Ptr p)
{
    SampleSlot::Ptr old;
    {
        const juce::SpinLock::ScopedLockType sl (slotLock);
        old = slots[(size_t) slot];
        slots[(size_t) slot] = p;
    }
    if (old != nullptr)
        graveyard.add (old);   // der Audio-Thread hält evtl. noch eine Kopie: später löschen
    sampleChanges.fetch_add (1);
}

SampleSlot::Ptr SequenceProcessor::getSlot (int slot) const
{
    if (slot < 0 || slot >= bsq::kNumSlots)
        return nullptr;
    return slots[(size_t) slot];
}

void SequenceProcessor::purgeOld()
{
    const juce::ScopedLock sl (graveyard.getLock());
    for (int i = graveyard.size(); --i >= 0;)
        if (graveyard.getObjectPointerUnchecked (i)->getReferenceCount() == 1)
            graveyard.remove (i);
}

// ---------------- Audio ----------------

void SequenceProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    engine.prepare (sampleRate);
   #if BUGZ_LICENSE
    bb.prepare (sampleRate);
   #endif
}

bool SequenceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SequenceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;

    // aktuelle Samples übernehmen (wenn gerade geladen wird, die alten behalten)
    {
        const juce::SpinLock::ScopedTryLockType sl (slotLock);
        if (sl.isLocked())
            audioSlots = slots;
    }
    bsq::SampleView views[bsq::kNumSlots];
    for (int s = 0; s < bsq::kNumSlots; ++s)
    {
        if (auto* sp = audioSlots[(size_t) s].get())
        {
            views[s].ch[0] = sp->audio.getReadPointer (0);
            views[s].ch[1] = sp->audio.getNumChannels() > 1 ? sp->audio.getReadPointer (1) : nullptr;
            views[s].len = sp->audio.getNumSamples();
            views[s].sampleRate = sp->sampleRate;
            views[s].onsets = sp->onsets.data();
            views[s].numOnsets = (int) sp->onsets.size();
            const double m = bpmMode[(size_t) s].load (std::memory_order_relaxed);
            views[s].bpm = m < 0.0 ? 0.0 : (m > 0.0 ? m : sp->detectedBpm);
        }
    }

    // MIDI
    int numEv = 0;
    for (const auto meta : midi)
    {
        if (numEv >= (int) noteEvents.size())
            break;
        const auto m = meta.getMessage();
        bsq::NoteEvent e;
        e.offset = juce::jlimit (0, n - 1, meta.samplePosition);
        if (m.isNoteOn())
        {
            e.note = m.getNoteNumber();
            e.vel = m.getFloatVelocity();
            e.on = true;
        }
        else if (m.isNoteOff())
        {
            e.note = m.getNoteNumber();
            e.on = false;
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            e.allOff = true;
        else
            continue;
        noteEvents[(size_t) numEv++] = e;
    }

    // Takt vom Host
    bsq::Transport tr;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) tr.bpm = *b;
            tr.playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) { tr.ppq = *q; tr.hasPpq = true; }
            if (auto ts = pos->getTimeSignature())
                if (ts->numerator > 0 && ts->denominator > 0)
                    tr.beatsPerBar = (double) ts->numerator * 4.0 / (double) ts->denominator;
        }
    }

    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, tr, readParams(),
                    views, noteEvents.data(), numEv);

   #if BUGZ_LICENSE
    bb.process (buffer);   // ohne Lizenz: alle 60 s kurz stumm
   #endif
}

juce::AudioProcessorEditor* SequenceProcessor::createEditor()
{
    return new SequenceEditor (*this);
}

// ---------------- Zustand ----------------

void SequenceProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("SAMPLES"), nullptr);
    juce::ValueTree samples ("SAMPLES");
    for (int s = 0; s < bsq::kNumSlots; ++s)
    {
        const auto p = slots[(size_t) s] != nullptr ? slots[(size_t) s]->path : missing[(size_t) s];
        samples.setProperty ("slot" + juce::String (s), p, nullptr);
        samples.setProperty ("bpm" + juce::String (s), bpmMode[(size_t) s].load(), nullptr);
    }
    state.appendChild (samples, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SequenceProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    const auto samples = tree.getChildWithName ("SAMPLES");
    tree.removeChild (samples, nullptr);
    apvts.replaceState (tree);

    for (int s = 0; s < bsq::kNumSlots; ++s)
    {
        const auto path = samples.isValid() ? samples.getProperty ("slot" + juce::String (s)).toString() : juce::String();
        if (path.isEmpty())
        {
            clearSample (s);
            continue;
        }
        const juce::File f (path);
        if (! loadSample (s, f))
        {
            clearSample (s);
            missing[(size_t) s] = path;   // Pfad merken, damit er beim nächsten Speichern nicht verloren geht
        }
        bpmMode[(size_t) s].store ((double) samples.getProperty ("bpm" + juce::String (s), 0.0));
    }
    sampleChanges.fetch_add (1);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SequenceProcessor();
}

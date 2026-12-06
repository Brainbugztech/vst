#include "PluginProcessor.h"
#include "PluginEditor.h"

// -----------------------------------------------------------------------------
static juce::PropertiesFile::Options licenseOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Highalyzer";
    o.folderName = "Psytohigh";
    o.filenameSuffix = "settings";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}

bool HighalyzerLicense::isUnlocked()
{
    juce::PropertiesFile pf (licenseOptions());
    return pf.getBoolValue ("unlocked", false);
}

void HighalyzerLicense::setUnlocked (bool b)
{
    juce::PropertiesFile pf (licenseOptions());
    pf.setValue ("unlocked", b);
    pf.saveIfNeeded();
}

// -----------------------------------------------------------------------------
const std::vector<HighalyzerProcessor::Target>& HighalyzerProcessor::targets()
{
    static const std::vector<Target> t {
        { "Spotify",      -14.0f },
        { "YouTube",      -14.0f },
        { "Apple Music",  -16.0f },
        { "Tidal",        -14.0f },
        { "SoundCloud",   -14.0f },
        { "Club / Psy",    -9.0f },
        { "Laut",          -7.0f },
        { "Broadcast",    -23.0f },
        { "Kein Ziel",   -200.0f } };
    return t;
}

HighalyzerProcessor::HighalyzerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

HighalyzerProcessor::~HighalyzerProcessor()
{
    refJobId.fetch_add (1);                  // laufende Referenz-Analyse abbrechen
    refPool.removeAllJobs (true, 5000);
    engine.shutdown();
}

bool HighalyzerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void HighalyzerProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    currentSampleRate.store (sr);
    meter.prepare (sr);
    engine.prepare (sr);
    doReset();
}

void HighalyzerProcessor::doReset()
{
    meter.reset();
    measuredSamples = 0;
    measuredSeconds.store (0);
    momentary.store (-200); shortTerm.store (-200); integrated.store (-200); lra.store (-1);
    tpMax.store (0); samplePeakMax.store (0); momentaryMax.store (-200); shortTermMax.store (-200);
    overs.store (0);
    engine.requestReset();
}

void HighalyzerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = std::min (getTotalNumInputChannels(), buffer.getNumChannels());
    for (int c = numIn; c < std::min (getTotalNumOutputChannels(), buffer.getNumChannels()); ++c) buffer.clear (c, 0, n);
    numInputChannels.store (numIn);
    if (n <= 0 || numIn <= 0) return;

    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) hostBpm.store (*bpm);
        }
    hostPlaying.store (playing);
    if (autoReset.load() && playing && ! wasPlaying) doReset();
    wasPlaying = playing;
    if (resetRequest.exchange (false)) doReset();

    const auto* const* data = buffer.getArrayOfReadPointers();
    meter.process (data, std::min (numIn, 2), n);
    measuredSamples += n;
    measuredSeconds.store ((double) measuredSamples / sr);

    momentary.store ((float) meter.momentary);
    shortTerm.store ((float) meter.shortTerm);
    integrated.store ((float) meter.integrated);
    lra.store ((float) meter.lra);
    tpMax.store (meter.tpMax);
    samplePeakMax.store (meter.samplePeakMax);
    overs.store (meter.overs);
    if (meter.momentary > momentaryMax.load()) momentaryMax.store ((float) meter.momentary);
    if (meter.shortTerm > shortTermMax.load() && measuredSamples > (juce::int64) (sr * 3.0))
        shortTermMax.store ((float) meter.shortTerm);

    engine.setLoudness ((float) meter.shortTerm, (float) meter.momentary);
    engine.push (data, std::min (numIn, 2), n);
    // Audio geht unveraendert durch
}

// -----------------------------------------------------------------------------
void HighalyzerProcessor::loadReference (const juce::File& f)
{
    if (! f.existsAsFile()) return;
    referencePath = f.getFullPathName();
    const int id = refJobId.fetch_add (1) + 1;
    referenceBusy.store (true);
    refPool.addJob ([this, f, id]
    {
        auto res = std::make_shared<hz::ReferenceResult> (
            hz::analyseReferenceFile (f, [this, id] { return refJobId.load() != id; }));
        if (refJobId.load() != id) return;           // inzwischen ersetzt/abgebrochen
        {
            const juce::SpinLock::ScopedLockType sl (refLock);
            reference = res;
        }
        referenceBusy.store (false);
    });
}

void HighalyzerProcessor::clearReference()
{
    refJobId.fetch_add (1);
    referencePath.clear();
    referenceBusy.store (false);
    const juce::SpinLock::ScopedLockType sl (refLock);
    reference.reset();
}

// -----------------------------------------------------------------------------
juce::AudioProcessorEditor* HighalyzerProcessor::createEditor() { return new HighalyzerEditor (*this); }

void HighalyzerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree v ("HIGHALYZER");
    v.setProperty ("version", 1, nullptr);
    v.setProperty ("target", targetIndex.load(), nullptr);
    v.setProperty ("genre", genreIndex.load(), nullptr);
    v.setProperty ("smoothing", engine.smoothingIndex.load(), nullptr);
    v.setProperty ("vuRef", vuRefIndex.load(), nullptr);
    v.setProperty ("waveSec", waveSecIndex.load(), nullptr);
    v.setProperty ("tab", tabIndex.load(), nullptr);
    v.setProperty ("scale", scalePercent.load(), nullptr);
    v.setProperty ("colours", colourIndex.load(), nullptr);
    v.setProperty ("autoReset", autoReset.load(), nullptr);
    v.setProperty ("markers", showMarkers.load(), nullptr);
    v.setProperty ("reference", referencePath, nullptr);
    if (auto xml = v.createXml()) copyXmlToBinary (*xml, destData);
}

void HighalyzerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto v = juce::ValueTree::fromXml (*xml);
    if (! v.hasType ("HIGHALYZER")) return;
    auto geti = [&] (const char* id, int def, int lo, int hi) { return juce::jlimit (lo, hi, (int) v.getProperty (id, def)); };
    targetIndex.store (geti ("target", 0, 0, (int) targets().size() - 1));
    genreIndex.store (geti ("genre", 0, 0, kNumGenres));
    engine.smoothingIndex.store (geti ("smoothing", 1, 0, 2));
    vuRefIndex.store (geti ("vuRef", 1, 0, (int) vuRefs().size() - 1));
    waveSecIndex.store (geti ("waveSec", 1, 0, (int) waveSeconds().size() - 1));
    tabIndex.store (geti ("tab", 0, 0, 6));
    scalePercent.store (geti ("scale", 100, 60, 200));
    colourIndex.store (geti ("colours", 0, 0, 1));
    autoReset.store ((bool) v.getProperty ("autoReset", true));
    showMarkers.store ((bool) v.getProperty ("markers", true));
    const juce::String ref = v.getProperty ("reference", "").toString();
    if (ref.isNotEmpty() && juce::File::isAbsolutePath (ref) && juce::File (ref).existsAsFile())
        loadReference (juce::File (ref));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HighalyzerProcessor(); }

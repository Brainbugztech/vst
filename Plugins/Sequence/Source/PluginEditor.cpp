#include "PluginEditor.h"

using namespace squi;

#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "0.0.0"   // nur fuer Test-Programme ohne Plugin-Definitionen
#endif

namespace
{
    constexpr int kSavePreset = 900, kOpenFolder = 901, kUserBase = 100;

    // Regler-Positionen aus der Vorlage (Mitte, Radius des Metallkörpers, Mitte der Wertezeile)
    struct KnobPos { float cx, cy, r, valueY; };
    constexpr KnobPos kStart { 1016.5f, 239.0f, 30.4f, 298.0f }, kDensity { 1127.5f, 238.5f, 30.4f, 298.0f },
                      kReverse { 1242.5f, 236.5f, 31.0f, 298.0f }, kGate { 1361.5f, 238.0f, 30.4f, 298.0f },
                      kChance { 1146.0f, 472.5f, 29.7f, 534.0f }, kLevel { 1252.5f, 472.5f, 29.0f, 534.0f },
                      kDecay { 1368.0f, 472.5f, 29.9f, 534.0f },
                      kSize { 87.0f, 723.0f, 31.0f, 782.0f }, kSpray { 209.5f, 722.5f, 31.0f, 782.0f }, kGDens { 330.5f, 722.5f, 31.0f, 782.0f },
                      kPitch { 111.5f, 874.0f, 31.0f, 931.0f }, kMix { 247.5f, 873.5f, 31.0f, 931.0f },
                      kOut { 1093.0f, 884.0f, 28.0f, 933.0f };
}

SequenceContent::SequenceContent (SequenceProcessor& p)
    : proc (p),
      patternBox (p.apvts, ParamIDs::patSlot, "Pattern", 14, 36),
      lockLenBox (p.apvts, ParamIDs::pattern, "Lock Length", 13, 36),
      lockBtn (p.apvts, ParamIDs::lock, col::gold, 6.0f, true),
      rateBox (p.apvts, ParamIDs::rate, "Rate", 16, 36),
      lenMinBox (p.apvts, ParamIDs::lenMin, "Length Min", 12, 26),
      lenMaxBox (p.apvts, ParamIDs::lenMax, "Length Max", 12, 26),
      warpBox (p.apvts, ParamIDs::warp, "Warp", 6, 30, true),
      snapBtn (p.apvts, ParamIDs::snap, col::gold, 6.0f),
      startKnob (p.apvts, ParamIDs::start, col::gold, true),
      densityKnob (p.apvts, ParamIDs::density, col::gold, true),
      reverseKnob (p.apvts, ParamIDs::reverse, col::gold, true),
      gateKnob (p.apvts, ParamIDs::gate, col::gold, true),
      repeatBtn (p.apvts, ParamIDs::repOn, col::cyan, 4.0f),
      zoneBox (p.apvts, ParamIDs::repZone, "Zone", 13, 30),
      everyBox (p.apvts, ParamIDs::repEvery, "Every", 15, 30),
      repRateBox (p.apvts, ParamIDs::repRate, "Repeat Rate", 13, 30),
      chanceKnob (p.apvts, ParamIDs::repChance, col::gold, false),
      levelKnob (p.apvts, ParamIDs::repLevel, col::gold, false),
      decayKnob (p.apvts, ParamIDs::repDecay, col::gold, false),
      grSizeKnob (p.apvts, ParamIDs::grSize, col::cyan, true),
      grSprayKnob (p.apvts, ParamIDs::grSpray, col::cyan, true),
      grDensKnob (p.apvts, ParamIDs::grDens, col::cyan, true),
      grPitchKnob (p.apvts, ParamIDs::grPitch, col::cyan, true),
      grMixKnob (p.apvts, ParamIDs::grMix, col::cyan, true),
      grainSync (p.apvts, ParamIDs::grSync, col::cyan, 7.0f),
      grainOn (p.apvts, ParamIDs::grOn, col::cyan, "ON", "OFF"),
      scope (p),
      spectrum (p),
      outKnob (p.apvts, ParamIDs::out, col::gold, false),
      meter (p)
{
    setLookAndFeel (&look);
    bg = img ("skin_bg_png");

    // Kopf
    presetBox.getProperties().set ("textLeft", 14);
    presetBox.getProperties().set ("textRight", 40);
    presetBox.setTitle ("Preset");
    presetBox.onChange = [this] { presetChosen(); };
    rebuildPresetBox();
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (1); };
    prevBtn.setTooltip ("Vorheriges Preset");
    nextBtn.setTooltip ("Nächstes Preset");
    diceBtn.onClick = [this] { proc.rollSeed(); };
    diceBtn.setTooltip ("Neu würfeln (neuer Seed)");
    lockBtn.setTooltip ("Lock: Muster bleibt gleich (Länge: LOCK LEN)");
    patternBox.setTooltip ("Pattern A-D: vier eigene Zufallsfolgen");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBox, &prevBtn, &nextBtn, &patternBox, &diceBtn, &lockBtn, &lockLenBox })
        addAndMakeVisible (c);

    for (int s = 0; s < bsq::kNumSlots; ++s)
    {
        rows[(size_t) s] = std::make_unique<SampleRow> (proc, s, [this] (int slot) { openLoader (slot); });
        addAndMakeVisible (*rows[(size_t) s]);
    }

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &rateBox, &lenMinBox, &lenMaxBox, &warpBox, &snapBtn, &startKnob, &densityKnob, &reverseKnob, &gateKnob,
             &repeatBtn, &zoneBox, &everyBox, &repRateBox, &chanceKnob, &levelKnob, &decayKnob,
             &grSizeKnob, &grSprayKnob, &grDensKnob, &grPitchKnob, &grMixKnob, &grainSync, &grainOn,
             &scope, &waveBtn, &listBtn, &expandBtn, &spectrum, &outKnob, &meter })
        addAndMakeVisible (c);

    snapBtn.setTooltip ("SNAP: Startpunkte nur auf Transienten im Sample, jeder Schnipsel spielt genau einen Hit");
    warpBox.setTooltip ("WARP: Samples mit Tempo (Schild in der Zeile) laufen im Songtempo. REPITCH = mit Tonhöhe, STRETCH = Tonhöhe bleibt. 1-SHOTs werden nie gewarped.");
    repeatBtn.setTooltip ("Repeat an/aus: wiederholt dezent am Taktende (ZONE)");
    grainSync.setTooltip ("SYNC: SPRAY rastet in 1/16-Schritten im Songtempo ein");
    scope.setTooltip ("Klick auf GRAIN ON/OFF schaltet die Grain Engine");
    grainOn.setTooltip ("Grain Engine an/aus");

    waveBtn.setToggleState (true, juce::dontSendNotification);
    waveBtn.setTooltip ("Wellenform");
    listBtn.setTooltip ("Liste der letzten Schnipsel");
    expandBtn.setTooltip ("Zeitfenster 2 s / 4 s");
    waveBtn.onClick = [this] { scope.listMode = false; waveBtn.setToggleState (true, juce::dontSendNotification); listBtn.setToggleState (false, juce::dontSendNotification); };
    listBtn.onClick = [this] { scope.listMode = true; listBtn.setToggleState (true, juce::dontSendNotification); waveBtn.setToggleState (false, juce::dontSendNotification); };
    expandBtn.setClickingTogglesState (true);
    expandBtn.onClick = [this] { scope.expanded = expandBtn.getToggleState(); };

    // Brain Bugz Center: LIZENZ links, Version/Status rechts in der Fußleiste
    licBtn.setText ("LIZENZ");
    licBtn.setTooltip ("Lizenz aktivieren / Infos / Rechner freigeben");
    licBtn.onClick = [this] { showLicense(); };
    corner.onClick = [this] { showCenterMenu(); };
    addAndMakeVisible (licBtn);
    addAndMakeVisible (corner);
   #if BUGZ_LICENSE
    centerBar = std::make_unique<bbcenter::CenterBar> (proc.bb);
    addChildComponent (*centerBar);   // bleibt unsichtbar, Dialoge zentrieren sich aufs Plugin
    centerBar->onChanged = [this] { refreshCorner(); };
   #endif

    layout();
    refreshCorner();
    lastDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    setSize (kRefW, kRefH);
    startTimerHz (30);
}

SequenceContent::~SequenceContent()
{
    stopTimer();
   #if BUGZ_LICENSE
    centerBar.reset();
   #endif
    setLookAndFeel (nullptr);
}

void SequenceContent::layout()
{
    // Kopf
    presetBox.setBounds (710, 41, 231, 34);
    prevBtn.setBounds (957, 42, 32, 33);
    nextBtn.setBounds (999, 42, 32, 33);
    patternBox.setBounds (1070, 41, 89, 34);
    diceBtn.setBounds (1185, 39, 37, 37);
    lockBtn.setBounds (1241, 39, 37, 37);
    lockLenBox.setBounds (1317, 41, 103, 34);

    for (int s = 0; s < bsq::kNumSlots; ++s)
        rows[(size_t) s]->setBounds (SampleRow::kX, SampleRow::kY + SampleRow::kStep * s, SampleRow::kW, SampleRow::kH);

    // Sequence
    snapBtn.setBounds (845, 179, 71, 25);
    rateBox.setBounds (725, 208, 202, 31);
    lenMinBox.setBounds (802, 254, 55, 31);
    lenMaxBox.setBounds (871, 254, 56, 31);
    warpBox.setBounds (803, 299, 124, 31);
    auto placeK = [] (KnobGroup& k, KnobPos p) { k.place (p.cx, p.cy, p.r, p.valueY); };
    placeK (startKnob, kStart);
    placeK (densityKnob, kDensity);
    placeK (reverseKnob, kReverse);
    placeK (gateKnob, kGate);

    // Repeat
    repeatBtn.setBounds (720, 432, 340, 67);
    repeatBtn.inner = { 7.0f, 6.0f, 326.0f, 55.0f };
    zoneBox.setBounds (724, 535, 108, 32);
    everyBox.setBounds (852, 535, 104, 32);
    repRateBox.setBounds (976, 535, 86, 32);
    placeK (chanceKnob, kChance);
    placeK (levelKnob, kLevel);
    placeK (decayKnob, kDecay);

    // Grain
    placeK (grSizeKnob, kSize);
    placeK (grSprayKnob, kSpray);
    placeK (grDensKnob, kGDens);
    placeK (grPitchKnob, kPitch);
    placeK (grMixKnob, kMix);
    grainSync.setBounds (322, 862, 62, 33);
    grainOn.setBounds (322, 818, 62, 33);

    // Scope
    waveBtn.setBounds (854, 625, 42, 30);
    listBtn.setBounds (903, 625, 42, 30);
    expandBtn.setBounds (952, 625, 40, 30);
    scope.setBounds (437, 672, 553, 288);
    scope.barR = { 0.0f, 0.0f, 553.0f, 34.0f };
    scope.waveR = { 4.0f, 47.0f, 546.0f, 238.0f };

    // Master
    spectrum.setBounds (Spectrum::kX0, Spectrum::kY0, Spectrum::kCols, Spectrum::kRows);
    placeK (outKnob, kOut);
    meter.setBounds (1205, 868, 207, 50);

    // Fußleiste: genau über den beiden Zierlinien der Metallplatte
    licBtn.setBounds (422, 1025, 116, 27);
    corner.setBounds (1010, 1025, 184, 27);
   #if BUGZ_LICENSE
    centerBar->setBounds (0, 0, kRefW, kRefH);
   #endif
}

// ---------------- Brain Bugz Center ----------------

void SequenceContent::refreshCorner()
{
    corner.setText ("v" JucePlugin_VersionString);
   #if BUGZ_LICENSE
    const auto& c = *centerBar;
    const auto upd = c.getUpdateText();
    if (upd.isNotEmpty())
        corner.setStatus ("UPDATE", col::cyan);
    else if (c.isLicensed())
        corner.setStatus ("LIZENZIERT", juce::Colour (0xff86d98f));
    else
        corner.setStatus ("DEMO", juce::Colour (0xffffc93d));

    juce::String tip;
    tip << "Brainbugz Sequence " << JucePlugin_VersionString << "\n"
        << (c.isLicensed() ? "Lizenziert fuer: " + c.getLicensedTo() : juce::String ("Nicht aktiviert (Demo: alle 60 s kurz stumm)"))
        << (upd.isNotEmpty() ? "\nUpdate verfuegbar: " + upd : juce::String())
        << "\nKlick = Updates, Lizenz, VST-Ordner";
    corner.setTooltip (tip);
   #else
    corner.setStatus ({}, juce::Colours::transparentBlack);
    corner.setTooltip ("Brainbugz Sequence " JucePlugin_VersionString " (Build ohne Lizenzsystem)");
   #endif
}

void SequenceContent::showLicense()
{
   #if BUGZ_LICENSE
    centerBar->showLicenseDialog();
   #else
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Lizenzsystem",
        "Diese Version wurde ohne Lizenzsystem gebaut und laeuft frei.\n\n"
        "So kommt es rein:\n"
        "1. Brain Bugz Center -> Plugins -> 'Schluessel-Datei fuers Modul' kopieren\n"
        "2. In G:\\Claude Ordner\\shared\\bb_center\\bb_center_keys.h einfuegen\n"
        "3. Im Center ein Plugin mit der ID 'sequence' anlegen\n"
        "4. Neu bauen", {}, this);
   #endif
}

void SequenceContent::showCenterMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&look);
    m.addSectionHeader ("Brainbugz Sequence v" JucePlugin_VersionString);
   #if BUGZ_LICENSE
    if (centerBar->isUpdateAvailable())
        m.addItem (1, centerBar->getUpdateText().isNotEmpty() ? "Update installieren (" + centerBar->getUpdateText() + ")" : juce::String ("Update installieren"));
    m.addItem (2, "Nach Updates suchen");
    m.addSeparator();
    m.addItem (3, centerBar->isLicensed() ? "Lizenz-Infos / Rechner freigeben ..." : "Lizenz aktivieren ...");
    m.addItem (4, "VST-Ordner fuer Updates ...");
   #else
    m.addItem (3, "Lizenzsystem einrichten ...");
   #endif
    juce::Component::SafePointer<SequenceContent> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&corner), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
       #if BUGZ_LICENSE
        auto& cb = *safe->centerBar;
        if (r == 1) cb.startUpdate();
        else if (r == 2) { cb.checkNow(); safe->corner.setStatus ("SUCHE ...", col::neutral); }
        else if (r == 3) cb.showLicenseDialog();
        else if (r == 4) cb.showVst3FolderDialog();
       #else
        if (r == 3) safe->showLicense();
       #endif
    });
}

void SequenceContent::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImageAt (bg, 0, 0);
}

void SequenceContent::tickAll()
{
    for (auto& r : rows) r->tick();
    meter.tick();
    spectrum.tick();
    scope.repaint();

    const float target = proc.engine.vizRepeat.load (std::memory_order_relaxed) ? 1.0f : 0.0f;
    repActivity += (target - repActivity) * 0.35f;
    if (std::abs (repeatBtn.activity - repActivity) > 0.01f)
    {
        repeatBtn.activity = repActivity;
        repeatBtn.repaint();
    }

    lenMinBox.sync();
    lenMaxBox.sync();

    const int sc = proc.sampleChanges.load();
    if (sc != lastSampleChanges)
    {
        lastSampleChanges = sc;
        for (auto& r : rows) r->repaint();
    }
    if (proc.getPresetIndex() != lastPresetIdx || proc.currentUserPreset != lastUserPreset)
        rebuildPresetBox();
}

// ---------------- Presets ----------------

void SequenceContent::rebuildPresetBox()
{
    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < sqpresets::kNumPresets; ++i)
        presetBox.addItem (sqpresets::kPresets[i].name, i + 1);
    userPresets = proc.getUserPresets();
    if (! userPresets.isEmpty())
    {
        presetBox.addSectionHeading ("USER");
        for (int i = 0; i < userPresets.size(); ++i)
            presetBox.addItem (userPresets[i].getFileNameWithoutExtension(), kUserBase + i);
    }
    presetBox.addSeparator();
    presetBox.addItem ("Save Preset...", kSavePreset);
    presetBox.addItem ("Open Preset Folder", kOpenFolder);

    lastPresetIdx = proc.getPresetIndex();
    lastUserPreset = proc.currentUserPreset;
    int sel = lastPresetIdx + 1;
    if (lastUserPreset.isNotEmpty())
        for (int i = 0; i < userPresets.size(); ++i)
            if (userPresets[i].getFileNameWithoutExtension() == lastUserPreset)
                sel = kUserBase + i;
    presetBox.setSelectedId (sel, juce::dontSendNotification);
}

void SequenceContent::presetChosen()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0) return;
    if (id <= sqpresets::kNumPresets)
        proc.applyPreset (id - 1);
    else if (id >= kUserBase && id - kUserBase < userPresets.size())
        proc.loadUserPreset (userPresets[id - kUserBase]);
    else if (id == kOpenFolder)
    {
        SequenceProcessor::getUserPresetFolder().createDirectory();
        SequenceProcessor::getUserPresetFolder().startAsProcess();
        rebuildPresetBox();
    }
    else if (id == kSavePreset)
    {
        rebuildPresetBox();
        auto folder = SequenceProcessor::getUserPresetFolder();
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save Sequence Preset", folder.getChildFile ("My Preset.bbseq"), "*.bbseq");
        juce::Component::SafePointer<SequenceContent> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            auto f = fc.getResult();
            if (f == juce::File()) return;
            safe->proc.saveUserPreset (f.withFileExtension ("bbseq"));
            safe->rebuildPresetBox();
        });
    }
}

void SequenceContent::stepPreset (int delta)
{
    // Werkspresets und eigene Presets als eine Liste durchschalten
    const int total = sqpresets::kNumPresets + userPresets.size();
    int cur = proc.getPresetIndex();
    if (proc.currentUserPreset.isNotEmpty())
        for (int i = 0; i < userPresets.size(); ++i)
            if (userPresets[i].getFileNameWithoutExtension() == proc.currentUserPreset)
                cur = sqpresets::kNumPresets + i;
    const int next = ((cur + delta) % total + total) % total;
    if (next < sqpresets::kNumPresets) proc.applyPreset (next);
    else proc.loadUserPreset (userPresets[next - sqpresets::kNumPresets]);
    rebuildPresetBox();
}

// ---------------- Samples laden ----------------

void SequenceContent::openLoader (int slot)
{
    chooser = std::make_unique<juce::FileChooser> ("Load samples into slot " + juce::String (slot + 1)
                                                       + " (several files fill the next slots)",
                                                   lastDir, proc.getWildcard());
    const auto fileFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                           | juce::FileBrowserComponent::canSelectMultipleItems;
    juce::Component::SafePointer<SequenceContent> safe (this);
    chooser->launchAsync (fileFlags, [safe, slot] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        int s = slot;
        for (const auto& f : fc.getResults())
        {
            if (s >= bsq::kNumSlots) break;
            if (safe->proc.loadSample (s, f))
            {
                safe->lastDir = f.getParentDirectory();
                ++s;
            }
        }
        for (auto& r : safe->rows) r->repaint();
    });
}

int SequenceContent::slotAt (int x, int y) const
{
    for (int s = 0; s < bsq::kNumSlots; ++s)
        if (rows[(size_t) s]->getBounds().contains (x, y))
            return s;
    return -1;
}

bool SequenceContent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (proc.isAudioFile (juce::File (f)))
            return true;
    return false;
}

void SequenceContent::fileDragMove (const juce::StringArray& files, int x, int y)
{
    const int target = slotAt (x, y);
    int count = 0;
    for (const auto& f : files)
        if (proc.isAudioFile (juce::File (f))) ++count;
    for (int s = 0; s < bsq::kNumSlots; ++s)
        rows[(size_t) s]->setDragHover (target >= 0 && s >= target && s < target + count);
}

void SequenceContent::fileDragExit (const juce::StringArray&)
{
    for (auto& r : rows) r->setDragHover (false);
}

void SequenceContent::filesDropped (const juce::StringArray& files, int x, int y)
{
    for (auto& r : rows) r->setDragHover (false);

    int s = slotAt (x, y);
    if (s < 0)
    {
        // neben die Zeilen gezogen: ab dem ersten freien Slot einfüllen
        s = 0;
        for (int k = 0; k < bsq::kNumSlots; ++k)
            if (proc.getSlot (k) == nullptr) { s = k; break; }
    }
    for (const auto& path : files)
    {
        if (s >= bsq::kNumSlots) break;
        const juce::File f (path);
        if (proc.isAudioFile (f) && proc.loadSample (s, f))
        {
            lastDir = f.getParentDirectory();
            ++s;
        }
    }
    for (auto& r : rows) r->repaint();
}

// ---------------- Editor (skaliert die Oberfläche) ----------------

SequenceEditor::SequenceEditor (SequenceProcessor& p)
    : AudioProcessorEditor (&p), proc (p), content (p)
{
    addAndMakeVisible (content);
    const double scale = juce::jlimit (0.45, 1.0, (double) proc.apvts.state.getProperty ("uiScale", 0.75));
    setResizable (true, true);
    setResizeLimits ((int) (kRefW * 0.45), (int) (kRefH * 0.45), kRefW, kRefH);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) kRefW / (double) kRefH);
    setSize (juce::roundToInt (kRefW * scale), juce::roundToInt (kRefH * scale));
}

void SequenceEditor::resized()
{
    // gleichmäßig skalieren (Seitenverhältnis 1448:1086), bei Bedarf mittig mit schwarzem Rand
    const float scale = std::min ((float) getWidth() / (float) kRefW, (float) getHeight() / (float) kRefH);
    const float ox = ((float) getWidth() - (float) kRefW * scale) * 0.5f;
    const float oy = ((float) getHeight() - (float) kRefH * scale) * 0.5f;
    content.setBounds (0, 0, kRefW, kRefH);
    content.setTransform (juce::AffineTransform::scale (scale).translated (ox, oy));
    proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}

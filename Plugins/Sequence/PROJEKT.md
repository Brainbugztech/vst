# Sequence
Status: In Arbeit
Typ: Instrument
Kurz: 6 Samples laden, MIDI-Note halten, und das Plugin spielt sie als zufällige kurze Oneshot-Sequenz mit unterschiedlichen Längen und Startpunkten; dazu ein Livecut-artiger Repeat am Taktende.

## Zusammenfassung
- 6 Slots (Drag & Drop oder Klick zum Laden, Rechtsklick = Leeren). Pro Slot: ON, Level, Tune (±24 Halbtöne).
- MIDI: Note halten = Sequenz läuft im Songtempo, loslassen = Stopp. Tonhöhe transponiert (C3 = Original). Jede neue Note setzt sofort einen frischen Schnipsel. Läuft auch bei gestopptem Song (eigener Takt ab der Note).
- Pro Schnipsel gewürfelt: Slot, Startpunkt (START = wie weit ins Sample), Länge (LEN MIN/MAX in RATE-Schritten), Pause (DENSITY), rückwärts (REVERSE). GATE kürzt jeden Schnipsel.
- SEED + DICE + LOCK: gleicher Seed klingt an derselben Songstelle immer gleich; LOCK wiederholt das Muster alle 1/2/4 Takte (LOCK LENGTH).
- REPEAT (Schalter, dauerhaft an): dezent im letzten Teil des Takts (ZONE: letztes 1/8, 1/4 oder 1/2 Takt; Standard 1/4), EVERY 1/2/4 Takte, RATE AUTO (zufällig wie Livecut, manchmal mit Roll) oder fest 1/8, 1/16, 1/16T, 1/32; CHANCE, LEVEL, DECAY.
- GRAIN (kleine Grain Engine hinter der Sequenz, vor dem Repeat): ON, SIZE 10–250 ms, SPRAY (bis 300 ms zurück), DENS 1–8, PITCH (± Zufall bis 12 Halbtöne), MIX.
- Kopf: PRESET (Werks- und eigene Presets, Pfeile, "Save Preset..." -> Dokumente/Brain Bugz/Sequence Presets/*.bbseq), PATTERN A-D (vier eigene Zufallsfolgen), Würfel (neuer Seed), Schloss (LOCK), LOCK LEN.
- Pro Slot zusätzlich STRT: ab hier im Sample streut START die Startpunkte.
- SCOPE-Ansichten: Wellenform, Liste der letzten Schnipsel, Expand (4 s statt 2 s). GRAIN an/aus über das Power-Symbol im Grain-Kopf.
- Timing-Fix (19.11.2026): SNAP (Standard an) setzt Startpunkte nur auf erkannte Transienten im Sample und lässt jeden Schnipsel genau einen Hit spielen (endet vor dem nächsten Transienten). Rückwärts-Schnipsel enden genau auf dem nächsten Step (Reverse-Swell). GRAIN SYNC (Standard an) rastet SPRAY in 1/16-Schritten ein. Test: tools/grid_test.cpp (alle Hits im Raster, max 3 ms).
- WARP (20.11.2026, Sequence-Panel, Standard STRETCH): Samples mit Tempo laufen im Songtempo. OFF = Originalgeschwindigkeit, REPITCH = schneller/langsamer mit Tonhöhe, STRETCH = Time-Stretch (WSOLA, 80-ms-Grains), Tonhöhe bleibt, MIDI-Note ändert nur die Tonhöhe; jeder Transient im Sample wird exakt und ungestreckt angesetzt (wie Beats-Modus), kein Vorab-Echo. Tempo pro Slot: aus Dateiname ("140bpm") oder aus Länge + Hits erkannt, sonst 1-SHOT (nie gewarped); Schild in der Zeile, Klick/Rechtsklick: Auto, One-shot, halb/doppelt, Tempo setzen (wird im Projekt gespeichert). Test: tools/warp_test.cpp.
- LENGTH MIN/MAX jetzt nebeneinander in einer Zeile ("LENGTH 1 4"), darunter WARP.
- Grain-Fix (20.11.2026): Mit SYNC rasteten fast alle Grains auf 0 ms Versatz ein und klangen wie ein Kammfilter statt Textur. Jetzt: große Versätze auf 1/16, dazu immer 3-13 ms zufällige Streuung (Textur bleibt, Hits bleiben im Raster, max. ~15 ms).
- 12 Werkspresets (auch als Programme im Host). Samples werden als Dateipfad im Projekt gespeichert; fehlt eine Datei, steht MISSING im Slot und der Pfad bleibt erhalten.
- Optik v4 (20.11.2026): Skin nach Benetts freigegebener Vorlage "BrainBugz_Sequence_Complete_GUI_Assets_Claude" (01_APPROVED_ORIGINAL_1448x1086.png): gebürstetes Silber, Graphit, dezentes Gold/Cyan, monochromes BRAINBUGZ-Logo, kein Käfer. Hintergrund = Referenzbild, aus dem alle Live-Stellen herausgerechnet sind (tools/skin/build_skin.py -> Skin/skin_bg.png). Live gezeichnet: Metall-Drehregler (Körper aus der Vorlage ohne Zeiger, Skin/knob_body.png), Werte, Dropdown-Texte, Sample-Namen, BPM-Schilder, Wellenformen, Scope, Spektrum-Analyzer (FFT 4096, MASTER), L/R-Pegel. Schalter (ON, SNAP, SYNC, REPEAT-LCD) zeigen in der Vorlage den AN-Zustand, AUS wird abgedunkelt; LOCK leuchtet golden. TUNE-Pfeile klickbar. GRAIN an/aus: eigener ON/OFF-Schalter über SYNC im GRAIN-Panel (zusätzlich Klick auf "GRAIN ON/OFF" im Scope). Schrift Barlow Condensed (OFL, Skin/licenses). Alter Ordner Assets/ (Neon-Look) wird nicht mehr benutzt.
- UI-Test tools/ui_test.cpp: 31 Regler, 16 Schalter/Taster, 10 Auswahlfelder alle wirksam, 57/57 Klickziele frei; Screenshot-Vergleich mit der Vorlage: statische Bereiche 99 % identisch (Kopf/Fuß), Unterschiede nur an Live-Werten.

## Stand
- Engine (`Source/dsp`) mit Test `tools/engine_test.cpp` (alle Prüfungen grün, auch Klickprüfung).
- Komplettes Plugin unter Linux mit JUCE 8.0.9 gebaut und getestet (Speichern/Laden, Presets, Oberfläche). Windows-Build: `Sequence bauen.bat`.
- Noch nicht in Ableton getestet.

## Nächste Schritte
- Benett testet in Ableton: Klang, wie dezent der Repeat ist, Bedienung.
- Danach Feinschliff nach Feedback (ggf. eigenes GUI-Bild).

## Notizen
- Abweichungen vom Kit: TUNE zeigt Halbtöne (st) statt Cent, damit Samples weit umgestimmt werden können. Einige Kit-PNGs (preset_prev/next, randomize, repeat_*, Dropdowns, Meter) haben eingebrannte Texte bzw. fehlende Zeichen, darum werden diese Teile im Code gezeichnet. Die Zeilenrahmen werden gezeichnet (nicht die Kit-PNGs), weil die Nummern dort anders sitzen als im Referenzbild.
- Samples sind nicht im Projekt eingebettet, nur der Pfad. Beim Weitergeben eines Ableton-Projekts die Samples mitkopieren.

## v0.2.0: Lizenz-Center + Mac (Etappe 2)
- **Brain Bugz Center** (Modul `Shared/bb_center`, Plugin-ID `sequence`): ohne Lizenz alle 60 s kurz stumm,
  3 Rechner pro Lizenz, Auto-Updater, VST-Ordner für Updates.
- Fußleiste: links die goldene Plakette **LIZENZ**, rechts die Versions-Pille (Version + Status: DEMO gelb,
  LIZENZIERT grün, UPDATE cyan). Klick auf die Pille = Menü: Update installieren, Nach Updates suchen, Lizenz, VST-Ordner.
- Lizenz an, sobald `bb_center_keys.h` ausgefüllt ist (Windows: `G:\Claude Ordner\shared\bb_center`, GitHub: Secret `BB_CENTER_KEYS`).
  `Sequence bauen.bat` zeigt "Lizenzsystem: AN" oder eine Warnung.
- **Mac** wie Touch Me!: `mac/CMakeLists.txt` (Universal arm64 + x86_64, macOS 10.13+), VST3 + AU (Instrument `aumu Bsqn Bbgz`),
  `mac/Installieren.command`, `mac/LIES_MICH.txt`, `mac/Selbst bauen.command` (Bauen direkt auf einem Mac).
  GitHub-Workflow `.github/workflows/sequence-mac.yml` baut auf macos-15 + macos-15-intel, ad-hoc signiert,
  testet mit pluginval + auval und legt die ZIP auf den Branch `sequence-mac-build`.

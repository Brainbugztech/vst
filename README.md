# HIGHALYZER by PSYTOHIGH (v1.0.0)

Mix-/Master-Analyzer als VST3. Er misst nur, das Audio geht unverändert durch.
Am besten als **letztes Device auf den Master** legen.
In Ableton: Plug-Ins → Psytohigh → Highalyzer

## Freischalten
Unten rechts auf **KEY EINGEBEN** klicken (oder Zahnrad → Key eingeben). Key: **666**
Die Freischaltung gilt danach für alle Projekte auf diesem Rechner (gespeichert unter `%APPDATA%\Psytohigh`).
Ohne Key läuft alles normal, es gibt nur den roten Hinweis unten.

## Kopfleiste
| Element | Funktion |
|---|---|
| Tabs | OVERVIEW (alles), dazu Detailansichten LOUDNESS, SPECTRUM, STEREO, WAVEFORM, MIX CHECK, REFERENCE |
| ZIEL | Lautheitsziel: Spotify/YouTube/Tidal/SoundCloud -14, Apple -16, Club/Psy -9, Laut -7, Broadcast -23, kein Ziel |
| GENRE | Zielkurve für Tonal Balance + Mix Check: Psytrance, Hitech, Darkpsy, Forest, Full-On, Techno, Rap/Trap oder der Referenz-Track |
| + REFERENZ | Referenz-Track laden (WAV, AIFF, FLAC, MP3, OGG), wird im Hintergrund komplett analysiert |
| ⟲ | Reset: alles neu messen |
| ❚❚ | Pause: Anzeige einfrieren |
| ⚙ | Spektrum-Glättung (1/3, 1/6, 1/12 Okt), VU-Referenz (-14/-18/-20 dBFS), Waveform-Fenster (5–30 s), Spektrogramm-Farben (Glut/Gold), Peak-Marker, Auto-Reset bei Play |
| Größe | 70–150 %, oder unten rechts an der Ecke ziehen |

## Module
- **Loudness**: LUFS integriert (BS.1770-4 / EBU R128), Momentary + Short-term mit Max-Werten, Loudness Range, True Peak (4x Oversampling) mit Overs, Hinweis „zu leise / zu laut / im Ziel“, Verlauf (60 s, im Tab 120 s)
- **Spectrum**: Mid (gelb) und Side (rot) getrennt, Peak-Marker mit Frequenz, Note und Cent
- **Stereo**: Goniometer im roten Ring, Korrelation (-1 … +1), Balance L/R
- **Levels**: Peak-Meter L/R mit Hold + RMS-Strich, Clip-Lampe, VU-Nadel, Crest Factor, PLR, PSR
- **Waveform**: L/R scrollend, rot = Clipping
- **Spectrogram**: 20 Hz – 20 kHz, „Glut“-Farben (schwarz → blutrot → gelb → weißglühend)
- **Tonal Balance**: dein Mix (Terzbänder) gegen das Zielband des Genres; Punkte gelb = im Band, orange/rot = daneben; gestrichelt = Referenz
- **Mix Check**: Harsh 2–5 kHz, Sibilance 5–10 kHz, Matsch 250–500 Hz, Lautheit vs. Ziel, Sub, Low End (inkl. Mono-Check), True Peak, Phase/Mono. Dazu Key-Erkennung, Host-BPM, Vocal Clarity, Width pro Band
- **Reference**: Dein Mix gegen den Referenz-Track: Lautheit, Short-term max, LRA, True Peak, Korrelation, Klangbalance-Abweichung, Width pro Band. „ALS ZIEL“ macht den Referenz-Track zur Tonal-Balance-Zielkurve

**Das Mech-Logo reagiert:** Die Augen glühen mit der Lautstärke (rot bei Clipping), die Kopfhörer-Ringe pulsieren mit dem Sub.

## Hinweise
- Mix Check startet nach 5 s Signal. Vorher steht dort „Messung läuft“.
- Die Genre-Zielkurven sind Richtwerte. Wer es genauer will: einen Lieblings-Track als Referenz laden und „ALS ZIEL“ drücken.
- Vocal Clarity ist eine Schätzung aus der Klangbalance (Matsch, Präsenz, Härte), keine echte Gesangserkennung.
- Tonart: Grundton aus dem Bass, Dur/Moll aus den Akkorden. Bei sehr atonalen Tracks steht „–“.

## Gegenüber dem Original behoben / verbessert
- Key-Anzeige bleibt nicht mehr leer (eigene Tonart-Erkennung)
- Messung läuft in einem eigenen Thread: das Audio wird nie blockiert, und die GUI kann jederzeit auf- und zugehen
- NaN/Inf-Samples vom Host bringen die Messung nicht durcheinander
- Samplerate-Wechsel (44.1 – 192 kHz), Mono-Spuren und beliebige Blockgrößen getestet
- Einstellungen + Referenz werden im Projekt gespeichert
- Getestet mit AddressSanitizer + UndefinedBehaviorSanitizer (keine Speicherfehler)

## Bauen (Windows)
1. Voraussetzungen: Visual Studio 2022 (C++), CMake, Git (alles kostenlos)
2. `build.bat` doppelklicken (beim ersten Mal lädt er JUCE von GitHub, dauert ein paar Minuten)
3. Ergebnis: `Fertig\Highalyzer.vst3` → in den VST3-Ordner kopieren, Ableton neu scannen

Code: Messung `Source/LoudnessCore.h` · Analyse `Source/Analysis.cpp` · Audio `Source/PluginProcessor.cpp` · GUI `Source/PluginEditor.cpp`
Schriften: Orbitron + Metal Mania (Titelbild), beide SIL Open Font License (siehe Resources).

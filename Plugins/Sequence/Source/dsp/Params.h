#pragma once

// Parameter der Sequence-Engine (reine Werte, keine JUCE-Typen)

#include <cstdint>

namespace bsq
{

inline constexpr int kNumSlots = 6;

// Raster der Sequenz in Beats: 1/8, 1/16, 1/32, 1/8 Triole, 1/16 Triole
inline constexpr double kRateBeats[5] { 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };

// Musterlänge für LOCK in Takten
inline constexpr int kPatternBars[3] { 1, 2, 4 };

// Repeat-Zone als Anteil vom Takt: letztes 1/8, letztes 1/4, letzte 1/2
inline constexpr double kZoneFrac[3] { 0.125, 0.25, 0.5 };

// Repeat alle 1, 2 oder 4 Takte
inline constexpr int kEveryBars[3] { 1, 2, 4 };

// Repeat-Rate in Beats; Index 0 = AUTO (zufällig wie Livecut)
inline constexpr double kRepeatBeats[5] { 0.0, 0.5, 0.25, 1.0 / 6.0, 0.125 };

struct SlotParams
{
    bool  on = true;
    float level = 1.0f;     // 0..1.5
    float tune = 0.0f;      // Halbtöne -24..24
    float start = 0.0f;     // 0..1: ab hier im Sample beginnt die Startpunkt-Streuung (STRT)
};

struct SeqParams
{
    int   rateIdx = 1;      // siehe kRateBeats
    int   lenMin = 1;       // kürzester Schnipsel in Schritten (1..8)
    int   lenMax = 4;       // längster Schnipsel in Schritten (1..8)
    float start = 0.6f;     // 0..1: wie weit der Startpunkt ins Sample wandern darf
    float density = 0.9f;   // 0..1: Anteil der Schnipsel, die wirklich spielen (Rest = Pause)
    float reverse = 0.1f;   // 0..1: Chance auf rückwärts
    float gate = 0.85f;     // 0.1..1: wie viel vom Schnipsel klingt
    int   seed = 1;         // 0..9999
    bool  lock = false;     // an: das Muster wiederholt sich
    int   patternIdx = 0;   // siehe kPatternBars
    int   patternSlot = 0;  // 0..3 = Pattern A..D (eigene Zufallsfolge pro Buchstabe)
    bool  snap = true;      // Startpunkte nur auf erkannten Transienten im Sample (Hits sitzen im Raster)
    int   warp = 0;         // 0 = OFF, 1 = REPITCH, 2 = STRETCH (Samples mit Tempo laufen im Songtempo)
};

struct RepeatParams
{
    bool  on = false;
    int   zoneIdx = 1;      // siehe kZoneFrac (Standard: letztes Viertel)
    int   everyIdx = 0;     // siehe kEveryBars
    int   rateIdx = 2;      // siehe kRepeatBeats (Standard 1/16)
    float chance = 1.0f;    // 0..1 pro Zone
    float level = 0.8f;     // 0..1: Lautstärke der Wiederholungen
    float decay = 0.25f;    // 0..1: jede Wiederholung leiser
};

struct GrainParams
{
    bool  on = false;
    float sizeMs = 60.0f;   // 10..250 ms
    float spray = 0.3f;     // 0..1 -> bis 300 ms zurück
    float density = 4.0f;   // 1..8 Grains gleichzeitig
    float pitch = 0.0f;     // 0..12 Halbtöne Zufall
    float mix = 0.4f;       // 0..1
    bool  sync = true;      // SPRAY rastet in 1/16-Schritten im Songtempo ein
};

struct EngineParams
{
    SeqParams    seq;
    RepeatParams repeat;
    GrainParams  grain;
    SlotParams   slot[kNumSlots];
    float outDb = 0.0f;
};

// Takt-Information vom Host
struct Transport
{
    double ppq = 0.0;          // Position in Vierteln am Blockanfang
    double bpm = 120.0;
    double beatsPerBar = 4.0;
    bool   playing = false;
    bool   hasPpq = false;
};

// Ein geladenes Sample, nur gelesen (gehört dem Processor)
struct SampleView
{
    const float* ch[2] { nullptr, nullptr };
    int    len = 0;
    double sampleRate = 48000.0;
    const int* onsets = nullptr;   // erkannte Transienten (Sample-Positionen, aufsteigend, erster = 0)
    int    numOnsets = 0;
    double bpm = 0.0;              // Tempo des Samples (0 = 1-SHOT, wird nicht gewarped)
};

// Noten-Ereignis im aktuellen Block
struct NoteEvent
{
    int   offset = 0;
    int   note = 60;
    float vel = 1.0f;
    bool  on = true;
    bool  allOff = false;
};

} // namespace bsq

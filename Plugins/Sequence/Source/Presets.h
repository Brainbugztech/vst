#pragma once

// Werks-Presets für Brainbugz Sequence (nur Sequenz/Repeat/Output, die Samples bleiben wie sie sind)

namespace sqpresets
{

struct Preset
{
    const char* name;
    int   rate, lenMin, lenMax;
    float start, density, reverse, gate;
    int   seed;
    bool  lock;
    int   pattern;
    bool  repOn;
    int   repZone, repEvery, repRate;
    float repChance, repLevel, repDecay;
    bool  grOn;
    float grSize, grSpray, grDens, grPitch, grMix;
};

//                 name               rate min max start dens  rev   gate  seed lock pat  rep  zone every rate chance level decay | grain on size spray dens pitch mix
inline constexpr Preset kPresets[] {
    { "Init",                  1,  1,  4, 0.60f, 0.90f, 0.10f, 0.85f,    1, false, 0, false, 1, 0, 2, 1.00f, 0.80f, 0.25f, false, 60.0f, 0.30f, 4.0f, 0.0f, 0.40f },
    { "Tight 16ths",           1,  1,  2, 0.30f, 1.00f, 0.00f, 0.70f,   12, false, 0, false, 1, 0, 2, 1.00f, 0.80f, 0.25f, false, 60.0f, 0.30f, 4.0f, 0.0f, 0.40f },
    { "Bar End Stutter",       1,  1,  4, 0.50f, 0.90f, 0.10f, 0.85f,   33, false, 0, true,  1, 0, 2, 1.00f, 0.80f, 0.25f, false, 60.0f, 0.30f, 4.0f, 0.0f, 0.40f },
    { "Livecut Ends",          1,  1,  4, 0.60f, 0.85f, 0.15f, 0.85f,  404, false, 0, true,  1, 0, 0, 0.75f, 0.85f, 0.30f, false, 60.0f, 0.30f, 4.0f, 0.0f, 0.40f },
    { "Long Cuts",             0,  2,  6, 0.80f, 0.90f, 0.20f, 0.95f,   57, false, 0, true,  2, 1, 1, 1.00f, 0.75f, 0.20f, true, 90.0f, 0.25f, 3.0f, 0.0f, 0.30f },
    { "Glitch Rain",           2,  1,  3, 1.00f, 0.75f, 0.35f, 0.60f,  999, false, 0, true,  1, 0, 0, 1.00f, 0.80f, 0.35f, true, 25.0f, 0.70f, 6.0f, 5.0f, 0.45f },
    { "Locked Groove",         1,  1,  4, 0.50f, 0.85f, 0.10f, 0.80f,    7, true,  1, true,  1, 1, 2, 1.00f, 0.80f, 0.25f, false, 60.0f, 0.30f, 4.0f, 0.0f, 0.40f },
    { "Triplet Shuffle",       4,  1,  3, 0.50f, 0.90f, 0.10f, 0.80f,  216, false, 0, true,  1, 0, 3, 1.00f, 0.75f, 0.25f, false, 60.0f, 0.30f, 4.0f, 0.0f, 0.40f },
    { "Sparse Hits",           1,  1,  2, 0.20f, 0.55f, 0.00f, 0.50f,   88, false, 0, false, 1, 0, 2, 1.00f, 0.80f, 0.25f, true, 140.0f, 0.60f, 5.0f, 0.0f, 0.35f },
    { "Grain Haze",            1,  2,  6, 0.70f, 0.85f, 0.15f, 0.95f,  321, false, 0, true,  1, 0, 2, 1.00f, 0.70f, 0.30f, true, 180.0f, 0.80f, 6.0f, 0.3f, 0.60f },
    { "Shimmer Chops",         1,  1,  4, 0.60f, 0.90f, 0.05f, 0.85f,  512, false, 0, true,  1, 0, 2, 1.00f, 0.80f, 0.25f, true,  70.0f, 0.40f, 4.0f, 12.0f, 0.35f },
    { "Half Bar Roll",         1,  1,  4, 0.60f, 0.90f, 0.10f, 0.85f,  123, false, 0, true,  2, 2, 0, 1.00f, 0.85f, 0.15f, false, 60.0f, 0.30f, 4.0f, 0.0f, 0.40f },
};

inline constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));

} // namespace sqpresets

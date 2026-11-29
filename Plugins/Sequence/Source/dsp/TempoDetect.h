#pragma once

// Tempo eines Samples bestimmen (beim Laden, nicht im Audio-Thread):
// 1. aus dem Dateinamen ("Loop 140bpm.wav", "Break_174_BPM.wav", "Pad-128.wav" bei längeren Dateien)
// 2. sonst aus Länge + Hits: Länge = 2/4/8/16/32/64 Beats bei einem Tempo zwischen 70 und 200 BPM,
//    und die Hits müssen bei diesem Tempo auf einem 1/16-Raster liegen
// 3. sonst 0 = 1-SHOT (wird nicht gewarped)

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace bsq
{

inline double bpmFromName (std::string name, double seconds)
{
    for (auto& c : name) c = (char) std::tolower ((unsigned char) c);
    // Zahl direkt vor "bpm"
    const auto p = name.find ("bpm");
    if (p != std::string::npos)
    {
        size_t e = p;
        while (e > 0 && (name[e - 1] == ' ' || name[e - 1] == '_' || name[e - 1] == '-')) --e;
        size_t b = e;
        while (b > 0 && (std::isdigit ((unsigned char) name[b - 1]) || name[b - 1] == '.' || name[b - 1] == ',')) --b;
        if (b < e)
        {
            std::string num = name.substr (b, e - b);
            std::replace (num.begin(), num.end(), ',', '.');
            const double v = std::atof (num.c_str());
            if (v >= 50.0 && v <= 250.0) return v;
        }
    }
    // alleinstehende Zahl 70..200, nur bei Dateien ab 1,5 s (Loops, keine Oneshots wie "Kick 120")
    if (seconds >= 1.5)
    {
        size_t i = 0;
        while (i < name.size())
        {
            if (std::isdigit ((unsigned char) name[i]))
            {
                size_t j = i;
                while (j < name.size() && std::isdigit ((unsigned char) name[j])) ++j;
                const bool sepL = i == 0 || ! std::isalnum ((unsigned char) name[i - 1]);
                const bool sepR = j >= name.size() || ! std::isalnum ((unsigned char) name[j]);
                const int v = std::atoi (name.substr (i, j - i).c_str());
                if (sepL && sepR && j - i <= 3 && v >= 70 && v <= 200) return (double) v;
                i = j;
            }
            else ++i;
        }
    }
    return 0.0;
}

inline double bpmFromAudio (const std::vector<int>& onsets, int len, double sr)
{
    const double seconds = (double) len / sr;
    if (seconds < 1.0 || onsets.size() < 4) return 0.0;

    double bestBpm = 0.0, bestScore = 1.0e9;
    static constexpr int beatsOptions[6] { 4, 8, 16, 2, 32, 64 };
    for (int bi = 0; bi < 6; ++bi)
    {
        const double bpm = 60.0 * beatsOptions[bi] / seconds;
        if (bpm < 70.0 || bpm > 200.0) continue;
        const double step = sr * 60.0 / bpm / 4.0;   // 1/16 in Samples
        double sum = 0.0;
        for (size_t k = 1; k < onsets.size(); ++k)
        {
            const double ph = (double) onsets[k] / step;
            sum += std::abs (ph - std::round (ph));   // 0 = genau auf dem Raster, 0,5 = genau dazwischen
        }
        double score = sum / (double) (onsets.size() - 1) + 0.01 * bi;   // leichte Vorliebe für 1/2/4 Takte
        if (bpm < 90.0 || bpm > 180.0) score += 0.05;   // halbes/doppeltes Tempo nur, wenn es klar besser passt
        if (score < bestScore) { bestScore = score; bestBpm = bpm; }
    }
    // Hits müssen deutlich am Raster kleben (Zufall läge bei ~0,25)
    return bestScore < 0.12 ? std::round (bestBpm * 100.0) / 100.0 : 0.0;
}

inline double detectBpm (const std::string& fileName, const std::vector<int>& onsets, int len, double sr)
{
    const double fromName = bpmFromName (fileName, (double) len / sr);
    if (fromName > 0.0) return fromName;
    return bpmFromAudio (onsets, len, sr);
}

} // namespace bsq

#pragma once

// Transienten-Erkennung beim Laden eines Samples (nicht im Audio-Thread).
// Schneller und langsamer Hüllkurvenfolger: steigt der schnelle deutlich über den langsamen, beginnt ein Hit.
// Die Position wird ein paar ms vorgezogen, damit der Anschlag komplett im Schnipsel ist.
// Ergebnis ist aufsteigend sortiert und beginnt immer mit 0 (Sample-Anfang).

#include <algorithm>
#include <cmath>
#include <vector>

namespace bsq
{

inline std::vector<int> detectOnsets (const float* l, const float* r, int n, double sr)
{
    std::vector<int> out { 0 };
    if (l == nullptr || n < 64) return out;

    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
        peak = std::max (peak, std::abs (l[i]) + (r != nullptr ? std::abs (r[i]) : 0.0f));
    if (peak <= 1.0e-6f) return out;

    const float fa = 1.0f - std::exp (-1.0f / (float) (0.0008 * sr));   // schnell: 0,8 ms Anstieg
    const float fr = 1.0f - std::exp (-1.0f / (float) (0.012 * sr));    //          12 ms Abfall
    const float sa = 1.0f - std::exp (-1.0f / (float) (0.060 * sr));    // langsam: 60 ms
    const int minGap = (int) (0.045 * sr);                               // höchstens ein Hit pro 45 ms
    const int preRoll = (int) (0.003 * sr);
    const float floorLevel = peak * 0.06f;

    float fast = 0.0f, slow = 0.0f;
    int last = 0;
    bool armed = true;
    for (int i = 0; i < n; ++i)
    {
        const float x = std::abs (l[i]) + (r != nullptr ? std::abs (r[i]) : 0.0f);
        fast += (x - fast) * (x > fast ? fa : fr);
        slow += (x - slow) * sa;

        if (armed && fast > floorLevel && fast > slow * 2.2f && i - last >= minGap)
        {
            const int pos = std::max (last + 1, i - preRoll);
            if (pos - out.back() >= minGap)
                out.push_back (pos);
            last = i;
            armed = false;
        }
        else if (! armed && fast < slow * 1.3f)
            armed = true;
    }
    return out;
}

} // namespace bsq

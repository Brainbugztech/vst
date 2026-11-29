#pragma once

// Kleine Grain Engine hinter der Sequenz (Textur wie im Warp-Modus "Texture"):
// Der Sequenz-Output läuft in einen Ringpuffer (3 s). In festen Abständen (SIZE / DENS) startet ein Grain,
// das ein Stück aus der jüngsten Vergangenheit liest: SPRAY = wie weit zurück (zufällig, bis 300 ms),
// PITCH = zufällige Tonhöhe (± Halbtöne), Hann-Fenster, leichte Stereo-Streuung. MIX mischt mit dem Original.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include "Params.h"
#include "Rng.h"

namespace bsq
{

class GrainEngine
{
public:
    static constexpr int kMaxGrains = 24;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = (int) (sr * 3.0);
        buf[0].assign ((size_t) size, 0.0f);
        buf[1].assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (buf[0].begin(), buf[0].end(), 0.0f);
        std::fill (buf[1].begin(), buf[1].end(), 0.0f);
        for (auto& g : grains) g.active = false;
        write = 0;
        countdown = 0;
        wetGain = 0.0f;
        rng = Rng (0x6A41ull);
        for (auto& v : vizAgo) v.store (-1.0f, std::memory_order_relaxed);
    }

    void process (float& l, float& r, const GrainParams& p, double syncStep = 0.0)
    {
        buf[0][(size_t) write] = l;
        buf[1][(size_t) write] = r;

        // An/Aus weich überblenden
        const float target = p.on ? std::clamp (p.mix, 0.0f, 1.0f) : 0.0f;
        wetGain += (target - wetGain) * 0.002f;

        const bool active = p.on || wetGain > 0.0005f;
        float wl = 0.0f, wr = 0.0f;
        if (active)
        {
            const int grainLen = std::clamp ((int) (std::clamp (p.sizeMs, 10.0f, 250.0f) * 0.001 * sr), 64, size / 4);
            const float dens = std::clamp (p.density, 1.0f, 8.0f);

            if (p.on && --countdown <= 0)
            {
                countdown = std::max (8, (int) ((float) grainLen / dens));
                spawn (grainLen, p, syncStep);
            }

            for (int gi = 0; gi < kMaxGrains; ++gi)
            {
                auto& g = grains[(size_t) gi];
                if (! g.active) continue;
                const float ph = (float) g.age / (float) g.len;
                const float win = 0.5f - 0.5f * std::cos (6.2831853f * ph);
                const float sl = read (0, g.pos), sr2 = read (1, g.pos);
                wl += (sl * g.panL) * win;
                wr += (sr2 * g.panR) * win;
                g.pos += g.ratio;
                if (++g.age >= g.len)
                {
                    g.active = false;
                    vizAgo[(size_t) gi].store (-1.0f, std::memory_order_relaxed);
                }
            }
            // Pegel ungefähr gleich halten, egal wie dicht
            const float norm = 1.5f / std::sqrt (dens);
            wl *= norm;
            wr *= norm;
        }

        l = l * (1.0f - wetGain) + wl * wetGain;
        r = r * (1.0f - wetGain) + wr * wetGain;

        if (++write >= size) write = 0;
    }

    // Anzeige: pro Grain, wie weit (in Sekunden) seine Leseposition hinter "jetzt" liegt, und seine Länge
    void publishViz()
    {
        for (int gi = 0; gi < kMaxGrains; ++gi)
        {
            const auto& g = grains[(size_t) gi];
            if (! g.active) continue;
            double ago = (double) write - g.pos;
            while (ago < 0.0) ago += size;
            vizAgo[(size_t) gi].store ((float) (ago / sr), std::memory_order_relaxed);
            vizLen[(size_t) gi].store ((float) (g.len * g.ratio / sr), std::memory_order_relaxed);
            vizPhase[(size_t) gi].store ((float) g.age / (float) g.len, std::memory_order_relaxed);
        }
    }

    std::array<std::atomic<float>, kMaxGrains> vizAgo {}, vizLen {}, vizPhase {};

private:
    struct Grain
    {
        bool active = false;
        double pos = 0.0, ratio = 1.0;
        int age = 0, len = 1;
        float panL = 1.0f, panR = 1.0f;
    };

    void spawn (int grainLen, const GrainParams& p, double syncStep)
    {
        Grain* g = nullptr;
        for (auto& c : grains)
            if (! c.active) { g = &c; break; }
        if (g == nullptr) return;

        const float st = std::clamp (p.pitch, 0.0f, 12.0f) * (rng.uni() * 2.0f - 1.0f);
        const double ratio = std::exp2 ((double) st / 12.0);
        // so weit zurück starten, dass das Grain den Schreibkopf nie überholt
        const double minBack = (double) grainLen * std::max (0.0, ratio - 1.0) + 64.0;
        double spray = (double) rng.uni() * std::clamp (p.spray, 0.0f, 1.0f) * 0.3 * sr;
        double back = minBack + spray;
        if (p.sync && syncStep > 16.0)
        {
            // SYNC: große Versätze rasten auf 1/16 ein (Echos im Raster), dazu immer eine kleine zufällige
            // Streuung (bis 3..13 ms), damit die Grains nach Textur klingen und nicht nach Kammfilter
            const double snapped = std::round (spray / syncStep) * syncStep;
            const double jitter = (double) rng.uni() * (0.003 + 0.010 * std::clamp (p.spray, 0.0f, 1.0f)) * sr;
            back = minBack + snapped + jitter;
        }
        double pos = (double) write - back;
        while (pos < 0.0) pos += size;

        const float pan = (rng.uni() * 2.0f - 1.0f) * 0.5f;   // ±50 %
        g->active = true;
        g->pos = pos;
        g->ratio = ratio;
        g->age = 0;
        g->len = grainLen;
        g->panL = std::min (1.0f, 1.0f - pan);
        g->panR = std::min (1.0f, 1.0f + pan);
    }

    float read (int ch, double pos) const
    {
        const int i = (int) pos;
        const float t = (float) (pos - (double) i);
        const int i0 = i % size, i1 = (i + 1) % size;
        return buf[ch][(size_t) i0] + (buf[ch][(size_t) i1] - buf[ch][(size_t) i0]) * t;
    }

    double sr = 48000.0;
    int size = 1, write = 0, countdown = 0;
    float wetGain = 0.0f;
    std::vector<float> buf[2];
    std::array<Grain, kMaxGrains> grains;
    Rng rng { 0x6A41ull };
};

} // namespace bsq

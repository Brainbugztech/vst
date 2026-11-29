// Warp-Test: Tempo-Erkennung, REPITCH/STRETCH (Tonhöhe und Raster)
// g++ -std=c++17 -O2 -I../Source warp_test.cpp -o warp_test
#include <cmath>
#include <cstdio>
#include <vector>
#include "dsp/SequenceEngine.h"
#include "dsp/Onsets.h"
#include "dsp/TempoDetect.h"
using namespace bsq;
static int fails = 0;
#define CHECK(c, msg) do { if (! (c)) { std::printf ("FEHLER: %s\n", msg); ++fails; } else std::printf ("ok: %s\n", msg); } while (0)

// Loop mit Hits auf 1/8 bei loopBpm, Ton mit fester Frequenz in jedem Hit
static std::vector<float> makeLoop (double sr, double loopBpm, int bars, double freq)
{
    const double beat = 60.0 / loopBpm * sr;
    const int n = (int) (beat * 4 * bars);
    std::vector<float> d ((size_t) n, 0.0f);
    for (int h = 0; h < bars * 8; ++h)
    {
        const int p = (int) (h * beat * 0.5);
        for (int i = 0; i < (int) (beat * 0.45) && p + i < n; ++i)
            d[(size_t) (p + i)] += (float) (0.7 * std::sin (2 * M_PI * freq * i / sr) * std::exp (-i / (beat * 0.12)));
    }
    return d;
}

struct Out { std::vector<float> L; double hz; int onGrid, offGrid; };

static Out render (std::vector<float>& smp, double loopBpm, double hostBpm, int warp, double sr = 48000.0, int note = 60)
{
    auto on = detectOnsets (smp.data(), nullptr, (int) smp.size(), sr);
    SampleView v[kNumSlots];
    v[0].ch[0] = smp.data(); v[0].len = (int) smp.size(); v[0].sampleRate = sr;
    v[0].onsets = on.data(); v[0].numOnsets = (int) on.size(); v[0].bpm = loopBpm;
    EngineParams p;
    p.seq.warp = warp; p.seq.snap = false; p.seq.start = 0.0f; p.seq.reverse = 0.0f; p.seq.density = 1.0f;
    p.seq.lenMin = 8; p.seq.lenMax = 8; p.seq.gate = 1.0f; p.seq.rateIdx = 1;
    SequenceEngine e; e.prepare (sr);
    const int total = (int) (4 * 4 * 60.0 / hostBpm * sr);
    Out o; o.L.assign ((size_t) total, 0.0f);
    std::vector<float> R ((size_t) total);
    double ppq = 0.0;
    for (int pos = 0; pos < total; pos += 256)
    {
        const int n = std::min (256, total - pos);
        Transport tr; tr.bpm = hostBpm; tr.playing = true; tr.hasPpq = true; tr.ppq = ppq;
        NoteEvent ev { 0, note, 1.0f, true, false };
        e.process (o.L.data() + pos, R.data() + pos, n, tr, p, v, &ev, pos == 0 ? 1 : 0);
        ppq += n * hostBpm / 60.0 / sr;
    }
    // Tonhöhe über Nulldurchgänge in lauten Bereichen
    int zc = 0, cnt = 0;
    std::vector<float> env (o.L.size(), 0.0f);
    for (size_t i = 0; i < o.L.size(); ++i)
        for (int k = -60; k <= 60; k += 6)
            if ((long) i + k >= 0 && (size_t) ((long) i + k) < o.L.size()) env[i] = std::max (env[i], std::abs (o.L[(size_t) ((long) i + k)]));
    for (size_t i = 1; i < o.L.size(); ++i)
        if (env[i] > 0.08f) { ++cnt; if ((o.L[i] >= 0) != (o.L[i - 1] >= 0)) ++zc; }
    o.hz = cnt > 0 ? zc / 2.0 / (cnt / sr) : 0.0;
    // Hits gegen das 1/8-Raster des Songs
    const double step = 60.0 / hostBpm * sr * 0.5;
    const int w = 48;
    std::vector<double> en (o.L.size() / w);
    for (size_t k = 0; k < en.size(); ++k) { double a = 0; for (int i = 0; i < w; ++i) a += o.L[k * w + i] * o.L[k * w + i]; en[k] = a; }
    o.onGrid = o.offGrid = 0;
    for (size_t k = 4; k < en.size(); ++k)
    {
        const double prev = (en[k - 1] + en[k - 2] + en[k - 3] + en[k - 4]) / 4;
        if (en[k] > 0.5 && en[k] > prev * 6)
        {
            const double ph = std::fmod (k * w, step);
            const double d = std::min (ph, step - ph) / sr * 1000.0;
            if (d > 6.0) ++o.offGrid; else ++o.onGrid;
            k += 40;
        }
    }
    return o;
}

int main()
{
    const double sr = 48000.0;
    // Tempo-Erkennung
    CHECK (std::abs (bpmFromName ("Drum Loop 140bpm", 3.0) - 140.0) < 0.01, "Name: '140bpm'");
    CHECK (std::abs (bpmFromName ("break_174_BPM", 3.0) - 174.0) < 0.01, "Name: '174_BPM'");
    CHECK (std::abs (bpmFromName ("pad-128", 4.0) - 128.0) < 0.01, "Name: 'pad-128' (lange Datei)");
    CHECK (bpmFromName ("Kick 120", 0.4) == 0.0, "Name: 'Kick 120' als Oneshot ignoriert");
    CHECK (bpmFromName ("Kick 01", 0.4) == 0.0, "Name: 'Kick 01' kein Tempo");
    for (double t : { 95.0, 128.0, 140.0, 174.0 })
    {
        auto loop = makeLoop (sr, t, 2, 300.0);
        auto on = detectOnsets (loop.data(), nullptr, (int) loop.size(), sr);
        const double b = bpmFromAudio (on, (int) loop.size(), sr);
        std::printf ("   Loop %.0f BPM -> erkannt %.2f\n", t, b);
        CHECK (std::abs (b - t) < 0.5, "Tempo aus dem Audio erkannt");
    }
    {
        std::vector<float> shot ((size_t) (0.4 * sr));
        for (size_t i = 0; i < shot.size(); ++i) shot[i] = (float) (std::sin (i * 0.02) * std::exp (-i / 5000.0));
        auto on = detectOnsets (shot.data(), nullptr, (int) shot.size(), sr);
        CHECK (bpmFromAudio (on, (int) shot.size(), sr) == 0.0, "Oneshot -> 1-SHOT");
    }

    // Warp: Loop mit 110 BPM in einem 140-BPM-Song
    auto loop = makeLoop (sr, 110.0, 2, 300.0);
    auto off = render (loop, 110.0, 140.0, 0);
    auto rep = render (loop, 110.0, 140.0, 1);
    auto str = render (loop, 110.0, 140.0, 2);
    std::printf ("   OFF:     %.0f Hz, Hits im Raster %d, daneben %d\n", off.hz, off.onGrid, off.offGrid);
    std::printf ("   REPITCH: %.0f Hz, Hits im Raster %d, daneben %d\n", rep.hz, rep.onGrid, rep.offGrid);
    std::printf ("   STRETCH: %.0f Hz, Hits im Raster %d, daneben %d\n", str.hz, str.onGrid, str.offGrid);
    CHECK (off.offGrid > 3, "OFF: Loop läuft neben dem Songraster (wie erwartet)");
    CHECK (rep.offGrid == 0 && rep.onGrid > 10, "REPITCH: alle Hits im Songraster");
    CHECK (std::abs (rep.hz - 300.0 * 140.0 / 110.0) < 25.0, "REPITCH: Tonhöhe geht mit (höher)");
    CHECK (str.offGrid == 0 && str.onGrid > 10, "STRETCH: alle Hits im Songraster");
    CHECK (std::abs (str.hz - 300.0) < 20.0, "STRETCH: Tonhöhe bleibt");
    float pk = 0.0f; bool fin = true;
    for (auto x : str.L) { pk = std::max (pk, std::abs (x)); fin = fin && std::isfinite (x); }
    CHECK (fin && pk <= 1.0f, "STRETCH: stabil");

    // langsamer Song (Loop 140 in 100): Stretch dehnt
    auto loop2 = makeLoop (sr, 140.0, 2, 300.0);
    auto s2 = render (loop2, 140.0, 100.0, 2);
    std::printf ("   STRETCH 140->100: %.0f Hz, Hits im Raster %d, daneben %d\n", s2.hz, s2.onGrid, s2.offGrid);
    CHECK (s2.offGrid == 0 && std::abs (s2.hz - 300.0) < 20.0, "STRETCH langsamer: Raster und Tonhöhe stimmen");

    // MIDI-Note +12 im STRETCH: doppelte Tonhöhe, Timing bleibt
    auto s3 = render (loop, 110.0, 140.0, 2, sr, 72);
    std::printf ("   STRETCH Note C4: %.0f Hz, Hits im Raster %d, daneben %d\n", s3.hz, s3.onGrid, s3.offGrid);
    CHECK (s3.offGrid == 0 && std::abs (s3.hz - 600.0) < 40.0, "STRETCH: Note ändert nur die Tonhöhe");

    std::printf ("\n%s (%d Fehler)\n", fails == 0 ? "ALLES OK" : "FEHLER GEFUNDEN", fails);
    return fails == 0 ? 0 : 1;
}

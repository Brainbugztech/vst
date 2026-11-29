// Test der Sequence-Engine ohne JUCE:  g++ -std=c++17 -O2 -I../Source engine_test.cpp -o engine_test
// Prüft: Ton kommt raus, keine NaN/Übersteuerung, gleicher Seed = gleiches Ergebnis, LOCK wiederholt den Takt,
// Repeat ist nur in der Zone am Taktende aktiv, Note-Off stoppt, Spielen ohne Host-Transport.

#include <cmath>
#include <cstdio>
#include <vector>
#include "dsp/SequenceEngine.h"

using namespace bsq;

static int fails = 0;
#define CHECK(c, msg) do { if (! (c)) { std::printf ("FEHLER: %s\n", msg); ++fails; } else std::printf ("ok: %s\n", msg); } while (0)

struct Bank
{
    std::vector<float> data[kNumSlots][2];
    SampleView views[kNumSlots];
    Bank (double sr)
    {
        for (int s = 0; s < kNumSlots; ++s)
        {
            const int n = (int) (sr * (0.3 + 0.15 * s));
            data[s][0].resize ((size_t) n);
            data[s][1].resize ((size_t) n);
            const double f = 110.0 * (s + 1);
            for (int i = 0; i < n; ++i)
            {
                const float v = (float) (0.7 * std::sin (2.0 * M_PI * f * i / sr) * std::exp (-3.0 * i / n));
                data[s][0][(size_t) i] = v;
                data[s][1][(size_t) i] = v * 0.8f;
            }
            views[s].ch[0] = data[s][0].data();
            views[s].ch[1] = data[s][1].data();
            views[s].len = n;
            views[s].sampleRate = sr;
        }
    }
};

struct Run
{
    std::vector<float> L, R;
    std::vector<int> repeatOn;     // pro Block: Repeater aktiv?
    std::vector<double> blockBeat;
    int hits = 0;
};

static Run render (const EngineParams& p, double bars, bool host, int noteOffAtBlock = -1, double sr = 48000.0)
{
    Bank bank (sr);
    SequenceEngine e;
    e.prepare (sr);
    const int bs = 256;
    const double bpm = 128.0;
    const int total = (int) (bars * 4.0 * 60.0 / bpm * sr);
    Run run;
    run.L.assign ((size_t) total, 0.0f);
    run.R.assign ((size_t) total, 0.0f);
    double ppq = 0.0;
    int blk = 0;
    for (int pos = 0; pos < total; pos += bs, ++blk)
    {
        const int n = std::min (bs, total - pos);
        Transport tr;
        tr.bpm = bpm;
        tr.playing = host;
        tr.hasPpq = host;
        tr.ppq = ppq;
        NoteEvent evs[2];
        int ne = 0;
        if (pos == 0) evs[ne++] = NoteEvent { 0, 60, 1.0f, true, false };
        if (blk == noteOffAtBlock) evs[ne++] = NoteEvent { 0, 60, 0.0f, false, false };
        e.process (run.L.data() + pos, run.R.data() + pos, n, tr, p, bank.views, evs, ne);
        run.repeatOn.push_back (e.vizRepeat.load() ? 1 : 0);
        run.blockBeat.push_back (ppq);
        ppq += n * bpm / 60.0 / sr;
    }
    run.hits = e.vizHits.load();
    return run;
}

static double rms (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b && i < v.size(); ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) std::max<size_t> (1, b - a));
}

int main()
{
    const double sr = 48000.0;
    const double samplesPerBar = 4.0 * 60.0 / 128.0 * sr;

    // 1) Grundfunktion
    EngineParams p;
    auto a = render (p, 4, true);
    float peak = 0.0f;
    bool finite = true;
    for (auto x : a.L) { peak = std::max (peak, std::abs (x)); finite = finite && std::isfinite (x); }
    CHECK (finite, "keine NaN/Inf");
    CHECK (peak > 0.05f, "es kommt Ton raus");
    CHECK (peak <= 1.0f, "nicht über 0 dBFS");
    std::printf ("   Schnipsel in 4 Takten: %d, Peak %.3f\n", a.hits, peak);
    CHECK (a.hits >= 16 && a.hits <= 64, "sinnvolle Anzahl Schnipsel (1/16, Länge 1..4)");

    // 2) gleicher Seed = gleiches Ergebnis
    auto b = render (p, 4, true);
    double diff = 0.0;
    for (size_t i = 0; i < a.L.size(); ++i) diff = std::max (diff, (double) std::abs (a.L[i] - b.L[i]));
    CHECK (diff < 1e-6, "gleicher Seed klingt gleich");

    EngineParams p2 = p;
    p2.seq.seed = 77;
    auto c = render (p2, 4, true);
    diff = 0.0;
    for (size_t i = 0; i < a.L.size(); ++i) diff = std::max (diff, (double) std::abs (a.L[i] - c.L[i]));
    CHECK (diff > 0.01, "anderer Seed klingt anders");

    // 3) LOCK: Takt 2 und 3 identisch (Muster 1 Takt)
    EngineParams pl = p;
    pl.seq.lock = true;
    auto d = render (pl, 4, true);
    const size_t B = (size_t) samplesPerBar;
    diff = 0.0;
    for (size_t i = 0; i < B - 64; ++i) diff = std::max (diff, (double) std::abs (d.L[B + i] - d.L[2 * B + i]));
    CHECK (diff < 1e-3, "LOCK wiederholt das Muster jeden Takt");

    // ohne LOCK unterscheiden sich die Takte
    diff = 0.0;
    for (size_t i = 0; i < B - 64; ++i) diff = std::max (diff, (double) std::abs (a.L[B + i] - a.L[2 * B + i]));
    CHECK (diff > 0.01, "ohne LOCK ändert sich jeder Takt");

    // 4) Repeat nur im letzten Viertel
    EngineParams pr = p;
    pr.repeat.on = true;
    auto r = render (pr, 4, true);
    int inZone = 0, outZone = 0;
    for (size_t k = 0; k < r.repeatOn.size(); ++k)
    {
        const double posInBar = std::fmod (r.blockBeat[k], 4.0);
        if (r.repeatOn[k])
        {
            if (posInBar >= 2.99) ++inZone; else ++outZone;
        }
    }
    std::printf ("   Repeat-Blöcke in der Zone: %d, außerhalb: %d\n", inZone, outZone);
    CHECK (inZone > 20 && outZone == 0, "Repeat läuft nur im letzten Viertel des Takts");

    // außerhalb der Zone identisch zum Lauf ohne Repeat
    diff = 0.0;
    for (size_t i = 0; i < (size_t) (samplesPerBar * 0.70); ++i) diff = std::max (diff, (double) std::abs (r.L[i] - a.L[i]));
    CHECK (diff < 1e-6, "vor der Zone unverändert");
    diff = 0.0;
    for (size_t i = (size_t) (samplesPerBar * 0.76); i < B; ++i) diff = std::max (diff, (double) std::abs (r.L[i] - a.L[i]));
    CHECK (diff > 0.001, "in der Zone wird wiederholt");

    // Zone 1/2 und alle 2 Takte
    EngineParams pr2 = pr;
    pr2.repeat.zoneIdx = 2;
    pr2.repeat.everyIdx = 1;
    auto r2 = render (pr2, 4, true);
    int bar1 = 0, bar2 = 0;
    for (size_t k = 0; k < r2.repeatOn.size(); ++k)
    {
        if (! r2.repeatOn[k]) continue;
        const int bar = (int) std::floor (r2.blockBeat[k] / 4.0);
        if (bar % 2 == 0) ++bar1; else ++bar2;
    }
    CHECK (bar1 == 0 && bar2 > 0, "EVERY 2 BARS: nur jeder zweite Takt");

    // AUTO-Rate läuft ohne Probleme
    EngineParams pa = pr;
    pa.repeat.rateIdx = 0;
    auto ra = render (pa, 8, true);
    finite = true;
    peak = 0.0f;
    for (auto x : ra.L) { finite = finite && std::isfinite (x); peak = std::max (peak, std::abs (x)); }
    CHECK (finite && peak <= 1.0f, "AUTO-Repeat stabil");

    // 5) Note-Off stoppt
    auto off = render (p, 2, true, 100);
    const size_t offAt = 100 * 256;
    CHECK (rms (off.L, offAt + 2000, off.L.size()) < 1e-6, "Note-Off: danach Stille");
    CHECK (rms (off.L, 0, offAt) > 0.01, "Note-Off: davor Ton");

    // 6) ohne Host-Transport (Keyboard bei gestopptem Song)
    auto free = render (pr, 2, false);
    CHECK (rms (free.L, 0, free.L.size()) > 0.01, "spielt auch ohne laufenden Song");

    // 7) Klickprüfung: größter Sprung zwischen Samples bleibt im Rahmen
    float maxJump = 0.0f;
    for (size_t i = 1; i < r.L.size(); ++i) maxJump = std::max (maxJump, std::abs (r.L[i] - r.L[i - 1]));
    std::printf ("   größter Sample-Sprung: %.4f\n", maxJump);
    CHECK (maxJump < 0.1f, "keine harten Klicks an Schnittstellen");

    // 8) andere Samplerate (44,1 kHz)
    auto s44 = render (pr, 2, true, -1, 44100.0);
    CHECK (rms (s44.L, 0, s44.L.size()) > 0.01, "läuft bei 44,1 kHz");

    // 9) Grain Engine
    {
        EngineParams pg = p;
        pg.grain.on = true;
        pg.grain.mix = 1.0f;
        pg.grain.pitch = 7.0f;
        pg.grain.spray = 0.8f;
        pg.grain.density = 6.0f;
        auto gr = render (pg, 4, true);
        bool ok = true;
        float pk = 0.0f;
        for (auto x : gr.L) { ok = ok && std::isfinite (x); pk = std::max (pk, std::abs (x)); }
        const double dry = rms (a.L, 0, a.L.size()), wet = rms (gr.L, 0, gr.L.size());
        std::printf ("   Grain: RMS trocken %.3f, Grain %.3f, Peak %.3f\n", dry, wet, pk);
        CHECK (ok && pk <= 1.0f, "Grain: stabil, nicht übersteuert");
        CHECK (wet > dry * 0.4 && wet < dry * 2.0, "Grain: Lautstärke im Rahmen");
        double gd = 0.0;
        for (size_t i = 0; i < a.L.size(); ++i) gd = std::max (gd, (double) std::abs (a.L[i] - gr.L[i]));
        CHECK (gd > 0.01, "Grain: Klang verändert sich");
        for (float sz : { 10.0f, 250.0f })
            for (float de : { 1.0f, 8.0f })
            {
                EngineParams pe = pg;
                pe.grain.sizeMs = sz;
                pe.grain.density = de;
                pe.grain.pitch = 12.0f;
                auto ge = render (pe, 2, true);
                bool fin = true;
                float m = 0.0f;
                for (auto x : ge.L) { fin = fin && std::isfinite (x); m = std::max (m, std::abs (x)); }
                CHECK (fin && m <= 1.0f, "Grain: Extremwerte stabil");
            }
    }

    std::printf ("\n%s (%d Fehler)\n", fails == 0 ? "ALLES OK" : "FEHLER GEFUNDEN", fails);
    return fails == 0 ? 0 : 1;
}

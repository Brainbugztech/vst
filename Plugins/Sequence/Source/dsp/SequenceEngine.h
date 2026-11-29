#pragma once

// Brainbugz Sequence: Engine ohne JUCE.
// Solange eine MIDI-Note gehalten wird, läuft eine Sequenz im Songtempo. An jeder Rastergrenze, an der der
// letzte Schnipsel zu Ende ist, wird ein neuer gewürfelt: welcher Slot, ab wo im Sample, wie lang (in Schritten),
// vorwärts oder rückwärts, oder eine Pause. Die Note transponiert (C3 = 60 = Originaltonhöhe).
// Danach: Grain Engine (Textur), Zonen-Repeater (Wiederholung am Taktende), Output.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include "Params.h"
#include "Rng.h"
#include "ZoneRepeater.h"
#include "GrainEngine.h"

namespace bsq
{

// 4-Punkt-Hermite-Interpolation, damit Repitch nicht matscht
inline float hermite (const float* d, int n, double pos)
{
    const int i = (int) std::floor (pos);
    const float t = (float) (pos - (double) i);
    auto at = [d, n] (int k) { return d[std::clamp (k, 0, n - 1)]; };
    const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}

class SequenceEngine
{
public:
    static constexpr int kVizChops = 64;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        att = std::max (8, (int) std::lround (0.001 * sr));
        rel = std::max (16, (int) std::lround (0.004 * sr));
        steal = std::max (16, (int) std::lround (0.003 * sr));
        edge = std::max (16, (int) std::lround (0.002 * sr));
        grainHop = std::max (64, (int) std::lround (0.040 * sr));
        grainSize = grainHop * 2;
        wsolaRange = std::max (16, (int) std::lround (0.008 * sr));
        transFade = std::max (16, (int) std::lround (0.002 * sr));
        repeater.prepare (sr);
        grain.prepare (sr);
        scopeHop = std::max (16, (int) std::lround (sr * kScopeSeconds / (double) kScopeCols));
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v.active = false;
        numHeld = 0;
        running = false;
        lastStep = kNoStep;
        stepsLeft = 0;
        freeBeat = 0.0;
        expectBeat = std::numeric_limits<double>::quiet_NaN();
        lastSlot = -1;
        repeater.reset();
        grain.reset();
        scopeCount = 0;
        scopeMin = scopeMax = 0.0f;
        for (auto& c : scope) { c.lo.store (0.0f); c.hi.store (0.0f); c.slot.store (-1); }
        vizRunning.store (false);
        vizSlot.store (-1);
        vizRepeat.store (false);
    }

    void process (float* L, float* R, int n, const Transport& tr, const EngineParams& p,
                  const SampleView* views, const NoteEvent* events, int numEvents)
    {
        const double bpm = std::clamp (tr.bpm, 20.0, 999.0);
        curBpm = bpm;
        const double bps = bpm / 60.0 / sr;          // Beats pro Sample
        const double spb = sr * 60.0 / bpm;          // Samples pro Beat
        const double barBeats = tr.beatsPerBar > 0.0 ? tr.beatsPerBar : 4.0;
        const bool hostDriven = tr.playing && tr.hasPpq;
        const double stepBeats = kRateBeats[std::clamp (p.seq.rateIdx, 0, 4)];
        const long long patSteps = std::max (1LL, (long long) std::llround (kPatternBars[std::clamp (p.seq.patternIdx, 0, 2)] * barBeats / stepBeats));
        const float outGain = std::pow (10.0f, std::clamp (p.outDb, -24.0f, 12.0f) / 20.0f);

        // Sprung im Host-Transport (Loop, Locator): neu ansetzen
        bool jumped = false;
        if (hostDriven)
        {
            if (! std::isnan (expectBeat) && std::abs (tr.ppq - expectBeat) > 0.01)
                jumped = true;
            expectBeat = tr.ppq + (double) n * bps;
        }
        else
            expectBeat = std::numeric_limits<double>::quiet_NaN();

        int ev = 0;
        double beat = 0.0;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEvents && events[ev].offset <= i)
                handleEvent (events[ev++], hostDriven);

            beat = hostDriven ? tr.ppq + (double) i * bps : freeBeat;
            if (! hostDriven)
                freeBeat += bps;

            if (running)
            {
                const long long step = (long long) std::floor (beat / stepBeats + 1e-7);
                const long long inPat = ((step % patSteps) + patSteps) % patSteps;

                if (retrigger)
                {
                    retrigger = false;
                    startChop (step, inPat, p, views, stepBeats, spb, firstChop);
                    firstChop = false;
                }
                else if (step != lastStep)
                {
                    --stepsLeft;
                    const bool forced = jumped || lastStep == kNoStep || step != lastStep + 1
                                        || (p.seq.lock && inPat == 0);
                    if (stepsLeft <= 0 || forced)
                        startChop (step, inPat, p, views, stepBeats, spb, false);
                    jumped = false;
                }
                lastStep = step;
            }

            float l = 0.0f, r = 0.0f;
            for (auto& v : voices)
                if (v.active)
                    renderVoice (v, views, l, r);

            grain.process (l, r, p.grain, spb * 0.25);
            repeater.process (l, r, beat, barBeats, spb, p.repeat, p.seq.seed, running);

            l = safety (l * outGain);
            r = safety (r * outGain);
            L[i] = l;
            R[i] = r;

            // Anzeige: laufende Wellenform (4 s) und Pegel
            const float m = 0.5f * (l + r);
            scopeMin = std::min (scopeMin, m);
            scopeMax = std::max (scopeMax, m);
            vizFft[(size_t) fftPos].store (m, std::memory_order_relaxed);
            fftPos = (fftPos + 1) & (kFftRing - 1);
            peakL = std::max (peakL, std::abs (l));
            peakR = std::max (peakR, std::abs (r));
            if (++scopeCount >= scopeHop)
            {
                const int w = vizScopeWrite.load (std::memory_order_relaxed);
                auto& col = scope[(size_t) (w % kScopeCols)];
                col.lo.store (scopeMin, std::memory_order_relaxed);
                col.hi.store (scopeMax, std::memory_order_relaxed);
                col.slot.store (currentSlot(), std::memory_order_relaxed);
                vizScopeWrite.store (w + 1, std::memory_order_release);
                scopeCount = 0;
                scopeMin = scopeMax = 0.0f;
            }
        }
        vizFftWrite.store (fftPos, std::memory_order_release);
        grain.publishViz();
        vizPeakL.store (peakL, std::memory_order_relaxed);
        vizPeakR.store (peakR, std::memory_order_relaxed);
        peakL *= 0.0f;
        peakR *= 0.0f;
        while (ev < numEvents)
            handleEvent (events[ev++], hostDriven);

        // Anzeige
        vizRunning.store (running, std::memory_order_relaxed);
        vizBeat.store (beat, std::memory_order_relaxed);
        vizBarBeats.store ((float) barBeats, std::memory_order_relaxed);
        vizRepeat.store (repeater.isActive(), std::memory_order_relaxed);
        const Voice* cur = nullptr;
        for (auto& v : voices)
            if (v.active && ! v.releasing && (cur == nullptr || v.age < cur->age))
                cur = &v;
        if (cur != nullptr && views[cur->slot].len > 0)
        {
            vizSlot.store (cur->slot, std::memory_order_relaxed);
            vizPos.store ((float) (cur->pos / (double) views[cur->slot].len), std::memory_order_relaxed);
        }
        else
            vizSlot.store (-1, std::memory_order_relaxed);
    }

    // ---- Anzeige (vom Audio-Thread geschrieben, von der Oberfläche gelesen) ----
    struct VizChop
    {
        std::atomic<double> beat { -1.0e9 };
        std::atomic<float>  len { 0.0f };
        std::atomic<int>    slot { -1 };       // -1 = Pause
        std::atomic<float>  start { 0.0f }, end { 0.0f };
        std::atomic<bool>   rev { false };
    };
    std::array<VizChop, kVizChops> vizChops;
    std::atomic<int>    vizChopCount { 0 };
    std::atomic<int>    vizHits { 0 };
    std::atomic<int>    vizSlot { -1 };
    std::atomic<float>  vizPos { 0.0f };
    std::atomic<bool>   vizRunning { false }, vizRepeat { false };
    std::atomic<double> vizBeat { 0.0 };
    std::atomic<float>  vizBarBeats { 4.0f };
    std::atomic<float>  vizPeakL { 0.0f }, vizPeakR { 0.0f };

    // laufende Wellenform: kScopeCols Spalten über kScopeSeconds (Anzeige zeigt 2 s, EXPAND 4 s)
    static constexpr int kScopeCols = 800;
    static constexpr double kScopeSeconds = 4.0;
    struct ScopeCol
    {
        std::atomic<float> lo { 0.0f }, hi { 0.0f };
        std::atomic<int>   slot { -1 };
    };
    std::array<ScopeCol, kScopeCols> scope;
    std::atomic<int> vizScopeWrite { 0 };

    // letzte Ausgangs-Samples (Mono) für den Spektrum-Analyzer im MASTER
    static constexpr int kFftRing = 8192;
    std::array<std::atomic<float>, kFftRing> vizFft {};
    std::atomic<int> vizFftWrite { 0 };   // nächste Schreibposition (0..kFftRing-1)

    GrainEngine grain;

private:
    int currentSlot() const
    {
        const Voice* cur = nullptr;
        for (auto& v : voices)
            if (v.active && ! v.releasing && (cur == nullptr || v.age < cur->age))
                cur = &v;
        return cur != nullptr ? cur->slot : -1;
    }

    static constexpr long long kNoStep = std::numeric_limits<long long>::min();

    // Ein Grain des Time-Stretchers (STRETCH): liest mit Tonhöhen-Geschwindigkeit, Hann-Fenster
    struct Grain
    {
        bool   on = false;
        double pos = 0.0;
        int    age = 0;
        int    fade = 0;   // > 0: wird schnell ausgeblendet (Platz für einen neuen Transienten)
    };

    struct Voice
    {
        bool   active = false, releasing = false;
        int    slot = 0;
        double pos = 0.0, inc = 1.0;      // Zeitachse im Sample (bei STRETCH: Ankerpunkt der Grains)
        int    age = 0, gateLen = 0, relLeft = 0, relLen = 1, delay = 0;
        float  gain = 1.0f;

        // STRETCH (Tempo und Tonhöhe getrennt)
        bool   stretch = false;
        double pInc = 1.0;                // Lesegeschwindigkeit in den Grains (Tonhöhe)
        int    hopLeft = 0;
        std::array<Grain, 6> grains {};
        int    lastGrain = -1;
        int    nextOnset = -1;            // nächster Transient auf der Zeitachse (Index in sv.onsets), -1 = keiner
    };

    void handleEvent (const NoteEvent& e, bool hostDriven)
    {
        if (e.allOff)
        {
            numHeld = 0;
            stopRunning();
            return;
        }
        if (e.on)
        {
            // Note merken (letzte Note gewinnt)
            removeHeld (e.note);
            if (numHeld < (int) held.size())
                held[(size_t) numHeld++] = e.note;
            curNote = e.note;
            curVel = std::clamp (e.vel, 0.0f, 1.0f);
            if (! running)
            {
                running = true;
                firstChop = true;
                lastStep = kNoStep;
                stepsLeft = 0;
                if (! hostDriven)
                    freeBeat = 0.0;   // ohne Host-Transport beginnt der Takt mit der Note
            }
            retrigger = true;         // jede neue Note setzt sofort einen frischen Schnipsel
        }
        else
        {
            removeHeld (e.note);
            if (numHeld > 0)
                curNote = held[(size_t) numHeld - 1];
            else
                stopRunning();
        }
    }

    void removeHeld (int note)
    {
        int w = 0;
        for (int i = 0; i < numHeld; ++i)
            if (held[(size_t) i] != note)
                held[(size_t) w++] = held[(size_t) i];
        numHeld = w;
    }

    void stopRunning()
    {
        running = false;
        retrigger = false;
        lastStep = kNoStep;
        for (auto& v : voices)
            releaseVoice (v, rel * 2);
    }

    void releaseVoice (Voice& v, int len)
    {
        if (! v.active) return;
        if (v.delay > 0)
        {
            v.active = false;   // hat noch nicht geklungen (wartender Rückwärts-Schnipsel)
            return;
        }
        if (v.releasing)
        {
            // schneller ausblenden, ohne dass die Lautstärke springt
            if (len < v.relLeft)
            {
                v.relLen = std::max (1, (int) ((double) v.relLen * (double) len / (double) v.relLeft));
                v.relLeft = len;
            }
            return;
        }
        v.releasing = true;
        v.relLen = std::max (1, len);
        v.relLeft = v.relLen;
    }

    void startChop (long long step, long long inPat, const EngineParams& p, const SampleView* views,
                    double stepBeats, double spb, bool first)
    {
        const auto& sp = p.seq;
        const uint64_t base = static_cast<uint64_t> (sp.seed + 1) * uint64_t { 0x2545F4914F6CDD1D }
                              + static_cast<uint64_t> (std::clamp (sp.patternSlot, 0, 3)) * uint64_t { 0x9E3779B97F4A7C15 };
        const uint64_t key = sp.lock ? hashCombine (base, (uint64_t) inPat)
                                     : hashCombine (base ^ 0x77ull, (uint64_t) step);
        Rng rng (key);

        // feste Reihenfolge der Zufallszahlen, damit gleiche Seeds immer gleich klingen
        const int lo = std::clamp (std::min (sp.lenMin, sp.lenMax), 1, 8);
        const int hi = std::clamp (std::max (sp.lenMin, sp.lenMax), 1, 8);
        const int len = rng.range (lo, hi);
        const float uDensity = rng.uni();
        const float uSlot = rng.uni();
        const float uAvoid = rng.uni();
        const float uSlot2 = rng.uni();
        const float uStart = rng.uni();
        const float uRev = rng.uni();

        stepsLeft = len;

        int avail[kNumSlots];
        int count = 0;
        for (int s = 0; s < kNumSlots; ++s)
            if (p.slot[s].on && views[s].len >= 16)
                avail[count++] = s;

        const bool play = count > 0 && (first || uDensity < std::clamp (sp.density, 0.0f, 1.0f));

        // laufenden Schnipsel kurz ausblenden
        for (auto& v : voices)
            releaseVoice (v, steal);

        const double beatStart = (double) step * stepBeats;
        if (! play)
        {
            pushViz (beatStart, len * stepBeats, -1, 0.0f, 0.0f, false);
            return;
        }

        int idx = std::min (count - 1, (int) (uSlot * (float) count));
        if (count > 1 && avail[idx] == lastSlot && uAvoid < 0.6f)
            idx = (idx + 1 + std::min (count - 2, (int) (uSlot2 * (float) (count - 1)))) % count;
        const int slot = avail[idx];
        lastSlot = slot;

        const auto& sv = views[slot];
        const auto& slp = p.slot[slot];
        const float range = std::clamp (sp.start, 0.0f, 1.0f);
        const float offs = std::clamp (slp.start, 0.0f, 0.95f);
        double snapLimit = -1.0;   // Länge bis zum nächsten Transienten (Sample-Samples), -1 = keine Grenze
        float startFrac = std::min (0.97f, offs + std::floor (uStart * range * (1.0f - offs) * 64.0f) / 64.0f);
        if (sp.snap && sv.onsets != nullptr && sv.numOnsets > 0)
        {
            // nur Transienten im erlaubten Bereich [offs, offs + range * (1 - offs)] als Startpunkt
            const double rangeLo = (double) offs * sv.len;
            const double rangeHi = ((double) offs + (double) range * (1.0 - offs)) * sv.len;
            int firstOn = -1, countOn = 0;
            for (int k = 0; k < sv.numOnsets; ++k)
            {
                const double o = (double) sv.onsets[k];
                if (o < rangeLo - 1.0) continue;
                if (o > rangeHi + 1.0) break;
                if (firstOn < 0) firstOn = k;
                ++countOn;
            }
            int pick = -1;
            if (countOn > 0)
                pick = firstOn + std::min (countOn - 1, (int) (uStart * (float) countOn));
            else
                for (int k = 0; k < sv.numOnsets; ++k)
                    if ((double) sv.onsets[k] >= rangeLo) { pick = k; break; }   // nächster Transient hinter STRT
            if (pick >= 0)
            {
                startFrac = std::min (0.97f, (float) ((double) sv.onsets[pick] / (double) sv.len));
                // nur dieser eine Hit: der Schnipsel endet vor dem nächsten Transienten im Sample,
                // sonst würden Hits aus dem Sample zwischen die Rasterlinien fallen
                if (pick + 1 < sv.numOnsets)
                    snapLimit = (double) (sv.onsets[pick + 1] - sv.onsets[pick]);
            }
        }
        const bool rev = uRev < std::clamp (sp.reverse, 0.0f, 1.0f);

        const double semis = (double) (curNote - 60) + (double) std::clamp (slp.tune, -24.0f, 24.0f);
        const double pitch = std::exp2 (semis / 12.0);
        const double srRatio = sv.sampleRate / sr;
        // WARP: Samples mit Tempo laufen im Songtempo (REPITCH = schneller/langsamer mit Tonhöhe, STRETCH = Tonhöhe bleibt)
        const bool canWarp = sp.warp > 0 && sv.bpm > 1.0;
        const double warpRatio = canWarp ? std::clamp (curBpm / sv.bpm, 0.25, 4.0) : 1.0;
        const bool stretch = canWarp && sp.warp == 2;
        const double speed = stretch ? srRatio * warpRatio                // Zeitachse
                                     : pitch * srRatio * warpRatio;      // klassisch: Zeit und Tonhöhe gekoppelt
        const double durS = (double) len * stepBeats * spb;
        const double gate = std::clamp ((double) sp.gate, 0.1, 1.0);
        const double startS = (double) startFrac * (double) (sv.len - 1);
        double span = durS * gate * speed;
        if (snapLimit > 0.0)
            span = std::min (span, std::max (64.0, snapLimit - (double) rel * speed));

        Voice* v = nullptr;
        for (auto& c : voices)
            if (! c.active) { v = &c; break; }
        if (v == nullptr)
        {
            // alle belegt: die älteste ausklingende Stimme nehmen
            for (auto& c : voices)
                if (v == nullptr || c.age > v->age) v = &c;
        }

        v->active = true;
        v->releasing = false;
        v->slot = slot;
        v->age = 0;
        v->delay = 0;
        const double playS = span / speed;   // so lange klingt der Schnipsel (Ausgabe-Samples)
        v->gateLen = std::max (att + rel, (int) playS - (snapLimit > 0.0 ? 0 : rel));
        if (rev)
        {
            // Rückwärts: der Anfang wird verzögert, damit der Transient genau auf dem nächsten Step landet
            v->delay = std::max (0, (int) (durS - playS));
            v->gateLen = std::max (att + rel, (int) playS);
        }
        v->gain = std::clamp (slp.level, 0.0f, 1.5f) * (0.2f + 0.8f * curVel);
        if (rev)
        {
            v->pos = std::min ((double) sv.len - 2.0, startS + span);
            v->inc = -speed;
        }
        else
        {
            v->pos = startS;
            v->inc = speed;
        }
        v->stretch = stretch;
        if (stretch)
        {
            v->pInc = (rev ? -1.0 : 1.0) * pitch * srRatio;
            // erstes Grain beginnt mit voller Lautstärke (Anschlag bleibt unverändert),
            // gleichzeitig startet das erste normale Grain an derselben Stelle
            for (auto& gr : v->grains) gr.on = false;
            v->grains[0] = { true, v->pos, grainHop, 0 };
            v->lastGrain = 0;
            v->hopLeft = 0;
            // Transienten im Sample werden beim Stretchen exakt neu angesetzt (nur vorwärts)
            v->nextOnset = -1;
            if (! rev && sv.onsets != nullptr)
                for (int k = 0; k < sv.numOnsets; ++k)
                    if ((double) sv.onsets[k] > v->pos + 1.0) { v->nextOnset = k; break; }
        }

        const float endFrac = (float) std::clamp ((startS + (rev ? 0.0 : span)) / (double) sv.len, 0.0, 1.0);
        const float a = rev ? (float) std::clamp (startS / (double) sv.len, 0.0, 1.0) : startFrac;
        const float b = rev ? (float) std::clamp ((startS + span) / (double) sv.len, 0.0, 1.0) : endFrac;
        pushViz (beatStart, len * stepBeats, slot, a, b, rev);
        vizHits.fetch_add (1, std::memory_order_relaxed);
    }

    void renderVoice (Voice& v, const SampleView* views, float& outL, float& outR)
    {
        const auto& sv = views[v.slot];
        if (sv.len < 16 || sv.ch[0] == nullptr || v.pos < 0.0 || v.pos > (double) (sv.len - 1))
        {
            v.active = false;
            return;
        }

        if (v.delay > 0)
        {
            --v.delay;   // Rückwärts-Schnipsel: kurz warten, damit er auf dem Step endet
            return;
        }

        float env = std::min (1.0f, (float) v.age / (float) att);

        if (! v.releasing && v.age >= v.gateLen)
            releaseVoice (v, rel);
        if (v.releasing)
        {
            env *= (float) v.relLeft / (float) v.relLen;
            if (--v.relLeft <= 0)
                v.active = false;
        }

        // Sample-Ende sanft erreichen
        const double remain = v.inc > 0.0 ? ((double) (sv.len - 1) - v.pos) / v.inc : v.pos / -v.inc;
        if (remain < (double) edge)
            env *= (float) std::max (0.0, remain / (double) edge);

        float sl, sr2;
        if (v.stretch)
            stretchSample (v, sv, sl, sr2);
        else
        {
            sl = hermite (sv.ch[0], sv.len, v.pos);
            sr2 = sv.ch[1] != nullptr ? hermite (sv.ch[1], sv.len, v.pos) : sl;
        }
        outL += sl * env * v.gain;
        outR += sr2 * env * v.gain;

        v.pos += v.inc;
        ++v.age;
    }

    // ---- STRETCH: überlappende Grains (50 %), Hann-Fenster, WSOLA-Ausrichtung gegen Phasen-Matsch ----
    void stretchSample (Voice& v, const SampleView& sv, float& outL, float& outR)
    {
        // Zeitachse erreicht einen Transienten: alte Grains schnell ausblenden, Hit exakt und ungestreckt ansetzen
        if (v.nextOnset >= 0 && v.nextOnset < sv.numOnsets && v.pos >= (double) sv.onsets[v.nextOnset])
        {
            for (auto& gr : v.grains)
                if (gr.on && gr.fade == 0) gr.fade = transFade;
            int idx = -1;
            for (int k = 0; k < (int) v.grains.size(); ++k)
                if (! v.grains[(size_t) k].on) { idx = k; break; }
            if (idx >= 0)
            {
                v.grains[(size_t) idx] = { true, (double) sv.onsets[v.nextOnset], grainHop, 0 };
                v.lastGrain = idx;
                v.pos = (double) sv.onsets[v.nextOnset];
                v.hopLeft = 0;
            }
            ++v.nextOnset;
            if (v.nextOnset >= sv.numOnsets) v.nextOnset = -1;
        }

        if (--v.hopLeft < 0)
        {
            startGrain (v, sv);
            v.hopLeft = grainHop - 1;
        }
        outL = outR = 0.0f;
        const double twoPiOverG = 6.283185307179586 / (double) grainSize;
        for (auto& gr : v.grains)
        {
            if (! gr.on) continue;
            float w = (float) (0.5 - 0.5 * std::cos (twoPiOverG * (double) gr.age));
            // kein Vorab-Echo: ein Grain darf nicht in den nächsten Transienten hineinlesen
            if (gr.fade == 0 && v.nextOnset >= 0 && v.nextOnset < sv.numOnsets
                && gr.pos + (double) transFade * v.pInc >= (double) sv.onsets[v.nextOnset])
                gr.fade = transFade;
            if (gr.fade > 0)
            {
                w *= (float) gr.fade / (float) transFade;
                if (--gr.fade <= 0) { gr.on = false; continue; }
            }
            if (gr.pos >= 0.0 && gr.pos <= (double) (sv.len - 1))
            {
                const float a = hermite (sv.ch[0], sv.len, gr.pos);
                outL += a * w;
                outR += (sv.ch[1] != nullptr ? hermite (sv.ch[1], sv.len, gr.pos) : a) * w;
            }
            gr.pos += v.pInc;
            if (++gr.age >= grainSize)
                gr.on = false;
        }
    }

    void startGrain (Voice& v, const SampleView& sv)
    {
        int slotIdx = -1;
        for (int k = 0; k < (int) v.grains.size(); ++k)
            if (! v.grains[(size_t) k].on) { slotIdx = k; break; }
        if (slotIdx < 0) return;

        double target = v.pos;
        // WSOLA: Startpunkt so verschieben, dass das neue Grain zur Fortsetzung des letzten passt
        const auto& lg = v.grains[(size_t) std::max (0, v.lastGrain)];
        // direkt nach einem Anschlag-Grain (age == grainHop, gleiche Stelle) nicht verschieben
        if (v.lastGrain >= 0 && lg.on && lg.fade == 0 && std::abs (lg.pos - v.pos) > 1.0)
        {
            const auto& prev = v.grains[(size_t) v.lastGrain];
            const int n = std::min (grainHop, 512);
            double best = -1.0e30;
            double bestOff = 0.0;
            const double dir = v.pInc >= 0.0 ? 1.0 : -1.0;
            for (int off = -wsolaRange; off <= wsolaRange; off += 2)
            {
                double c = 0.0;
                for (int k = 0; k < n; k += 4)
                {
                    const double pa = prev.pos + (double) k * v.pInc;
                    const double pb = target + (double) off * dir + (double) k * v.pInc;
                    const int ia = (int) pa, ib = (int) pb;
                    if (ia < 0 || ib < 0 || ia >= sv.len || ib >= sv.len) continue;
                    c += (double) sv.ch[0][ia] * (double) sv.ch[0][ib];
                }
                if (c > best) { best = c; bestOff = (double) off * dir; }
            }
            target += bestOff;
        }
        v.grains[(size_t) slotIdx] = { true, target, 0, 0 };
        v.lastGrain = slotIdx;
    }

    void pushViz (double beat, double len, int slot, float a, float b, bool rev)
    {
        const int w = vizChopCount.load (std::memory_order_relaxed);
        auto& c = vizChops[(size_t) (w % kVizChops)];
        c.beat.store (beat, std::memory_order_relaxed);
        c.len.store ((float) len, std::memory_order_relaxed);
        c.slot.store (slot, std::memory_order_relaxed);
        c.start.store (a, std::memory_order_relaxed);
        c.end.store (b, std::memory_order_relaxed);
        c.rev.store (rev, std::memory_order_relaxed);
        vizChopCount.store (w + 1, std::memory_order_release);
    }

    // weiche Begrenzung erst ab 0,9 (darunter unverändert)
    static float safety (float x)
    {
        const float a = std::abs (x);
        if (a <= 0.9f) return x;
        const float y = 0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f);
        return x < 0.0f ? -y : y;
    }

    double sr = 48000.0, curBpm = 120.0;
    int att = 48, rel = 192, steal = 144, edge = 96;
    int grainSize = 3840, grainHop = 1920, wsolaRange = 384;   // STRETCH: 80 ms Grains, 40 ms Abstand, ±8 ms Suche
    int transFade = 96;                                         // 2 ms Ausblenden vor einem neuen Transienten

    std::array<Voice, 4> voices;
    std::array<int, 16> held {};
    int numHeld = 0, curNote = 60;
    float curVel = 1.0f;
    bool running = false, retrigger = false, firstChop = false;
    long long lastStep = kNoStep;
    int stepsLeft = 0, lastSlot = -1;
    double freeBeat = 0.0, expectBeat = 0.0;

    ZoneRepeater repeater;
    int scopeHop = 240, scopeCount = 0, fftPos = 0;
    float scopeMin = 0.0f, scopeMax = 0.0f, peakL = 0.0f, peakR = 0.0f;
};

} // namespace bsq

#pragma once

// Repeat im Livecut-Stil, aber dezent und nur am Taktende:
// In der Zone (z. B. letztes Viertel des Takts) wird die erste Einheit (z. B. 1/16) normal gespielt und
// dabei aufgenommen, danach bis zum Taktende wiederholt. Jede Wiederholung wird etwas leiser (Decay).
// Bei Rate AUTO wird pro Zone zufällig eine Einheit gewählt, manchmal mit Beschleunigung (Roll).

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include "Params.h"
#include "Rng.h"

namespace bsq
{

class ZoneRepeater
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        capSize = (int) (sr * 2.5) + 8;   // reicht für 1/8 bei sehr langsamen Tempi
        cap[0].assign ((size_t) capSize, 0.0f);
        cap[1].assign ((size_t) capSize, 0.0f);
        fade = std::max (16, (int) std::lround (0.0015 * sr));
        reset();
    }

    void reset()
    {
        state = Idle;
        lastEventBar = std::numeric_limits<long long>::min();
        liveGain = 1.0f;
    }

    bool isActive() const { return state != Idle; }
    float currentUnitBeats() const { return (float) unitBeats; }

    void process (float& l, float& r, double beat, double barBeats, double spb,
                  const RepeatParams& p, int seed, bool running)
    {
        if (! p.on || ! running || barBeats <= 0.0)
        {
            stop();
            lastEventBar = std::numeric_limits<long long>::min();
            rampLive (l, r);
            return;
        }

        const long long barIdx = (long long) std::floor (beat / barBeats + 1e-9);
        const double posInBar = beat - (double) barIdx * barBeats;
        const double zoneBeats = barBeats * kZoneFrac[std::clamp (p.zoneIdx, 0, 2)];
        const double zoneStart = barBeats - zoneBeats;
        const long long every = kEveryBars[std::clamp (p.everyIdx, 0, 2)];
        const bool eventBar = (((barIdx + 1) % every) + every) % every == 0;
        const bool inZone = eventBar && posInBar >= zoneStart - 1e-9;

        // Zone vorbei oder Sprung im Transport: zurück zum Live-Signal
        if (state != Idle && (barIdx != eventBarIdx || ! inZone))
            stop();

        if (state == Idle && inZone && barIdx != lastEventBar)
        {
            lastEventBar = barIdx;
            const uint64_t key = hashCombine (static_cast<uint64_t> (seed + 1) * uint64_t { 0x9E37 } ^ uint64_t { 0x5E9 }, static_cast<uint64_t> (barIdx));
            if (hash01 (key) < std::clamp (p.chance, 0.0f, 1.0f))
            {
                accel = false;
                if (p.rateIdx <= 0)
                {
                    // AUTO: meist 1/16, manchmal 1/8, 1/16T oder 1/32, ab und zu mit Roll
                    static constexpr double opts[6] { 0.25, 0.25, 0.5, 1.0 / 6.0, 0.125, 0.25 };
                    unitBeats = opts[(int) (hash01 (key ^ 0xA1ull) * 5.999f)];
                    accel = hash01 (key ^ 0xB2ull) < 0.3f;
                }
                else
                    unitBeats = kRepeatBeats[std::clamp (p.rateIdx, 1, 4)];

                // mindestens eine Wiederholung muss in die Zone passen
                const double remaining = barBeats - posInBar;
                while (unitBeats > remaining * 0.5 + 1e-9 && unitBeats > 1.0 / 16.0)
                    unitBeats *= 0.5;

                unitLen = std::clamp ((int) std::lround (unitBeats * spb), 8, capSize);
                curLen = unitLen;
                accelAt = accel ? (int) std::lround (remaining * 0.5 * spb) : std::numeric_limits<int>::max();
                eventBarIdx = barIdx;
                state = Capture;
                recPos = 0;
                playPos = 0;
                elapsed = 0;
                k = 0;
            }
        }

        switch (state)
        {
            case Idle:
                rampLive (l, r);
                break;

            case Capture:
                cap[0][(size_t) recPos] = l;
                cap[1][(size_t) recPos] = r;
                if (++recPos >= unitLen)
                {
                    state = Play;
                    playPos = 0;
                    k = 1;
                }
                ++elapsed;
                break;

            case Play:
            {
                if (elapsed >= accelAt && curLen == unitLen && unitLen >= 32)
                {
                    curLen = unitLen / 2;   // Roll: doppelt so schnell
                    playPos = 0;
                }

                const int gateLen = std::max (fade * 2, (int) (0.92 * curLen));
                const float fi = std::min (1.0f, (float) playPos / (float) fade);
                const float fo = std::clamp ((float) (gateLen - playPos) / (float) fade, 0.0f, 1.0f);
                const float d = std::clamp (p.decay, 0.0f, 1.0f) * 0.5f;
                const float g = std::clamp (p.level, 0.0f, 1.0f) * std::pow (1.0f - d, (float) (k - 1));
                const float env = fi * fo * g;
                const int idx = std::min (playPos, recPos - 1);
                // beim Übergang Aufnahme -> erste Wiederholung das Live-Signal weich ausblenden (kein Klick)
                const float liveKeep = (k == 1 && curLen == unitLen) ? 1.0f - fi : 0.0f;
                l = cap[0][(size_t) idx] * env + l * liveKeep;
                r = cap[1][(size_t) idx] * env + r * liveKeep;

                if (++playPos >= curLen)
                {
                    playPos = 0;
                    ++k;
                }
                ++elapsed;
                break;
            }
        }
    }

private:
    enum State { Idle, Capture, Play };

    void stop()
    {
        if (state != Idle)
        {
            state = Idle;
            liveGain = 0.0f;
        }
    }

    void rampLive (float& l, float& r)
    {
        if (liveGain < 1.0f)
        {
            liveGain = std::min (1.0f, liveGain + 1.0f / (float) fade);
            l *= liveGain;
            r *= liveGain;
        }
    }

    double sr = 48000.0;
    int capSize = 0, fade = 72;
    std::vector<float> cap[2];

    State state = Idle;
    long long lastEventBar = std::numeric_limits<long long>::min();
    long long eventBarIdx = 0;
    double unitBeats = 0.25;
    bool accel = false;
    int unitLen = 0, curLen = 0, recPos = 0, playPos = 0, elapsed = 0, accelAt = 0, k = 0;
    float liveGain = 1.0f;
};

} // namespace bsq

#pragma once
// =============================================================================
//  Highalyzer – Lautheits-Kern (ohne JUCE, echtzeitfest, keine Allokation im Audio-Thread)
//  Lautheit nach ITU-R BS.1770-4 / EBU R128:
//    - K-Filter (High-Shelf + Hochpass), fuer jede Samplerate berechnet
//    - Momentary (400 ms), Short-term (3 s), Integrated (Gating -70 / -10 LU)
//    - Loudness Range (LRA, EBU Tech 3342: -70 / -20 LU, 10.–95. Perzentil)
//    - True Peak: 4-fach Oversampling (polyphasiger FIR)
// =============================================================================
#include <array>
#include <cmath>
#include <cstring>
#include <algorithm>

namespace hz
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxCh = 2;

inline double energyToLufs (double e) { return e > 0.0 ? -0.691 + 10.0 * std::log10 (e) : -200.0; }
inline double lufsToEnergy (double l) { return std::pow (10.0, (l + 0.691) / 10.0); }
inline float  gainToDb (float g)      { return g > 1.0e-9f ? 20.0f * std::log10 (g) : -180.0f; }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;
    inline double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

/** Histogramm 0.1-dB-Raster von -70 bis +30 LUFS (fuer Integrated und LRA ohne Speicherwachstum) */
struct LoudnessHistogram
{
    static constexpr int kBins = 1000;
    std::array<unsigned, kBins> counts {};
    unsigned total = 0;

    void clear() { counts.fill (0); total = 0; }
    static double binLufs (int i) { return -70.0 + (i + 0.5) * 0.1; }
    void add (double lufs)
    {
        if (lufs < -70.0) return;                         // absolutes Gate
        const int i = std::clamp ((int) ((lufs + 70.0) * 10.0), 0, kBins - 1);
        ++counts[(size_t) i]; ++total;
    }

    /** Integrated nach BS.1770 (relatives Gate -10 LU). -200 = noch kein Wert */
    double integrated() const
    {
        if (total == 0) return -200.0;
        double sum = 0;
        for (int i = 0; i < kBins; ++i) if (counts[(size_t) i]) sum += counts[(size_t) i] * lufsToEnergy (binLufs (i));
        const double rel = energyToLufs (sum / total) - 10.0;
        double s2 = 0; unsigned n2 = 0;
        for (int i = 0; i < kBins; ++i)
            if (counts[(size_t) i] && binLufs (i) >= rel) { s2 += counts[(size_t) i] * lufsToEnergy (binLufs (i)); n2 += counts[(size_t) i]; }
        return n2 ? energyToLufs (s2 / n2) : -200.0;
    }

    /** LRA nach EBU Tech 3342 (relatives Gate -20 LU, 10.–95. Perzentil). -1 = noch kein Wert */
    double range() const
    {
        if (total < 10) return -1.0;
        double sum = 0;
        for (int i = 0; i < kBins; ++i) if (counts[(size_t) i]) sum += counts[(size_t) i] * lufsToEnergy (binLufs (i));
        const double rel = energyToLufs (sum / total) - 20.0;
        const int first = std::clamp ((int) std::ceil ((rel + 70.0) * 10.0 - 0.5), 0, kBins - 1);
        unsigned n = 0;
        for (int i = first; i < kBins; ++i) n += counts[(size_t) i];
        if (n < 2) return 0.0;
        auto percentile = [&] (double p)
        {
            const double target = p * (n - 1);
            unsigned acc = 0;
            for (int i = first; i < kBins; ++i)
            {
                acc += counts[(size_t) i];
                if (acc > target) return binLufs (i);
            }
            return binLufs (kBins - 1);
        };
        return std::max (0.0, percentile (0.95) - percentile (0.10));
    }
};

/** 4x True-Peak-Detektor (48 Taps, 12 pro Phase, Kaiser-gefensterter Sinc) */
struct TruePeak
{
    static constexpr int kPhases = 4, kTapsPerPhase = 12, kTaps = kPhases * kTapsPerPhase;
    std::array<std::array<float, kTapsPerPhase>, kPhases> coef {};
    std::array<std::array<float, kTapsPerPhase * 2>, kMaxCh> hist {};
    std::array<int, kMaxCh> pos {};

    static double besselI0 (double x)
    {
        double s = 1, t = 1;
        for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
        return s;
    }

    TruePeak()
    {
        const double beta = 6.0, c = (kTaps - 1) * 0.5;
        for (int n = 0; n < kTaps; ++n)
        {
            const double x = (n - c) / kPhases;
            const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (kPi * x) / (kPi * x);
            const double r = (n - c) / c;
            const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
            coef[(size_t) (n % kPhases)][(size_t) (n / kPhases)] = (float) (sinc * w);
        }
        reset();
    }
    void reset() { for (auto& h : hist) h.fill (0.0f); pos.fill (0); }

    /** liefert den groessten Betrag der 4 interpolierten Werte (inkl. Original) */
    inline float process (int ch, float x)
    {
        auto& h = hist[(size_t) ch];
        int& p = pos[(size_t) ch];
        h[(size_t) p] = h[(size_t) (p + kTapsPerPhase)] = x;     // doppelter Ring -> zusammenhaengend lesbar
        p = (p + 1) % kTapsPerPhase;
        const float* d = h.data() + p;                          // aeltestes .. neuestes
        float m = std::abs (x);
        for (int ph = 0; ph < kPhases; ++ph)
        {
            const auto& c = coef[(size_t) ph];
            float acc = 0;
            for (int k = 0; k < kTapsPerPhase; ++k) acc += c[(size_t) k] * d[kTapsPerPhase - 1 - k];
            m = std::max (m, std::abs (acc));
        }
        return m;
    }
};

/** Komplette Lautheitsmessung, Block fuer Block (Audio-Thread) */
class LoudnessMeter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // Stufe 1: High-Shelf (+4 dB ab ~1.7 kHz)
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& f : shelf)
            {
                f.b0 = (Vh + Vb * K / Q + K * K) / a0;
                f.b1 = 2.0 * (K * K - Vh) / a0;
                f.b2 = (Vh - Vb * K / Q + K * K) / a0;
                f.a1 = 2.0 * (K * K - 1.0) / a0;
                f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        // Stufe 2: Hochpass (~38 Hz)
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
            for (auto& f : hp)
            {
                f.b0 = 1.0; f.b1 = -2.0; f.b2 = 1.0;
                f.a1 = 2.0 * (K * K - 1.0) / a0;
                f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        subLen = std::max (1, (int) std::lround (fs * 0.1));
        reset();
    }

    void reset()
    {
        for (auto& f : shelf) f.reset();
        for (auto& f : hp) f.reset();
        tp.reset();
        subAcc = 0; subCount = 0; subFilled = 0; subPos = 0;
        sub.fill (0.0);
        intHist.clear(); lraHist.clear();
        momentary = shortTerm = integrated = -200.0; lra = -1.0;
        tpMax = 0; samplePeakMax = 0; overs = 0;
    }

    /** ch: Anzahl Kanaele (1 oder 2). Mono wird wie ein Kanal gewichtet. */
    void process (const float* const* data, int numCh, int n)
    {
        numCh = std::min (numCh, kMaxCh);
        for (int i = 0; i < n; ++i)
        {
            double e = 0;
            for (int c = 0; c < numCh; ++c)
            {
                float x = data[c][i];
                if (! std::isfinite (x)) x = 0.0f;          // NaN/Inf vom Host nicht in die Filter lassen
                const double y = hp[(size_t) c].process (shelf[(size_t) c].process (x));
                e += y * y;
                const float a = std::abs (x);
                if (a > samplePeakMax) samplePeakMax = a;
                const float t = tp.process (c, x);
                if (t > tpBlock) tpBlock = t;
                if (t > subTp) subTp = t;
            }
            subAcc += e;
            if (++subCount >= subLen) finishSubBlock();
        }
    }

    /** True Peak seit dem letzten Abholen (fuer Anzeige/Columns) */
    float takeBlockTruePeak() { const float t = tpBlock; tpBlock = 0; return t; }

    double momentary = -200, shortTerm = -200, integrated = -200, lra = -1;
    float tpMax = 0, samplePeakMax = 0;
    int overs = 0;           // Anzahl 100-ms-Abschnitte mit True Peak > 0 dBTP

private:
    void finishSubBlock()
    {
        sub[(size_t) subPos] = subAcc / subCount;
        subPos = (subPos + 1) % kSub; subFilled = std::min (subFilled + 1, kSub);
        subAcc = 0; subCount = 0;

        auto meanLast = [&] (int k)
        {
            double s = 0;
            for (int j = 1; j <= k; ++j) s += sub[(size_t) ((subPos - j + kSub) % kSub)];
            return s / k;
        };
        if (subFilled >= 4)
        {
            momentary = energyToLufs (meanLast (4));
            intHist.add (momentary);                 // 400-ms-Bloecke, 75 % Ueberlappung
            integrated = intHist.integrated();
        }
        if (subFilled >= 30)
        {
            shortTerm = energyToLufs (meanLast (30));
            lraHist.add (shortTerm);
            lra = lraHist.range();
        }
        else if (subFilled >= 4)
            shortTerm = energyToLufs (meanLast (subFilled));

        if (subTp > 1.0f) ++overs;
        if (subTp > tpMax) tpMax = subTp;
        subTp = 0;
    }

    static constexpr int kSub = 30;
    double fs = 44100;
    std::array<Biquad, kMaxCh> shelf, hp;
    TruePeak tp;
    int subLen = 4410, subCount = 0, subFilled = 0, subPos = 0;
    double subAcc = 0;
    std::array<double, kSub> sub {};
    LoudnessHistogram intHist, lraHist;
    float tpBlock = 0, subTp = 0;
};
} // namespace hz

#include "Analysis.h"

namespace hz
{
const float kTonalFreqs[kTonalBands] = { 20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630,
                                         800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000,
                                         12500, 16000, 20000 };
const char* const kWidthNames[kWidthBands] = { "Sub", "Bass", "Low Mid", "Mid", "Presence", "Air" };
const float kWidthEdges[kWidthBands + 1]   = { 20, 60, 200, 600, 2500, 8000, 20000 };
const char* const kKeyNames[24] = { "C maj", "C# maj", "D maj", "D# maj", "E maj", "F maj", "F# maj", "G maj", "G# maj", "A maj", "A# maj", "B maj",
                                    "C min", "C# min", "D min", "D# min", "E min", "F min", "F# min", "G min",
                                    "G# min", "A min", "A# min", "B min" };

static inline double coefFor (double seconds, double sr) { return 1.0 - std::exp (-1.0 / (seconds * sr)); }
static inline float powToDb (float p) { return p > 1.0e-20f ? 10.0f * std::log10 (p) : -200.0f; }

juce::String noteName (float freq, int* centsOut)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (freq <= 0.0f) { if (centsOut) *centsOut = 0; return "-"; }
    const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
    const int n = (int) std::lround (midi);
    const int cents = (int) std::lround ((midi - n) * 100.0);
    if (centsOut) *centsOut = cents;
    const int pc = ((n % 12) + 12) % 12;
    const int octave = (int) std::floor (n / 12.0) - 1;
    return juce::String (names[pc]) + juce::String (octave);
}

// -----------------------------------------------------------------------------
static void buildMap (BandMap& map, const std::vector<std::pair<double, double>>& ranges,
                      double sr, int N, bool interpolateNarrow)
{
    const double df = sr / N;
    const int maxBin = N / 2;
    map.bands.assign (ranges.size(), {});
    for (size_t b = 0; b < ranges.size(); ++b)
    {
        const double lo = std::max (0.0, ranges[b].first), hi = std::min (sr * 0.5, ranges[b].second);
        auto& out = map.bands[b];
        if (hi <= lo) { out.push_back ({ std::clamp ((int) std::lround (lo / df), 1, maxBin), 1.0f }); continue; }

        if (interpolateNarrow && (hi - lo) < df)
        {
            const double pos = std::sqrt (lo * hi) / df;           // Bandmitte (geometrisch) in Bins
            const int k0 = std::clamp ((int) std::floor (pos), 1, maxBin);
            const int k1 = std::min (k0 + 1, maxBin);
            const float frac = (float) std::clamp (pos - k0, 0.0, 1.0);
            out.push_back ({ k0, 1.0f - frac });
            if (k1 != k0 && frac > 0) out.push_back ({ k1, frac });
            continue;
        }
        const int kStart = std::max (1, (int) std::floor (lo / df - 0.5));
        const int kEnd   = std::min (maxBin, (int) std::ceil (hi / df + 0.5));
        for (int k = kStart; k <= kEnd; ++k)
        {
            const double a = (k - 0.5) * df, c = (k + 0.5) * df;
            const double ov = std::min (hi, c) - std::max (lo, a);
            if (ov > 0) out.push_back ({ k, (float) (ov / df) });
        }
        if (out.empty()) out.push_back ({ std::clamp ((int) std::lround (std::sqrt (lo * hi) / df), 1, maxBin), 1.0f });
    }
}

void BandMap::build (const std::vector<std::pair<double, double>>& ranges, double sampleRate, int fftSize)
{
    buildMap (*this, ranges, sampleRate, fftSize, false);
}

static std::vector<std::pair<double, double>> tonalRanges()
{
    std::vector<std::pair<double, double>> r;
    for (int b = 0; b < kTonalBands; ++b)
        r.push_back ({ kTonalFreqs[b] * std::pow (2.0, -1.0 / 6.0), kTonalFreqs[b] * std::pow (2.0, 1.0 / 6.0) });
    return r;
}

static std::vector<std::pair<double, double>> widthRanges()
{
    std::vector<std::pair<double, double>> r;
    for (int b = 0; b < kWidthBands; ++b) r.push_back ({ kWidthEdges[b], kWidthEdges[b + 1] });
    return r;
}

void normaliseTonal (std::array<float, kTonalBands>& db)
{
    double s = 0; int n = 0;
    for (int b = 0; b < kTonalBands; ++b)
        if (kTonalFreqs[b] >= 500.0f && kTonalFreqs[b] <= 2000.0f) { s += db[(size_t) b]; ++n; }
    const float off = (float) (s / n);
    for (auto& v : db) v -= off;
}

// -----------------------------------------------------------------------------
const std::vector<GenreProfile>& genreProfiles()
{
    static const std::vector<GenreProfile> profiles = []
    {
        struct Def { const char* name; std::vector<std::pair<float, float>> pts; };
        const std::vector<Def> defs = {
            { "Psytrance", { {20,-4},{31.5f,4},{45,10},{63,11},{80,9},{125,4},{250,1},{500,0},{1000,-1},{2000,-3},{4000,-5.5f},{8000,-8},{12500,-11},{16000,-15},{20000,-24} } },
            { "Hitech",    { {20,-6},{31.5f,2},{50,8},{63,9},{100,6},{200,2},{500,0},{1000,-0.5f},{2000,-2},{4000,-4},{8000,-6},{12500,-9},{16000,-13},{20000,-22} } },
            { "Darkpsy",   { {20,-6},{31.5f,2},{50,8},{63,9},{100,6},{200,2.5f},{500,0.5f},{1000,0},{2000,-1.5f},{4000,-3.5f},{8000,-6},{12500,-9.5f},{16000,-14},{20000,-23} } },
            { "Forest",    { {20,-5},{40,6},{63,9},{125,5},{250,2},{500,0.5f},{1000,-1},{2000,-3.5f},{4000,-6.5f},{8000,-10},{12500,-13},{16000,-17},{20000,-26} } },
            { "Full-On",   { {20,-4},{31.5f,4},{45,10},{63,11},{80,9},{125,4},{250,1},{500,0},{1000,-0.5f},{2000,-2},{4000,-4},{8000,-6.5f},{12500,-9.5f},{16000,-13.5f},{20000,-22} } },
            { "Techno",    { {20,-2},{40,8},{55,11},{80,10},{125,5},{250,1},{500,0},{1000,-1.5f},{2000,-3.5f},{4000,-6},{8000,-9},{12500,-12},{16000,-15},{20000,-24} } },
            { "Rap / Trap",{ {20,2},{31.5f,9},{45,13},{63,12},{100,7},{200,2},{500,0},{1000,-1},{2000,-2.5f},{4000,-4.5f},{8000,-7.5f},{12500,-10.5f},{16000,-14},{20000,-23} } },
        };
        std::vector<GenreProfile> out;
        for (auto& d : defs)
        {
            GenreProfile p { d.name, {}, {} };
            for (int b = 0; b < kTonalBands; ++b)
            {
                const float f = kTonalFreqs[b];
                float v = d.pts.front().second;
                if (f >= d.pts.back().first) v = d.pts.back().second;
                else
                    for (size_t i = 0; i + 1 < d.pts.size(); ++i)
                        if (f >= d.pts[i].first && f <= d.pts[i + 1].first)
                        {
                            const float u = std::log2 (f / d.pts[i].first) / std::log2 (d.pts[i + 1].first / d.pts[i].first);
                            v = d.pts[i].second + u * (d.pts[i + 1].second - d.pts[i].second);
                            break;
                        }
                p.target[(size_t) b] = v;
                float tol = 2.5f;
                if (f < 40) tol += 2.0f; else if (f < 63) tol += 1.0f;
                if (f >= 16000) tol += 3.5f; else if (f >= 10000) tol += 1.5f;
                p.tolerance[(size_t) b] = tol;
            }
            normaliseTonal (p.target);
            out.push_back (p);
        }
        return out;
    }();
    return profiles;
}

int estimateKey (const std::array<double, 12>& chroma, float* confidence)
{
    static const double major[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double sum = 0; for (auto c : chroma) sum += c;
    if (sum <= 1.0e-12) { if (confidence) *confidence = 0; return -1; }

    auto pearson = [&] (const double* prof, int rot)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += chroma[(size_t) i]; my += prof[(i - rot + 12) % 12]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = chroma[(size_t) i] - mx, y = prof[(i - rot + 12) % 12] - my;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return (sxx > 0 && syy > 0) ? sxy / std::sqrt (sxx * syy) : 0.0;
    };
    int best = -1; double bestR = -2;
    for (int k = 0; k < 12; ++k)
    {
        const double a = pearson (major, k), b = pearson (minor, k);
        if (a > bestR) { bestR = a; best = k; }
        if (b > bestR) { bestR = b; best = 12 + k; }
    }
    if (confidence) *confidence = (float) bestR;
    return best;
}

// =============================================================================
AnalysisEngine::AnalysisEngine() : juce::Thread ("Highalyzer Analyse")
{
    ringL.assign ((size_t) kRingSize, 0.0f);
    ringR.assign ((size_t) kRingSize, 0.0f);
    waveBuf.resize (8192);
    sgBuf.resize (256);
    snap.mid.fill (-200); snap.side.fill (-200);
    dispMid.fill (-200); dispSide.fill (-200);
    stHist.fill (-200); momHist.fill (-200);
}

AnalysisEngine::~AnalysisEngine() { stopThread (3000); }

void AnalysisEngine::prepare (double sampleRate)
{
    srAtomic.store (sampleRate);
    start();
}

void AnalysisEngine::push (const float* const* data, int numCh, int n) noexcept
{
    if (numCh <= 0 || n <= 0) return;
    const juce::int64 w = written.load (std::memory_order_relaxed);
    const float* l = data[0];
    const float* r = numCh > 1 ? data[1] : data[0];
    for (int i = 0; i < n; ++i)
    {
        const size_t idx = (size_t) ((w + i) & kRingMask);
        ringL[idx] = l[i];
        ringR[idx] = r[i];
    }
    written.store (w + n, std::memory_order_release);
}

void AnalysisEngine::run()
{
    while (! threadShouldExit())
    {
        tick();
        wait (12);
    }
}

void AnalysisEngine::rebuildMaps()
{
    fftOrder = sr <= 50000.0 ? 13 : (sr <= 100000.0 ? 14 : 15);
    fftSize = 1 << fftOrder;
    fft = std::make_unique<juce::dsp::FFT> (fftOrder);
    window.resize ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) fftSize);
    fftM.assign ((size_t) fftSize * 2, 0.0f);
    fftS.assign ((size_t) fftSize * 2, 0.0f);
    powM.assign ((size_t) fftSize / 2 + 1, 0.0f);
    powS.assign ((size_t) fftSize / 2 + 1, 0.0f);
    powT.assign ((size_t) fftSize / 2 + 1, 0.0f);
    hop = std::max (64, (int) std::lround (sr / kFramesPerSec));

    // Spektrum-Kurve (Glaettung nach Einstellung)
    smoothingBuilt = juce::jlimit (0, 2, smoothingIndex.load());
    const double oct = smoothingBuilt == 0 ? 1.0 / 3.0 : (smoothingBuilt == 1 ? 1.0 / 6.0 : 1.0 / 12.0);
    {
        std::vector<std::pair<double, double>> r;
        for (int p = 0; p < kSpecPts; ++p)
        {
            const double f = kMinFreq * std::pow (kMaxFreq / kMinFreq, (double) p / (kSpecPts - 1));
            r.push_back ({ f * std::pow (2.0, -oct * 0.5), f * std::pow (2.0, oct * 0.5) });
        }
        buildMap (specMap, r, sr, fftSize, true);
    }
    {
        std::vector<std::pair<double, double>> r;
        const double step = std::pow (kMaxFreq / kMinFreq, 1.0 / kSgRows);
        for (int row = 0; row < kSgRows; ++row)
        {
            const double lo = kMinFreq * std::pow (step, row);
            r.push_back ({ lo, lo * step });
        }
        buildMap (sgMap, r, sr, fftSize, true);
    }
    buildMap (tonalMap, tonalRanges(), sr, fftSize, false);
    buildMap (widthMap, widthRanges(), sr, fftSize, false);
    buildMap (subMap, { { 20.0, 90.0 } }, sr, fftSize, false);

    chromaBins.clear();
    const double df = sr / fftSize;
    for (int k = 1; k <= fftSize / 2; ++k)
    {
        const double f = k * df;
        if (f < 100.0) continue;
        if (f > 4000.0) break;
        chromaBins.push_back ({ k, (float) (12.0 * std::log2 (f / 16.351597831287414)) });
    }

    aRms = coefFor (0.3, sr);
    aVu = coefFor (0.1, sr);
    aCorr = coefFor (0.3, sr);
    aCorrLong = coefFor (8.0, sr);
    slotLen = std::max (1, (int) std::lround (sr * 0.1));
    waveLen = std::max (1, (int) std::lround (sr / kWaveColsPerSec));
    histLen = std::max (1, (int) std::lround (sr * 0.1));
}

void AnalysisEngine::resetState()
{
    tickPeakL = tickPeakR = 0; tickClip = false;
    msL = msR = msVu = 0;
    sLL = sRR = sLR = 0; lLL = lRR = lLR = 0;
    slotPeak.fill (0); slotMs.fill (0); slotPos = slotCount = slotN = 0; slotPeakAcc = 0; slotMsAcc = 0;
    waveN = 0; waveAcc = {};
    dispMid.fill (-200); dispSide.fill (-200);
    tonalAcc.fill (0); widthM.fill (0); widthS.fill (0); chroma.fill (0);
    gatedFrames = 0; subDb = -120;
    histN = 0; stHist.fill (-200); momHist.fill (-200); histCount = histPos = 0;
    sinceFrame = 0;

    const juce::SpinLock::ScopedLockType sl (lock);
    const int rc = snap.resetCounter;
    snap = Snapshot();
    snap.mid.fill (-200); snap.side.fill (-200);
    snap.stHist.fill (-200); snap.momHist.fill (-200);
    snap.resetCounter = rc;
}

void AnalysisEngine::tick()
{
    const double s = srAtomic.load();
    if (s <= 0) return;
    if (s != sr || fft == nullptr)
    {
        sr = s;
        rebuildMaps();
        resetState();
        consumed = written.load (std::memory_order_acquire);
    }
    else if (smoothingIndex.load() != smoothingBuilt)
    {
        rebuildMaps();
        dispMid.fill (-200); dispSide.fill (-200);
    }

    const int rr = resetRequests.load();
    if (rr != localResets)
    {
        localResets = rr;
        resetState();
        ++resetCounter;
    }

    const juce::int64 total = written.load (std::memory_order_acquire);
    const juce::int64 maxLag = kRingSize - fftSize - 8192;
    if (total - consumed > maxLag) consumed = total - maxLag;       // zu weit hinten -> aufholen
    if (total < consumed) consumed = total;                          // Sicherheitsnetz

    while (consumed < total)
    {
        const int chunk = (int) std::min<juce::int64> (total - consumed, hop - sinceFrame);
        processSamples (consumed, chunk);
        consumed += chunk;
        sinceFrame += chunk;
        if (sinceFrame >= hop)
        {
            sinceFrame = 0;
            doFrame (consumed);
        }
    }

    // ---- veroeffentlichen
    std::array<float, kTonalBands> tonalDb {};
    const bool tonalOk = gatedFrames >= kFramesPerSec;
    if (tonalOk)
    {
        for (int b = 0; b < kTonalBands; ++b) tonalDb[(size_t) b] = powToDb ((float) tonalAcc[(size_t) b]);
        normaliseTonal (tonalDb);
    }
    std::array<float, kWidthBands> widthPct {};
    bool widthOk = gatedFrames >= kFramesPerSec / 2;
    for (int b = 0; b < kWidthBands; ++b)
        widthPct[(size_t) b] = widthM[(size_t) b] > 1.0e-14
                                   ? (float) juce::jlimit (0.0, 200.0, 100.0 * std::sqrt (widthS[(size_t) b] / widthM[(size_t) b]))
                                   : 0.0f;
    float keyConf = 0;
    const int key = gatedFrames >= kFramesPerSec * 3 ? estimateKey (chroma, &keyConf) : -1;

    float p3 = 0; double m3 = 0;
    for (int i = 0; i < slotCount; ++i) { p3 = std::max (p3, slotPeak[(size_t) i]); m3 += slotMs[(size_t) i]; }
    if (slotCount > 0) m3 /= slotCount;

    const juce::SpinLock::ScopedLockType sl (lock);
    snap.mid = dispMid;
    snap.side = dispSide;
    snap.tonalValid = tonalOk;
    if (tonalOk) snap.tonal = tonalDb;
    snap.width = widthPct;
    snap.widthValid = widthOk;
    snap.analysedSeconds = (float) gatedFrames / (float) kFramesPerSec;
    snap.peakL = std::max (snap.peakL, tickPeakL);
    snap.peakR = std::max (snap.peakR, tickPeakR);
    snap.clipped = snap.clipped || tickClip;
    tickPeakL = tickPeakR = 0; tickClip = false;
    snap.rmsL = (float) std::sqrt (msL);
    snap.rmsR = (float) std::sqrt (msR);
    snap.vuRms = (float) std::sqrt (msVu);
    snap.peak3s = p3;
    snap.rms3s = (float) std::sqrt (m3);
    snap.subDb = subDb;
    const double e = sLL + sRR;
    snap.stereoSilent = e < 1.0e-9;
    if (! snap.stereoSilent)
    {
        snap.corr = (float) juce::jlimit (-1.0, 1.0, sLR / std::sqrt (std::max (1.0e-30, sLL * sRR)));
        snap.balance = (float) juce::jlimit (-1.0, 1.0, (sRR - sLL) / e);
    }
    if (lLL + lRR > 1.0e-9)
        snap.corrLong = (float) juce::jlimit (-1.0, 1.0, lLR / std::sqrt (std::max (1.0e-30, lLL * lRR)));

    // Goniometer: die letzten kScopeN Samples
    const int n = (int) std::min<juce::int64> (kScopeN, consumed);
    for (int i = 0; i < n; ++i)
    {
        const size_t idx = (size_t) ((consumed - n + i) & kRingMask);
        snap.scopeL[(size_t) i] = ringL[idx];
        snap.scopeR[(size_t) i] = ringR[idx];
    }
    snap.scopeN = n;
    snap.keyIndex = key;
    snap.keyConfidence = keyConf;
    snap.stHist = stHist;
    snap.momHist = momHist;
    snap.histCount = histCount;
    snap.histPos = histPos;
    snap.resetCounter = resetCounter;
    snap.sampleRate = sr;
}

void AnalysisEngine::processSamples (juce::int64 from, int count)
{
    const bool gui = guiActive.load();
    for (int i = 0; i < count; ++i)
    {
        const size_t idx = (size_t) ((from + i) & kRingMask);
        float L = ringL[idx], R = ringR[idx];
        if (! std::isfinite (L)) L = 0.0f;                      // kaputte Samples nicht weiterreichen
        if (! std::isfinite (R)) R = 0.0f;
        const float aL = std::abs (L), aR = std::abs (R);
        tickPeakL = std::max (tickPeakL, aL);
        tickPeakR = std::max (tickPeakR, aR);
        if (aL > 1.0f || aR > 1.0f) tickClip = true;

        const double LL = (double) L * L, RR = (double) R * R, LR = (double) L * R;
        msL += aRms * (LL - msL);
        msR += aRms * (RR - msR);
        msVu += aVu * ((LL + RR) * 0.5 - msVu);
        sLL += aCorr * (LL - sLL); sRR += aCorr * (RR - sRR); sLR += aCorr * (LR - sLR);
        lLL += aCorrLong * (LL - lLL); lRR += aCorrLong * (RR - lRR); lLR += aCorrLong * (LR - lLR);

        slotPeakAcc = std::max (slotPeakAcc, std::max (aL, aR));
        slotMsAcc += (LL + RR) * 0.5;
        if (++slotN >= slotLen)
        {
            slotPeak[(size_t) slotPos] = slotPeakAcc;
            slotMs[(size_t) slotPos] = slotMsAcc / slotN;
            slotPos = (slotPos + 1) % (int) slotPeak.size();
            slotCount = std::min (slotCount + 1, (int) slotPeak.size());
            slotN = 0; slotPeakAcc = 0; slotMsAcc = 0;
        }

        if (waveN == 0) { waveAcc.minL = waveAcc.maxL = L; waveAcc.minR = waveAcc.maxR = R; waveAcc.clip = false; }
        else
        {
            waveAcc.minL = std::min (waveAcc.minL, L); waveAcc.maxL = std::max (waveAcc.maxL, L);
            waveAcc.minR = std::min (waveAcc.minR, R); waveAcc.maxR = std::max (waveAcc.maxR, R);
        }
        if (aL > 1.0f || aR > 1.0f) waveAcc.clip = true;
        if (++waveN >= waveLen)
        {
            waveN = 0;
            if (gui)
            {
                int s1, n1, s2, n2;
                waveFifo.prepareToWrite (1, s1, n1, s2, n2);
                if (n1 > 0) { waveBuf[(size_t) s1] = waveAcc; waveFifo.finishedWrite (1); }
            }
        }

        if (++histN >= histLen)
        {
            histN = 0;
            stHist[(size_t) histPos] = stIn.load (std::memory_order_relaxed);
            momHist[(size_t) histPos] = momIn.load (std::memory_order_relaxed);
            histPos = (histPos + 1) % kLoudHist;
            histCount = std::min (histCount + 1, kLoudHist);
        }
    }
}

void AnalysisEngine::doFrame (juce::int64 endPos)
{
    const juce::int64 start = endPos - fftSize;
    for (int i = 0; i < fftSize; ++i)
    {
        float l = 0, r = 0;
        if (start + i >= 0)
        {
            const size_t idx = (size_t) ((start + i) & kRingMask);
            l = ringL[idx]; r = ringR[idx];
            if (! std::isfinite (l)) l = 0;
            if (! std::isfinite (r)) r = 0;
        }
        const float w = window[(size_t) i];
        fftM[(size_t) i] = 0.5f * (l + r) * w;
        fftS[(size_t) i] = 0.5f * (l - r) * w;
    }
    std::fill (fftM.begin() + fftSize, fftM.end(), 0.0f);
    std::fill (fftS.begin() + fftSize, fftS.end(), 0.0f);
    fft->performFrequencyOnlyForwardTransform (fftM.data(), true);
    fft->performFrequencyOnlyForwardTransform (fftS.data(), true);

    const float norm = 4.0f / (float) fftSize;                   // Sinus mit Amplitude 1 -> 0 dB
    const int nb = fftSize / 2 + 1;
    for (int k = 0; k < nb; ++k)
    {
        const float m = fftM[(size_t) k] * norm, s = fftS[(size_t) k] * norm;
        powM[(size_t) k] = m * m;
        powS[(size_t) k] = s * s;
        powT[(size_t) k] = m * m + s * s;
    }

    // ---- Spektrum-Kurve (schnell hoch, langsam runter)
    for (int p = 0; p < kSpecPts; ++p)
    {
        const float dm = std::max (-150.0f, powToDb (specMap.mean (p, powM.data())));
        const float ds = std::max (-150.0f, powToDb (specMap.mean (p, powS.data())));
        auto& vm = dispMid[(size_t) p];
        auto& vs = dispSide[(size_t) p];
        vm += (dm > vm ? 0.6f : 0.12f) * (dm - vm);
        vs += (ds > vs ? 0.6f : 0.12f) * (ds - vs);
        if (vm < -150.0f) vm = -150.0f;
        if (vs < -150.0f) vs = -150.0f;
    }

    // ---- Peak-Marker (2 staerkste Spitzen, mind. 0.8 Oktaven auseinander)
    {
        std::vector<std::pair<float, int>> cand;
        for (int p = 3; p < kSpecPts - 3; ++p)
        {
            const float f = kMinFreq * std::pow (kMaxFreq / kMinFreq, (float) p / (kSpecPts - 1));
            if (f < 25.0f || f > 16000.0f) continue;
            const float v = dispMid[(size_t) p];
            if (v < -80.0f) continue;
            bool isMax = true;
            for (int d = 1; d <= 3 && isMax; ++d)
                if (dispMid[(size_t) (p - d)] > v || dispMid[(size_t) (p + d)] >= v) isMax = false;
            if (isMax) cand.push_back ({ v, p });
        }
        std::sort (cand.begin(), cand.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        Snapshot::Marker found[2];
        int nf = 0;
        const double df = sr / fftSize;
        for (auto& c : cand)
        {
            if (nf >= 2) break;
            const float fp = kMinFreq * std::pow (kMaxFreq / kMinFreq, (float) c.second / (kSpecPts - 1));
            // genaue Frequenz: groesster Bin in der Naehe + Parabel-Interpolation
            const int k0 = std::max (2, (int) std::floor (fp * 0.94 / df));
            const int k1 = std::min (fftSize / 2 - 2, (int) std::ceil (fp * 1.06 / df));
            int kb = k0;
            for (int k = k0; k <= k1; ++k) if (powM[(size_t) k] > powM[(size_t) kb]) kb = k;
            const float a = powToDb (powM[(size_t) kb - 1]), b = powToDb (powM[(size_t) kb]), g = powToDb (powM[(size_t) kb + 1]);
            const float den = a - 2 * b + g;
            const float delta = std::abs (den) > 1.0e-6f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - g) / den) : 0.0f;
            const float freq = (float) ((kb + delta) * df);
            bool tooClose = false;
            for (int j = 0; j < nf; ++j) if (std::abs (std::log2 (freq / found[j].freq)) < 0.8f) tooClose = true;
            if (tooClose) continue;
            found[nf++] = { freq, c.first };
        }
        const juce::SpinLock::ScopedLockType sl (lock);
        snap.numMarkers = nf;
        for (int j = 0; j < nf; ++j) snap.markers[(size_t) j] = found[j];
    }

    // ---- Spektrogramm-Spalte
    if (guiActive.load())
    {
        int s1, n1, s2, n2;
        sgFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0)
        {
            auto& col = sgBuf[(size_t) s1];
            for (int r = 0; r < kSgRows; ++r) col.db[(size_t) r] = powToDb (sgMap.mean (r, powT.data()));
            sgFifo.finishedWrite (1);
        }
    }

    // ---- Sub-Energie (schnell) fuer die Kopfhoerer-Ringe
    {
        const float d = powToDb (subMap.sum (0, powT.data()));
        subDb += (d > subDb ? 0.7f : 0.25f) * (d - subDb);
        if (subDb < -120.0f) subDb = -120.0f;
    }

    // ---- Langzeit-Mittel nur mit Signal (> -50 dBFS RMS)
    if (msVu < 1.0e-5) return;
    ++gatedFrames;
    const double aTonal = std::max (1.0 / (double) gatedFrames, 1.0 / (30.0 * kFramesPerSec));
    const double aWidth = std::max (1.0 / (double) gatedFrames, 1.0 / (4.0 * kFramesPerSec));
    const double aKey   = std::max (1.0 / (double) gatedFrames, 1.0 / (40.0 * kFramesPerSec));
    for (int b = 0; b < kTonalBands; ++b)
        tonalAcc[(size_t) b] += aTonal * (tonalMap.sum (b, powT.data()) - tonalAcc[(size_t) b]);
    for (int b = 0; b < kWidthBands; ++b)
    {
        widthM[(size_t) b] += aWidth * (widthMap.sum (b, powM.data()) - widthM[(size_t) b]);
        widthS[(size_t) b] += aWidth * (widthMap.sum (b, powS.data()) - widthS[(size_t) b]);
    }
    // Bass-Grundton (staerkste Spitze 30–130 Hz) finden und seine Obertoene aus dem Chroma nehmen,
    // sonst zieht z. B. die grosse Terz im 5. Oberton einer Saw-Bassline die Tonart Richtung Dur.
    const double df = sr / fftSize;
    int kb = -1; float pb = 0;
    for (int k = std::max (2, (int) (30.0 / df)); k <= (int) (130.0 / df) && k < fftSize / 2 - 1; ++k)
        if (powM[(size_t) k] > pb && powM[(size_t) k] >= powM[(size_t) k - 1] && powM[(size_t) k] >= powM[(size_t) k + 1]) { pb = powM[(size_t) k]; kb = k; }
    double fb = 0;
    if (kb > 0 && pb > 1.0e-6f)
    {
        const float a = powToDb (powM[(size_t) kb - 1]), b = powToDb (powM[(size_t) kb]), g = powToDb (powM[(size_t) kb + 1]);
        const float den = a - 2 * b + g;
        fb = (kb + (std::abs (den) > 1.0e-6f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - g) / den) : 0.0f)) * df;
    }
    std::array<double, 12> fc {};
    double fsum = 0;
    if (fb > 0)
    {
        const double semis = 12.0 * std::log2 (fb / 16.351597831287414);
        const int pc = (((int) std::round (semis) % 12) + 12) % 12;
        const double m = std::sqrt ((double) pb) * 0.5;
        fc[(size_t) pc] += m; fsum += m;
    }
    for (auto& cb : chromaBins)
    {
        if (fb > 0)
        {
            const double r = cb.first * df / fb;
            const double n = std::round (r);
            if (n >= 2 && n <= 24 && std::abs (r - n) / n < 0.025) continue;   // Oberton des Basses
        }
        const double mag = std::sqrt ((double) powM[(size_t) cb.first]);
        const double semis = cb.second;
        const double nearest = std::round (semis);
        const double w = std::max (0.0, 1.0 - 2.0 * std::abs (semis - nearest));
        const int pc = (((int) nearest % 12) + 12) % 12;
        fc[(size_t) pc] += mag * w;
        fsum += mag * w;
    }
    if (fsum > 1.0e-12)
        for (int i = 0; i < 12; ++i) chroma[(size_t) i] += aKey * (fc[(size_t) i] / fsum - chroma[(size_t) i]);
}

void AnalysisEngine::copySnapshot (Snapshot& dest)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    dest = snap;
    snap.peakL = snap.peakR = 0;
    snap.clipped = false;
}

// =============================================================================
ReferenceResult analyseReferenceFile (const juce::File& file, std::function<bool()> shouldCancel)
{
    ReferenceResult res;
    res.name = file.getFileNameWithoutExtension();

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr) { res.error = "Datei kann nicht gelesen werden"; return res; }

    const double fs = reader->sampleRate;
    if (fs < 8000.0 || fs > 400000.0) { res.error = "Samplerate wird nicht unterstuetzt"; return res; }
    const juce::int64 len = std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (fs * 60.0 * 30.0));
    if (len < (juce::int64) (fs * 2.0)) { res.error = "Datei ist zu kurz"; return res; }
    res.seconds = (double) len / fs;

    LoudnessMeter meter;
    meter.prepare (fs);

    const int order = fs <= 50000.0 ? 13 : (fs <= 100000.0 ? 14 : 15);
    const int N = 1 << order, fhop = N / 2;
    juce::dsp::FFT f (order);
    std::vector<float> win ((size_t) N), bufM ((size_t) N * 2), bufS ((size_t) N * 2), histL ((size_t) N), histR ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
    std::vector<float> pM ((size_t) N / 2 + 1), pS ((size_t) N / 2 + 1), pT ((size_t) N / 2 + 1);
    BandMap tMap, wMap;
    tMap.build (tonalRanges(), fs, N);
    wMap.build (widthRanges(), fs, N);

    std::array<double, kTonalBands> tAcc {};
    std::array<double, kWidthBands> wM {}, wS {};
    double cLL = 0, cRR = 0, cLR = 0;
    juce::int64 frames = 0;
    float stMax = -200;
    int hpos = 0, since = 0;
    juce::int64 filled = 0;

    const int block = 16384;
    juce::AudioBuffer<float> buf (2, block);
    for (juce::int64 pos = 0; pos < len; pos += block)
    {
        if (shouldCancel && shouldCancel()) { res.error = "abgebrochen"; return res; }
        const int num = (int) std::min<juce::int64> (block, len - pos);
        buf.clear();
        if (reader->numChannels >= 2)
            reader->read (&buf, 0, num, pos, true, true);
        else
        {
            reader->read (&buf, 0, num, pos, true, false);
            buf.copyFrom (1, 0, buf, 0, 0, num);              // Mono wie im DAW auf beide Seiten
        }
        meter.process (buf.getArrayOfReadPointers(), 2, num);
        if (meter.shortTerm > stMax) stMax = (float) meter.shortTerm;

        const float* l = buf.getReadPointer (0);
        const float* r = buf.getReadPointer (1);
        for (int i = 0; i < num; ++i)
        {
            histL[(size_t) hpos] = l[i]; histR[(size_t) hpos] = r[i];
            hpos = (hpos + 1) % N;
            cLL += (double) l[i] * l[i]; cRR += (double) r[i] * r[i]; cLR += (double) l[i] * r[i];
            ++filled;
            if (++since >= fhop && filled >= N)
            {
                since = 0;
                double ms = 0;
                for (int k = 0; k < N; ++k)
                {
                    const size_t idx = (size_t) ((hpos + k) % N);
                    const float a = histL[idx], b = histR[idx];
                    ms += ((double) a * a + (double) b * b) * 0.5;
                    bufM[(size_t) k] = 0.5f * (a + b) * win[(size_t) k];
                    bufS[(size_t) k] = 0.5f * (a - b) * win[(size_t) k];
                }
                ms /= N;
                if (ms < 1.0e-5) continue;                       // Stille nicht mitzaehlen
                std::fill (bufM.begin() + N, bufM.end(), 0.0f);
                std::fill (bufS.begin() + N, bufS.end(), 0.0f);
                f.performFrequencyOnlyForwardTransform (bufM.data(), true);
                f.performFrequencyOnlyForwardTransform (bufS.data(), true);
                const float nrm = 4.0f / (float) N;
                for (int k = 0; k <= N / 2; ++k)
                {
                    const float m = bufM[(size_t) k] * nrm, s = bufS[(size_t) k] * nrm;
                    pM[(size_t) k] = m * m; pS[(size_t) k] = s * s; pT[(size_t) k] = m * m + s * s;
                }
                for (int b = 0; b < kTonalBands; ++b) tAcc[(size_t) b] += tMap.sum (b, pT.data());
                for (int b = 0; b < kWidthBands; ++b) { wM[(size_t) b] += wMap.sum (b, pM.data()); wS[(size_t) b] += wMap.sum (b, pS.data()); }
                ++frames;
            }
        }
    }
    if (frames == 0) { res.error = "kein hoerbares Signal gefunden"; return res; }

    for (int b = 0; b < kTonalBands; ++b) res.tonal[(size_t) b] = powToDb ((float) (tAcc[(size_t) b] / frames));
    normaliseTonal (res.tonal);
    for (int b = 0; b < kWidthBands; ++b)
        res.width[(size_t) b] = wM[(size_t) b] > 1.0e-14 ? (float) juce::jlimit (0.0, 200.0, 100.0 * std::sqrt (wS[(size_t) b] / wM[(size_t) b])) : 0.0f;
    res.integrated = (float) meter.integrated;
    res.lra = (float) meter.lra;
    res.tpMax = gainToDb (meter.tpMax);
    res.shortTermMax = stMax;
    res.corr = (cLL > 0 && cRR > 0) ? (float) (cLR / std::sqrt (cLL * cRR)) : 1.0f;
    res.valid = true;
    return res;
}

} // namespace hz

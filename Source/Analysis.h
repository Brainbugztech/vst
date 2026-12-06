#pragma once
// =============================================================================
//  Highalyzer – Analyse-Engine
//  Laeuft in einem eigenen Thread (nicht im Audio-Thread, nicht in der GUI).
//  Der Audio-Thread schreibt nur Samples in einen Ringpuffer; die Engine
//  verarbeitet jedes Sample genau einmal der Reihe nach und berechnet:
//    Pegel/RMS/VU, Crest, Korrelation, Balance, Goniometer-Punkte,
//    Spektrum Mid/Side, Peak-Marker (Note + Cent), Spektrogramm-Spalten,
//    Tonal Balance (Terzbaender), Width pro Band, Tonart, Lautheitsverlauf.
//  Ergebnisse gehen per SpinLock-geschuetztem Snapshot bzw. Lock-free-FIFO
//  an die GUI. Die GUI kann jederzeit zu- oder aufgehen.
// =============================================================================
#include <JuceHeader.h>
#include "LoudnessCore.h"

namespace hz
{
constexpr int kSpecPts      = 480;     // Punkte der Spektrum-Kurve (log 20 Hz .. 20 kHz)
constexpr int kSgRows       = 256;     // Zeilen des Spektrogramms
constexpr int kTonalBands   = 31;      // Terzbaender 20 Hz .. 20 kHz
constexpr int kWidthBands   = 6;       // Sub, Bass, Low Mid, Mid, Presence, Air
constexpr int kScopeN       = 1024;    // Goniometer-Punkte pro Bild
constexpr int kLoudHist     = 1200;    // Lautheitsverlauf: 10 Werte/s -> 120 s
constexpr int kWaveColsPerSec = 100;   // Wellenform: 10-ms-Spalten
constexpr int kFramesPerSec = 40;      // FFT-Bilder pro Sekunde (= Spektrogramm-Spalten)
constexpr int kRingBits     = 18;
constexpr int kRingSize     = 1 << kRingBits;
constexpr int kRingMask     = kRingSize - 1;

constexpr float kMinFreq = 20.0f, kMaxFreq = 20000.0f;

extern const float kTonalFreqs[kTonalBands];
extern const char* const kWidthNames[kWidthBands];
extern const float kWidthEdges[kWidthBands + 1];
extern const char* const kKeyNames[24];

/** Frequenz <-> Notenname + Cent */
juce::String noteName (float freq, int* centsOut = nullptr);

/** Gewichte Bin -> Band (Bin-Ueberlappung, damit auch schmale Baender im Bass sauber sind) */
struct BandMap
{
    struct Entry { int bin; float w; };
    std::vector<std::vector<Entry>> bands;

    void build (const std::vector<std::pair<double, double>>& ranges, double sampleRate, int fftSize);
    /** Summe der Leistung (P = Leistung pro Bin) im Band */
    float sum (int band, const float* P) const
    {
        float s = 0;
        for (auto& e : bands[(size_t) band]) s += e.w * P[e.bin];
        return s;
    }
    float mean (int band, const float* P) const
    {
        float s = 0, w = 0;
        for (auto& e : bands[(size_t) band]) { s += e.w * P[e.bin]; w += e.w; }
        return w > 0 ? s / w : 0.0f;
    }
};

/** Genre-Zielkurven fuer Tonal Balance (relativ, auf 500 Hz–2 kHz normiert) */
struct GenreProfile
{
    const char* name;
    std::array<float, kTonalBands> target;     // dB
    std::array<float, kTonalBands> tolerance;  // +/- dB
};
const std::vector<GenreProfile>& genreProfiles();

/** Normierung einer Terzband-Kurve (dB) auf den Mittelwert 500 Hz – 2 kHz */
void normaliseTonal (std::array<float, kTonalBands>& db);

/** Tonart-Schaetzung aus Chroma (Krumhansl-Schmuckler). Liefert 0..23 oder -1 */
int estimateKey (const std::array<double, 12>& chroma, float* confidence);

// -----------------------------------------------------------------------------
struct WaveCol { float minL = 0, maxL = 0, minR = 0, maxR = 0; bool clip = false; };
struct SgCol   { std::array<float, kSgRows> db {}; };

struct Snapshot
{
    // Spektrum (dBFS, Sinus-kalibriert)
    std::array<float, kSpecPts> mid {}, side {};
    struct Marker { float freq = 0, db = -200; };
    std::array<Marker, 2> markers {};
    int numMarkers = 0;

    // Tonal Balance (normiert) + Width
    std::array<float, kTonalBands> tonal {};
    bool tonalValid = false;
    std::array<float, kWidthBands> width {};   // %
    bool widthValid = false;
    float analysedSeconds = 0;                 // Sekunden mit Signal (fuer Mix Check)

    // Pegel
    float peakL = 0, peakR = 0;                // linear, Maximum seit letztem Abholen
    float rmsL = 0, rmsR = 0;                  // linear (300 ms)
    float vuRms = 0;                           // linear (VU-Ballistik vorbereitet)
    float peak3s = 0, rms3s = 0;               // linear
    bool  clipped = false;                     // seit letztem Abholen > 0 dBFS
    float subDb = -120;                        // Sub-Energie (< 90 Hz), schnell – fuer die Kopfhoerer-Ringe

    // Stereo
    float corr = 1, corrLong = 1, balance = 0;
    bool  stereoSilent = true;
    std::array<float, kScopeN> scopeL {}, scopeR {};
    int scopeN = 0;

    // Tonart
    int keyIndex = -1;
    float keyConfidence = 0;

    // Lautheitsverlauf (10 Werte/s)
    std::array<float, kLoudHist> stHist {}, momHist {};
    int histCount = 0, histPos = 0;

    int resetCounter = 0;
    double sampleRate = 0;
};

// -----------------------------------------------------------------------------
class AnalysisEngine : private juce::Thread
{
public:
    AnalysisEngine();
    ~AnalysisEngine() override;

    void prepare (double sampleRate);          // Message-/Host-Thread (prepareToPlay)
    void start()  { if (! isThreadRunning()) startThread (juce::Thread::Priority::low); }
    void shutdown() { stopThread (3000); }

    // ---- Audio-Thread (echtzeitfest, keine Allokation, keine Locks)
    void push (const float* const* data, int numCh, int n) noexcept;
    void setLoudness (float shortTerm, float momentary) noexcept { stIn.store (shortTerm); momIn.store (momentary); }
    void requestReset() noexcept { resetRequests.fetch_add (1); }

    // ---- Einstellungen (beliebiger Thread)
    std::atomic<int> smoothingIndex { 1 };     // 0 = 1/3, 1 = 1/6, 2 = 1/12 Oktave

    // ---- GUI
    void copySnapshot (Snapshot& dest);        // holt alles, setzt Peak-Halter zurueck
    void setGuiActive (bool b) noexcept { guiActive.store (b); }
    juce::AbstractFifo waveFifo { 8192 };
    std::vector<WaveCol> waveBuf;
    juce::AbstractFifo sgFifo { 256 };
    std::vector<SgCol> sgBuf;

private:
    void run() override;
    void tick();
    void resetState();
    void rebuildMaps();
    void processSamples (juce::int64 from, int count);
    void doFrame (juce::int64 endPos);

    // Ring (Audio-Thread schreibt, Engine liest)
    std::vector<float> ringL, ringR;
    std::atomic<juce::int64> written { 0 };
    std::atomic<double> srAtomic { 0 };
    std::atomic<float> stIn { -200 }, momIn { -200 };
    std::atomic<int> resetRequests { 0 };
    std::atomic<bool> guiActive { false };

    // Engine-Zustand (nur Engine-Thread)
    double sr = 0;
    int fftOrder = 13, fftSize = 8192, hop = 1200, smoothingBuilt = -1;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, fftM, fftS, powM, powS, powT;
    BandMap specMap, sgMap, tonalMap, widthMap, subMap;
    std::vector<std::pair<int, float>> chromaBins;   // Bin, Tonhoehe in Halbtoenen (kontinuierlich)
    juce::int64 consumed = 0;
    int localResets = 0, resetCounter = 0;
    int sinceFrame = 0;

    // Pegel / Stereo
    float tickPeakL = 0, tickPeakR = 0;
    bool tickClip = false;
    double msL = 0, msR = 0, msVu = 0, aRms = 0, aVu = 0;
    double sLL = 0, sRR = 0, sLR = 0, aCorr = 0;
    double lLL = 0, lRR = 0, lLR = 0, aCorrLong = 0;
    std::array<float, 30> slotPeak {};
    std::array<double, 30> slotMs {};
    int slotPos = 0, slotCount = 0, slotLen = 4800, slotN = 0;
    float slotPeakAcc = 0;
    double slotMsAcc = 0;

    // Wellenform
    int waveLen = 480, waveN = 0;
    WaveCol waveAcc;

    // Spektrum-Anzeige (zeitlich geglaettet)
    std::array<float, kSpecPts> dispMid {}, dispSide {};

    // Langzeit-Mittel
    std::array<double, kTonalBands> tonalAcc {};
    std::array<double, kWidthBands> widthM {}, widthS {};
    std::array<double, 12> chroma {};
    juce::int64 gatedFrames = 0;
    float subDb = -120;

    // Lautheitsverlauf
    int histLen = 4800, histN = 0;
    std::array<float, kLoudHist> stHist {}, momHist {};
    int histCount = 0, histPos = 0;

    // Ergebnis
    juce::SpinLock lock;
    Snapshot snap;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalysisEngine)
};

// -----------------------------------------------------------------------------
/** Offline-Analyse eines Referenz-Tracks (eigener Hintergrund-Thread) */
struct ReferenceResult
{
    juce::String name;
    bool valid = false;
    juce::String error;
    double seconds = 0;
    float integrated = -200, lra = -1, tpMax = 0, shortTermMax = -200;
    std::array<float, kTonalBands> tonal {};
    std::array<float, kWidthBands> width {};
    float corr = 1;
};

ReferenceResult analyseReferenceFile (const juce::File& file, std::function<bool()> shouldCancel);

} // namespace hz

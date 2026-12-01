// NovaTune - real-time pitch correction core.
//
// Signal flow (per hop of ~64 samples):
//   input -> MPM pitch detector -> voicing logic -> PitchCorrector (scale, note
//   stabilizer, retune speed, vibrato) -> per-frame record {f0, shift}
//   input -> waveform-similarity pitch-mark tracker -> PSOLA grain scheduler
//   (Hann grains, formant-preserving, optional formant shift) -> overlap-add
//   coverage-normalised crossfade with the delayed dry signal -> doubler.
//
// Everything is look-ahead based: the audio is delayed by latency() samples so
// that the pitch for each grain is known before it is played (no "chasing").
// No JUCE dependency, no allocation / locks after prepare().
#pragma once
#include "Doubler.h"
#include "PitchCorrector.h"
#include "PitchDetector.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nt
{
template <typename T, size_t N>
class SpscRing
{
public:
    bool push (const T& v)
    {
        const size_t w = wr.load (std::memory_order_relaxed);
        const size_t n = (w + 1) % N;
        if (n == rd.load (std::memory_order_acquire)) return false;
        data[w] = v;
        wr.store (n, std::memory_order_release);
        return true;
    }
    bool pop (T& v)
    {
        const size_t r = rd.load (std::memory_order_relaxed);
        if (r == wr.load (std::memory_order_acquire)) return false;
        v = data[r];
        rd.store ((r + 1) % N, std::memory_order_release);
        return true;
    }
private:
    std::array<T, N> data {};
    std::atomic<size_t> wr { 0 }, rd { 0 };
};

struct UiFrame
{
    float midiIn  = 0.0f;
    float midiOut = 0.0f;
    float shift   = 0.0f;
    bool  voiced  = false;
};

struct TunerParams
{
    CorrectorParams corr;
    float formantSemis = 0.0f;
    float mix          = 1.0f;
    float outGain      = 1.0f;
    float dblLevel     = 0.0f;
    float dblWidth     = 0.7f;
};

class TunerCore
{
public:
    static constexpr float kMaxHz = 1000.0f;

    // minHz: lowest voice frequency to track (sets the latency).
    void prepare (double sampleRate, float minHz)
    {
        sr   = sampleRate;
        hop  = 64 * std::max (1, (int) std::ceil (sr / 50000.0));
        const double tMax = sr / (double) minHz;
        D    = hop + (int) std::ceil (3.85 * tMax) + 8;

        int inSize = 1;  while (inSize < D + 6 * (int) tMax + 4 * hop) inSize <<= 1;
        int accSz  = 1;  while (accSz < 5 * (int) tMax + 4 * hop) accSz <<= 1;
        inMask  = inSize - 1;
        accMask = accSz - 1;

        inRing.assign ((size_t) inSize, 0.0f);
        dryL.assign ((size_t) inSize, 0.0f);
        dryR.assign ((size_t) inSize, 0.0f);
        acc.assign ((size_t) accSz, 0.0f);
        cvg.assign ((size_t) accSz, 0.0f);

        detector.prepare (sr, minHz, kMaxHz);
        halfWin = detector.windowSamples() / 2;
        corrector.prepare (sr, hop);
        doubler.prepare (sr);
        reset();
    }

    int latency() const { return D; }
    int hopSize() const { return hop; }

    void reset()
    {
        std::fill (inRing.begin(), inRing.end(), 0.0f);
        std::fill (dryL.begin(), dryL.end(), 0.0f);
        std::fill (dryR.begin(), dryR.end(), 0.0f);
        std::fill (acc.begin(), acc.end(), 0.0f);
        std::fill (cvg.begin(), cvg.end(), 0.0f);
        nWritten = 0;
        frameCount = 0;
        haveMark = false; marksEnded = false; markCount = 0; lastMark = 0; lastT = 100;
        epochActive = false; pendingEpoch = -1; nextEpoch = 0.0;
        voiced = false; holdCount = 0; jumpCount = 0; lastF0 = 0.0f;
        corrector.reset();
    }

    SpscRing<UiFrame, 8192>& uiFrames() { return uiRing; }
    std::atomic<float> meterShiftCents { 0.0f };
    std::atomic<float> meterLevel { 0.0f };

    // inR / outR may be nullptr for mono.
    void process (const float* inL, const float* inR, float* outL, float* outR,
                  int numSamples, const TunerParams& P)
    {
        params = P;
        formantRatio = std::exp2 (P.formantSemis / 12.0f);
        doubler.setTargets (P.dblLevel, P.dblWidth);

        float peak = 0.0f;
        for (int s = 0; s < numSamples; ++s)
        {
            const float l = inL[s];
            const float r = inR != nullptr ? inR[s] : l;
            const float mono = 0.5f * (l + r);
            peak = std::max (peak, std::fabs (mono));

            const int64_t w = nWritten;
            inRing[(size_t) (w & inMask)] = mono;
            dryL  [(size_t) (w & inMask)] = l;
            dryR  [(size_t) (w & inMask)] = r;
            detector.push (mono);
            ++nWritten;

            if (nWritten % hop == 0)
                onHop();

            float oL = 0.0f, oR = 0.0f;
            const int64_t p = w - D;
            if (p >= 0)
            {
                const size_t ai = (size_t) (p & accMask);
                const float wet = acc[ai];
                const float cov = cvg[ai];
                acc[ai] = 0.0f;
                cvg[ai] = 0.0f;

                const float c    = std::min (cov, 1.0f);
                const float norm = wet / std::max (cov, 1.0f);
                const float dl = dryL[(size_t) (p & inMask)];
                const float dr = dryR[(size_t) (p & inMask)];
                const float tl = norm + dl * (1.0f - c);
                const float tr = norm + dr * (1.0f - c);

                float dL = 0.0f, dR = 0.0f;
                doubler.process (0.5f * (tl + tr), dL, dR);

                oL = (dl + (tl - dl) * params.mix + dL) * params.outGain;
                oR = (dr + (tr - dr) * params.mix + dR) * params.outGain;
            }
            outL[s] = oL;
            if (outR != nullptr) outR[s] = oR;
        }

        const float prev = meterLevel.load (std::memory_order_relaxed);
        meterLevel.store (std::max (peak, prev * 0.92f), std::memory_order_relaxed);
    }

private:
    struct FrameRec
    {
        int64_t time = 0;
        float   f0 = 100.0f, shift = 0.0f, midiIn = 0.0f;
        bool    voiced = false;
    };
    static constexpr int kFrameRing = 4096;

    // ------------------------------------------------------------------ helpers
    inline float inAt (int64_t i) const { return inRing[(size_t) (i & inMask)]; }

    inline float readInterp (double pos) const
    {
        const double lim = (double) (nWritten - 2);
        if (pos > lim) pos = lim;
        const int64_t i0 = (int64_t) std::floor (pos);
        const float fr = (float) (pos - (double) i0);
        return inAt (i0) * (1.0f - fr) + inAt (i0 + 1) * fr;
    }

    const FrameRec* lookupFrame (int64_t t) const
    {
        if (frameCount == 0) return nullptr;
        int64_t i = (int64_t) std::floor (((double) t + (double) halfWin) / (double) hop + 0.5) - 1;
        const int64_t lo = std::max<int64_t> (0, frameCount - kFrameRing + 2);
        i = std::max (lo, std::min (frameCount - 1, i));
        return &frames[(size_t) (i % kFrameRing)];
    }

    int64_t nearestMark (int64_t e) const
    {
        if (markCount == 0) return -1;
        const int n = (int) std::min<int64_t> (markCount, 64);
        int64_t best = -1, bd = INT64_MAX;
        for (int i = 0; i < n; ++i)
        {
            const int64_t m = marks[(size_t) ((markCount - 1 - i) & 63)];
            const int64_t d = m > e ? m - e : e - m;
            if (d < bd) { bd = d; best = m; }
        }
        return best;
    }

    // ------------------------------------------------------------------ per hop
    void onHop()
    {
        const PitchResult res = detector.detect();

        // ---- voicing decision with hysteresis / hold / octave-jump protection
        const bool strong = res.valid && res.rms > 0.0012f && res.clarity >= (voiced ? 0.70f : 0.82f);
        float f0 = lastF0;
        if (strong)
        {
            bool accept = true;
            if (voiced && lastF0 > 0.0f && std::fabs (std::log2 (res.freq / lastF0)) > 0.4f)
            {
                if (++jumpCount < 3) accept = false;
            }
            else
                jumpCount = 0;

            if (accept) { f0 = res.freq; voiced = true; jumpCount = 0; }
            holdCount = 4;
        }
        else if (voiced && holdCount > 0)
            --holdCount;
        else
        {
            voiced = false;
            jumpCount = 0;
        }
        if (voiced) lastF0 = f0;

        const Frame fr = corrector.process (voiced, f0, params.corr);

        FrameRec& rec = frames[(size_t) (frameCount % kFrameRing)];
        rec.time   = nWritten - halfWin;
        rec.voiced = fr.voiced;
        rec.f0     = std::max (30.0f, fr.f0);
        rec.shift  = fr.shift;
        rec.midiIn = fr.midiIn;
        ++frameCount;

        UiFrame ui;
        ui.voiced  = fr.voiced;
        ui.midiIn  = fr.midiIn;
        ui.midiOut = fr.midiIn + fr.shift;
        ui.shift   = fr.shift;
        uiRing.push (ui);
        meterShiftCents.store (fr.voiced ? fr.shift * 100.0f : 0.0f, std::memory_order_relaxed);

        trackMarks();
        scheduleGrains();
    }

    void pushMark (int64_t pos)
    {
        marks[(size_t) (markCount & 63)] = pos;
        ++markCount;
        lastMark = pos;
    }

    void tryStartMarks()
    {
        if (haveMark || frameCount == 0) return;
        const FrameRec& f = frames[(size_t) ((frameCount - 1) % kFrameRing)];
        if (! f.voiced) return;

        const int T = std::max (8, (int) std::lround (sr / f.f0));
        int64_t lo = f.time - T / 2;
        if (markCount > 0) lo = std::max (lo, lastMark + T / 2);
        const int64_t hi = lo + T;
        if (hi + 2 >= nWritten || lo < 1) return;

        int64_t best = lo;
        float bv = -1.0e9f;
        for (int64_t i = lo; i < hi; ++i)
        {
            const float v = inAt (i);
            if (v > bv) { bv = v; best = i; }
        }
        pushMark (best);
        haveMark   = true;
        marksEnded = false;
        lastT      = T;
        pendingEpoch = best;
    }

    void trackMarks()
    {
        tryStartMarks();

        while (haveMark)
        {
            const FrameRec* fr = lookupFrame (lastMark + lastT);
            if (fr == nullptr || ! fr->voiced) { haveMark = false; marksEnded = true; break; }

            const int T = std::max (8, (int) std::lround (sr / fr->f0));
            const int h = T / 2;
            const int R = std::max (2, T / 4);
            if (lastMark + T + R + h + 2 >= nWritten) break;

            const int st = std::max (1, T / 128);
            const int cntK = (T + st - 1) / st;
            float ref[160];
            float eRef = 0.0f;
            for (int k = 0, idx = 0; k < T && idx < 160; k += st, ++idx)
            {
                ref[idx] = inAt (lastMark - h + k);
                eRef += ref[idx] * ref[idx];
            }

            const int64_t center = lastMark + T;
            int64_t bestPos = center;
            float bestScore = -1.0e9f;
            for (int64_t s = center - R; s <= center + R; ++s)
            {
                float dot = 0.0f, eS = 0.0f;
                for (int k = 0, idx = 0; idx < cntK && idx < 160; k += st, ++idx)
                {
                    const float b = inAt (s - h + k);
                    dot += ref[idx] * b;
                    eS  += b * b;
                }
                float score = dot / std::sqrt (eRef * eS + 1.0e-12f);
                const int64_t dd = s > center ? s - center : center - s;
                score -= 0.03f * (float) dd / (float) R;
                if (score > bestScore) { bestScore = score; bestPos = s; }
            }

            if (bestPos <= lastMark) bestPos = lastMark + 1;
            pushMark (bestPos);
            lastT = T;
        }
    }

    void scheduleGrains()
    {
        if (! epochActive && pendingEpoch >= 0)
        {
            nextEpoch    = (double) pendingEpoch;
            pendingEpoch = -1;
            epochActive  = true;
        }

        const int64_t pEnd = nWritten + hop - D;                 // emission needs everything before this
        const int64_t pMin = std::max<int64_t> (0, nWritten - 1 - D);

        int guard = 0;
        while (epochActive && guard++ < 64)
        {
            const int64_t e = (int64_t) std::llround (nextEpoch);
            const FrameRec* fr = lookupFrame (e);
            if (fr == nullptr || ! fr->voiced) { epochActive = false; break; }

            const float T  = (float) (sr / fr->f0);
            const float Ts = T / std::exp2 (fr->shift / 12.0f);
            const float Wh = std::max (T, Ts);
            const int   hs = std::max (8, (int) std::lround (Wh));

            if (e - hs >= pEnd) break;

            const int64_t Ti = (int64_t) T;
            if (haveMark && lastMark < e - Ti / 2) break;                     // tracker not there yet
            if (! haveMark && e > lastMark + Ti / 2) { epochActive = false; break; }

            const int64_t m = nearestMark (e);
            if (m < 0) break;

            const float gain = Ts / (float) hs;
            const bool  plain = std::fabs (formantRatio - 1.0f) < 1.0e-4f;
            const float invHs = 3.14159265358979f / (float) hs;
            for (int j = -hs; j < hs; ++j)
            {
                const int64_t pos = e + j;
                if (pos < pMin) continue;
                const float v = plain ? inAt (std::min<int64_t> (m + j, nWritten - 1))
                                      : readInterp ((double) m + (double) j * (double) formantRatio);
                const float w = 0.5f * (1.0f + std::cos ((float) j * invHs)) * gain;
                const size_t ai = (size_t) (pos & accMask);
                acc[ai] += v * w;
                cvg[ai] += w;
            }
            nextEpoch += (double) Ts;
        }
    }

    // ------------------------------------------------------------------ state
    double sr = 48000.0;
    int    hop = 64, D = 2500, halfWin = 400;
    int64_t inMask = 0, accMask = 0;
    int64_t nWritten = 0;

    std::vector<float> inRing, dryL, dryR, acc, cvg;

    PitchDetector  detector;
    PitchCorrector corrector;
    Doubler        doubler;
    TunerParams    params;
    float          formantRatio = 1.0f;

    std::array<FrameRec, kFrameRing> frames {};
    int64_t frameCount = 0;

    bool  voiced = false;
    int   holdCount = 0, jumpCount = 0;
    float lastF0 = 0.0f;

    std::array<int64_t, 64> marks {};
    int64_t markCount = 0, lastMark = 0;
    int     lastT = 100;
    bool    haveMark = false, marksEnded = false;

    bool    epochActive = false;
    int64_t pendingEpoch = -1;
    double  nextEpoch = 0.0;

    SpscRing<UiFrame, 8192> uiRing;
};
} // namespace nt

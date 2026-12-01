// NovaTune - note selection, note stabilizer and retune dynamics.
// Works on "frames" (one per analysis hop). No JUCE dependency.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace nt
{
struct CorrectorParams
{
    float refA       = 440.0f;
    std::array<bool, 12> mask { { true, true, true, true, true, true, true, true, true, true, true, true } };
    float speedMs    = 25.0f;   // < 0 : "hard lock" mode
    float amount     = 1.0f;    // 0..1
    float stabilizer = 0.35f;   // 0..1
    float humanize   = 0.2f;    // 0..1
    float vibrato    = 1.0f;    // 0..2 (1 = natural)
    bool  midiMode   = false;
    int   heldNote   = -1;      // 0..127, -1 = none
};

struct Frame
{
    bool  voiced  = false;
    float f0      = 0.0f;   // smoothed input frequency (Hz)
    float midiIn  = 0.0f;   // smoothed input pitch (semitones, A = 69)
    float shift   = 0.0f;   // semitones to apply to this part of the signal
};

class PitchCorrector
{
public:
    void prepare (double sampleRate, int hopSamples)
    {
        dt = (float) hopSamples / (float) sampleRate;
        reset();
    }

    void reset()
    {
        haveNote = false;
        candFrames = 0;
        unvoicedTime = 1.0f;
        histCount = 0;
        shiftRaw = 0.0f;
        center = 0.0f;
        curNote = 0.0f;
        lastShift = 0.0f;
    }

    Frame process (bool voiced, float f0, const CorrectorParams& p)
    {
        Frame out;

        if (! voiced)
        {
            unvoicedTime += dt;
            shiftRaw += (0.0f - shiftRaw) * (1.0f - std::exp (-dt / 0.012f));
            if (unvoicedTime > 0.12f)
            {
                haveNote = false;
                histCount = 0;
                shiftRaw = 0.0f;
            }
            out.voiced = false;
            out.shift  = shiftRaw * p.amount;
            lastShift  = out.shift;
            return out;
        }

        if (unvoicedTime > 0.12f) { histCount = 0; haveNote = false; }
        unvoicedTime = 0.0f;

        const float midiRaw = 69.0f + 12.0f * std::log2 (f0 / p.refA);

        // median of last 5 frames (kills single-frame octave glitches)
        hist[(size_t) histPos] = midiRaw;
        histPos = (histPos + 1) % 5;
        histCount = std::min (histCount + 1, 5);
        float tmp[5];
        for (int i = 0; i < histCount; ++i) tmp[i] = hist[(size_t) (((histPos - 1 - i) % 5 + 5) % 5)];
        for (int a = 1; a < histCount; ++a)
        {
            const float key = tmp[a];
            int b = a - 1;
            while (b >= 0 && tmp[b] > key) { tmp[b + 1] = tmp[b]; --b; }
            tmp[b + 1] = key;
        }
        const float med = tmp[histCount / 2];

        const bool  hard   = p.speedMs < 0.0f;
        float stab = p.stabilizer;
        if (hard) stab = std::min (1.0f, stab + (1.0f - stab) * std::min (1.0f, -p.speedMs / 100.0f) * 0.8f);

        // ---- running centre of the current note (used to ignore vibrato for note decisions)
        if (! haveNote) center = med;
        else            center += (med - center) * (1.0f - std::exp (-dt / 0.12f));
        const float dev = med - center;
        const float dv  = std::fabs (dev) < 0.8f ? center + 0.4f * dev : med;   // decision pitch

        // ---- choose target note --------------------------------------------------------
        const float cand = pickNote (dv, p);
        float target = med;           // no correction if nothing to pick
        const bool hasTarget = cand > -900.0f;

        if (hasTarget)
        {
            if (! haveNote)
            {
                curNote = cand; haveNote = true; center = med; candFrames = 0;
            }
            else if (std::fabs (cand - curNote) > 0.01f)
            {
                if (p.midiMode)
                {
                    curNote = cand; center = med; candFrames = 0;
                }
                else
                {
                    const float dCur  = std::fabs (dv - curNote);
                    const float dCand = std::fabs (dv - cand);
                    const float hyst  = 0.02f + 0.40f * stab;
                    const float holdS = (hard ? 0.010f : 0.0f) + 0.060f * stab;
                    if (dCur - dCand > 2.0f * hyst)
                    {
                        candFrames += 1;
                        if ((float) candFrames * dt >= holdS)
                        {
                            curNote = cand; center = med; candFrames = 0;
                        }
                    }
                    else
                        candFrames = 0;
                }
            }
            else
                candFrames = 0;
            target = curNote;
        }

        // ---- natural pitch components -------------------------------------------------
        const float resid = std::max (-1.0f, std::min (1.0f, med - center));

        float goalShift = 0.0f;
        if (hasTarget)
        {
            const float off  = std::max (-0.5f, std::min (0.5f, center - target));
            const float goal = target + p.humanize * off + p.vibrato * resid;
            goalShift = goal - med;
        }

        // ---- retune speed ---------------------------------------------------------------
        const float tau   = std::max (0.0f, p.speedMs) * 0.001f;
        const float alpha = tau < 1.0e-4f ? 1.0f : 1.0f - std::exp (-dt / tau);
        shiftRaw += (goalShift - shiftRaw) * alpha;
        shiftRaw = std::max (-6.0f, std::min (6.0f, shiftRaw));

        out.voiced = true;
        out.midiIn = med;
        out.f0     = p.refA * std::exp2 ((med - 69.0f) / 12.0f);
        out.shift  = shiftRaw * p.amount;
        lastShift  = out.shift;
        return out;
    }

private:
    // Returns the target note (in semitones, may be fractional only for MIDI) or -1000.
    static float pickNote (float m, const CorrectorParams& p)
    {
        if (p.midiMode)
        {
            if (p.heldNote < 0) return -1000.0f;
            const int pc = p.heldNote % 12;
            return std::floor ((m - (float) pc) / 12.0f + 0.5f) * 12.0f + (float) pc;
        }

        const int n0 = (int) std::lround (m);
        for (int d = 0; d <= 12; ++d)
        {
            const int lo = n0 - d, hi = n0 + d;
            const bool okLo = p.mask[(size_t) (((lo % 12) + 12) % 12)];
            const bool okHi = p.mask[(size_t) (((hi % 12) + 12) % 12)];
            if (okLo && okHi)
                return std::fabs (m - (float) lo) < std::fabs (m - (float) hi) ? (float) lo : (float) hi;
            if (okLo) return (float) lo;
            if (okHi) return (float) hi;
        }
        return -1000.0f;
    }

    float dt = 0.001f;
    bool  haveNote = false;
    int   candFrames = 0;
    float unvoicedTime = 1.0f;
    std::array<float, 5> hist {};
    int   histPos = 0, histCount = 0;
    float shiftRaw = 0.0f, center = 0.0f, curNote = 0.0f, lastShift = 0.0f;
};
} // namespace nt

// NovaTune - pitch detector (McLeod Pitch Method / NSDF on a decimated signal)
// No JUCE dependency, no allocations after prepare().
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nt
{
struct PitchResult
{
    bool  valid   = false;
    float freq    = 0.0f;   // Hz
    float clarity = 0.0f;   // 0..1 (height of the NSDF peak)
    float rms     = 0.0f;   // RMS of the analysis window
};

class PitchDetector
{
public:
    void prepare (double sampleRate, float minHz, float maxHz)
    {
        sr     = sampleRate;
        decim  = std::max (1, (int) std::lround (sr / 12000.0));
        srD    = sr / decim;
        minLag = std::max (2, (int) std::floor (srD / maxHz));
        maxLag = (int) std::ceil (srD / minHz);
        win    = (int) std::ceil (2.2 * maxLag) + 8;

        int ringSize = 1;
        while (ringSize < win * 2) ringSize <<= 1;
        ring.assign ((size_t) ringSize, 0.0f);
        mask = ringSize - 1;
        wp   = 0;
        buf.assign ((size_t) win, 0.0f);
        prefix.assign ((size_t) win + 1, 0.0);
        nsdf.assign ((size_t) maxLag + 4, 0.0f);
        acc = 0.0f;
        cnt = 0;
    }

    // Length of the analysis window in full-rate samples.
    int windowSamples() const { return win * decim; }

    void push (float x)
    {
        acc += x;
        if (++cnt >= decim)
        {
            ring[(size_t) (wp & mask)] = acc / (float) decim;
            ++wp;
            acc = 0.0f;
            cnt = 0;
        }
    }

    PitchResult detect()
    {
        PitchResult r;
        const int W = win;

        double mean = 0.0;
        for (int i = 0; i < W; ++i)
        {
            const float v = ring[(size_t) ((wp - W + i) & mask)];
            buf[(size_t) i] = v;
            mean += v;
        }
        mean /= W;

        prefix[0] = 0.0;
        for (int i = 0; i < W; ++i)
        {
            const float v = buf[(size_t) i] - (float) mean;
            buf[(size_t) i]      = v;
            prefix[(size_t) i + 1] = prefix[(size_t) i] + (double) v * v;
        }

        r.rms = (float) std::sqrt (prefix[(size_t) W] / W);
        if (r.rms < 1.0e-5f)
            return r;

        const int tauMax = maxLag + 1;
        nsdf[0] = 1.0f;

        const float* b0 = buf.data();
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            const int len = W - tau;
            const float* a = b0;
            const float* b = b0 + tau;
            float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
            int j = 0;
            for (; j + 3 < len; j += 4)
            {
                s0 += a[j] * b[j];
                s1 += a[j + 1] * b[j + 1];
                s2 += a[j + 2] * b[j + 2];
                s3 += a[j + 3] * b[j + 3];
            }
            for (; j < len; ++j) s0 += a[j] * b[j];
            const double acf = (double) s0 + s1 + s2 + s3;
            const double m   = prefix[(size_t) len] + (prefix[(size_t) W] - prefix[(size_t) tau]);
            nsdf[(size_t) tau] = m > 1.0e-12 ? (float) (2.0 * acf / m) : 0.0f;
        }

        // Peak picking: highest peak of each positive lobe after the first zero crossing.
        struct Peak { int tau; float v; };
        Peak peaks[24];
        int  np   = 0;
        float best = 0.0f;

        int tau = 1;
        while (tau <= tauMax && nsdf[(size_t) tau] > 0.0f) ++tau;

        while (tau <= tauMax)
        {
            while (tau <= tauMax && nsdf[(size_t) tau] <= 0.0f) ++tau;
            if (tau > tauMax) break;

            int   pk = tau;
            float pv = nsdf[(size_t) tau];
            while (tau <= tauMax && nsdf[(size_t) tau] > 0.0f)
            {
                if (nsdf[(size_t) tau] > pv) { pv = nsdf[(size_t) tau]; pk = tau; }
                ++tau;
            }
            if (pk >= minLag && pk <= maxLag && np < 24)
            {
                peaks[np++] = { pk, pv };
                best = std::max (best, pv);
            }
        }

        if (np == 0)
            return r;

        const float thr = 0.9f * best;
        int sel = 0;
        for (int i = 0; i < np; ++i)
            if (peaks[i].v >= thr) { sel = i; break; }

        const int   t  = peaks[sel].tau;
        const float y0 = nsdf[(size_t) t - 1], y1 = nsdf[(size_t) t], y2 = nsdf[(size_t) t + 1];
        const float den = y0 - 2.0f * y1 + y2;
        float shift = std::fabs (den) > 1.0e-9f ? 0.5f * (y0 - y2) / den : 0.0f;
        shift = std::max (-1.0f, std::min (1.0f, shift));

        const float lag = (float) t + shift;
        r.freq    = (float) (srD / lag);
        r.clarity = std::min (1.0f, y1 - 0.25f * (y0 - y2) * shift);
        r.valid   = true;
        return r;
    }

private:
    double sr = 48000.0, srD = 12000.0;
    int decim = 4, minLag = 10, maxLag = 150, win = 400, mask = 0;
    int64_t wp = 0;
    float acc = 0.0f;
    int   cnt = 0;
    std::vector<float>  ring, buf, nsdf;
    std::vector<double> prefix;
};
} // namespace nt

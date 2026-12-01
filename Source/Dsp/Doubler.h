// NovaTune - simple stereo vocal doubler (two slowly detuned, delayed voices).
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace nt
{
class Doubler
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        int size = 1;
        while ((double) size < sr * 0.1) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        wp = 0;
        ph[0] = 0.0; ph[1] = 1.7;
        const double twoPi = 6.283185307179586;
        inc[0] = twoPi * 0.37 / sr;
        inc[1] = twoPi * 0.53 / sr;
        lvl = lvlTarget = 0.0f;
        wid = widTarget = 0.7f;
    }

    void setTargets (float level, float width) { lvlTarget = level; widTarget = width; }

    void process (float in, float& outL, float& outR)
    {
        buf[(size_t) (wp & mask)] = in;

        lvl += (lvlTarget - lvl) * 0.002f;
        wid += (widTarget - wid) * 0.002f;

        const double base[2]  = { 0.017, 0.026 };
        const double depth[2] = { 0.0018, 0.0024 };
        float v[2];
        for (int i = 0; i < 2; ++i)
        {
            const double d = (base[i] + depth[i] * std::sin (ph[i])) * sr;
            ph[i] += inc[i];
            if (ph[i] > 6.283185307179586) ph[i] -= 6.283185307179586;
            const double rp = (double) wp - d;
            const int64_t i0 = (int64_t) std::floor (rp);
            const float fr = (float) (rp - (double) i0);
            v[i] = buf[(size_t) (i0 & mask)] * (1.0f - fr) + buf[(size_t) ((i0 + 1) & mask)] * fr;
        }
        ++wp;

        const float k = 0.75f * lvl;
        outL = k * (v[0] + (1.0f - wid) * v[1]);
        outR = k * (v[1] + (1.0f - wid) * v[0]);
    }

private:
    double sr = 48000.0;
    std::vector<float> buf;
    int64_t wp = 0, mask = 0;
    double ph[2] { 0, 1.7 }, inc[2] { 0, 0 };
    float lvl = 0, lvlTarget = 0, wid = 0.7f, widTarget = 0.7f;
};
} // namespace nt

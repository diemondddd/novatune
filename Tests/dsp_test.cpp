// Offline test harness for the DSP core:  dsp_test in.raw out.raw sr speed stab amount human vib formant minHz mask12 [mix] [dbl]
#include "../Source/Dsp/TunerCore.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 12) { std::fprintf (stderr, "usage\n"); return 1; }
    const double sr = std::atof (argv[3]);
    nt::TunerParams P;
    P.corr.speedMs = (float) std::atof (argv[4]);
    P.corr.stabilizer = (float) std::atof (argv[5]);
    P.corr.amount = (float) std::atof (argv[6]);
    P.corr.humanize = (float) std::atof (argv[7]);
    P.corr.vibrato = (float) std::atof (argv[8]);
    P.formantSemis = (float) std::atof (argv[9]);
    const float minHz = (float) std::atof (argv[10]);
    const std::string mask = argv[11];
    for (int i = 0; i < 12; ++i) P.corr.mask[(size_t) i] = mask[(size_t) i] == '1';
    P.mix = argc > 12 ? (float) std::atof (argv[12]) : 1.0f;
    P.dblLevel = argc > 13 ? (float) std::atof (argv[13]) : 0.0f;

    FILE* f = std::fopen (argv[1], "rb");
    std::vector<float> in;
    float buf[4096];
    size_t n;
    while ((n = std::fread (buf, sizeof (float), 4096, f)) > 0) in.insert (in.end(), buf, buf + n);
    std::fclose (f);

    nt::TunerCore core;
    core.prepare (sr, minHz);
    std::fprintf (stderr, "latency %d samples (%.1f ms)\n", core.latency(), 1000.0 * core.latency() / sr);

    std::vector<float> outL (in.size()), outR (in.size());
    const size_t blk = 441;
    for (size_t i = 0; i < in.size(); i += blk)
    {
        const int m = (int) std::min (blk, in.size() - i);
        core.process (in.data() + i, in.data() + i, outL.data() + i, outR.data() + i, m, P);
    }
    f = std::fopen (argv[2], "wb");
    std::fwrite (outL.data(), sizeof (float), outL.size(), f);
    std::fclose (f);
    return 0;
}

#pragma once

#include <array>
#include <algorithm>
#include "Filters.h"
#include "ModeProfile.h"

namespace rx950
{
/**
    Filtro de reconstrucción analógico (LOW-PASS FILTER).

    Dos SVF TPT en cascada: 24 dB/oct en CLEAN (Butterworth, sin realce) y
    CLASSIC (con un ligero realce cerca del corte, típico de los filtros de
    reconstrucción de los samplers de los 80), 12 dB/oct en DIRTY.

    Ambas secciones se calculan siempre, así que cambiar de modo no deja
    estados "fríos" que provoquen clics. Es un pasa-bajos puro: los graves
    pasan con ganancia unitaria y fase mínima.
*/
class AnalogFilterStage
{
public:
    static constexpr int kMaxChannels = 2;

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        lastCutoff = -1.0;
        lastProfile = nullptr;
        for (auto& s : s1) s.reset();
        for (auto& s : s2) s.reset();
    }

    void process (double* const* channels, int numChannels, int numSamples,
                  const double* cutoff, const ModeProfile& p) noexcept
    {
        numChannels = std::min (numChannels, kMaxChannels);
        const double maxFc = fs * 0.45;

        for (int i = 0; i < numSamples; ++i)
        {
            const double fc = std::min (cutoff[i], maxFc);

            if (fc != lastCutoff || &p != lastProfile)
            {
                c1.setLowpass (fc, p.lpfQ1, fs);
                c2.setLowpass (fc, p.lpfQ2, fs);
                lastCutoff = fc;
                lastProfile = &p;
            }

            for (int c = 0; c < numChannels; ++c)
            {
                const double y1 = s1[(size_t) c].processLowpass (c1, channels[c][i]);
                const double y2 = s2[(size_t) c].processLowpass (c2, y1);
                channels[c][i] = p.lpfStages == 2 ? y2 : y1;
            }
        }
    }

private:
    double fs = 44100.0;
    double lastCutoff = -1.0;
    const ModeProfile* lastProfile = nullptr;
    SvfCoeffs c1, c2;
    std::array<SvfState, kMaxChannels> s1 {}, s2 {};
};
} // namespace rx950

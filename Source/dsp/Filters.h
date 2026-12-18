#pragma once

#include <cmath>

namespace rx950
{
constexpr double kPi = 3.14159265358979323846;

//==============================================================================
/** Coeficientes de un filtro de variable de estado TPT (Zavalishin).
    Estable con modulación rápida de la frecuencia de corte, ideal para
    filtros que siguen a un parámetro suavizado. */
struct SvfCoeffs
{
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;

    void setLowpass (double cutoffHz, double q, double sampleRate) noexcept
    {
        const double g = std::tan (kPi * cutoffHz / sampleRate);
        const double k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
};

struct SvfState
{
    double ic1 = 0.0, ic2 = 0.0;

    void reset() noexcept { ic1 = ic2 = 0.0; }

    inline double processLowpass (const SvfCoeffs& c, double v0) noexcept
    {
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v2;
    }
};

//==============================================================================
/** Biquad (forma directa transpuesta II) con diseños de shelving RBJ. */
struct BiquadCoeffs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    static BiquadCoeffs lowShelf (double sampleRate, double freq, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * freq / sampleRate;
        const double cs = std::cos (w), sn = std::sin (w);
        const double alpha = sn / (2.0 * q);
        const double sA = 2.0 * std::sqrt (A) * alpha;

        const double a0 = (A + 1.0) + (A - 1.0) * cs + sA;
        BiquadCoeffs c;
        c.b0 = A * ((A + 1.0) - (A - 1.0) * cs + sA) / a0;
        c.b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cs) / a0;
        c.b2 = A * ((A + 1.0) - (A - 1.0) * cs - sA) / a0;
        c.a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cs) / a0;
        c.a2 = ((A + 1.0) + (A - 1.0) * cs - sA) / a0;
        return c;
    }

    static BiquadCoeffs highShelf (double sampleRate, double freq, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * freq / sampleRate;
        const double cs = std::cos (w), sn = std::sin (w);
        const double alpha = sn / (2.0 * q);
        const double sA = 2.0 * std::sqrt (A) * alpha;

        const double a0 = (A + 1.0) - (A - 1.0) * cs + sA;
        BiquadCoeffs c;
        c.b0 = A * ((A + 1.0) + (A - 1.0) * cs + sA) / a0;
        c.b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cs) / a0;
        c.b2 = A * ((A + 1.0) + (A - 1.0) * cs - sA) / a0;
        c.a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cs) / a0;
        c.a2 = ((A + 1.0) - (A - 1.0) * cs - sA) / a0;
        return c;
    }
};

struct BiquadState
{
    double z1 = 0.0, z2 = 0.0;

    void reset() noexcept { z1 = z2 = 0.0; }

    inline double process (const BiquadCoeffs& c, double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

//==============================================================================
/** Bloqueador de DC de un polo (~3 Hz). Elimina el offset que generan la
    saturación asimétrica y la cuantización truncada sin tocar los graves. */
struct DcBlocker
{
    double r = 0.9993, x1 = 0.0, y1 = 0.0;

    void prepare (double sampleRate, double cutoffHz = 5.0) noexcept
    {
        r = std::exp (-2.0 * kPi * cutoffHz / sampleRate);
        reset();
    }

    void reset() noexcept { x1 = y1 = 0.0; }

    inline double process (double x) noexcept
    {
        const double y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};
} // namespace rx950

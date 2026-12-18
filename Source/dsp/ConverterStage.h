#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include "Filters.h"
#include "ModeProfile.h"

namespace rx950
{
/**
    Etapa de conversión AD/DA: SAMPLE RATE + BIT DEPTH.

    Modelo:
      ADC  -> filtro anti-aliasing (según modo) -> sample & hold a la frecuencia
              objetivo -> cuantización lineal sin dither (como un ADC de 12 bits).
      DAC  -> escalera R-2R con pequeños errores de peso por bit (no linealidad
              diferencial) -> retención de orden cero (zero-order hold).

    Detalles para que suene a conversor y no a "bitcrusher":
      * El instante de muestreo se calcula con precisión fraccionaria y la señal
        se interpola en ese instante, así que el reloj del sampler no queda
        atado a la rejilla de muestras del host.
      * Cada escalón del zero-order hold se suaviza con un polyBLEP de 2 puntos.
        Esto elimina el "jitter" que aparece cuando la relación entre la
        frecuencia del host y la objetivo no es entera (ruido inarmónico ajeno
        al carácter buscado) y deja intactos el aliasing y las imágenes reales
        del conversor. Cuesta 1 muestra de latencia, fija y siempre reportada.
      * SAMPLE RATE y BIT DEPTH son independientes: cualquiera puede estar
        desactivado sin afectar al otro.
*/
class ConverterStage
{
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kMaxBits = 16;

    ConverterStage()
    {
        // Errores de peso de bit fijos (semilla constante = "unidad" reproducible).
        // Índice 0 = MSB. Los bits menos significativos son relativamente menos precisos.
        std::uint32_t seed = 950u;
        for (int j = 0; j < kMaxBits; ++j)
        {
            seed = seed * 1664525u + 1013904223u;
            const double r = ((seed >> 8) / double (1u << 24)) * 2.0 - 1.0;
            relativeBitError[(size_t) j] = r * 0.0025 * (1.0 + 0.15 * j);
        }
    }

    void prepare (double sampleRate) noexcept
    {
        hostRate = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        phase = 0.0;
        lastPreRate = -1.0;
        lastPreProfile = nullptr;
        for (auto& s : state)
            s = ChannelState{};
    }

    /** Procesa in-place. rate[] y bits[] son valores por muestra (ya suavizados). */
    void process (double* const* channels, int numChannels, int numSamples,
                  const double* rate, const double* bits,
                  bool sampleRateOn, bool bitDepthOn,
                  const ModeProfile& profile, bool& clipped) noexcept
    {
        numChannels = std::min (numChannels, kMaxChannels);

        for (int i = 0; i < numSamples; ++i)
        {
            const double r = rate[i];
            const bool hold = sampleRateOn && r < hostRate * 0.995;
            const double step = r / hostRate;

            if (hold)
                updatePreFilter (r, profile);

            bool event = false;
            double frac = 0.0; // distancia (en muestras del host) desde el instante de muestreo

            if (hold)
            {
                phase += step;
                if (phase >= 1.0)
                {
                    phase -= std::floor (phase);
                    event = true;
                    frac = std::clamp (phase / step, 0.0, 0.999999);
                }
            }

            Quantiser q;
            if (bitDepthOn)
                q.setup (bits[i], profile);

            for (int c = 0; c < numChannels; ++c)
            {
                auto& s = state[(size_t) c];
                const double x = channels[c][i];
                double out;

                if (hold)
                {
                    const double xf = preFilter (s, x, profile);

                    if (event)
                    {
                        // Valor en el instante exacto de muestreo (interpolación lineal).
                        const double sampled = xf - frac * (xf - s.prevFiltered);
                        const double value = bitDepthOn ? quantise (q, sampled, clipped) : sampled;

                        // Escalón del zero-order hold con corrección polyBLEP.
                        const double h = value - s.held;
                        s.held = value;
                        s.pending += h * 0.5 * frac * frac;                // muestra anterior
                        out = s.held - h * 0.5 * (1.0 - frac) * (1.0 - frac); // muestra actual
                    }
                    else
                    {
                        out = s.held;
                    }

                    s.prevFiltered = xf;
                }
                else
                {
                    // Sin reducción de frecuencia: el filtro sigue "caliente" para
                    // que al reactivarlo no haya transitorios.
                    s.prevFiltered = preFilter (s, x, profile);
                    out = bitDepthOn ? quantise (q, x, clipped) : x;
                    s.held = out;
                }

                // Una muestra de retardo fija (necesaria para el polyBLEP).
                channels[c][i] = s.pending;
                s.pending = out;
            }
        }
    }

    static constexpr int getLatencySamples() noexcept { return 1; }

private:
    struct ChannelState
    {
        double held = 0.0, pending = 0.0, prevFiltered = 0.0;
        SvfState pre1, pre2;
    };

    struct Quantiser
    {
        double levels = 2048.0, invLevels = 1.0 / 2048.0;
        int numBits = 12;
        double dnl = 0.0;
        bool truncate = false;

        void setup (double bits, const ModeProfile& p) noexcept
        {
            bits = std::clamp (bits, 1.0, (double) kMaxBits);
            levels = std::exp2 (bits - 1.0);
            invLevels = 1.0 / levels;
            numBits = std::clamp ((int) std::ceil (bits - 1.0e-9), 1, kMaxBits);
            dnl = p.dnlAmount;
            truncate = p.truncate;
        }
    };

    inline double quantise (const Quantiser& q, double x, bool& clipped) const noexcept
    {
        // El ADC satura de forma dura a fondo de escala (como el hardware).
        if (x >= 1.0 || x < -1.0)
            clipped = true;

        double v = std::clamp (x * q.levels, -q.levels, q.levels - 1.0);
        const double code = q.truncate ? std::floor (v) : std::floor (v + 0.5);
        double y = code * q.invLevels;

        if (q.dnl > 0.0)
        {
            // DAC R-2R: cada bit activo aporta su peso con un pequeño error.
            // Centrado (bit=1 -> +0.5, bit=0 -> -0.5) para no generar DC.
            // El salto del MSB en el paso por cero produce la típica
            // distorsión de cruce de bajo nivel de los DAC antiguos.
            const std::int64_t half = std::int64_t (1) << (q.numBits - 1);
            const std::int64_t maxU = (std::int64_t (1) << q.numBits) - 1;
            const std::int64_t u = std::clamp ((std::int64_t) code + half, (std::int64_t) 0, maxU);

            double err = 0.0;
            for (int k = 0; k < q.numBits; ++k)
            {
                const double sign = ((u >> k) & 1) ? 0.5 : -0.5;
                err += sign * relativeBitError[(size_t) (q.numBits - 1 - k)] * double (std::int64_t (1) << k);
            }
            y += q.dnl * err * q.invLevels;
        }

        return y;
    }

    void updatePreFilter (double r, const ModeProfile& p) noexcept
    {
        if (p.preFilterStages == 0)
            return;

        if (&p == lastPreProfile && std::abs (r - lastPreRate) <= lastPreRate * 0.002)
            return;

        lastPreRate = r;
        lastPreProfile = &p;

        const double fc = std::clamp (r * p.preFilterRatio, 20.0, hostRate * 0.45);

        if (p.preFilterStages == 1)
        {
            pre1.setLowpass (fc, 0.7071, hostRate);
        }
        else
        {
            pre1.setLowpass (fc, 0.5412, hostRate);
            pre2.setLowpass (fc, 1.3066, hostRate);
        }
    }

    inline double preFilter (ChannelState& s, double x, const ModeProfile& p) noexcept
    {
        if (p.preFilterStages == 0)
            return x;

        const double y1 = s.pre1.processLowpass (pre1, x);
        return p.preFilterStages == 1 ? y1 : s.pre2.processLowpass (pre2, y1);
    }

    double hostRate = 44100.0;
    double phase = 0.0;
    double lastPreRate = -1.0;
    const ModeProfile* lastPreProfile = nullptr;
    SvfCoeffs pre1, pre2;
    std::array<ChannelState, kMaxChannels> state {};
    std::array<double, kMaxBits> relativeBitError {};
};
} // namespace rx950

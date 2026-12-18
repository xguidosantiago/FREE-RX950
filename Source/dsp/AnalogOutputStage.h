#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <memory>
#include <vector>
#include "Filters.h"
#include "ModeProfile.h"

namespace rx950
{
/**
    Etapa de salida analógica (ANALOG SATURATION).

    Cadena:
        pre-énfasis (shelf de agudos +g)
        -> sobremuestreo (OFF / 2x / 4x, IIR polifásico de media banda)
        -> no linealidad asimétrica tipo amplificador de salida
        -> diezmado
        -> de-énfasis (shelf de agudos -g, inverso exacto del anterior)
        -> refuerzo sutil de cuerpo en graves

    La no linealidad está normalizada para tener ganancia unitaria en
    pequeña señal: con ajustes moderados solo "redondea" los picos (densidad
    y pegada) en lugar de distorsionar. El pre/de-énfasis hace que la
    saturación dependa de la frecuencia: los agudos se colorean más que los
    graves, que conservan cuerpo y ataque.
*/
class AnalogOutputStage
{
public:
    static constexpr int kMaxChannels = 2;

    void prepare (double sampleRate, int maxBlockSize, int numChannels)
    {
        fs = sampleRate;
        channels = std::clamp (numChannels, 1, kMaxChannels);

        for (int k = 1; k <= 2; ++k)
        {
            oversamplers[(size_t) k] = std::make_unique<juce::dsp::Oversampling<double>> (
                (size_t) channels, (size_t) k,
                juce::dsp::Oversampling<double>::filterHalfBandPolyphaseIIR,
                true,   // máxima calidad
                true);  // latencia entera (para compensar el camino dry exactamente)
            oversamplers[(size_t) k]->initProcessing ((size_t) maxBlockSize);
        }

        const auto n = (size_t) maxBlockSize;
        drive.assign (n, 1.0);
        bias.assign (n, 0.0);
        tanhBias.assign (n, 0.0);
        norm.assign (n, 1.0);
        wetAmount.assign (n, 0.0);

        reset();
    }

    void reset() noexcept
    {
        for (auto& os : oversamplers)
            if (os != nullptr)
                os->reset();

        for (auto& s : preEmphasis) s.reset();
        for (auto& s : deEmphasis) s.reset();
        for (auto& s : lowBody) s.reset();
        lastAmount = -1.0;
        lastProfile = nullptr;
    }

    /** 0 = OFF, 1 = 2x, 2 = 4x */
    void setOversampling (int index) noexcept
    {
        current = std::clamp (index, 0, 2);
        if (oversamplers[(size_t) current] != nullptr)
            oversamplers[(size_t) current]->reset();
    }

    int getLatencySamples (int index) const noexcept
    {
        index = std::clamp (index, 0, 2);
        if (index == 0 || oversamplers[(size_t) index] == nullptr)
            return 0;
        return (int) std::lround (oversamplers[(size_t) index]->getLatencyInSamples());
    }

    /** Si enabled == false la etapa es transparente, pero el sobremuestreo se sigue
        ejecutando para que la latencia reportada no cambie al activar/desactivar. */
    void process (double* const* data, int numChannels, int numSamples,
                  const double* amount, bool enabled, const ModeProfile& p) noexcept
    {
        numChannels = std::min (numChannels, channels);

        if (enabled)
        {
            double avg = 0.0;
            for (int i = 0; i < numSamples; ++i)
            {
                const double a = amount[i];
                avg += a;

                // Curva progresiva: la primera mitad del recorrido colorea con suavidad,
                // el último tramo entra en saturación real.
                const double d = std::pow (10.0, a * std::sqrt (a) * p.satMaxDriveDb / 20.0);
                const double b = p.satBias * a;
                const double tb = std::tanh (b);
                drive[(size_t) i] = d;
                bias[(size_t) i] = b;
                tanhBias[(size_t) i] = tb;
                norm[(size_t) i] = 1.0 / (d * (1.0 - tb * tb)); // ganancia unitaria en pequeña señal
                wetAmount[(size_t) i] = std::min (1.0, a * 3.0);
            }
            avg /= std::max (1, numSamples);
            updateShelves (avg, p);

            for (int c = 0; c < numChannels; ++c)
                for (int i = 0; i < numSamples; ++i)
                    data[c][i] = preEmphasis[(size_t) c].process (preCoeffs, data[c][i]);
        }

        juce::dsp::AudioBlock<double> block (data, (size_t) numChannels, (size_t) numSamples);

        if (current == 0)
        {
            if (enabled)
                shape (block, 0);
        }
        else
        {
            auto& os = *oversamplers[(size_t) current];
            auto up = os.processSamplesUp (block);
            if (enabled)
                shape (up, current);
            os.processSamplesDown (block);
        }

        if (enabled)
        {
            for (int c = 0; c < numChannels; ++c)
                for (int i = 0; i < numSamples; ++i)
                {
                    double y = deEmphasis[(size_t) c].process (deCoeffs, data[c][i]);
                    data[c][i] = lowBody[(size_t) c].process (bodyCoeffs, y);
                }
        }
    }

private:
    void shape (juce::dsp::AudioBlock<double>& block, int log2Factor) noexcept
    {
        const auto n = block.getNumSamples();

        for (size_t c = 0; c < block.getNumChannels(); ++c)
        {
            double* d = block.getChannelPointer (c);

            for (size_t j = 0; j < n; ++j)
            {
                const size_t k = j >> log2Factor;
                const double x = d[j];
                const double y = (std::tanh (drive[k] * x + bias[k]) - tanhBias[k]) * norm[k];
                d[j] = x + wetAmount[k] * (y - x);
            }
        }
    }

    void updateShelves (double amount, const ModeProfile& p) noexcept
    {
        if (&p == lastProfile && std::abs (amount - lastAmount) < 0.002)
            return;

        lastAmount = amount;
        lastProfile = &p;

        const double emph = p.emphasisDb * amount;
        preCoeffs  = BiquadCoeffs::highShelf (fs, 3000.0, 0.7071,  emph);
        deCoeffs   = BiquadCoeffs::highShelf (fs, 3000.0, 0.7071, -emph);
        bodyCoeffs = BiquadCoeffs::lowShelf  (fs,   90.0, 0.7071, p.lowBodyDb * amount);
    }

    double fs = 44100.0;
    int channels = 2;
    int current = 0;
    std::array<std::unique_ptr<juce::dsp::Oversampling<double>>, 3> oversamplers;

    std::vector<double> drive, bias, tanhBias, norm, wetAmount;

    BiquadCoeffs preCoeffs, deCoeffs, bodyCoeffs;
    std::array<BiquadState, kMaxChannels> preEmphasis {}, deEmphasis {}, lowBody {};
    double lastAmount = -1.0;
    const ModeProfile* lastProfile = nullptr;
};
} // namespace rx950

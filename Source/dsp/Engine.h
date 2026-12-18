#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>
#include "ModeProfile.h"
#include "Filters.h"
#include "ConverterStage.h"
#include "AnalogFilterStage.h"
#include "AnalogOutputStage.h"

namespace rx950
{
/** Parámetros del motor en unidades reales (independiente de JUCE/APVTS). */
struct EngineParams
{
    double inputGainDb   = 0.0;
    double outputGainDb  = 0.0;
    double sampleRateHz  = 26040.0;
    double bitDepth      = 12.0;
    double saturation    = 0.35;   // 0..1
    double cutoffHz      = 12000.0;
    double mix           = 1.0;    // 0..1
    int    mode          = 1;      // 0 CLEAN 12-BIT, 1 CLASSIC S950, 2 DIRTY
    int    oversampling  = 1;      // 0 OFF, 1 2x, 2 4x
    bool   sampleRateOn  = true;
    bool   bitDepthOn    = true;
    bool   saturationOn  = true;
    bool   filterOn      = true;
    bool   autoGain      = false;
};

/**
    Motor DSP completo. Arquitectura modular, en este orden:

      INPUT GAIN -> [ConverterStage: SR + BITS] -> [AnalogFilterStage: LPF]
      -> [AnalogOutputStage: SATURATION + sobremuestreo] -> bloqueador de DC
      -> compensación automática de ganancia (opcional) -> MIX (dry alineado)
      -> OUTPUT GAIN

    Todo el procesamiento interno es en double (64 bits). El camino dry se
    retrasa exactamente la latencia del camino wet, así MIX nunca produce
    filtrado en peine.
*/
class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Llamar al principio de cada bloque. snap = saltar el suavizado (prepare/carga de estado). */
    void setParameters (const EngineParams& p, bool snap = false);

    void process (juce::AudioBuffer<float>& buffer);
    void process (juce::AudioBuffer<double>& buffer);

    int getLatencySamples() const noexcept { return latency; }

    bool consumeInputClip() noexcept  { return inputClip.exchange (false); }
    bool consumeOutputClip() noexcept { return outputClip.exchange (false); }

private:
    void processChunk (double* const* ch, int numCh, int n);

    double fs = 44100.0;
    int maxBlock = 512;
    int channels = 2;

    ConverterStage converter;
    AnalogFilterStage filter;
    AnalogOutputStage output;
    std::array<DcBlocker, 2> dcBlockers;

    juce::SmoothedValue<double> inGain { 1.0 }, outGain { 1.0 }, bits { 12.0 }, sat { 0.0 }, mix { 1.0 };
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> rate { 26040.0 }, cutoff { 12000.0 };

    std::vector<double> inGainArr, outGainArr, rateArr, bitsArr, satArr, cutoffArr, mixArr;

    juce::AudioBuffer<double> work, dry;

    static constexpr int ringSize = 1024; // potencia de 2, > latencia máxima
    std::array<std::array<double, ringSize>, 2> ring {};
    int ringPos = 0;

    EngineParams params;
    int oversamplingIndex = -1;
    int latency = ConverterStage::getLatencySamples();

    // Compensación automática de ganancia
    double dryMs = 0.0, wetMs = 0.0, agGain = 1.0, agTarget = 1.0, msCoef = 0.0, agCoef = 0.0;

    std::atomic<bool> inputClip { false }, outputClip { false };
};
} // namespace rx950

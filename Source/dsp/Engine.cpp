#include "Engine.h"

namespace rx950
{
void Engine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    fs = sampleRate;
    maxBlock = std::max (16, maxBlockSize);
    channels = std::clamp (numChannels, 1, 2);

    converter.prepare (fs);
    filter.prepare (fs);
    output.prepare (fs, maxBlock, channels);
    for (auto& d : dcBlockers)
        d.prepare (fs, 3.0);

    const auto n = (size_t) maxBlock;
    for (auto* v : { &inGainArr, &outGainArr, &rateArr, &bitsArr, &satArr, &cutoffArr, &mixArr })
        v->assign (n, 0.0);

    work.setSize (channels, maxBlock, false, true, true);
    dry.setSize (channels, maxBlock, false, true, true);

    inGain.reset (fs, 0.03);
    outGain.reset (fs, 0.03);
    mix.reset (fs, 0.03);
    bits.reset (fs, 0.05);
    sat.reset (fs, 0.05);
    rate.reset (fs, 0.05);
    cutoff.reset (fs, 0.03);

    msCoef = 1.0 - std::exp (-1.0 / (0.4 * fs));   // detector RMS de ~400 ms
    agCoef = 1.0 - std::exp (-1.0 / (0.05 * fs));  // suavizado de la ganancia ~50 ms

    oversamplingIndex = -1; // fuerza la reconfiguración en setParameters
    reset();
}

void Engine::reset()
{
    converter.reset();
    filter.reset();
    output.reset();
    for (auto& d : dcBlockers)
        d.reset();
    for (auto& r : ring)
        r.fill (0.0);
    ringPos = 0;
    dryMs = wetMs = 0.0;
    agGain = agTarget = 1.0;
}

void Engine::setParameters (const EngineParams& p, bool snap)
{
    params = p;

    const double inG  = juce::Decibels::decibelsToGain (p.inputGainDb, -120.0);
    const double outG = juce::Decibels::decibelsToGain (p.outputGainDb, -120.0);
    const double r    = std::clamp (p.sampleRateHz, 1000.0, fs);
    const double fc   = std::clamp (p.cutoffHz, 20.0, fs * 0.5);

    if (snap)
    {
        inGain.setCurrentAndTargetValue (inG);
        outGain.setCurrentAndTargetValue (outG);
        rate.setCurrentAndTargetValue (r);
        bits.setCurrentAndTargetValue (p.bitDepth);
        sat.setCurrentAndTargetValue (p.saturation);
        cutoff.setCurrentAndTargetValue (fc);
        mix.setCurrentAndTargetValue (p.mix);
    }
    else
    {
        inGain.setTargetValue (inG);
        outGain.setTargetValue (outG);
        rate.setTargetValue (r);
        bits.setTargetValue (p.bitDepth);
        sat.setTargetValue (p.saturation);
        cutoff.setTargetValue (fc);
        mix.setTargetValue (p.mix);
    }

    if (p.oversampling != oversamplingIndex)
    {
        oversamplingIndex = std::clamp (p.oversampling, 0, 2);
        output.setOversampling (oversamplingIndex);
        latency = ConverterStage::getLatencySamples() + output.getLatencySamples (oversamplingIndex);
        for (auto& rr : ring)
            rr.fill (0.0);
    }
}

void Engine::process (juce::AudioBuffer<float>& buffer)
{
    const int numCh = std::min (buffer.getNumChannels(), channels);
    const int total = buffer.getNumSamples();

    for (int offset = 0; offset < total; offset += maxBlock)
    {
        const int n = std::min (maxBlock, total - offset);

        for (int c = 0; c < numCh; ++c)
        {
            const float* src = buffer.getReadPointer (c, offset);
            double* dst = work.getWritePointer (c);
            for (int i = 0; i < n; ++i)
                dst[i] = (double) src[i];
        }

        processChunk (work.getArrayOfWritePointers(), numCh, n);

        for (int c = 0; c < numCh; ++c)
        {
            const double* src = work.getReadPointer (c);
            float* dst = buffer.getWritePointer (c, offset);
            for (int i = 0; i < n; ++i)
                dst[i] = (float) src[i];
        }
    }
}

void Engine::process (juce::AudioBuffer<double>& buffer)
{
    const int numCh = std::min (buffer.getNumChannels(), channels);
    const int total = buffer.getNumSamples();

    for (int offset = 0; offset < total; offset += maxBlock)
    {
        const int n = std::min (maxBlock, total - offset);
        double* ptrs[2] = { nullptr, nullptr };
        for (int c = 0; c < numCh; ++c)
            ptrs[c] = buffer.getWritePointer (c, offset);

        processChunk (ptrs, numCh, n);
    }
}

void Engine::processChunk (double* const* ch, int numCh, int n)
{
    // 1) Valores de parámetros suavizados por muestra (sin clics ni saltos).
    for (int i = 0; i < n; ++i)
    {
        inGainArr[(size_t) i]  = inGain.getNextValue();
        outGainArr[(size_t) i] = outGain.getNextValue();
        rateArr[(size_t) i]    = rate.getNextValue();
        bitsArr[(size_t) i]    = bits.getNextValue();
        satArr[(size_t) i]     = sat.getNextValue();
        cutoffArr[(size_t) i]  = cutoff.getNextValue();
        mixArr[(size_t) i]     = mix.getNextValue();
    }

    const auto& profile = getModeProfile (params.mode);

    // 2) Camino dry retrasado exactamente la latencia del camino wet.
    for (int c = 0; c < numCh; ++c)
    {
        auto& r = ring[(size_t) c];
        double* d = dry.getWritePointer (c);
        int pos = ringPos;
        for (int i = 0; i < n; ++i)
        {
            r[(size_t) pos] = ch[c][i];
            d[i] = r[(size_t) ((pos - latency) & (ringSize - 1))];
            pos = (pos + 1) & (ringSize - 1);
        }
    }
    ringPos = (ringPos + n) & (ringSize - 1);

    // 3) INPUT GAIN + detección de clip a la entrada del conversor.
    bool inClip = false;
    for (int c = 0; c < numCh; ++c)
        for (int i = 0; i < n; ++i)
        {
            const double x = ch[c][i] * inGainArr[(size_t) i];
            inClip |= std::abs (x) >= 1.0;
            ch[c][i] = x;
        }

    // 4) Conversión AD/DA (SAMPLE RATE + BIT DEPTH).
    converter.process (ch, numCh, n, rateArr.data(), bitsArr.data(),
                       params.sampleRateOn, params.bitDepthOn, profile, inClip);
    if (inClip)
        inputClip.store (true);

    // 5) Filtro de reconstrucción.
    if (params.filterOn)
        filter.process (ch, numCh, n, cutoffArr.data(), profile);

    // 6) Etapa analógica de salida.
    output.process (ch, numCh, n, satArr.data(), params.saturationOn, profile);

    // 7) DC, compensación automática, mezcla y ganancia de salida.
    bool outClip = false;
    const double invCh = 1.0 / numCh;

    for (int i = 0; i < n; ++i)
    {
        double dSum = 0.0, wSum = 0.0;
        for (int c = 0; c < numCh; ++c)
        {
            const double w = dcBlockers[(size_t) c].process (ch[c][i]);
            ch[c][i] = w;
            const double d = dry.getSample (c, i);
            dSum += d * d;
            wSum += w * w;
        }

        dryMs += msCoef * (dSum * invCh - dryMs);
        wetMs += msCoef * (wSum * invCh - wetMs);

        if (params.autoGain)
        {
            if (dryMs > 1.0e-8) // por encima de -80 dBFS; en silencio mantiene la ganancia
                agTarget = std::clamp (std::sqrt ((dryMs + 1.0e-12) / (wetMs + 1.0e-12)), 0.125, 4.0);
        }
        else
        {
            agTarget = 1.0;
        }
        agGain += agCoef * (agTarget - agGain);

        const double m = mixArr[(size_t) i];
        const double og = outGainArr[(size_t) i];

        for (int c = 0; c < numCh; ++c)
        {
            const double y = (dry.getSample (c, i) * (1.0 - m) + ch[c][i] * agGain * m) * og;
            outClip |= std::abs (y) >= 1.0;
            ch[c][i] = y;
        }
    }

    if (outClip)
        outputClip.store (true);
}
} // namespace rx950

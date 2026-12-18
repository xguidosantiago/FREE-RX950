// Tests offline del motor DSP y del procesador.
// Uso: RX950Tests [carpeta_salida_para_capturas]

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <random>
#include <chrono>
#include "dsp/Engine.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

using namespace rx950;

static int failures = 0;

static void check (bool ok, const juce::String& what)
{
    std::printf ("[%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

static double toDb (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-20)); }

/** Amplitud de una frecuencia (Goertzel con ventana de Hann). */
static double toneAmplitude (const std::vector<double>& x, double freq, double fs, size_t start = 0)
{
    const size_t n = x.size() - start;
    const double w = 2.0 * kPi * freq / fs;
    const double coeff = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0, wsum = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) (n - 1));
        wsum += win;
        const double s0 = x[start + i] * win + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double re = s1 - s2 * std::cos (w), im = s2 * std::sin (w);
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

static std::vector<double> sine (double freq, double amp, double fs, size_t n)
{
    std::vector<double> v (n);
    for (size_t i = 0; i < n; ++i)
        v[i] = amp * std::sin (2.0 * kPi * freq * (double) i / fs);
    return v;
}

/** Procesa una señal mono duplicada en estéreo; devuelve el canal izquierdo. */
static std::vector<double> run (const EngineParams& p, const std::vector<double>& in, double fs,
                                int block = 512, int* latencyOut = nullptr)
{
    Engine e;
    e.prepare (fs, block, 2);
    e.setParameters (p, true);
    if (latencyOut) *latencyOut = e.getLatencySamples();

    juce::AudioBuffer<double> buf (2, block);
    std::vector<double> out (in.size());
    for (size_t pos = 0; pos < in.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, in.size() - pos);
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                buf.setSample (c, i, in[pos + (size_t) i]);
        e.setParameters (p);
        e.process (buf);
        for (int i = 0; i < n; ++i)
            out[pos + (size_t) i] = buf.getSample (0, i);
    }
    return out;
}

static EngineParams allOff()
{
    EngineParams p;
    p.sampleRateOn = p.bitDepthOn = p.saturationOn = p.filterOn = false;
    p.oversampling = 0;
    p.mix = 1.0;
    return p;
}

static double nullDb (const std::vector<double>& a, const std::vector<double>& ref, int delay, size_t skip)
{
    double e = 0.0, r = 0.0;
    for (size_t i = skip; i < a.size(); ++i)
    {
        const double rv = ref[i - (size_t) delay];
        e += (a[i] - rv) * (a[i] - rv);
        r += rv * rv;
    }
    return 10.0 * std::log10 (std::max (e, 1e-30) / std::max (r, 1e-30));
}

//==============================================================================
static void engineTests()
{
    const double fs = 44100.0;
    const size_t N = 1 << 16;

    // 1) Todas las etapas desactivadas = transparente (salvo el bloqueador de DC a 5 Hz).
    {
        int lat = 0;
        auto in = sine (1000.0, 0.5, fs, N);
        auto out = run (allOff(), in, fs, 512, &lat);
        const double nd = nullDb (out, in, lat, 4096);
        check (lat == 1 && nd < -40.0, juce::String ("Bypass de etapas transparente: latencia ") + juce::String (lat)
                                           + ", residuo " + juce::String (nd, 1) + " dB");
    }

    // 2) MIX = 0 devuelve el dry exacto, alineado con la latencia (4x).
    {
        EngineParams p;
        p.oversampling = 2;
        p.mix = 0.0;
        int lat = 0;
        auto in = sine (440.0, 0.7, fs, N);
        auto out = run (p, in, fs, 512, &lat);
        double maxErr = 0.0;
        for (size_t i = (size_t) lat; i < N; ++i)
            maxErr = std::max (maxErr, std::abs (out[i] - in[i - (size_t) lat]));
        check (maxErr < 1e-12, "MIX 0 = dry exacto con 4x (latencia " + juce::String (lat) + ", error " + juce::String (maxErr) + ")");
    }

    // 3) La latencia del sobremuestreo está bien compensada (dry/wet en fase).
    //    Referencia: misma cadena sin sobremuestreo (incluye el bloqueador de DC).
    {
        int latRef = 0;
        auto in = sine (200.0, 0.5, fs, N);
        auto ref = run (allOff(), in, fs, 512, &latRef);
        for (int os = 1; os <= 2; ++os)
        {
            EngineParams p = allOff();
            p.oversampling = os;
            int lat = 0;
            auto out = run (p, in, fs, 512, &lat);
            const double nd = nullDb (out, ref, lat - latRef, 4096);
            check (nd < -40.0, "Alineación wet/dry con " + juce::String (os == 1 ? "2x" : "4x") + ": latencia "
                                   + juce::String (lat) + ", residuo a 200 Hz " + juce::String (nd, 1) + " dB");
        }
    }

    // 4) Cuantización de 12 bits: error RMS cercano al teórico (LSB/sqrt(12) = -77 dBFS)
    //    más el pequeño error de linealidad del DAC.
    {
        EngineParams p = allOff();
        p.bitDepthOn = true;
        p.bitDepth = 12.0;
        p.mode = 0;
        auto in = sine (997.0, 0.5, fs, N);
        auto ref = run (allOff(), in, fs);
        auto out = run (p, in, fs);
        double e = 0.0;
        for (size_t i = 4096; i < N; ++i)
            e += std::pow (out[i] - ref[i], 2.0);
        const double rmsDb = toDb (std::sqrt (e / double (N - 4096)));
        check (rmsDb > -80.0 && rmsDb < -66.0, "Ruido de cuantización 12 bits: " + juce::String (rmsDb, 1) + " dBFS RMS");
    }

    // 5) Aliasing según el modo: seno de 7 kHz a 10 kHz de muestreo -> alias en 3 kHz.
    {
        const char* names[] = { "CLEAN 12-BIT", "CLASSIC S950", "DIRTY" };
        double alias[3];
        for (int m = 0; m < 3; ++m)
        {
            EngineParams p = allOff();
            p.sampleRateOn = true;
            p.sampleRateHz = 10000.0;
            p.mode = m;
            auto in = sine (7000.0, 0.5, fs, N);
            auto out = run (p, in, fs);
            alias[m] = toDb (toneAmplitude (out, 3000.0, fs, 4096) / 0.5);
            std::printf ("       alias a 3 kHz en %-12s: %6.1f dB\n", names[m], alias[m]);
        }
        check (alias[0] < alias[1] && alias[1] < alias[2], "Aliasing creciente CLEAN < CLASSIC < DIRTY");
        check (alias[2] > -6.0, "DIRTY conserva el aliasing completo");
    }

    // 7) Saturación: ganancia unitaria en señal baja, armónicos en señal alta.
    {
        EngineParams p = allOff();
        p.saturationOn = true;
        p.saturation = 0.35;
        p.oversampling = 1;
        p.mode = 1;

        auto lo = run (p, sine (100.0, 0.03, fs, N), fs);
        const double gLo = toDb (toneAmplitude (lo, 100.0, fs, 8192) / 0.03);
        auto hi = run (p, sine (100.0, 0.5, fs, N), fs);
        const double h1 = toneAmplitude (hi, 100.0, fs, 8192);
        const double h2 = toDb (toneAmplitude (hi, 200.0, fs, 8192) / h1);
        const double h3 = toDb (toneAmplitude (hi, 300.0, fs, 8192) / h1);
        std::printf ("       saturación 35%% CLASSIC, 100 Hz -6 dBFS: H2 %.1f dB, H3 %.1f dB, nivel %.2f dB\n",
                     h2, h3, toDb (h1 / 0.5));
        {
            auto p100 = p; p100.saturation = 1.0;
            auto full = run (p100, sine (100.0, 0.5, fs, N), fs);
            const double f1 = toneAmplitude (full, 100.0, fs, 8192);
            std::printf ("       saturación 100%% CLASSIC: H2 %.1f dB, H3 %.1f dB\n",
                         toDb (toneAmplitude (full, 200.0, fs, 8192) / f1), toDb (toneAmplitude (full, 300.0, fs, 8192) / f1));
        }
        check (std::abs (gLo) < 1.5, "Saturación con ganancia casi unitaria a -30 dBFS (" + juce::String (gLo, 2) + " dB)");
        check (h2 > -60.0 && h2 < -25.0 && h3 < -25.0, "Armónicos sutiles (pares + impares) con ajuste moderado");
    }

    // 8) Filtro: graves intactos, agudos atenuados.
    {
        EngineParams p = allOff();
        p.filterOn = true;
        p.cutoffHz = 5000.0;
        p.mode = 0;
        const double g100 = toDb (toneAmplitude (run (p, sine (100.0, 0.5, fs, N), fs), 100.0, fs, 4096) / 0.5);
        const double g15k = toDb (toneAmplitude (run (p, sine (15000.0, 0.5, fs, N), fs), 15000.0, fs, 4096) / 0.5);
        check (std::abs (g100) < 0.1 && g15k < -30.0,
               "LPF 5 kHz: 100 Hz " + juce::String (g100, 2) + " dB, 15 kHz " + juce::String (g15k, 1) + " dB");
    }

    // 9) Estrés: automatización aleatoria, bloques de 1 a 2048 muestras, 3 frecuencias de muestreo.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::mt19937 rng (1234);
        std::uniform_real_distribution<double> u (0.0, 1.0);
        Engine e;
        e.prepare (rate, 512, 2);
        bool finite = true;
        double peak = 0.0;
        juce::AudioBuffer<double> buf;
        size_t t = 0;
        for (int b = 0; b < 600; ++b)
        {
            EngineParams p;
            p.inputGainDb = -24.0 + 48.0 * u (rng);
            p.outputGainDb = -12.0 + 12.0 * u (rng);
            p.sampleRateHz = 4000.0 + 44000.0 * u (rng);
            p.bitDepth = 4.0 + 12.0 * u (rng);
            p.saturation = u (rng);
            p.cutoffHz = 1000.0 + 19000.0 * u (rng);
            p.mix = u (rng);
            p.mode = (int) (u (rng) * 3.0);
            p.oversampling = (int) (u (rng) * 3.0);
            p.sampleRateOn = u (rng) > 0.2; p.bitDepthOn = u (rng) > 0.2;
            p.saturationOn = u (rng) > 0.2; p.filterOn = u (rng) > 0.2;
            p.autoGain = u (rng) > 0.5;
            e.setParameters (p);

            const int n = 1 + (int) (u (rng) * 2047.0);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i, ++t)
                for (int c = 0; c < 2; ++c)
                    buf.setSample (c, i, 0.8 * std::sin (2.0 * kPi * 110.0 * (double) t / rate) + 0.1 * (u (rng) - 0.5));
            e.process (buf);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const double v = buf.getSample (c, i);
                    finite &= std::isfinite (v);
                    peak = std::max (peak, std::abs (v));
                }
        }
        check (finite && peak < 64.0, "Estrés a " + juce::String (rate / 1000.0, 1) + " kHz sin NaN/Inf (pico "
                                          + juce::String (toDb (peak), 1) + " dBFS)");
    }

    // 10) Ruta float == ruta double (el procesamiento interno es siempre double).
    {
        EngineParams p;
        Engine a, b;
        a.prepare (fs, 256, 2); a.setParameters (p, true);
        b.prepare (fs, 256, 2); b.setParameters (p, true);
        juce::AudioBuffer<float> bf (2, 256);
        juce::AudioBuffer<double> bd (2, 256);
        double maxErr = 0.0;
        for (int blk = 0; blk < 100; ++blk)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 256; ++i)
                {
                    const float v = (float) (0.6 * std::sin (0.031 * (blk * 256 + i) + c));
                    bf.setSample (c, i, v);
                    bd.setSample (c, i, (double) v);
                }
            a.process (bf);
            b.process (bd);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 256; ++i)
                    maxErr = std::max (maxErr, std::abs ((double) bf.getSample (c, i) - bd.getSample (c, i)));
        }
        check (maxErr < 1e-6, "Ruta float coincide con la ruta double (error " + juce::String (maxErr) + ")");
    }

    // 11) Compensación automática de ganancia.
    {
        EngineParams p;
        p.inputGainDb = 12.0;
        p.saturation = 0.8;
        p.autoGain = true;
        auto in = sine (150.0, 0.25, fs, N * 2);
        auto out = run (p, in, fs);
        double ei = 0.0, eo = 0.0;
        for (size_t i = N; i < N * 2; ++i) { ei += in[i] * in[i]; eo += out[i] * out[i]; }
        const double diff = 10.0 * std::log10 (eo / ei);
        check (std::abs (diff) < 1.5, "AUTO GAIN con +12 dB de entrada: diferencia de nivel " + juce::String (diff, 2) + " dB");
    }

    // 12) Coste de CPU: 60 s estéreo, todas las etapas, 4x.
    {
        EngineParams p;
        p.oversampling = 2;
        Engine e;
        e.prepare (fs, 512, 2);
        e.setParameters (p, true);
        juce::AudioBuffer<float> buf (2, 512);
        const int blocks = (int) (60.0 * fs / 512.0);
        auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    buf.setSample (c, i, (float) (0.5 * std::sin (0.05 * (b * 512 + i))));
            e.setParameters (p);
            e.process (buf);
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("       60 s de audio estéreo (4x, todas las etapas) en %.2f s -> %.0fx tiempo real, ~%.2f %% de un núcleo\n",
                     secs, 60.0 / secs, 100.0 * secs / 60.0);
        check (secs < 6.0, "Consumo de CPU razonable");
    }
}

//==============================================================================
static void processorTests (const juce::File& outDir)
{
    RX950AudioProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    check (proc.getLatencySamples() > 1, "Latencia reportada al host con 2x: " + juce::String (proc.getLatencySamples()) + " muestras");

    // Cambiar a OFF reporta 1 muestra
    proc.apvts.getParameter (ids::oversampling)->setValueNotifyingHost (0.0f);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    buf.clear();
    proc.processBlock (buf, midi);
    check (proc.getLatencySamples() == 1, "Latencia con sobremuestreo OFF: " + juce::String (proc.getLatencySamples()) + " muestra");

    // Todos los presets de fábrica procesan sin problemas
    bool allFinite = true;
    for (int i = 0; i < proc.presets.getNumFactoryPresets(); ++i)
    {
        proc.presets.loadPreset (i);
        for (int b = 0; b < 20; ++b)
        {
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < 512; ++s)
                    buf.setSample (c, s, 0.7f * std::sin (0.02f * float (b * 512 + s)));
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < 512; ++s)
                    allFinite &= std::isfinite (buf.getSample (c, s));
        }
    }
    check (allFinite, "Los " + juce::String (proc.presets.getNumFactoryPresets()) + " presets de fábrica procesan sin NaN/Inf");

    // Guardar / restaurar estado
    proc.presets.loadPreset (8);
    juce::MemoryBlock mb;
    proc.getStateInformation (mb);
    proc.presets.loadPreset (0);
    proc.setStateInformation (mb.getData(), (int) mb.getSize());
    const float sr = proc.apvts.getParameter (ids::sampleRate)->convertFrom0to1 (proc.apvts.getParameter (ids::sampleRate)->getValue());
    check (std::abs (sr - 9000.0f) < 2.0f && proc.presets.getCurrentName() == "Dirty Sound Design",
           "Estado guardado/restaurado (" + proc.presets.getCurrentName() + ", " + juce::String (sr, 0) + " Hz)");

    // A/B
    proc.presets.loadPreset (1);
    proc.switchToSlot (1);
    proc.presets.loadPreset (9);
    proc.switchToSlot (0);
    const float bitsA = proc.apvts.getParameter (ids::bitDepth)->convertFrom0to1 (proc.apvts.getParameter (ids::bitDepth)->getValue());
    proc.switchToSlot (1);
    const float bitsB = proc.apvts.getParameter (ids::bitDepth)->convertFrom0to1 (proc.apvts.getParameter (ids::bitDepth)->getValue());
    check (std::abs (bitsA - 12.0f) < 0.01f && std::abs (bitsB - 6.0f) < 0.01f, "Comparación A/B conserva ambos ajustes");
    proc.switchToSlot (0);

    // Texto de parámetros
    auto* rateParam = proc.apvts.getParameter (ids::sampleRate);
    std::printf ("       ejemplo de display: %s / %s / %s\n",
                 rateParam->getText (rateParam->getValue(), 32).toRawUTF8(),
                 proc.apvts.getParameter (ids::bitDepth)->getCurrentValueAsText().toRawUTF8(),
                 proc.apvts.getParameter (ids::cutoff)->getCurrentValueAsText().toRawUTF8());

    // Captura de la interfaz
    if (outDir != juce::File())
    {
        proc.presets.loadPreset (6);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setBounds (0, 0, ed->getWidth(), ed->getHeight());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        auto file = outDir.getChildFile ("rx950_gui.png");
        file.deleteFile();
        juce::FileOutputStream os (file);
        juce::PNGImageFormat png;
        check (os.openedOk() && png.writeImageToStream (img, os), "Captura de la interfaz: " + file.getFullPathName());
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    std::printf ("=== RX950: tests del motor DSP ===\n");
    engineTests();
    std::printf ("=== RX950: tests del procesador ===\n");
    processorTests (argc > 1 ? juce::File (argv[1]) : juce::File());

    std::printf ("\n%s (%d fallos)\n", failures == 0 ? "TODO CORRECTO" : "HAY FALLOS", failures);
    return failures == 0 ? 0 : 1;
}

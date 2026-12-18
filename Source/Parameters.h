#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace rx950::ids
{
inline constexpr const char* inputGain    = "inputGain";
inline constexpr const char* outputGain   = "outputGain";
inline constexpr const char* sampleRate   = "sampleRate";
inline constexpr const char* bitDepth     = "bitDepth";
inline constexpr const char* saturation   = "saturation";
inline constexpr const char* cutoff       = "lpfCutoff";
inline constexpr const char* mix          = "mix";
inline constexpr const char* mode         = "mode";
inline constexpr const char* sampleRateOn = "sampleRateOn";
inline constexpr const char* bitDepthOn   = "bitDepthOn";
inline constexpr const char* saturationOn = "saturationOn";
inline constexpr const char* filterOn     = "filterOn";
inline constexpr const char* oversampling = "oversampling";
inline constexpr const char* autoGain     = "autoGain";
} // namespace rx950::ids

namespace rx950
{
inline juce::StringArray getModeNames()         { return { "CLEAN 12-BIT", "CLASSIC S950", "DIRTY" }; }
inline juce::StringArray getOversamplingNames() { return { "OFF", "2x", "4x" }; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    using Attr = AudioParameterFloatAttributes;

    auto db = [] (float v, int) { return (v > 0.0f ? "+" : "") + String (v, 1) + " dB"; };
    auto pct = [] (float v, int) { return String (roundToInt (v)) + " %"; };
    auto hz = [] (float v, int)
    {
        return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                            : String (roundToInt (v)) + " Hz";
    };
    auto parseHz = [] (const String& t)
    {
        auto v = t.retainCharacters ("0123456789.").getFloatValue();
        return (t.containsIgnoreCase ("k") || v < 100.0f) ? v * 1000.0f : v;
    };
    auto parseNum = [] (const String& t) { return t.retainCharacters ("-+0123456789.").getFloatValue(); };

    NormalisableRange<float> gainRange (-24.0f, 24.0f, 0.1f);

    NormalisableRange<float> rateRange (4000.0f, 48000.0f, 1.0f);
    rateRange.setSkewForCentre (18000.0f);

    NormalisableRange<float> bitsRange (4.0f, 16.0f, 0.01f);

    NormalisableRange<float> cutoffRange (1000.0f, 20000.0f, 1.0f);
    cutoffRange.setSkewForCentre (6000.0f);

    NormalisableRange<float> pctRange (0.0f, 100.0f, 0.1f);

    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::inputGain, 1 }, "Input Gain", gainRange, 0.0f,
                    Attr().withStringFromValueFunction (db).withValueFromStringFunction (parseNum).withLabel ("dB")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::outputGain, 1 }, "Output Gain", gainRange, 0.0f,
                    Attr().withStringFromValueFunction (db).withValueFromStringFunction (parseNum).withLabel ("dB")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::sampleRate, 1 }, "Sample Rate", rateRange, 26040.0f,
                    Attr().withStringFromValueFunction (hz).withValueFromStringFunction (parseHz).withLabel ("Hz")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::bitDepth, 1 }, "Bit Depth", bitsRange, 12.0f,
                    Attr().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " bit"; })
                          .withValueFromStringFunction (parseNum).withLabel ("bit")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::saturation, 1 }, "Analog Saturation", pctRange, 35.0f,
                    Attr().withStringFromValueFunction (pct).withValueFromStringFunction (parseNum).withLabel ("%")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::cutoff, 1 }, "Low-Pass Filter", cutoffRange, 12000.0f,
                    Attr().withStringFromValueFunction (hz).withValueFromStringFunction (parseHz).withLabel ("Hz")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::mix, 1 }, "Mix", pctRange, 100.0f,
                    Attr().withStringFromValueFunction (pct).withValueFromStringFunction (parseNum).withLabel ("%")));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, "Mode", getModeNames(), 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::oversampling, 1 }, "Oversampling", getOversamplingNames(), 1));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::sampleRateOn, 1 }, "Sample Rate On", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::bitDepthOn, 1 },   "Bit Depth On", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::saturationOn, 1 }, "Saturation On", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::filterOn, 1 },     "Low-Pass On", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::autoGain, 1 },     "Auto Gain", false));

    return layout;
}
} // namespace rx950

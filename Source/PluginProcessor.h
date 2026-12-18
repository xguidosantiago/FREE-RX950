#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "PresetManager.h"

class RX950AudioProcessor : public juce::AudioProcessor
{
public:
    RX950AudioProcessor();
    ~RX950AudioProcessor() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RX950"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Comparación A/B (hilo de mensajes)
    void switchToSlot (int slot);
    void copyCurrentToOtherSlot();
    int getCurrentSlot() const noexcept { return currentSlot; }

    bool consumeInputClip() noexcept  { return engine.consumeInputClip(); }
    bool consumeOutputClip() noexcept { return engine.consumeOutputClip(); }

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };

private:
    template <typename SampleType>
    void processImpl (juce::AudioBuffer<SampleType>& buffer);

    rx950::EngineParams readParameters() const;

    rx950::Engine engine;

    struct RawParams
    {
        std::atomic<float>* inputGain = nullptr;
        std::atomic<float>* outputGain = nullptr;
        std::atomic<float>* sampleRate = nullptr;
        std::atomic<float>* bitDepth = nullptr;
        std::atomic<float>* saturation = nullptr;
        std::atomic<float>* cutoff = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* mode = nullptr;
        std::atomic<float>* oversampling = nullptr;
        std::atomic<float>* sampleRateOn = nullptr;
        std::atomic<float>* bitDepthOn = nullptr;
        std::atomic<float>* saturationOn = nullptr;
        std::atomic<float>* filterOn = nullptr;
        std::atomic<float>* autoGain = nullptr;
    } raw;

    std::array<juce::ValueTree, 2> abSlots;
    int currentSlot = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RX950AudioProcessor)
};

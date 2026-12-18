#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

using namespace rx950;

RX950AudioProcessor::RX950AudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RX950State", createParameterLayout())
{
    raw.inputGain    = apvts.getRawParameterValue (ids::inputGain);
    raw.outputGain   = apvts.getRawParameterValue (ids::outputGain);
    raw.sampleRate   = apvts.getRawParameterValue (ids::sampleRate);
    raw.bitDepth     = apvts.getRawParameterValue (ids::bitDepth);
    raw.saturation   = apvts.getRawParameterValue (ids::saturation);
    raw.cutoff       = apvts.getRawParameterValue (ids::cutoff);
    raw.mix          = apvts.getRawParameterValue (ids::mix);
    raw.mode         = apvts.getRawParameterValue (ids::mode);
    raw.oversampling = apvts.getRawParameterValue (ids::oversampling);
    raw.sampleRateOn = apvts.getRawParameterValue (ids::sampleRateOn);
    raw.bitDepthOn   = apvts.getRawParameterValue (ids::bitDepthOn);
    raw.saturationOn = apvts.getRawParameterValue (ids::saturationOn);
    raw.filterOn     = apvts.getRawParameterValue (ids::filterOn);
    raw.autoGain     = apvts.getRawParameterValue (ids::autoGain);
}

bool RX950AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

EngineParams RX950AudioProcessor::readParameters() const
{
    EngineParams p;
    p.inputGainDb  = raw.inputGain->load();
    p.outputGainDb = raw.outputGain->load();
    p.sampleRateHz = raw.sampleRate->load();
    p.bitDepth     = raw.bitDepth->load();
    p.saturation   = raw.saturation->load() * 0.01;
    p.cutoffHz     = raw.cutoff->load();
    p.mix          = raw.mix->load() * 0.01;
    p.mode         = juce::roundToInt (raw.mode->load());
    p.oversampling = juce::roundToInt (raw.oversampling->load());
    p.sampleRateOn = raw.sampleRateOn->load() > 0.5f;
    p.bitDepthOn   = raw.bitDepthOn->load() > 0.5f;
    p.saturationOn = raw.saturationOn->load() > 0.5f;
    p.filterOn     = raw.filterOn->load() > 0.5f;
    p.autoGain     = raw.autoGain->load() > 0.5f;
    return p;
}

void RX950AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numChannels = std::max (1, getTotalNumOutputChannels());
    engine.prepare (sampleRate, samplesPerBlock, numChannels);
    engine.setParameters (readParameters(), true);
    setLatencySamples (engine.getLatencySamples());
}

template <typename SampleType>
void RX950AudioProcessor::processImpl (juce::AudioBuffer<SampleType>& buffer)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    engine.setParameters (readParameters());

    // La latencia solo cambia al elegir otro factor de sobremuestreo.
    if (engine.getLatencySamples() != getLatencySamples())
        setLatencySamples (engine.getLatencySamples());

    engine.process (buffer);
}

void RX950AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)  { processImpl (buffer); }
void RX950AudioProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) { processImpl (buffer); }

//==============================================================================
void RX950AudioProcessor::switchToSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == currentSlot)
        return;

    abSlots[(size_t) currentSlot] = apvts.copyState();

    if (! abSlots[(size_t) slot].isValid())
        abSlots[(size_t) slot] = abSlots[(size_t) currentSlot].createCopy();

    apvts.replaceState (abSlots[(size_t) slot].createCopy());
    currentSlot = slot;
}

void RX950AudioProcessor::copyCurrentToOtherSlot()
{
    abSlots[(size_t) (1 - currentSlot)] = apvts.copyState();
}

//==============================================================================
void RX950AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presets.getCurrentName(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void RX950AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            presets.setCurrentName (tree.getProperty ("presetName").toString());
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* RX950AudioProcessor::createEditor()
{
    return new RX950AudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RX950AudioProcessor();
}

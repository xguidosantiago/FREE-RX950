#include "PresetManager.h"
#include "Parameters.h"

using namespace rx950;

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state) : apvts (state)
{
    // Modo: 0 = CLEAN 12-BIT, 1 = CLASSIC S950, 2 = DIRTY
    factory = {
        { "Init - Classic S950", {} },
        { "House Kick Punch",    { { ids::mode, 0 }, { ids::inputGain, 2.0f }, { ids::sampleRate, 32000 }, { ids::bitDepth, 12 },
                                   { ids::saturation, 45 }, { ids::cutoff, 14000 }, { ids::autoGain, 1 } } },
        { "Minimal Kick Grit",   { { ids::mode, 1 }, { ids::inputGain, 1.5f }, { ids::sampleRate, 22050 }, { ids::bitDepth, 12 },
                                   { ids::saturation, 55 }, { ids::cutoff, 9500 }, { ids::autoGain, 1 } } },
        { "Bassline Warmth",     { { ids::mode, 0 }, { ids::sampleRate, 26040 }, { ids::bitDepth, 12 },
                                   { ids::saturation, 40 }, { ids::cutoff, 7000 } } },
        { "Hats Crunch",         { { ids::mode, 1 }, { ids::sampleRate, 20000 }, { ids::bitDepth, 10 },
                                   { ids::saturation, 25 }, { ids::cutoff, 12000 }, { ids::mix, 70 } } },
        { "Drum Bus Glue",       { { ids::mode, 0 }, { ids::sampleRate, 40000 }, { ids::bitDepth, 12 },
                                   { ids::saturation, 30 }, { ids::cutoff, 16000 }, { ids::mix, 60 }, { ids::autoGain, 1 } } },
        { "Loop Vintage 26k",    { { ids::mode, 1 }, { ids::sampleRate, 26040 }, { ids::bitDepth, 12 },
                                   { ids::saturation, 40 }, { ids::cutoff, 10000 } } },
        { "Synth Lo-Fi",         { { ids::mode, 1 }, { ids::sampleRate, 15000 }, { ids::bitDepth, 11 },
                                   { ids::saturation, 35 }, { ids::cutoff, 6500 } } },
        { "Dirty Sound Design",  { { ids::mode, 2 }, { ids::sampleRate, 9000 }, { ids::bitDepth, 8 },
                                   { ids::saturation, 70 }, { ids::cutoff, 5000 }, { ids::oversampling, 2 } } },
        { "Dirty Destroy",       { { ids::mode, 2 }, { ids::sampleRate, 6000 }, { ids::bitDepth, 6 },
                                   { ids::saturation, 85 }, { ids::cutoff, 3500 }, { ids::mix, 80 }, { ids::oversampling, 2 } } },
    };

    currentName = factory.front().name;
    refreshUserPresets();
}

juce::File PresetManager::getUserPresetDirectory() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("RX950").getChildFile ("Presets");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

void PresetManager::refreshUserPresets()
{
    userFiles = getUserPresetDirectory().findChildFiles (juce::File::findFiles, false,
                                                         juce::String ("*") + fileExtension);
    userFiles.sort();
}

juce::StringArray PresetManager::getPresetNames() const
{
    juce::StringArray names;
    for (auto& p : factory)
        names.add (p.name);
    for (auto& f : userFiles)
        names.add (f.getFileNameWithoutExtension());
    return names;
}

void PresetManager::applyFactory (const FactoryPreset& preset)
{
    // Todo a valores por defecto y luego los valores del preset.
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());

    for (auto& [id, value] : preset.values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

void PresetManager::loadPreset (int index)
{
    const int numFactory = getNumFactoryPresets();

    if (index >= 0 && index < numFactory)
    {
        applyFactory (factory[(size_t) index]);
        currentIndex = index;
        currentName = factory[(size_t) index].name;
        return;
    }

    const int userIndex = index - numFactory;
    if (userIndex < 0 || userIndex >= userFiles.size())
        return;

    const auto file = userFiles[userIndex];
    if (auto xml = juce::XmlDocument::parse (file))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.hasType (apvts.state.getType()))
        {
            apvts.replaceState (tree);
            currentIndex = index;
            currentName = file.getFileNameWithoutExtension();
        }
    }
}

void PresetManager::loadNext()
{
    const int total = getNumFactoryPresets() + userFiles.size();
    loadPreset ((currentIndex + 1) % total);
}

void PresetManager::loadPrevious()
{
    const int total = getNumFactoryPresets() + userFiles.size();
    loadPreset ((currentIndex - 1 + total) % total);
}

bool PresetManager::savePreset (const juce::File& file)
{
    auto target = file.withFileExtension (fileExtension);
    auto state = apvts.copyState();
    state.removeProperty ("presetName", nullptr);

    if (auto xml = state.createXml())
    {
        if (xml->writeTo (target))
        {
            refreshUserPresets();
            currentName = target.getFileNameWithoutExtension();
            const int idx = userFiles.indexOf (target);
            currentIndex = idx >= 0 ? getNumFactoryPresets() + idx : currentIndex;
            return true;
        }
    }
    return false;
}

void PresetManager::setCurrentName (const juce::String& name)
{
    if (name.isEmpty())
        return;

    currentName = name;
    const auto names = getPresetNames();
    const int idx = names.indexOf (name);
    if (idx >= 0)
        currentIndex = idx;
}

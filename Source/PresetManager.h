#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

/**
    Presets de fábrica (definidos en código) + presets de usuario guardados
    como XML (*.rx950preset) en:
        macOS:   ~/Library/RX950/Presets
        Windows: %APPDATA%\RX950\Presets
        Linux:   ~/.config/RX950/Presets
*/
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& state);

    juce::StringArray getPresetNames() const;
    int getNumFactoryPresets() const noexcept { return (int) factory.size(); }

    void loadPreset (int index);
    void loadNext();
    void loadPrevious();
    bool savePreset (const juce::File& file);

    juce::File getUserPresetDirectory() const;
    void refreshUserPresets();

    juce::String getCurrentName() const { return currentName; }
    int getCurrentIndex() const noexcept { return currentIndex; }
    void setCurrentName (const juce::String& name);

    static constexpr const char* fileExtension = ".rx950preset";

private:
    struct FactoryPreset
    {
        juce::String name;
        std::vector<std::pair<const char*, float>> values;
    };

    void applyFactory (const FactoryPreset& preset);

    juce::AudioProcessorValueTreeState& apvts;
    std::vector<FactoryPreset> factory;
    juce::Array<juce::File> userFiles;
    juce::String currentName;
    int currentIndex = 0;
};

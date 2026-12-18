#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/RX950LookAndFeel.h"

/** LED de clip con retención. */
class ClipLed : public juce::Component
{
public:
    void setLit (bool shouldBeLit)
    {
        if (lit != shouldBeLit)
        {
            lit = shouldBeLit;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override;

private:
    bool lit = false;
};

class RX950AudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RX950AudioProcessorEditor (RX950AudioProcessor&);
    ~RX950AudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment   = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label title;
        std::unique_ptr<SliderAttachment> attachment;
    };

    void timerCallback() override;
    void setupKnob (Knob&, const char* paramID, const juce::String& title);
    void setupStageToggle (juce::ToggleButton&, std::unique_ptr<ButtonAttachment>&, const char* paramID);
    void refreshPresetList();
    void updateModeButtons (int mode);
    void updateABButtons();
    void savePresetAsync();
    juce::Rectangle<int> column (int index) const;

    RX950AudioProcessor& proc;
    RX950LookAndFeel lnf;

    Knob inputKnob, rateKnob, bitsKnob, filterKnob, satKnob, mixKnob, outputKnob;

    juce::ToggleButton rateOn { "ON" }, bitsOn { "ON" }, filterOn { "ON" }, satOn { "ON" };
    std::unique_ptr<ButtonAttachment> rateOnAtt, bitsOnAtt, filterOnAtt, satOnAtt;

    std::array<juce::TextButton, 3> modeButtons;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;

    juce::Label osLabel;
    juce::ComboBox osBox;
    std::unique_ptr<ComboBoxAttachment> osAtt;

    juce::ToggleButton autoGainButton { "AUTO GAIN" };
    std::unique_ptr<ButtonAttachment> autoGainAtt;

    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" };
    juce::TextButton aButton { "A" }, bButton { "B" }, copyButton;
    std::unique_ptr<juce::FileChooser> chooser;

    ClipLed inClipLed, outClipLed;
    int inClipHold = 0, outClipHold = 0;
    juce::String shownPresetName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RX950AudioProcessorEditor)
};

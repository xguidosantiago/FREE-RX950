#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace rx950::colours
{
inline const juce::Colour chassisTop    { 0xffd3cdbf };
inline const juce::Colour chassisBottom { 0xffbfb8a8 };
inline const juce::Colour panel         { 0xffc6bfae };
inline const juce::Colour header        { 0xff232324 };
inline const juce::Colour ink           { 0xff2a2826 };
inline const juce::Colour inkSoft       { 0xff5d5850 };
inline const juce::Colour cream         { 0xffeee6d3 };
inline const juce::Colour accent        { 0xffd9542b };
inline const juce::Colour ledGreen      { 0xff7fd34e };
inline const juce::Colour ledRed        { 0xffff3b2a };
inline const juce::Colour lcdBack       { 0xff9fb07c };
inline const juce::Colour lcdInk        { 0xff1f2a14 };
inline const juce::Colour knobBody      { 0xff2b2a29 };
} // namespace rx950::colours

/** Estética de rack de sampler de los 80: chasis beige, rótulos serigrafiados,
    potenciómetros negros con indicador crema, LEDs y display LCD verde. */
class RX950LookAndFeel : public juce::LookAndFeel_V4
{
public:
    RX950LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& background,
                               bool highlighted, bool down) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool down, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getLabelFont (juce::Label&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;

    static juce::Font panelFont (float height, bool bold = true);
    static juce::Font lcdFont (float height);
};

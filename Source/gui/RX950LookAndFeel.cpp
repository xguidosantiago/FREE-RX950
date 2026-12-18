#include "RX950LookAndFeel.h"

using namespace juce;
namespace col = rx950::colours;

RX950LookAndFeel::RX950LookAndFeel()
{
    setColour (Slider::textBoxTextColourId, col::lcdInk);
    setColour (Slider::textBoxBackgroundColourId, col::lcdBack);
    setColour (Slider::textBoxOutlineColourId, Colour (0xff3c3a36));
    setColour (Slider::textBoxHighlightColourId, col::accent.withAlpha (0.4f));
    setColour (Label::textColourId, col::ink);
    setColour (TextEditor::textColourId, col::lcdInk);
    setColour (TextEditor::backgroundColourId, col::lcdBack);
    setColour (TextEditor::highlightColourId, col::accent.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, col::lcdInk);

    setColour (TextButton::buttonColourId, Colour (0xff3a3937));
    setColour (TextButton::buttonOnColourId, col::accent);
    setColour (TextButton::textColourOffId, col::cream);
    setColour (TextButton::textColourOnId, Colours::white);

    setColour (ComboBox::backgroundColourId, col::lcdBack);
    setColour (ComboBox::textColourId, col::lcdInk);
    setColour (ComboBox::arrowColourId, col::lcdInk);
    setColour (ComboBox::outlineColourId, Colour (0xff3c3a36));

    setColour (PopupMenu::backgroundColourId, Colour (0xff2c2b2a));
    setColour (PopupMenu::textColourId, col::cream);
    setColour (PopupMenu::highlightedBackgroundColourId, col::accent);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
}

Font RX950LookAndFeel::panelFont (float height, bool bold)
{
    return Font (FontOptions (height, bold ? Font::bold : Font::plain)).withExtraKerningFactor (0.06f);
}

Font RX950LookAndFeel::lcdFont (float height)
{
    return Font (FontOptions (Font::getDefaultMonospacedFontName(), height, Font::bold));
}

//==============================================================================
void RX950LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int width, int height, float sliderPos,
                                         float startAngle, float endAngle, Slider&)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + sliderPos * (endAngle - startAngle);

    // Escala serigrafiada
    g.setColour (col::inkSoft);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
        const float r1 = radius * 0.93f, r2 = radius * (i % 5 == 0 ? 1.0f : 0.97f);
        g.drawLine (centre.x + r1 * std::sin (a), centre.y - r1 * std::cos (a),
                    centre.x + r2 * std::sin (a), centre.y - r2 * std::cos (a), i % 5 == 0 ? 1.6f : 1.0f);
    }

    // Pista y arco de valor
    const float arcR = radius * 0.84f;
    Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Colour (0xff8f897c));
    g.strokePath (track, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
    g.setColour (col::accent);
    g.strokePath (value, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

    // Cuerpo del potenciómetro
    const float knobR = radius * 0.70f;
    const auto knob = Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (centre);

    g.setColour (Colours::black.withAlpha (0.28f));
    g.fillEllipse (knob.translated (0.0f, 3.0f).expanded (1.5f));

    g.setGradientFill (ColourGradient (Colour (0xff4a4846), centre.x, knob.getY(),
                                       Colour (0xff181717), centre.x, knob.getBottom(), false));
    g.fillEllipse (knob);

    // Moleteado
    g.setColour (Colours::white.withAlpha (0.05f));
    for (int i = 0; i < 36; ++i)
    {
        const float a = (float) i / 36.0f * MathConstants<float>::twoPi;
        g.drawLine (centre.x + knobR * 0.86f * std::sin (a), centre.y - knobR * 0.86f * std::cos (a),
                    centre.x + knobR * std::sin (a), centre.y - knobR * std::cos (a), 1.0f);
    }

    const auto cap = knob.reduced (knobR * 0.16f);
    g.setGradientFill (ColourGradient (Colour (0xff3d3b39), centre.x, cap.getY(),
                                       col::knobBody, centre.x, cap.getBottom(), false));
    g.fillEllipse (cap);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawEllipse (cap, 1.0f);

    // Indicador
    Path pointer;
    pointer.addRoundedRectangle (-1.6f, -knobR * 0.95f, 3.2f, knobR * 0.5f, 1.6f);
    g.setColour (col::cream);
    g.fillPath (pointer, AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

//==============================================================================
void RX950LookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    const auto bounds = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();

    const float d = jmin (10.0f, bounds.getHeight() - 4.0f);
    const auto led = Rectangle<float> (d, d).withCentre ({ bounds.getX() + d * 0.5f + 2.0f, bounds.getCentreY() });

    if (on)
    {
        g.setColour (col::ledGreen.withAlpha (0.35f));
        g.fillEllipse (led.expanded (3.0f));
    }
    g.setColour (on ? col::ledGreen : Colour (0xff3b4a33));
    g.fillEllipse (led);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (led, 1.0f);

    g.setColour (highlighted ? col::ink : col::inkSoft);
    g.setFont (panelFont (11.0f));
    g.drawText (b.getButtonText(), bounds.withLeft (led.getRight() + 5.0f), Justification::centredLeft, false);
}

void RX950LookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& background,
                                             bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = background;
    if (down)             c = c.darker (0.2f);
    else if (highlighted) c = c.brighter (0.08f);

    g.setColour (Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.0f);

    g.setGradientFill (ColourGradient (c.brighter (0.12f), 0.0f, r.getY(), c.darker (0.12f), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

Font RX950LookAndFeel::getTextButtonFont (TextButton&, int buttonHeight)
{
    return panelFont (jmin (13.0f, (float) buttonHeight * 0.48f));
}

//==============================================================================
void RX950LookAndFeel::drawComboBox (Graphics& g, int width, int height, bool, int, int, int, int, ComboBox& box)
{
    const auto r = Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    g.setColour (box.findColour (ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 2.5f);
    g.setColour (Colours::black.withAlpha (0.12f));
    g.fillRect (r.withHeight (3.0f).translated (0.0f, 0.5f));
    g.setColour (box.findColour (ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, 2.5f, 1.2f);

    Path arrow;
    const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (box.findColour (ComboBox::arrowColourId));
    g.fillPath (arrow);
}

Font RX950LookAndFeel::getComboBoxFont (ComboBox& box)
{
    return lcdFont (jmin (15.0f, (float) box.getHeight() * 0.58f));
}

void RX950LookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

Font RX950LookAndFeel::getLabelFont (Label& label)
{
    if (dynamic_cast<Slider*> (label.getParentComponent()) != nullptr)
        return lcdFont (14.0f);
    return panelFont (12.0f);
}

Label* RX950LookAndFeel::createSliderTextBox (Slider& slider)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (slider);
    l->setFont (lcdFont (14.0f));
    l->setColour (Label::textColourId, col::lcdInk);
    l->setColour (Label::backgroundColourId, col::lcdBack);
    l->setColour (Label::outlineColourId, Colour (0xff3c3a36));
    l->setColour (Label::textWhenEditingColourId, col::lcdInk);
    l->setColour (Label::backgroundWhenEditingColourId, col::lcdBack.brighter (0.15f));
    return l;
}

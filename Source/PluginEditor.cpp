#include "PluginEditor.h"
#include "Parameters.h"

using namespace juce;
using namespace rx950;
namespace col = rx950::colours;

namespace
{
constexpr int editorWidth = 900;
constexpr int editorHeight = 420;
constexpr int columnWidth = 120;
constexpr int columnsX = 30;
constexpr int panelTop = 128;
constexpr int clipHoldTicks = 30; // ~1 s a 30 Hz
} // namespace

//==============================================================================
void ClipLed::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float d = 10.0f;
    const auto led = Rectangle<float> (d, d).withCentre ({ b.getX() + d * 0.5f + 2.0f, b.getCentreY() });

    if (lit)
    {
        g.setColour (col::ledRed.withAlpha (0.4f));
        g.fillEllipse (led.expanded (3.5f));
    }
    g.setColour (lit ? col::ledRed : Colour (0xff4a2b26));
    g.fillEllipse (led);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (led, 1.0f);

    g.setColour (col::inkSoft);
    g.setFont (RX950LookAndFeel::panelFont (11.0f));
    g.drawText ("CLIP", b.withLeft (led.getRight() + 5.0f), Justification::centredLeft, false);
}

//==============================================================================
RX950AudioProcessorEditor::RX950AudioProcessorEditor (RX950AudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (inputKnob,  ids::inputGain,  "INPUT");
    setupKnob (rateKnob,   ids::sampleRate, "SAMPLE RATE");
    setupKnob (bitsKnob,   ids::bitDepth,   "BIT DEPTH");
    setupKnob (filterKnob, ids::cutoff,     "LOW-PASS");
    setupKnob (satKnob,    ids::saturation, "SATURATION");
    setupKnob (mixKnob,    ids::mix,        "MIX");
    setupKnob (outputKnob, ids::outputGain, "OUTPUT");

    // Doble clic = valor por defecto
    for (auto* k : { &inputKnob, &rateKnob, &bitsKnob, &filterKnob, &satKnob, &mixKnob, &outputKnob })
        if (auto* param = proc.apvts.getParameter (k->slider.getComponentID()))
            k->slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    setupStageToggle (rateOn,   rateOnAtt,   ids::sampleRateOn);
    setupStageToggle (bitsOn,   bitsOnAtt,   ids::bitDepthOn);
    setupStageToggle (filterOn, filterOnAtt, ids::filterOn);
    setupStageToggle (satOn,    satOnAtt,    ids::saturationOn);

    // --- Modos ---------------------------------------------------------------
    const auto modeNames = getModeNames();
    for (int i = 0; i < 3; ++i)
    {
        auto& b = modeButtons[(size_t) i];
        b.setButtonText (modeNames[i]);
        b.setClickingTogglesState (false);
        b.onClick = [this, i] { if (modeAttachment) modeAttachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    modeAttachment = std::make_unique<ParameterAttachment> (
        *proc.apvts.getParameter (ids::mode), [this] (float v) { updateModeButtons (roundToInt (v)); }, nullptr);
    modeAttachment->sendInitialUpdate();

    // --- Sobremuestreo y ganancia automática ----------------------------------
    osLabel.setText ("OVERSAMPLING", dontSendNotification);
    osLabel.setJustificationType (Justification::centredRight);
    osLabel.setColour (Label::textColourId, col::ink);
    addAndMakeVisible (osLabel);

    osBox.addItemList (getOversamplingNames(), 1);
    osBox.setTooltip ("Sobremuestreo de la etapa de saturación. OFF = latencia mínima (1 muestra).");
    addAndMakeVisible (osBox);
    osAtt = std::make_unique<ComboBoxAttachment> (proc.apvts, ids::oversampling, osBox);

    addAndMakeVisible (autoGainButton);
    autoGainAtt = std::make_unique<ButtonAttachment> (proc.apvts, ids::autoGain, autoGainButton);

    // --- Presets ---------------------------------------------------------------
    presetBox.setTextWhenNothingSelected ("- PRESET -");
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (idx >= 0 && idx != proc.presets.getCurrentIndex())
            proc.presets.loadPreset (idx);
        shownPresetName = proc.presets.getCurrentName();
    };
    addAndMakeVisible (presetBox);

    prevButton.onClick = [this] { proc.presets.loadPrevious(); refreshPresetList(); };
    nextButton.onClick = [this] { proc.presets.loadNext(); refreshPresetList(); };
    saveButton.onClick = [this] { savePresetAsync(); };
    for (auto* b : { &prevButton, &nextButton, &saveButton })
        addAndMakeVisible (b);

    // --- A/B ----------------------------------------------------------------------
    aButton.onClick = [this] { proc.switchToSlot (0); updateABButtons(); };
    bButton.onClick = [this] { proc.switchToSlot (1); updateABButtons(); };
    copyButton.onClick = [this] { proc.copyCurrentToOtherSlot(); };
    aButton.setTooltip ("Ajuste A");
    bButton.setTooltip ("Ajuste B");
    for (auto* b : { &aButton, &bButton, &copyButton })
        addAndMakeVisible (b);
    updateABButtons();

    addAndMakeVisible (inClipLed);
    addAndMakeVisible (outClipLed);

    refreshPresetList();
    setSize (editorWidth, editorHeight);
    startTimerHz (30);
}

RX950AudioProcessorEditor::~RX950AudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void RX950AudioProcessorEditor::setupKnob (Knob& k, const char* paramID, const String& title)
{
    k.slider.setComponentID (paramID);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 92, 22);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k.slider.setMouseDragSensitivity (220);
    k.slider.setVelocityBasedMode (false);
    k.slider.setColour (Slider::textBoxTextColourId, col::lcdInk);
    k.slider.setColour (Slider::textBoxBackgroundColourId, col::lcdBack);
    k.slider.setColour (Slider::textBoxOutlineColourId, Colour (0xff3c3a36));
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<SliderAttachment> (proc.apvts, paramID, k.slider);

    k.title.setText (title, dontSendNotification);
    k.title.setJustificationType (Justification::centred);
    k.title.setFont (RX950LookAndFeel::panelFont (13.0f));
    k.title.setColour (Label::textColourId, col::ink);
    addAndMakeVisible (k.title);
}

void RX950AudioProcessorEditor::setupStageToggle (ToggleButton& b, std::unique_ptr<ButtonAttachment>& att, const char* paramID)
{
    b.setTooltip ("Activa / desactiva esta etapa");
    addAndMakeVisible (b);
    att = std::make_unique<ButtonAttachment> (proc.apvts, paramID, b);
}

void RX950AudioProcessorEditor::updateModeButtons (int mode)
{
    for (int i = 0; i < 3; ++i)
        modeButtons[(size_t) i].setToggleState (i == mode, dontSendNotification);
}

void RX950AudioProcessorEditor::updateABButtons()
{
    const int slot = proc.getCurrentSlot();
    aButton.setToggleState (slot == 0, dontSendNotification);
    bButton.setToggleState (slot == 1, dontSendNotification);
    copyButton.setButtonText (slot == 0 ? String::fromUTF8 ("A \xe2\x86\x92 B") : String::fromUTF8 ("B \xe2\x86\x92 A"));
    copyButton.setTooltip (slot == 0 ? "Copiar A en B" : "Copiar B en A");
    refreshPresetList();
}

void RX950AudioProcessorEditor::refreshPresetList()
{
    proc.presets.refreshUserPresets();
    presetBox.clear (dontSendNotification);

    const auto names = proc.presets.getPresetNames();
    const int numFactory = proc.presets.getNumFactoryPresets();
    for (int i = 0; i < names.size(); ++i)
    {
        if (i == numFactory)
            presetBox.addSeparator();
        presetBox.addItem (names[i], i + 1);
    }

    presetBox.setSelectedItemIndex (proc.presets.getCurrentIndex(), dontSendNotification);
    shownPresetName = proc.presets.getCurrentName();
}

void RX950AudioProcessorEditor::savePresetAsync()
{
    chooser = std::make_unique<FileChooser> ("Guardar preset",
                                             proc.presets.getUserPresetDirectory().getChildFile (proc.presets.getCurrentName()),
                                             String ("*") + PresetManager::fileExtension);

    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (file != File() && proc.presets.savePreset (file))
                                  refreshPresetList();
                          });
}

void RX950AudioProcessorEditor::timerCallback()
{
    inClipHold  = proc.consumeInputClip()  ? clipHoldTicks : std::max (0, inClipHold - 1);
    outClipHold = proc.consumeOutputClip() ? clipHoldTicks : std::max (0, outClipHold - 1);
    inClipLed.setLit (inClipHold > 0);
    outClipLed.setLit (outClipHold > 0);

    // Estado cambiado desde fuera (host, A/B, carga de sesión)
    if (shownPresetName != proc.presets.getCurrentName())
        refreshPresetList();
}

//==============================================================================
Rectangle<int> RX950AudioProcessorEditor::column (int index) const
{
    return { columnsX + index * columnWidth, panelTop, columnWidth, 280 };
}

void RX950AudioProcessorEditor::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // Chasis
    g.setGradientFill (ColourGradient (col::chassisTop, 0.0f, 0.0f, col::chassisBottom, 0.0f, bounds.getBottom(), false));
    g.fillAll();

    // Cabecera
    const auto headerArea = bounds.withHeight (70.0f);
    g.setColour (col::header);
    g.fillRect (headerArea);
    g.setColour (col::accent);
    g.fillRect (headerArea.withY (70.0f).withHeight (3.0f));

    g.setColour (col::cream);
    g.setFont (RX950LookAndFeel::panelFont (32.0f));
    g.drawText ("RX950", 24, 8, 160, 36, Justification::centredLeft, false);
    g.setColour (col::cream.withAlpha (0.7f));
    g.setFont (RX950LookAndFeel::panelFont (10.5f));
    g.drawText ("CLASSIC AD/DA CONVERTER", 26, 44, 220, 16, Justification::centredLeft, false);

    // Panel de controles
    const auto panel = Rectangle<float> (18.0f, (float) panelTop, (float) editorWidth - 36.0f, 256.0f);
    g.setColour (col::panel);
    g.fillRoundedRectangle (panel, 6.0f);
    g.setColour (Colours::white.withAlpha (0.35f));
    g.drawLine (panel.getX() + 6.0f, panel.getBottom() + 0.5f, panel.getRight() - 6.0f, panel.getBottom() + 0.5f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.18f));
    g.drawRoundedRectangle (panel, 6.0f, 1.0f);

    // Separadores entre grupos y rótulos del flujo de señal
    struct Group { int first, last; const char* name; };
    const Group groups[] = { { 0, 0, "IN" }, { 1, 2, "DIGITAL CONVERSION" }, { 3, 4, "ANALOG STAGE" }, { 5, 6, "OUT" } };

    for (auto& grp : groups)
    {
        const auto a = column (grp.first), b = column (grp.last);
        const float x1 = (float) a.getX() + 12.0f, x2 = (float) b.getRight() - 12.0f;
        const float y = 352.0f;

        g.setColour (col::inkSoft);
        g.drawLine (x1, y, x2, y, 1.2f);
        g.drawLine (x1, y - 5.0f, x1, y, 1.2f);
        g.drawLine (x2, y - 5.0f, x2, y, 1.2f);

        g.setColour (col::ink);
        g.setFont (RX950LookAndFeel::panelFont (11.0f));
        g.drawText (grp.name, Rectangle<float> (x1, y + 4.0f, x2 - x1, 16.0f), Justification::centred, false);

        if (grp.last < 6)
        {
            g.setColour (Colours::black.withAlpha (0.12f));
            const float sx = (float) b.getRight();
            g.drawLine (sx, (float) panelTop + 14.0f, sx, (float) panelTop + 210.0f, 1.0f);
            g.setColour (Colours::white.withAlpha (0.3f));
            g.drawLine (sx + 1.0f, (float) panelTop + 14.0f, sx + 1.0f, (float) panelTop + 210.0f, 1.0f);
        }
    }

    // Pie
    g.setColour (col::inkSoft);
    g.setFont (RX950LookAndFeel::panelFont (10.0f, false));
    g.drawText (String::fromUTF8 ("64-BIT DSP  \xc2\xb7  12-BIT VINTAGE CONVERSION  \xc2\xb7  ANALOG OUTPUT STAGE"),
                getLocalBounds().removeFromBottom (32).reduced (24, 0), Justification::centredLeft, false);
    g.drawText ("RX950  v1.0", getLocalBounds().removeFromBottom (32).reduced (24, 0), Justification::centredRight, false);
}

void RX950AudioProcessorEditor::resized()
{
    // Cabecera: presets y A/B
    prevButton.setBounds (300, 20, 28, 30);
    presetBox.setBounds (332, 20, 256, 30);
    nextButton.setBounds (592, 20, 28, 30);
    saveButton.setBounds (626, 20, 58, 30);

    aButton.setBounds (714, 20, 34, 30);
    bButton.setBounds (752, 20, 34, 30);
    copyButton.setBounds (792, 20, 84, 30);

    // Fila de modo
    for (int i = 0; i < 3; ++i)
        modeButtons[(size_t) i].setBounds (30 + i * 146, 86, 138, 28);

    osLabel.setBounds (540, 86, 112, 28);
    osBox.setBounds (658, 86, 82, 28);
    autoGainButton.setBounds (762, 86, 116, 28);

    // Columnas de potenciómetros (orden del flujo de señal)
    Knob* knobs[] = { &inputKnob, &rateKnob, &bitsKnob, &filterKnob, &satKnob, &mixKnob, &outputKnob };
    for (int i = 0; i < 7; ++i)
    {
        const auto c = column (i);
        knobs[i]->slider.setBounds (c.getX() + 5, panelTop + 38, columnWidth - 10, 150);
        knobs[i]->title.setBounds (c.getX(), panelTop + 192, columnWidth, 20);
    }

    auto toggleBounds = [] (Rectangle<int> c) { return Rectangle<int> (c.getCentreX() - 24, panelTop + 12, 52, 20); };
    inClipLed.setBounds (toggleBounds (column (0)));
    rateOn.setBounds    (toggleBounds (column (1)));
    bitsOn.setBounds    (toggleBounds (column (2)));
    filterOn.setBounds  (toggleBounds (column (3)));
    satOn.setBounds     (toggleBounds (column (4)));
    outClipLed.setBounds (toggleBounds (column (6)));
}

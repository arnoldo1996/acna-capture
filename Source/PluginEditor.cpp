#include "PluginEditor.h"

#include "AcnaBrand.h"
#include "AcnaBrandTheme.h"
#include "AcnaUserPaths.h"

#include <cmath>

namespace acna
{
namespace
{
const std::array<const char*, 6> effectIDs {
    params::id::fxTape,
    params::id::fxSpace,
    params::id::fxSuspend,
    params::id::fxHalo,
    params::id::fxTone,
    params::id::fxDuck
};

const std::array<const char*, 6> effectNames {
    "TAPE", "SPACE", "SUSPEND", "HALO", "TONE", "DUCK"
};
} // namespace

ACNACaptureAudioProcessorEditor::Chrome::Chrome (ACNACaptureAudioProcessor& p)
    : processor (p)
{
    setInterceptsMouseClicks (false, false);
    setOpaque (true);
}

void ACNACaptureAudioProcessorEditor::Chrome::paint (juce::Graphics& g)
{
    using namespace theme;

    g.fillAll (background);

    juce::ColourGradient headerGlow (juce::Colour (0xff121a20), 0.0f, 0.0f,
                                     background, 0.0f, 132.0f, false);
    g.setGradientFill (headerGlow);
    g.fillRect (0, 0, getWidth(), 132);

    // Header identity
    acna::brand::drawMark (g, juce::Rectangle<float> (20.0f, 8.0f, 12.0f, 12.0f),
                           text, accent);

    g.setFont (theme::displayFont (28.0f, true));
    g.setColour (text);
    g.drawFittedText ("CAPTURE", 20, 22, 230, 34, juce::Justification::centredLeft, 1, 0.85f);

    g.setColour (gridBright);
    g.fillRect (134, 25, 1, 27);

    g.setFont (theme::displayFont (8.0f, true));
    g.setColour (textMuted);
    g.drawFittedText ("MEMORY  /  TRANSFORMATION  /  EMERGENCE",
                      148, 25, 410, 13,
                      juce::Justification::centredLeft,
                      1);

    g.setFont (theme::monoFont (8.0f));
    g.setColour (textDim);
    g.drawFittedText ("AMBIENT GENERATIVE INSTRUMENT",
                      148, 39, 320, 13,
                      juce::Justification::centredLeft,
                      1);

    // Live status
    const auto exporting = processor.isExporting();
    const auto frozen = processor.getArchive().isFrozen();
    const auto capturing = processor.isCapturing();

    juce::String status = "ARCHIVING";
    auto statusColour = accent;

    if (exporting)
    {
        status = "EXPORTING";
        statusColour = amber;
    }
    else if (frozen)
    {
        status = "ARCHIVE FROZEN";
        statusColour = amber;
    }
    else if (capturing)
    {
        status = processor.isGridCapturing() ? "CAPTURING GRID" : "CAPTURING PHRASE";
        statusColour = teal;
    }

    const auto badge = juce::Rectangle<float> (616.0f, 24.0f, 154.0f, 26.0f);
    g.setColour (panelRaised);
    g.fillRoundedRectangle (badge, 4.0f);
    g.setColour (statusColour.withAlpha (0.4f));
    g.drawRoundedRectangle (badge, 4.0f, 0.8f);

    g.setColour (statusColour);
    g.fillEllipse (628.0f, 35.0f, 4.0f, 4.0f);
    g.setFont (theme::monoFont (8.0f, true));
    g.drawFittedText (status,
                      638, 30, 124, 14,
                      juce::Justification::centredLeft,
                      1);

    // Memory readout
    const auto& archive = processor.getArchive();
    const auto capacityFrames = archive.getCapacityFrames();
    const auto sliceFrames = processor.getSlicePool().getMaxSliceFrames();
    const auto bytes = static_cast<double> (capacityFrames) * 2.0 * sizeof (float)
                       + static_cast<double> (sliceFrames) * 2.0 * sizeof (float) * SlicePool::numSlots;
    const auto availableSeconds = archive.getSampleRate() > 0.0
                                      ? static_cast<double> (archive.getAvailableFrames()) / archive.getSampleRate()
                                      : 0.0;

    g.setFont (theme::monoFont (8.0f, true));
    g.setColour (textMuted);
    g.drawFittedText (juce::String (juce::roundToInt (bytes / (1024.0 * 1024.0))) + " MB RAM",
                      782, 25, 130, 12,
                      juce::Justification::centredRight,
                      1);

    g.setFont (theme::monoFont (8.0f));
    g.setColour (textDim);
    g.drawFittedText ("ARCHIVE " + juce::String (static_cast<int> (availableSeconds / 60.0)).paddedLeft ('0', 2)
                          + ":" + juce::String (static_cast<int> (std::fmod (availableSeconds, 60.0))).paddedLeft ('0', 2),
                      782, 38, 130, 12,
                      juce::Justification::centredRight,
                      1);

    // Header/footer rules
    g.setColour (grid);
    g.fillRect (20, 72, getWidth() - 40, 1);
    g.fillRect (20, 748, getWidth() - 40, 1);

    g.setFont (theme::monoFont (7.5f));
    g.setColour (textDim);
    g.drawFittedText ("ACNA CAPTURE  0.1.0  /  MEMORY ENGINE",
                      20, 756, 390, 14,
                      juce::Justification::centredLeft,
                      1);

    const auto sampleRate = archive.getSampleRate();
    g.drawFittedText (juce::String (sampleRate / 1000.0, 1) + " kHz  /  STEREO  /  24-BIT WAV",
                      430, 756, 330, 14,
                      juce::Justification::centred,
                      1);

    g.setColour (processor.isHistoryChangePending() ? amber : textDim);
    g.drawFittedText (processor.isHistoryChangePending() ? "HISTORY PENDING / NEXT OPEN" : "VST3  /  HISTORY LIVE",
                      1040, 756, 180, 14,
                      juce::Justification::centredRight,
                      1);

    // Subtle side rules
    g.setColour (grid.withAlpha (0.45f));
    g.fillRect (20, 760, 1, 0);
}

ACNACaptureAudioProcessorEditor::ACNACaptureAudioProcessorEditor (ACNACaptureAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      chrome (p),
      archiveView (p),
      dragOutButton (p)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);
    setResizable (true, true);
    setResizeLimits (868, 560, 1860, 1200);
    if (auto* editorConstrainer = getConstrainer())
        editorConstrainer->setFixedAspectRatio (1240.0 / 800.0);
    addAndMakeVisible (canvas);
    canvas.addAndMakeVisible (chrome);

    canvas.addAndMakeVisible (archivePanel);
    canvas.addAndMakeVisible (capturePanel);
    canvas.addAndMakeVisible (treatmentsPanel);
    canvas.addAndMakeVisible (layersPanel);
    canvas.addAndMakeVisible (effectsPanel);

    canvas.addAndMakeVisible (freezeButton);
    canvas.addAndMakeVisible (clearButton);
    canvas.addAndMakeVisible (exportButton);
    canvas.addAndMakeVisible (footerMessage);

    archivePanel.addAndMakeVisible (archiveView);
    archivePanel.addAndMakeVisible (historyLabel);
    archivePanel.addAndMakeVisible (historySlider);
    archivePanel.addAndMakeVisible (historyValue);
    archivePanel.addAndMakeVisible (sourceLabel);
    archivePanel.addAndMakeVisible (sourceStartSlider);
    archivePanel.addAndMakeVisible (sourceLengthSlider);
    archivePanel.addAndMakeVisible (sourceValue);
    archivePanel.addAndMakeVisible (dragOutButton);

    configureControls();
    layoutHeader();

    chrome.setBounds (0, 0, 1240, 800);
    archivePanel.setBounds (20, 84, 776, 320);
    capturePanel.setBounds (812, 84, 408, 320);
    treatmentsPanel.setBounds (20, 420, 776, 168);
    layersPanel.setBounds (20, 604, 776, 140);
    effectsPanel.setBounds (812, 420, 408, 324);
    editorReady = true;

    auto defaultWidth = 1240;
    auto defaultHeight = 800;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        auto availableWidth = display->userArea.getWidth();
        auto availableHeight = display->userArea.getHeight();

        const auto maxWidth = juce::jmax (868, availableWidth - 32);
        const auto maxHeight = juce::jmax (560, availableHeight - 40);
        defaultWidth = juce::jmin (defaultWidth, maxWidth);
        defaultHeight = juce::roundToInt (static_cast<float> (defaultWidth) / (1240.0f / 800.0f));

        if (defaultHeight > maxHeight)
        {
            defaultHeight = maxHeight;
            defaultWidth = juce::roundToInt (static_cast<float> (defaultHeight) * (1240.0f / 800.0f));
        }
    }

    defaultWidth = juce::jlimit (868, 1860, defaultWidth);
    defaultHeight = juce::jlimit (560, 1200, defaultHeight);
    setSize (defaultWidth, defaultHeight);
    startTimerHz (30);
    updateLabels();
}

ACNACaptureAudioProcessorEditor::~ACNACaptureAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::String ACNACaptureAudioProcessorEditor::formatTime (double seconds) const
{
    const auto total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}

void ACNACaptureAudioProcessorEditor::configureControls()
{
    using namespace theme;

    auto styleLabel = [] (juce::Label& label,
                          const juce::String& text,
                          float height,
                          juce::Colour colour,
                          juce::Justification justification)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (height >= 18.0f ? theme::monoFont (height, true) : theme::displayFont (height, true));
        label.setColour (juce::Label::textColourId, colour);
        label.setJustificationType (justification);
        label.setInterceptsMouseClicks (false, false);
    };

    styleLabel (historyLabel, "HISTORY", 7.5f, textDim, juce::Justification::centredLeft);
    styleLabel (historyValue, "5:00", 8.5f, textMuted, juce::Justification::centredRight);
    styleLabel (sourceLabel, "SOURCE", 7.5f, textDim, juce::Justification::centredLeft);
    styleLabel (sourceValue, "0:00 - 5:00", 8.5f, textMuted, juce::Justification::centredRight);
    styleLabel (captureSectionLabel, "CAPTURE INPUT", 7.5f, textDim, juce::Justification::centredLeft);
    styleLabel (playbackSectionLabel, "GENERATIVE PLAYBACK", 7.5f, textDim, juce::Justification::centredLeft);
    styleLabel (sensitivityLabel, "SENSITIVITY", 8.0f, textMuted, juce::Justification::centredLeft);
    styleLabel (sensitivityValue, "55%", 8.5f, textMuted, juce::Justification::centredRight);
    styleLabel (probabilityLabel, "TRIGGER PROBABILITY", 8.0f, textMuted, juce::Justification::centredLeft);
    styleLabel (probabilityValue, "55%", 8.5f, textMuted, juce::Justification::centredRight);
    styleLabel (shuffleLabel, "SHUFFLE", 7.5f, textDim, juce::Justification::centredLeft);
    styleLabel (divisionLabel, "DIVISION", 7.5f, textDim, juce::Justification::centredLeft);
    styleLabel (gridNoteLabel, "GESTURE / ATTACK + DECAY", 7.0f, amber, juce::Justification::centredRight);
    styleLabel (tempoLabel, "90.0 BPM", 7.5f, textMuted, juce::Justification::centredRight);
    styleLabel (modSectionLabel, "SLOW EVOLUTION", 7.0f, textDim, juce::Justification::centredLeft);

    capturePanel.addAndMakeVisible (captureSectionLabel);
    capturePanel.addAndMakeVisible (playbackSectionLabel);
    capturePanel.addAndMakeVisible (sensitivityLabel);
    capturePanel.addAndMakeVisible (sensitivityValue);
    capturePanel.addAndMakeVisible (probabilityLabel);
    capturePanel.addAndMakeVisible (probabilityValue);
    capturePanel.addAndMakeVisible (shuffleLabel);
    capturePanel.addAndMakeVisible (divisionLabel);
    capturePanel.addAndMakeVisible (gridNoteLabel);
    capturePanel.addAndMakeVisible (tempoLabel);
    capturePanel.addAndMakeVisible (modSectionLabel);

    // Header actions
    freezeButton.setClickingTogglesState (true);
    freezeButton.setColour (juce::TextButton::buttonOnColourId, amber);
    freezeButton.setTooltip ("Stop writing to the rolling archive while playback continues");
    freezeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getValueTreeState(), params::id::freeze, freezeButton);

    clearButton.setColour (juce::TextButton::buttonOnColourId, rose);
    clearButton.setTooltip ("Clear the rolling archive and all protected slices");
    clearButton.onClick = [this]
    {
        processor.requestClear();
        transientMessage = "ARCHIVE CLEARED";
        transientMessageUntil = juce::Time::getMillisecondCounterHiRes() + 2400.0;
    };

    exportButton.setColour (juce::TextButton::buttonOnColourId, accent);
    exportButton.setTooltip ("Write the selected source range as a 24-bit WAV");
    exportButton.onClick = [this] { exportClicked(); };

    // Archive controls
    historySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    historySlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    historySlider.setColour (juce::Slider::trackColourId, accentSoft);
    historySlider.setTooltip ("Archive window. Changes apply at the next prepareToPlay.");
    historyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getValueTreeState(), params::id::historySeconds, historySlider);

    sourceStartSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    sourceStartSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sourceStartSlider.setColour (juce::Slider::trackColourId, amber);
    sourceStartSlider.setTooltip ("Start of the source range used for playback and export");
    sourceStartAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getValueTreeState(), params::id::sourceStart, sourceStartSlider);

    sourceLengthSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    sourceLengthSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sourceLengthSlider.setColour (juce::Slider::trackColourId, teal);
    sourceLengthSlider.setTooltip ("Length of the source range used for playback and export");
    sourceLengthAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getValueTreeState(), params::id::sourceLength, sourceLengthSlider);

    // Capture/playback
    const auto populateChoices = [this] (juce::ComboBox& box, const char* parameterID)
    {
        if (auto* parameter = dynamic_cast<juce::AudioParameterChoice*> (
                processor.getValueTreeState().getParameter (parameterID)))
            box.addItemList (parameter->choices, 1);
    };

    populateChoices (captureModeBox, params::id::captureMode);
    populateChoices (shuffleModeBox, params::id::shuffleMode);
    populateChoices (divisionBox, params::id::shuffleDivision);

    captureModeBox.setTooltip ("Gesture phrase capture is active in this milestone");
    captureModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.getValueTreeState(), params::id::captureMode, captureModeBox);

    shuffleModeBox.setTooltip ("Continuous, bar-locked, or only while input is silent");
    shuffleModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.getValueTreeState(), params::id::shuffleMode, shuffleModeBox);

    divisionBox.setTooltip ("Shuffle clock division");
    divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.getValueTreeState(), params::id::shuffleDivision, divisionBox);

    sensitivitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    sensitivitySlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sensitivitySlider.setColour (juce::Slider::trackColourId, accent);
    sensitivityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getValueTreeState(), params::id::sensitivity, sensitivitySlider);

    probabilitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    probabilitySlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    probabilitySlider.setColour (juce::Slider::trackColourId, amber);
    probabilityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getValueTreeState(), params::id::shuffleProbability, probabilitySlider);

    autoplayButton.setClickingTogglesState (true);
    autoplayButton.setColour (juce::TextButton::buttonOnColourId, accent);
    autoplayButton.setTooltip ("Allow the generative engine to trigger slices");
    autoplayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getValueTreeState(), params::id::autoplay, autoplayButton);

    holdButton.setClickingTogglesState (true);
    holdButton.setColour (juce::TextButton::buttonOnColourId, amber);
    holdButton.setTooltip ("Stop scheduling new triggers; existing voices finish");
    holdAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getValueTreeState(), params::id::shuffleHold, holdButton);

    syncButton.setClickingTogglesState (true);
    syncButton.setColour (juce::TextButton::buttonOnColourId, teal);
    syncButton.setTooltip ("Follow host tempo when available");
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getValueTreeState(), params::id::tempoSync, syncButton);

    {
        const std::array<const char*, 5> modIDs { params::id::modDrift, params::id::modTidal,
                                                  params::id::modMemory, params::id::modBloom,
                                                  params::id::modErosion };
        const std::array<const char*, 5> modNames { "DRIFT", "TIDAL", "MEMORY", "BLOOM", "EROSION" };
        const std::array<juce::Colour, 5> modColours { teal, amber, violet, accent, rose };

        for (int i = 0; i < 5; ++i)
        {
            auto& slider = modSliders[static_cast<size_t> (i)];
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider.setColour (juce::Slider::rotarySliderFillColourId, modColours[static_cast<size_t> (i)]);
            slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                        juce::MathConstants<float>::pi * 2.8f,
                                        true);
            slider.setTooltip (juce::String ("Slow ") + modNames[static_cast<size_t> (i)] + " evolution");
            capturePanel.addAndMakeVisible (slider);

            styleLabel (modLabels[static_cast<size_t> (i)], modNames[static_cast<size_t> (i)],
                        6.5f, textMuted, juce::Justification::centred);
            capturePanel.addAndMakeVisible (modLabels[static_cast<size_t> (i)]);

            styleLabel (modValues[static_cast<size_t> (i)], "0%", 6.5f, textDim,
                        juce::Justification::centred);
            capturePanel.addAndMakeVisible (modValues[static_cast<size_t> (i)]);

            modAttachments[static_cast<size_t> (i)] =
                std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                    processor.getValueTreeState(), modIDs[static_cast<size_t> (i)], slider);
        }
    }

    for (auto& label : { &captureModeBox, &shuffleModeBox, &divisionBox })
        capturePanel.addAndMakeVisible (*label);

    capturePanel.addAndMakeVisible (sensitivitySlider);
    capturePanel.addAndMakeVisible (probabilitySlider);
    capturePanel.addAndMakeVisible (autoplayButton);
    capturePanel.addAndMakeVisible (holdButton);
    capturePanel.addAndMakeVisible (syncButton);

    // Treatments
    for (int i = 0; i < 6; ++i)
    {
        treatmentCells[static_cast<size_t> (i)] = std::make_unique<TreatmentCell> (processor, i);
        treatmentsPanel.addAndMakeVisible (*treatmentCells[static_cast<size_t> (i)]);
    }

    randomizeButton.setColour (juce::TextButton::buttonOnColourId, accent);
    randomizeButton.setTooltip ("Randomize enabled, unlocked treatment weights and advance the seed");
    randomizeButton.onClick = [this]
    {
        processor.randomizeTreatments();
        transientMessage = "TREATMENT LOTTERY RANDOMIZED";
        transientMessageUntil = juce::Time::getMillisecondCounterHiRes() + 2600.0;
    };
    treatmentsPanel.addAndMakeVisible (randomizeButton);

    stackButton.setClickingTogglesState (true);
    stackButton.setColour (juce::TextButton::buttonOnColourId, teal);
    stackButton.setTooltip ("Allow a second treatment to stack on the primary one");
    stackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getValueTreeState(), params::id::treatmentStack, stackButton);
    treatmentsPanel.addAndMakeVisible (stackButton);

    // Layers
    for (int i = 0; i < 8; ++i)
    {
        layerStrips[static_cast<size_t> (i)] = std::make_unique<LayerStrip> (processor, i);
        layersPanel.addAndMakeVisible (*layerStrips[static_cast<size_t> (i)]);
    }

    // Effects
    static const std::array<juce::Colour, 6> effectColours {
        teal, violet, amber, accent, juce::Colour (0xff8eb8e8), rose
    };

    for (int i = 0; i < 6; ++i)
    {
        auto& slider = effectSliders[static_cast<size_t> (i)];
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::rotarySliderFillColourId, effectColours[static_cast<size_t> (i)]);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                    juce::MathConstants<float>::pi * 2.8f,
                                    true);
        slider.setTooltip (effectNames[static_cast<size_t> (i)]);
        effectsPanel.addAndMakeVisible (slider);

        auto& label = effectLabels[static_cast<size_t> (i)];
        styleLabel (label, effectNames[static_cast<size_t> (i)], 7.5f, textMuted, juce::Justification::centred);
        effectsPanel.addAndMakeVisible (label);

        auto& value = effectValues[static_cast<size_t> (i)];
        styleLabel (value, "0", 8.0f, textDim, juce::Justification::centred);
        effectsPanel.addAndMakeVisible (value);

        effectAttachments[static_cast<size_t> (i)] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.getValueTreeState(), effectIDs[static_cast<size_t> (i)], slider);
    }

    footerMessage.setFont (theme::monoFont (8.0f, true));
    footerMessage.setColour (juce::Label::textColourId, accent);
    footerMessage.setJustificationType (juce::Justification::centredRight);
    footerMessage.setInterceptsMouseClicks (false, false);
}

void ACNACaptureAudioProcessorEditor::layoutHeader()
{
    freezeButton.setBounds (930, 24, 82, 26);
    clearButton.setBounds (1020, 24, 68, 26);
    exportButton.setBounds (1096, 24, 104, 26);
    footerMessage.setBounds (760, 756, 300, 14);
}

void ACNACaptureAudioProcessorEditor::resized()
{
    if (! editorReady)
        return;

    const auto scale = juce::jmin (static_cast<float> (getWidth()) / 1240.0f,
                                   static_cast<float> (getHeight()) / 800.0f);
    const auto offsetX = (static_cast<float> (getWidth()) - 1240.0f * scale) * 0.5f;
    const auto offsetY = (static_cast<float> (getHeight()) - 800.0f * scale) * 0.5f;

    canvas.setBounds (0, 0, 1240, 800);
    canvas.setTransform (juce::AffineTransform::scale (scale).translated (offsetX, offsetY));

    // Archive panel
    {
        auto content = archivePanel.getLocalBounds().withTrimmedTop (34).reduced (12, 10);
        archiveView.setBounds (content.removeFromTop (202));
        content.removeFromTop (4);

        auto historyRow = content.removeFromTop (18);
        historyLabel.setBounds (historyRow.removeFromLeft (54));
        historySlider.setBounds (historyRow.removeFromLeft (566));
        historyValue.setBounds (historyRow);

        content.removeFromTop (2);
        auto sourceRow = content.removeFromTop (18);
        sourceLabel.setBounds (sourceRow.removeFromLeft (54));
        sourceStartSlider.setBounds (sourceRow.removeFromLeft (270));
        sourceRow.removeFromLeft (8);
        sourceLengthSlider.setBounds (sourceRow.removeFromLeft (246));
        sourceValue.setBounds (sourceRow.removeFromLeft (96));
        dragOutButton.setBounds (sourceRow.removeFromLeft (78).reduced (2, 0));
    }

    // Capture panel
    {
        auto content = capturePanel.getLocalBounds().withTrimmedTop (34).reduced (12, 10);
        const auto x = content.getX();
        const auto y = content.getY();
        const auto w = content.getWidth();

        captureSectionLabel.setBounds (x, y, w, 11);
        captureModeBox.setBounds (x, y + 16, 180, 22);
        gridNoteLabel.setBounds (x + 188, y + 16, w - 188, 22);

        sensitivityLabel.setBounds (x, y + 50, 220, 11);
        sensitivityValue.setBounds (x + w - 80, y + 50, 80, 11);
        sensitivitySlider.setBounds (x, y + 62, w, 14);

        playbackSectionLabel.setBounds (x, y + 88, w, 11);

        shuffleLabel.setBounds (x, y + 104, 180, 10);
        divisionLabel.setBounds (x + 200, y + 104, 184, 10);
        shuffleModeBox.setBounds (x, y + 115, 180, 22);
        divisionBox.setBounds (x + 200, y + 115, 184, 22);

        probabilityLabel.setBounds (x, y + 145, 240, 11);
        probabilityValue.setBounds (x + w - 80, y + 145, 80, 11);
        probabilitySlider.setBounds (x, y + 157, w, 14);

        autoplayButton.setBounds (x, y + 181, 90, 22);
        holdButton.setBounds (x + 96, y + 181, 66, 22);
        syncButton.setBounds (x + 168, y + 181, 66, 22);
        tempoLabel.setBounds (x + 240, y + 181, w - 240, 22);

        modSectionLabel.setBounds (x, y + 211, w, 9);
        for (int i = 0; i < 5; ++i)
        {
            const auto cellWidth = w / 5;
            const auto cellX = x + i * cellWidth;
            modSliders[static_cast<size_t> (i)].setBounds (cellX + cellWidth / 2 - 12, y + 222, 24, 24);
            modLabels[static_cast<size_t> (i)].setBounds (cellX, y + 247, cellWidth, 8);
            modValues[static_cast<size_t> (i)].setBounds (cellX, y + 255, cellWidth, 8);
        }
    }

    // Treatment cells
    {
        auto content = treatmentsPanel.getLocalBounds().withTrimmedTop (34).reduced (12, 10);
        auto cellRow = content.removeFromTop (92);
        const auto gap = 8;
        const auto cellWidth = (content.getWidth() - gap * 5) / 6;
        for (int i = 0; i < 6; ++i)
        {
            const auto x = cellRow.getX() + i * (cellWidth + gap);
            treatmentCells[static_cast<size_t> (i)]->setBounds (x, cellRow.getY(), cellWidth, cellRow.getHeight());
        }

        content.removeFromTop (4);
        randomizeButton.setBounds (content.getX(), content.getY(), 112, 18);
        stackButton.setBounds (content.getX() + 118, content.getY(), 64, 18);
    }

    // Layer strips
    {
        auto content = layersPanel.getLocalBounds().withTrimmedTop (34).reduced (12, 10);
        const auto gap = 4;
        const auto stripWidth = (content.getWidth() - gap * 7) / 8;
        for (int i = 0; i < 8; ++i)
        {
            const auto x = content.getX() + i * (stripWidth + gap);
            layerStrips[static_cast<size_t> (i)]->setBounds (x, content.getY(), stripWidth, content.getHeight());
        }
    }

    // Effects
    {
        auto content = effectsPanel.getLocalBounds().withTrimmedTop (34).reduced (12, 10);
        const auto columnWidth = 122;
        const auto rowHeight = 126;

        for (int i = 0; i < 6; ++i)
        {
            const auto col = i % 3;
            const auto row = i / 3;
            const auto x = content.getX() + col * (columnWidth + 9);
            const auto y = content.getY() + row * rowHeight + 6;

            effectSliders[static_cast<size_t> (i)].setBounds (x + 29, y, 64, 64);
            effectLabels[static_cast<size_t> (i)].setBounds (x, y + 68, columnWidth, 11);
            effectValues[static_cast<size_t> (i)].setBounds (x, y + 81, columnWidth, 11);
        }
    }
}

void ACNACaptureAudioProcessorEditor::timerCallback()
{
    updateLabels();
    archiveView.repaint();
    chrome.repaint();
}

void ACNACaptureAudioProcessorEditor::updateLabels()
{
    using namespace theme;

    auto& state = processor.getValueTreeState();
    historyValue.setColour (juce::Label::textColourId, textMuted);
    historyValue.setText (formatTime (historySlider.getValue()), juce::dontSendNotification);
    historyValue.setTooltip ({});

    const auto sampleRate = processor.getArchive().getSampleRate();
    const auto availableSeconds = sampleRate > 0.0
                                      ? static_cast<double> (processor.getArchive().getAvailableFrames()) / sampleRate
                                      : 0.0;
    const auto startSeconds = sourceStartSlider.getValue() * availableSeconds;
    const auto lengthSeconds = sourceLengthSlider.getValue() * availableSeconds;
    sourceValue.setText (formatTime (startSeconds) + " - " + formatTime (startSeconds + lengthSeconds),
                         juce::dontSendNotification);

    auto* sensitivity = state.getRawParameterValue (params::id::sensitivity);
    auto* probability = state.getRawParameterValue (params::id::shuffleProbability);
    auto* sync = state.getRawParameterValue (params::id::tempoSync);
    auto* bpm = state.getRawParameterValue (params::id::tempoBpm);

    if (sensitivity != nullptr)
        sensitivityValue.setText (juce::String (juce::roundToInt (sensitivity->load())) + "%",
                                  juce::dontSendNotification);
    if (probability != nullptr)
        probabilityValue.setText (juce::String (juce::roundToInt (probability->load())) + "%",
                                  juce::dontSendNotification);

    if (auto* mode = state.getRawParameterValue (params::id::captureMode))
    {
        const auto gridMode = mode->load() > 0.5f;
        gridNoteLabel.setText (gridMode ? "GRID / HOST CLOCK" : "GESTURE / ATTACK + DECAY",
                               juce::dontSendNotification);
        gridNoteLabel.setColour (juce::Label::textColourId, gridMode ? teal : amber);
    }

    const auto hostBpm = processor.getHostBpm();
    const auto usingHost = sync != nullptr && sync->load() > 0.5f && hostBpm > 0.0;
    const auto shownBpm = usingHost ? hostBpm : (bpm != nullptr ? bpm->load() : 90.0f);
    tempoLabel.setText ((usingHost ? "HOST " : "FREE ") + juce::String (shownBpm, 1) + " BPM",
                        juce::dontSendNotification);

    for (int i = 0; i < 6; ++i)
    {
        const auto value = effectSliders[static_cast<size_t> (i)].getValue();
        if (i == 4)
            effectValues[static_cast<size_t> (i)].setText (
                (value >= 0.0 ? "+" : "") + juce::String (juce::roundToInt (value)),
                juce::dontSendNotification);
        else
            effectValues[static_cast<size_t> (i)].setText (
                juce::String (juce::roundToInt (value)) + "%",
                juce::dontSendNotification);
    }

    {
        const std::array<const char*, 5> modIDs { params::id::modDrift, params::id::modTidal,
                                                  params::id::modMemory, params::id::modBloom,
                                                  params::id::modErosion };
        for (int i = 0; i < 5; ++i)
        {
            if (auto* parameter = state.getRawParameterValue (modIDs[static_cast<size_t> (i)]))
                modValues[static_cast<size_t> (i)].setText (
                    juce::String (juce::roundToInt (parameter->load())) + "%",
                    juce::dontSendNotification);
        }
    }

    archivePanel.setStatusText (formatTime (availableSeconds) + " / " + formatTime (historySlider.getValue()));

    int originalWeight = 100;
    for (int i = 0; i < 6; ++i)
    {
        if (auto* weight = state.getRawParameterValue (params::treatmentID (i, "weight")))
            originalWeight -= juce::roundToInt (weight->load());
    }
    originalWeight = juce::jlimit (0, 100, originalWeight);
    treatmentsPanel.setStatusText ("ORIGINAL " + juce::String (originalWeight) + "%");

    int enabledLayers = 0;
    for (int i = 0; i < params::numLayers; ++i)
        if (auto* enabled = state.getRawParameterValue (params::layerID (i, "enabled")))
            enabledLayers += enabled->load() > 0.5f ? 1 : 0;

    layersPanel.setStatusText (juce::String (enabledLayers) + " / 8 ENABLED");

    if (auto* wet = state.getRawParameterValue (params::id::mixWet))
        effectsPanel.setStatusText ("WET " + juce::String (juce::roundToInt (wet->load())) + "%");

    if (transientMessage.isNotEmpty()
        && juce::Time::getMillisecondCounterHiRes() > transientMessageUntil)
        transientMessage.clear();

    footerMessage.setText (transientMessage, juce::dontSendNotification);
}

bool ACNACaptureAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (acna::brandtheme::handleThemeKey (key))
    {
        repaint();
        return true;
    }
    return false;
}

void ACNACaptureAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
}

void ACNACaptureAudioProcessorEditor::exportClicked()
{
    const auto defaultFile = acna::userpaths::exports ("CAPTURE")
                                 .getChildFile ("ACNA_CAPTURE_"
                                                + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S")
                                                + ".wav");

    fileChooser = std::make_unique<juce::FileChooser> ("Export source range",
                                                       defaultFile,
                                                       "*.wav");

    const auto chooserFlags = juce::FileBrowserComponent::saveMode
                       | juce::FileBrowserComponent::canSelectFiles
                       | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<ACNACaptureAudioProcessorEditor> safeThis (this);
    fileChooser->launchAsync (chooserFlags, [safeThis] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;

        const auto file = chooser.getResult();
        if (file.getFullPathName().isEmpty())
            return;

        safeThis->transientMessage = "EXPORTING  " + file.getFileName();
        safeThis->transientMessageUntil = juce::Time::getMillisecondCounterHiRes() + 30000.0;

        safeThis->processor.beginExportSourceRange (
            file,
            [safeThis, fileName = file.getFileName()] (bool success, juce::String error)
            {
                if (safeThis == nullptr)
                    return;

                if (success)
                {
                    safeThis->transientMessage = "EXPORTED  " + fileName;
                    safeThis->transientMessageUntil = juce::Time::getMillisecondCounterHiRes() + 5000.0;
                }
                else
                {
                    safeThis->transientMessage.clear();
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                            "Export failed",
                                                            error);
                }
            });
    });
}
} // namespace acna



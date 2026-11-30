#include "TreatmentCell.h"

namespace acna
{
TreatmentCell::TreatmentCell (ACNACaptureAudioProcessor& p, int treatmentIndex)
    : processor (p), index (treatmentIndex)
{
    using namespace theme;
    const auto colour = treatmentColour (index);
    setWantsKeyboardFocus (false);

    nameLabel.setText (params::treatments[static_cast<size_t> (index)].name, juce::dontSendNotification);
    nameLabel.setFont (displayFont (9.5f, true));
    nameLabel.setColour (juce::Label::textColourId, text);
    nameLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (nameLabel);

    enableButton.setClickingTogglesState (true);
    enableButton.setTooltip ("Enable this treatment in the lottery");
    addAndMakeVisible (enableButton);

    lockButton.setClickingTogglesState (true);
    lockButton.setTooltip ("Prevent this treatment from being randomised");
    addAndMakeVisible (lockButton);

    weightSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    weightSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    weightSlider.setColour (juce::Slider::trackColourId, colour);
    weightSlider.setTooltip ("Probability weight (original receives the remainder)");
    addAndMakeVisible (weightSlider);

    intensitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    intensitySlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    intensitySlider.setColour (juce::Slider::trackColourId, colour.withAlpha (0.65f));
    intensitySlider.setTooltip ("Treatment intensity");
    addAndMakeVisible (intensitySlider);

    weightLabel.setFont (monoFont (20.0f, true));
    weightLabel.setColour (juce::Label::textColourId, colour);
    weightLabel.setJustificationType (juce::Justification::centredLeft);
    weightLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (weightLabel);

    weightUnit.setText ("%", juce::dontSendNotification);
    weightUnit.setFont (monoFont (8.5f));
    weightUnit.setColour (juce::Label::textColourId, textDim);
    weightUnit.setJustificationType (juce::Justification::bottomLeft);
    weightUnit.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (weightUnit);

    intensityLabel.setText ("INTENSITY", juce::dontSendNotification);
    intensityLabel.setFont (displayFont (7.5f, true));
    intensityLabel.setColour (juce::Label::textColourId, textDim);
    intensityLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (intensityLabel);

    intensityValue.setFont (monoFont (8.0f));
    intensityValue.setColour (juce::Label::textColourId, textMuted);
    intensityValue.setJustificationType (juce::Justification::centredRight);
    intensityValue.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (intensityValue);

    auto& state = processor.getValueTreeState();
    weightAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, params::treatmentID (index, "weight"), weightSlider);
    intensityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, params::treatmentID (index, "intensity"), intensitySlider);
    enableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        state, params::treatmentID (index, "enabled"), enableButton);
    lockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        state, params::treatmentID (index, "lock"), lockButton);

    weightSlider.onValueChange = [this] { refreshLabels(); };
    intensitySlider.onValueChange = [this] { refreshLabels(); };

    refreshLabels();
    startTimerHz (12);
}

void TreatmentCell::refreshLabels()
{
    auto* weight = processor.getValueTreeState()
                       .getRawParameterValue (params::treatmentID (index, "weight"));
    auto* intensity = processor.getValueTreeState()
                          .getRawParameterValue (params::treatmentID (index, "intensity"));
    auto* isEnabled = processor.getValueTreeState()
                          .getRawParameterValue (params::treatmentID (index, "enabled"));
    auto* isLocked = processor.getValueTreeState()
                         .getRawParameterValue (params::treatmentID (index, "lock"));

    if (weight != nullptr)
        weightLabel.setText (juce::String (juce::roundToInt (weight->load())),
                             juce::dontSendNotification);

    if (intensity != nullptr)
        intensityValue.setText (juce::String (juce::roundToInt (intensity->load())) + "%",
                                juce::dontSendNotification);

    const auto nowEnabled = isEnabled == nullptr || isEnabled->load() > 0.5f;
    const auto nowLocked = isLocked != nullptr && isLocked->load() > 0.5f;

    if (nowEnabled != enabled || nowLocked != locked)
    {
        enabled = nowEnabled;
        locked = nowLocked;
        repaint();
    }

    enableButton.setButtonText (enabled ? "ON" : "OFF");
    setAlpha (enabled ? 1.0f : 0.48f);
    repaint();
}

void TreatmentCell::timerCallback()
{
    refreshLabels();
}

void TreatmentCell::resized()
{
    auto bounds = getLocalBounds().reduced (6, 4);

    auto header = bounds.removeFromTop (16);
    nameLabel.setBounds (header.removeFromLeft (60));
    header.removeFromLeft (2);
    lockButton.setBounds (header.removeFromLeft (16).reduced (1, 1));
    header.removeFromLeft (2);
    enableButton.setBounds (header.removeFromLeft (22).reduced (0, 1));

    bounds.removeFromTop (2);
    auto valueRow = bounds.removeFromTop (24);
    weightLabel.setBounds (valueRow.removeFromLeft (43));
    weightUnit.setBounds (valueRow.removeFromLeft (14).withTrimmedTop (9));

    bounds.removeFromTop (2);
    weightSlider.setBounds (bounds.removeFromTop (10));

    bounds.removeFromTop (6);
    auto intensityHeader = bounds.removeFromTop (12);
    intensityLabel.setBounds (intensityHeader.removeFromLeft (54));
    intensityValue.setBounds (intensityHeader);

    bounds.removeFromTop (1);
    intensitySlider.setBounds (bounds.removeFromTop (9));
}

void TreatmentCell::paint (juce::Graphics& g)
{
    using namespace theme;

    const auto colour = treatmentColour (index);
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (enabled ? panelRaised : panelDeep);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (colour.withAlpha (enabled ? 0.45f : 0.12f));
    g.drawRoundedRectangle (bounds, 4.0f, 0.9f);

    g.setColour (colour.withAlpha (enabled ? 0.9f : 0.25f));
    g.fillEllipse (6.0f, 7.0f, 3.0f, 3.0f);
}
} // namespace acna

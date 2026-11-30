#include "LayerStrip.h"

#include <cmath>

namespace acna
{
LayerStrip::LayerStrip (ACNACaptureAudioProcessor& p, int layerIndex)
    : processor (p), index (layerIndex)
{
    using namespace theme;
    numberLabel.setText (juce::String (index + 1).paddedLeft ('0', 2), juce::dontSendNotification);
    numberLabel.setFont (monoFont (11.0f, true));
    numberLabel.setColour (juce::Label::textColourId, textMuted);
    numberLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (numberLabel);

    enableButton.setClickingTogglesState (true);
    enableButton.setTooltip ("Enable layer");
    addAndMakeVisible (enableButton);

    muteButton.setClickingTogglesState (true);
    muteButton.setColour (juce::TextButton::buttonOnColourId, rose);
    muteButton.setTooltip ("Mute layer");
    addAndMakeVisible (muteButton);

    soloButton.setClickingTogglesState (true);
    soloButton.setColour (juce::TextButton::buttonOnColourId, amber);
    soloButton.setTooltip ("Solo layer");
    addAndMakeVisible (soloButton);

    holdButton.setClickingTogglesState (true);
    holdButton.setColour (juce::TextButton::buttonOnColourId, teal);
    holdButton.setTooltip ("Hold this layer's current material");
    addAndMakeVisible (holdButton);

    levelSlider.setSliderStyle (juce::Slider::LinearVertical);
    levelSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    levelSlider.setColour (juce::Slider::trackColourId, accent);
    levelSlider.setTooltip ("Layer level");
    addAndMakeVisible (levelSlider);

    panSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    panSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    panSlider.setColour (juce::Slider::trackColourId, teal);
    panSlider.setTooltip ("Layer pan");
    addAndMakeVisible (panSlider);

    densitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    densitySlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    densitySlider.setColour (juce::Slider::trackColourId, accentSoft);
    densitySlider.setTooltip ("Layer trigger density");
    addAndMakeVisible (densitySlider);

    levelValue.setFont (monoFont (8.0f));
    levelValue.setColour (juce::Label::textColourId, textMuted);
    levelValue.setJustificationType (juce::Justification::centredLeft);
    levelValue.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (levelValue);

    panLabel.setText ("PAN", juce::dontSendNotification);
    panLabel.setFont (displayFont (6.5f, true));
    panLabel.setColour (juce::Label::textColourId, textDim);
    panLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (panLabel);

    densityLabel.setText ("DENS", juce::dontSendNotification);
    densityLabel.setFont (displayFont (6.5f, true));
    densityLabel.setColour (juce::Label::textColourId, textDim);
    densityLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (densityLabel);

    auto& state = processor.getValueTreeState();
    levelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, params::layerID (index, "level"), levelSlider);
    panAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, params::layerID (index, "pan"), panSlider);
    densityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, params::layerID (index, "density"), densitySlider);
    enableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        state, params::layerID (index, "enabled"), enableButton);
    muteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        state, params::layerID (index, "mute"), muteButton);
    soloAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        state, params::layerID (index, "solo"), soloButton);
    holdAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        state, params::layerID (index, "hold"), holdButton);

    levelSlider.onValueChange = [this]
    {
        levelValue.setText (juce::String (juce::roundToInt (levelSlider.getValue())) + "%",
                            juce::dontSendNotification);
    };

    startTimerHz (15);
}

void LayerStrip::timerCallback()
{
    auto& state = processor.getValueTreeState();
    auto* enabledParam = state.getRawParameterValue (params::layerID (index, "enabled"));
    auto* muteParam = state.getRawParameterValue (params::layerID (index, "mute"));
    auto* holdParam = state.getRawParameterValue (params::layerID (index, "hold"));
    auto* levelParam = state.getRawParameterValue (params::layerID (index, "level"));

    const auto nowEnabled = enabledParam != nullptr && enabledParam->load() > 0.5f;
    const auto nowMuted = muteParam != nullptr && muteParam->load() > 0.5f;
    const auto nowHeld = holdParam != nullptr && holdParam->load() > 0.5f;

    if (nowEnabled != enabled || nowMuted != muted || nowHeld != held)
    {
        enabled = nowEnabled;
        muted = nowMuted;
        held = nowHeld;
        enableButton.setButtonText (enabled ? "ON" : "OFF");
        setAlpha (enabled ? 1.0f : 0.45f);
    }

    if (levelParam != nullptr)
        levelValue.setText (juce::String (juce::roundToInt (levelParam->load())) + "%",
                            juce::dontSendNotification);

    repaint();
}

void LayerStrip::resized()
{
    auto bounds = getLocalBounds().reduced (5, 4);

    auto header = bounds.removeFromTop (16);
    numberLabel.setBounds (header.removeFromLeft (22));
    enableButton.setBounds (header.removeFromRight (28).reduced (0, 1));

    bounds.removeFromTop (2);
    auto buttons = bounds.removeFromTop (15);
    const auto buttonWidth = (buttons.getWidth() - 4) / 3;
    muteButton.setBounds (buttons.removeFromLeft (buttonWidth));
    buttons.removeFromLeft (2);
    soloButton.setBounds (buttons.removeFromLeft (buttonWidth));
    buttons.removeFromLeft (2);
    holdButton.setBounds (buttons.removeFromLeft (buttonWidth));

    bounds.removeFromTop (4);
    auto body = bounds;

    levelSlider.setBounds (body.removeFromLeft (18).withHeight (juce::jmin (body.getHeight(), 45)));
    body.removeFromLeft (3);
    levelValue.setBounds (body.removeFromLeft (20).withHeight (10));

    auto controls = body.withTrimmedLeft (2);
    panSlider.setBounds (controls.getX(), controls.getY() + 2, controls.getWidth(), 8);
    panLabel.setBounds (controls.getX(), controls.getY() + 10, controls.getWidth(), 8);
    densitySlider.setBounds (controls.getX(), controls.getY() + 21, controls.getWidth(), 8);
    densityLabel.setBounds (controls.getX(), controls.getY() + 29, controls.getWidth(), 8);
}

void LayerStrip::paint (juce::Graphics& g)
{
    using namespace theme;

    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (enabled ? panelDeep : background);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (enabled ? grid : grid.withAlpha (0.5f));
    g.drawRoundedRectangle (bounds, 4.0f, 0.8f);

    const auto activity = processor.getPlaybackEngine().getLayerActivity (index);
    const auto meterHeight = juce::jlimit (0.0f, 1.0f, std::sqrt (activity) * 1.5f) * (bounds.getHeight() - 10.0f);

    g.setColour (grid);
    g.fillRoundedRectangle (bounds.getRight() - 4.0f, bounds.getY() + 5.0f, 2.0f,
                            bounds.getHeight() - 10.0f, 1.0f);
    g.setColour (muted ? rose.withAlpha (0.7f) : accent.withAlpha (0.85f));
    g.fillRoundedRectangle (bounds.getRight() - 4.0f,
                            bounds.getBottom() - 5.0f - meterHeight,
                            2.0f,
                            meterHeight,
                            1.0f);

    if (held)
    {
        g.setColour (teal);
        g.fillEllipse (bounds.getX() + 6.0f, bounds.getBottom() - 8.0f, 3.0f, 3.0f);
    }
}
} // namespace acna

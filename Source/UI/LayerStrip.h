#pragma once

#include "CaptureLookAndFeel.h"

#include "../PluginProcessor.h"

namespace acna
{
class LayerStrip final : public juce::Component,
                         private juce::Timer
{
public:
    LayerStrip (ACNACaptureAudioProcessor& processor, int layerIndex);
    ~LayerStrip() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    ACNACaptureAudioProcessor& processor;
    const int index;

    juce::Label numberLabel;
    juce::TextButton enableButton { "ON" };
    juce::TextButton muteButton { "M" };
    juce::TextButton soloButton { "S" };
    juce::TextButton holdButton { "H" };
    juce::Slider levelSlider;
    juce::Slider panSlider;
    juce::Slider densitySlider;
    juce::Label levelValue;
    juce::Label panLabel;
    juce::Label densityLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> panAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> densityAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> holdAttachment;

    bool enabled = false;
    bool muted = false;
    bool held = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LayerStrip)
};
} // namespace acna

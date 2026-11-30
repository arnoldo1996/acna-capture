#pragma once

#include "CaptureLookAndFeel.h"

#include "../PluginProcessor.h"

namespace acna
{
class TreatmentCell final : public juce::Component,
                            private juce::Timer
{
public:
    TreatmentCell (ACNACaptureAudioProcessor& processor, int treatmentIndex);
    ~TreatmentCell() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshLabels();

    ACNACaptureAudioProcessor& processor;
    const int index;

    juce::Label nameLabel;
    juce::TextButton enableButton { "ON" };
    juce::TextButton lockButton { "L" };
    juce::Slider weightSlider;
    juce::Slider intensitySlider;
    juce::Label weightLabel;
    juce::Label weightUnit;
    juce::Label intensityLabel;
    juce::Label intensityValue;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> weightAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> intensityAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> lockAttachment;

    bool enabled = true;
    bool locked = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TreatmentCell)
};
} // namespace acna

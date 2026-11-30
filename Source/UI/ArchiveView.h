#pragma once

#include "CaptureLookAndFeel.h"

#include "../PluginProcessor.h"

namespace acna
{
class ArchiveView final : public juce::Component
{
public:
    explicit ArchiveView (ACNACaptureAudioProcessor& processor);
    ~ArchiveView() override = default;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::String formatTime (double seconds) const;
    float frameToX (int64_t frame, juce::Rectangle<float> area, int64_t oldest, int64_t available) const;
    juce::Rectangle<float> getWaveArea() const;
    void setSourceRange (float startNormalised, float lengthNormalised);

    ACNACaptureAudioProcessor& processor;

    bool draggingSelection = false;
    bool dragMoved = false;
    float dragAnchor = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ArchiveView)
};
} // namespace acna

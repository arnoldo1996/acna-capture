#pragma once

#include "CaptureLookAndFeel.h"
#include "../PluginProcessor.h"

namespace acna
{
/** A small button whose primary gesture is dragging a rendered WAV out to the
    host OS. A plain click intentionally does nothing.
*/
class DragOutButton final : public juce::TextButton
{
public:
    explicit DragOutButton (ACNACaptureAudioProcessor& processor);

    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    ACNACaptureAudioProcessor& processor;
    bool dragStarted = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DragOutButton)
};
} // namespace acna

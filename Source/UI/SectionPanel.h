#pragma once

#include "CaptureLookAndFeel.h"

namespace acna
{
class SectionPanel final : public juce::Component
{
public:
    explicit SectionPanel (juce::String panelTitle, juce::String panelCode = {});

    void setTitle (juce::String newTitle);
    void setCode (juce::String newCode);
    void setStatusText (juce::String newStatus);
    void setAccentColour (juce::Colour newAccent);

    juce::Rectangle<int> getContentBounds() const;

    void paint (juce::Graphics&) override;

private:
    juce::String title;
    juce::String code;
    juce::String statusText;
    juce::Colour accentColour = theme::accent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SectionPanel)
};
} // namespace acna

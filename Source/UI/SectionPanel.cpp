#include "SectionPanel.h"

namespace acna
{
SectionPanel::SectionPanel (juce::String panelTitle, juce::String panelCode)
    : title (std::move (panelTitle)), code (std::move (panelCode))
{
    setInterceptsMouseClicks (false, true);
}

void SectionPanel::setTitle (juce::String newTitle)
{
    title = std::move (newTitle);
    repaint();
}

void SectionPanel::setCode (juce::String newCode)
{
    code = std::move (newCode);
    repaint();
}

void SectionPanel::setStatusText (juce::String newStatus)
{
    statusText = std::move (newStatus);
    repaint();
}

void SectionPanel::setAccentColour (juce::Colour newAccent)
{
    accentColour = newAccent;
    repaint();
}

juce::Rectangle<int> SectionPanel::getContentBounds() const
{
    return getLocalBounds().withTrimmedTop (34).reduced (12, 10);
}

void SectionPanel::paint (juce::Graphics& g)
{
    using namespace theme;

    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (panel);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (grid);
    g.drawRoundedRectangle (bounds, 6.0f, 0.8f);

    // Header rule
    g.setColour (grid);
    g.fillRect (12.0f, 33.0f, static_cast<float> (getWidth()) - 24.0f, 1.0f);

    g.setColour (accentColour);
    g.fillEllipse (13.0f, 14.0f, 4.0f, 4.0f);

    g.setFont (theme::displayFont (10.0f, true));
    g.setColour (text);
    g.drawFittedText (title,
                      24, 7, juce::jmax (20, getWidth() - 220), 18,
                      juce::Justification::centredLeft,
                      1,
                      0.8f);

    if (code.isNotEmpty())
    {
        g.setFont (theme::monoFont (9.0f));
        g.setColour (textDim);
        g.drawFittedText (code,
                          getWidth() - 150, 8, 138, 16,
                          juce::Justification::centredRight,
                          1,
                          0.8f);
    }

    if (statusText.isNotEmpty())
    {
        g.setFont (theme::monoFont (9.0f));
        g.setColour (textMuted);
        g.drawFittedText (statusText,
                          120, 8, getWidth() - 250, 16,
                          juce::Justification::centredRight,
                          1);
    }
}
} // namespace acna

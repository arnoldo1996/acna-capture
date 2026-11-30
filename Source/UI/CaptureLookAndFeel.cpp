#include "CaptureLookAndFeel.h"

namespace acna::theme
{
juce::Font displayFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions ("Segoe UI", height, bold ? juce::Font::bold : juce::Font::plain)
                           .withKerningFactor (0.03f));
}

juce::Font monoFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions ("Consolas", height, bold ? juce::Font::bold : juce::Font::plain)
                           .withKerningFactor (0.02f));
}

juce::Colour treatmentColour (int treatmentIndex)
{
    static const std::array<juce::Colour, 6> colours {
        teal, amber, violet, rose, accent, juce::Colour (0xff8eb8e8)
    };

    return colours[static_cast<size_t> (juce::jlimit (0, 5, treatmentIndex))];
}
} // namespace acna::theme

namespace acna
{
CaptureLookAndFeel::CaptureLookAndFeel()
{
    using namespace theme;

    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::TextButton::buttonColourId, panelRaised);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, textMuted);
    setColour (juce::TextButton::textColourOnId, background);
    setColour (juce::ComboBox::backgroundColourId, panelDeep);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, grid);
    setColour (juce::ComboBox::arrowColourId, textMuted);
    setColour (juce::PopupMenu::backgroundColourId, panelRaised);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accentSoft);
    setColour (juce::PopupMenu::highlightedTextColourId, background);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::backgroundColourId, grid);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::Slider::thumbColourId, text);
    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, grid);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ToggleButton::textColourId, textMuted);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::ToggleButton::tickDisabledColourId, gridBright);
}

juce::Font CaptureLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return theme::displayFont (juce::jmin (11.0f, buttonHeight * 0.42f), true);
}

juce::Font CaptureLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return theme::displayFont (11.0f, false);
}

juce::Font CaptureLookAndFeel::getLabelFont (juce::Label& label)
{
    return label.getFont();
}

juce::Font CaptureLookAndFeel::getPopupMenuFont()
{
    return theme::displayFont (12.0f, false);
}

void CaptureLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour& backgroundColour,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    using namespace theme;

    juce::ignoreUnused (backgroundColour);

    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto toggled = button.getToggleState();
    const auto onColour = button.findColour (juce::TextButton::buttonOnColourId);
    auto fill = toggled ? onColour : panelRaised;

    if (shouldDrawButtonAsDown)
        fill = toggled ? onColour.brighter (0.12f) : gridBright;
    else if (shouldDrawButtonAsHighlighted)
        fill = toggled ? onColour.brighter (0.06f) : panelRaised.brighter (0.12f);

    if (! button.isEnabled())
        fill = panel;

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (toggled ? onColour.brighter (0.15f) : gridBright);
    g.drawRoundedRectangle (bounds, 4.0f, 0.8f);
}

void CaptureLookAndFeel::drawButtonText (juce::Graphics& g,
                                          juce::TextButton& button,
                                          bool,
                                          bool)
{
    using namespace theme;

    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.setColour (button.getToggleState() ? background : (button.isEnabled() ? textMuted : textDim));

    g.drawFittedText (button.getButtonText(),
                      button.getLocalBounds().reduced (4, 1),
                      juce::Justification::centred,
                      1,
                      0.8f);
}

void CaptureLookAndFeel::drawLinearSlider (juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPos,
                                            float minSliderPos,
                                            float maxSliderPos,
                                            juce::Slider::SliderStyle style,
                                            juce::Slider& slider)
{
    using namespace theme;

    juce::ignoreUnused (minSliderPos, maxSliderPos);

    const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                 static_cast<float> (y),
                                                 static_cast<float> (width),
                                                 static_cast<float> (height));
    const auto isHorizontal = style == juce::Slider::LinearHorizontal
                              || style == juce::Slider::LinearBar
                              || style == juce::Slider::IncDecButtons;
    const auto colour = slider.findColour (juce::Slider::trackColourId);

    if (isHorizontal)
    {
        const auto track = juce::Rectangle<float> (bounds.getX(),
                                                    bounds.getCentreY() - 2.0f,
                                                    bounds.getWidth(),
                                                    4.0f);
        g.setColour (grid);
        g.fillRoundedRectangle (track, 2.0f);

        g.setColour (colour.withAlpha (slider.isEnabled() ? 0.9f : 0.35f));
        g.fillRoundedRectangle (track.withRight (sliderPos), 2.0f);

        g.setColour (text);
        g.fillEllipse (sliderPos - 3.5f, track.getCentreY() - 3.5f, 7.0f, 7.0f);
    }
    else
    {
        const auto track = juce::Rectangle<float> (bounds.getCentreX() - 2.0f,
                                                    bounds.getY(),
                                                    4.0f,
                                                    bounds.getHeight());
        g.setColour (grid);
        g.fillRoundedRectangle (track, 2.0f);

        g.setColour (colour.withAlpha (slider.isEnabled() ? 0.9f : 0.35f));
        g.fillRoundedRectangle (track.withTop (sliderPos), 2.0f);

        g.setColour (text);
        g.fillEllipse (track.getCentreX() - 3.5f, sliderPos - 3.5f, 7.0f, 7.0f);
    }
}

void CaptureLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPosProportional,
                                            float rotaryStartAngle,
                                            float rotaryEndAngle,
                                            juce::Slider& slider)
{
    using namespace theme;

    const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                 static_cast<float> (y),
                                                 static_cast<float> (width),
                                                 static_cast<float> (height)).reduced (5.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const auto lineWidth = juce::jmax (2.0f, radius * 0.13f);
    const auto arcRadius = radius - lineWidth * 0.5f;
    const auto angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    const auto colour = slider.findColour (juce::Slider::rotarySliderFillColourId);

    juce::Path backgroundArc;
    backgroundArc.addCentredArc (centre.x,
                                 centre.y,
                                 arcRadius,
                                 arcRadius,
                                 0.0f,
                                 rotaryStartAngle,
                                 rotaryEndAngle,
                                 true);
    g.setColour (grid);
    g.strokePath (backgroundArc, juce::PathStrokeType (lineWidth, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));

    if (sliderPosProportional > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x,
                                centre.y,
                                arcRadius,
                                arcRadius,
                                0.0f,
                                rotaryStartAngle,
                                angle,
                                true);
        g.setColour (colour.withAlpha (slider.isEnabled() ? 1.0f : 0.35f));
        g.strokePath (valueArc, juce::PathStrokeType (lineWidth, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
    }

    g.setColour (panelDeep);
    g.fillEllipse (centre.x - arcRadius + lineWidth, centre.y - arcRadius + lineWidth,
                   (arcRadius - lineWidth) * 2.0f, (arcRadius - lineWidth) * 2.0f);

    const auto pointerLength = arcRadius * 0.62f;
    const auto pointerThickness = juce::jmax (1.4f, lineWidth * 0.5f);
    juce::Path pointer;
    pointer.addRoundedRectangle (-pointerThickness * 0.5f, -arcRadius * 0.40f,
                                 pointerThickness, pointerLength * 0.72f, pointerThickness * 0.5f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centre));
    g.setColour (text);
    g.fillPath (pointer);
}

void CaptureLookAndFeel::drawComboBox (juce::Graphics& g,
                                        int width, int height,
                                        bool,
                                        int, int, int, int,
                                        juce::ComboBox& box)
{
    using namespace theme;

    const auto bounds = juce::Rectangle<float> (0.5f, 0.5f,
                                                 static_cast<float> (width) - 1.0f,
                                                 static_cast<float> (height) - 1.0f);
    g.setColour (panelDeep);
    g.fillRoundedRectangle (bounds, 3.0f);
    g.setColour (box.isEnabled() ? grid : grid.withAlpha (0.5f));
    g.drawRoundedRectangle (bounds, 3.0f, 0.8f);

    juce::Path arrow;
    const auto cx = static_cast<float> (width) - 12.0f;
    const auto cy = static_cast<float> (height) * 0.5f;
    arrow.startNewSubPath (cx - 4.0f, cy - 2.0f);
    arrow.lineTo (cx, cy + 2.0f);
    arrow.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (textMuted);
    g.strokePath (arrow, juce::PathStrokeType (1.2f));
}

void CaptureLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (5, 0, box.getWidth() - 30, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
    label.setBorderSize ({ 0, 0, 0, 0 });
}

void CaptureLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    using namespace theme;

    g.fillAll (panelRaised);
    g.setColour (gridBright);
    g.drawRect (0, 0, width, height, 1);
}

void CaptureLookAndFeel::drawPopupMenuItem (juce::Graphics& g,
                                             const juce::Rectangle<int>& area,
                                             bool isSeparator,
                                             bool isActive,
                                             bool isHighlighted,
                                             bool isTicked,
                                             bool hasSubMenu,
                                             const juce::String& text,
                                             const juce::String& shortcutKeyText,
                                             const juce::Drawable* icon,
                                             const juce::Colour* textColour)
{
    using namespace theme;

    if (isSeparator)
    {
        g.setColour (grid);
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    if (isHighlighted)
    {
        g.setColour (accentSoft);
        g.fillRect (area.reduced (3, 1));
    }

    if (isTicked)
    {
        g.setColour (isHighlighted ? background : accent);
        g.fillEllipse (area.getX() + 7.0f, area.getCentreY() - 2.0f, 4.0f, 4.0f);
    }

    g.setFont (theme::displayFont (12.0f));
    g.setColour (isHighlighted ? theme::background : (isActive ? theme::text : theme::textDim));
    g.drawFittedText (text,
                      area.reduced (18, 0),
                      juce::Justification::centredLeft,
                      1,
                      0.8f);

    if (shortcutKeyText.isNotEmpty())
    {
        g.setFont (theme::monoFont (10.0f));
        g.setColour (isHighlighted ? background.withAlpha (0.7f) : textDim);
        g.drawFittedText (shortcutKeyText, area.reduced (8, 0), juce::Justification::centredRight, 1);
    }

    juce::ignoreUnused (icon, textColour);
}
} // namespace acna

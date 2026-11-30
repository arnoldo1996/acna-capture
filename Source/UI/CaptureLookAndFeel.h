#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace acna::theme
{
inline const juce::Colour background     { 0xff090c0f };
inline const juce::Colour panel          { 0xff11161b };
inline const juce::Colour panelRaised    { 0xff182028 };
inline const juce::Colour panelDeep      { 0xff0c1014 };
inline const juce::Colour grid           { 0xff232c34 };
inline const juce::Colour gridBright     { 0xff34414c };
inline const juce::Colour text           { 0xffe7e3d8 };
inline const juce::Colour textMuted      { 0xff7d8992 };
inline const juce::Colour textDim        { 0xff53606a };
inline const juce::Colour accent         { 0xffc7f36b };
inline const juce::Colour accentSoft     { 0xff8fae4d };
inline const juce::Colour amber          { 0xffe3b26b };
inline const juce::Colour teal           { 0xff75c8bf };
inline const juce::Colour rose           { 0xffe07c86 };
inline const juce::Colour violet         { 0xffa89ad8 };

juce::Font displayFont (float height, bool bold = false);
juce::Font monoFont (float height, bool bold = false);
juce::Colour treatmentColour (int treatmentIndex);

} // namespace acna::theme

namespace acna
{
class CaptureLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    CaptureLookAndFeel();

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getPopupMenuFont() override;

    void drawButtonBackground (juce::Graphics&,
                               juce::Button&,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics&,
                         juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

    void drawLinearSlider (juce::Graphics&,
                           int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle,
                           juce::Slider&) override;

    void drawRotarySlider (juce::Graphics&,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider&) override;

    void drawComboBox (juce::Graphics&,
                       int width, int height,
                       bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;

    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&,
                            const juce::Rectangle<int>& area,
                            bool isSeparator,
                            bool isActive,
                            bool isHighlighted,
                            bool isTicked,
                            bool hasSubMenu,
                            const juce::String& text,
                            const juce::String& shortcutKeyText,
                            const juce::Drawable* icon,
                            const juce::Colour* textColour) override;
};
} // namespace acna

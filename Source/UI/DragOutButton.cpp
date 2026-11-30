#include "DragOutButton.h"

namespace acna
{
DragOutButton::DragOutButton (ACNACaptureAudioProcessor& p)
    : juce::TextButton ("DRAG"), processor (p)
{
    setTooltip ("Drag a rendered 24-bit WAV of the source range to Explorer or a DAW");
    setColour (juce::TextButton::buttonOnColourId, theme::teal);
}

void DragOutButton::mouseDrag (const juce::MouseEvent& event)
{
    if (dragStarted || event.getDistanceFromDragStart() < 5)
        return;

    dragStarted = true;

    const auto temporaryFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                   .getNonexistentChildFile ("ACNA_CAPTURE_drag", ".wav", false);

    juce::String error;
    if (! processor.exportSourceRange (temporaryFile, error))
    {
        dragStarted = false;

        if (error.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Drag export failed",
                                                    error);
        return;
    }

    juce::DragAndDropContainer::performExternalDragDropOfFiles (
        juce::StringArray { temporaryFile.getFullPathName() }, true, this);
}

void DragOutButton::mouseUp (const juce::MouseEvent& event)
{
    dragStarted = false;
    juce::TextButton::mouseUp (event);
}
} // namespace acna

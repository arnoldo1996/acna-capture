#include "ArchiveView.h"

#include <cmath>

namespace acna
{
ArchiveView::ArchiveView (ACNACaptureAudioProcessor& p)
    : processor (p)
{
    setInterceptsMouseClicks (true, false);
    setOpaque (false);
}

juce::Rectangle<float> ArchiveView::getWaveArea() const
{
    return getLocalBounds().toFloat().reduced (10.0f, 10.0f).withTrimmedBottom (18.0f);
}

void ArchiveView::setSourceRange (float startNormalised, float lengthNormalised)
{
    startNormalised = juce::jlimit (0.0f, 0.99f, startNormalised);
    lengthNormalised = juce::jlimit (0.01f, 1.0f, lengthNormalised);
    lengthNormalised = juce::jmin (lengthNormalised, 1.0f - startNormalised);

    auto& state = processor.getValueTreeState();
    const auto apply = [&state] (const char* id, float value)
    {
        if (auto* parameter = state.getParameter (id))
            parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (value));
    };

    apply (params::id::sourceStart, startNormalised);
    apply (params::id::sourceLength, lengthNormalised);
    repaint();
}

void ArchiveView::mouseDown (const juce::MouseEvent& event)
{
    if (! event.mods.isLeftButtonDown())
        return;

    const auto waveArea = getWaveArea();
    if (! waveArea.contains (event.position))
        return;

    draggingSelection = true;
    dragMoved = false;
    dragAnchor = juce::jlimit (0.0f, 1.0f,
                               (event.position.x - waveArea.getX()) / juce::jmax (1.0f, waveArea.getWidth()));

    if (auto* parameter = processor.getValueTreeState().getParameter (params::id::sourceStart))
        parameter->beginChangeGesture();
    if (auto* parameter = processor.getValueTreeState().getParameter (params::id::sourceLength))
        parameter->beginChangeGesture();
}

void ArchiveView::mouseDrag (const juce::MouseEvent& event)
{
    if (! draggingSelection)
        return;

    const auto waveArea = getWaveArea();
    const auto current = juce::jlimit (0.0f, 1.0f,
                                       (event.position.x - waveArea.getX()) / juce::jmax (1.0f, waveArea.getWidth()));

    if (! dragMoved && std::abs (event.getDistanceFromDragStartX()) < 3)
        return;

    dragMoved = true;
    const auto start = juce::jmin (dragAnchor, current);
    const auto end = juce::jmax (dragAnchor, current);
    setSourceRange (start, end - start);
}

void ArchiveView::mouseUp (const juce::MouseEvent&)
{
    if (! draggingSelection)
        return;

    draggingSelection = false;

    if (auto* parameter = processor.getValueTreeState().getParameter (params::id::sourceStart))
        parameter->endChangeGesture();
    if (auto* parameter = processor.getValueTreeState().getParameter (params::id::sourceLength))
        parameter->endChangeGesture();

    dragMoved = false;
}

void ArchiveView::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (! getWaveArea().contains (event.position))
        return;

    setSourceRange (0.0f, 1.0f);
}

juce::String ArchiveView::formatTime (double seconds) const
{
    const auto total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}

float ArchiveView::frameToX (int64_t frame,
                             juce::Rectangle<float> area,
                             int64_t oldest,
                             int64_t available) const
{
    if (available <= 0)
        return area.getX();

    const auto normalised = static_cast<float> (frame - oldest) / static_cast<float> (available);
    return area.getX() + juce::jlimit (0.0f, 1.0f, normalised) * area.getWidth();
}

void ArchiveView::paint (juce::Graphics& g)
{
    using namespace theme;

    const auto outer = getLocalBounds().toFloat();
    g.setColour (panelDeep);
    g.fillRoundedRectangle (outer, 4.0f);

    const auto waveArea = outer.reduced (10.0f, 10.0f).withTrimmedBottom (18.0f);
    const auto centreY = waveArea.getCentreY();

    // Fine grid
    g.setColour (grid.withAlpha (0.55f));
    for (int i = 1; i < 4; ++i)
    {
        const auto x = waveArea.getX() + waveArea.getWidth() * static_cast<float> (i) / 4.0f;
        g.drawVerticalLine (juce::roundToInt (x), waveArea.getY(), waveArea.getBottom());
    }

    for (int i = 1; i < 4; ++i)
    {
        const auto y = waveArea.getY() + waveArea.getHeight() * static_cast<float> (i) / 4.0f;
        g.drawHorizontalLine (juce::roundToInt (y), waveArea.getX(), waveArea.getRight());
    }

    g.setColour (gridBright.withAlpha (0.55f));
    g.drawHorizontalLine (juce::roundToInt (centreY), waveArea.getX(), waveArea.getRight());

    const auto& archive = processor.getArchive();
    const auto available = archive.getAvailableFrames();
    const auto oldest = archive.getOldestFrame();

    if (available > 0 && archive.getSampleRate() > 0.0)
    {
        const auto width = juce::jmax (1, juce::roundToInt (waveArea.getWidth()));
        const auto halfHeight = waveArea.getHeight() * 0.48f;

        juce::ColourGradient gradient (teal.withAlpha (0.92f), waveArea.getX(), waveArea.getY(),
                                       amber.withAlpha (0.92f), waveArea.getX(), waveArea.getBottom(),
                                       false);
        gradient.addColour (0.5, accent.withAlpha (0.95f));
        g.setGradientFill (gradient);

        for (int x = 0; x < width; ++x)
        {
            const auto normalised = (static_cast<float> (x) + 0.5f) / static_cast<float> (width);
            const auto frame = oldest + static_cast<int64_t> (normalised * static_cast<float> (available));
            const auto rawPeak = archive.getPeakForFrame (frame);
            const auto shaped = juce::jlimit (0.0f, 1.0f, std::sqrt (rawPeak) * 1.05f);
            const auto height = juce::jmax (0.5f, shaped * halfHeight);

            g.drawVerticalLine (juce::roundToInt (waveArea.getX()) + x,
                                centreY - height,
                                centreY + height);
        }

        // Source-range selection
        const auto sourceStart = juce::jlimit (0.0f, 1.0f,
                                               processor.getValueTreeState()
                                                   .getRawParameterValue (params::id::sourceStart)
                                                   ->load (std::memory_order_relaxed));
        const auto sourceLength = juce::jlimit (0.01f, 1.0f,
                                                processor.getValueTreeState()
                                                    .getRawParameterValue (params::id::sourceLength)
                                                    ->load (std::memory_order_relaxed));

        const auto rangeX1 = waveArea.getX() + sourceStart * waveArea.getWidth();
        const auto rangeX2 = rangeX1 + sourceLength * waveArea.getWidth();

        if (sourceStart > 0.001f || sourceLength < 0.999f)
        {
            const auto range = juce::Rectangle<float> (rangeX1,
                                                        waveArea.getY(),
                                                        rangeX2 - rangeX1,
                                                        waveArea.getHeight());
            g.setColour (accent.withAlpha (0.045f));
            g.fillRect (range);
            g.setColour (accent.withAlpha (0.55f));
            g.drawLine (rangeX1, waveArea.getY(), rangeX1, waveArea.getBottom(), 1.0f);
            g.drawLine (rangeX2, waveArea.getY(), rangeX2, waveArea.getBottom(), 1.0f);
            g.drawHorizontalLine (juce::roundToInt (waveArea.getY()), rangeX1, rangeX2);
            g.drawHorizontalLine (juce::roundToInt (waveArea.getBottom()) - 1, rangeX1, rangeX2);
        }

        // Slice markers
        for (int slot = 0; slot < SlicePool::numSlots; ++slot)
        {
            const auto info = processor.getSlicePool().getInfo (slot);
            if (! info.active)
                continue;

            if (info.sourceStart < oldest || info.sourceStart > oldest + available)
                continue;

            const auto x = frameToX (info.sourceStart, waveArea, oldest, available);
            const auto colour = info.treatment >= 0 ? theme::treatmentColour (info.treatment) : textMuted;

            g.setColour (colour.withAlpha (0.75f));
            g.drawVerticalLine (juce::roundToInt (x), waveArea.getY(), waveArea.getY() + 7.0f);

            juce::Path marker;
            marker.addTriangle (x - 3.0f, waveArea.getY(),
                                x + 3.0f, waveArea.getY(),
                                x, waveArea.getY() + 4.0f);
            g.fillPath (marker);
        }

        // Playhead / newest edge
        g.setColour (text.withAlpha (0.45f));
        g.drawVerticalLine (juce::roundToInt (waveArea.getRight()) - 1,
                            waveArea.getY(),
                            waveArea.getBottom());

        g.setFont (theme::monoFont (9.0f, true));
        g.setColour (textMuted);
        g.drawFittedText ("0:00",
                          juce::roundToInt (waveArea.getX()),
                          juce::roundToInt (waveArea.getBottom()) + 3,
                          46, 14,
                          juce::Justification::centredLeft,
                          1);

        const auto duration = static_cast<double> (available) / archive.getSampleRate();
        const auto midpoint = formatTime (duration * 0.5);
        g.drawFittedText (midpoint,
                          juce::roundToInt (waveArea.getCentreX()) - 30,
                          juce::roundToInt (waveArea.getBottom()) + 3,
                          60, 14,
                          juce::Justification::centred,
                          1);

        g.drawFittedText (formatTime (duration),
                          juce::roundToInt (waveArea.getRight()) - 54,
                          juce::roundToInt (waveArea.getBottom()) + 3,
                          54, 14,
                          juce::Justification::centredRight,
                          1);
    }
    else
    {
        g.setFont (theme::displayFont (11.0f));
        g.setColour (textDim);
        g.drawFittedText ("WAITING FOR AUDIO",
                          getLocalBounds(),
                          juce::Justification::centred,
                          1);
    }

    // Status chips
    const auto capturing = processor.isCapturing();
    const auto frozen = archive.isFrozen();

    g.setFont (theme::monoFont (9.0f, true));

    if (capturing)
    {
        const auto pulse = 0.55f + 0.45f * std::sin (static_cast<float> (juce::Time::getMillisecondCounterHiRes() * 0.006));
        g.setColour (accent.withAlpha (pulse));
        g.fillEllipse (waveArea.getX() + 3.0f, waveArea.getY() + 4.0f, 5.0f, 5.0f);
        g.setColour (accent);
        g.drawFittedText (processor.isGridCapturing() ? "CAPTURING GRID CELL" : "CAPTURING PHRASE",
                          juce::roundToInt (waveArea.getX()) + 13,
                          juce::roundToInt (waveArea.getY()) + 1,
                          150, 13,
                          juce::Justification::centredLeft,
                          1);
    }

    if (frozen)
    {
        g.setColour (amber);
        g.drawFittedText ("HOLD / ARCHIVE FROZEN",
                          getLocalBounds().reduced (12, 10).withTrimmedBottom (14),
                          juce::Justification::centredRight,
                          1);
    }
}
} // namespace acna

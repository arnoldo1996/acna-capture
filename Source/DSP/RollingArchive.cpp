#include "RollingArchive.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace acna
{
bool RollingArchive::prepare (double newSampleRate, int newNumChannels, double requestedSeconds)
{
    jassert (newSampleRate > 0.0);

    reset();

    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    numChannels = juce::jlimit (1, 2, newNumChannels);
    requestedHistorySeconds.store (juce::jlimit (30.0, maximumHistorySeconds, requestedSeconds),
                                   std::memory_order_relaxed);

    const auto bytesPerFrame = static_cast<int64_t> (numChannels) * static_cast<int64_t> (sizeof (float));
    const auto budgetFrames = memoryBudgetBytes / juce::jmax (int64_t (1), bytesPerFrame);
    const auto ceilingFrames = static_cast<int64_t> (std::llround (sampleRate * maximumHistorySeconds));
    const auto frames = static_cast<int> (juce::jmax (int64_t (1), juce::jmin (ceilingFrames, budgetFrames)));
    const auto requestedFrames = static_cast<int64_t> (std::llround (sampleRate
                                                                     * requestedHistorySeconds.load (std::memory_order_relaxed)));

    try
    {
        buffer.setSize (numChannels, frames, false, true, false);
        buffer.clear();

        peakValues = std::make_unique<std::atomic<float>[]> (peakBins);
        peakCycles = std::make_unique<std::atomic<uint32_t>[]> (peakBins);

        for (int i = 0; i < peakBins; ++i)
        {
            peakValues[static_cast<size_t> (i)].store (0.0f, std::memory_order_relaxed);
            peakCycles[static_cast<size_t> (i)].store (0, std::memory_order_relaxed);
        }
    }
    catch (const std::bad_alloc&)
    {
        buffer.setSize (0, 0);
        peakValues.reset();
        peakCycles.reset();
        historyFrames.store (0, std::memory_order_release);
        return false;
    }

    writePosition = 0;
    totalFrames.store (0, std::memory_order_release);
    historyFrames.store (juce::jlimit (int64_t (1), static_cast<int64_t> (frames), requestedFrames),
                         std::memory_order_release);
    return true;
}

void RollingArchive::reset() noexcept
{
    if (peakValues != nullptr)
    {
        for (int i = 0; i < peakBins; ++i)
        {
            peakValues[static_cast<size_t> (i)].store (0.0f, std::memory_order_relaxed);
            peakCycles[static_cast<size_t> (i)].store (0, std::memory_order_relaxed);
        }
    }

    buffer.clear();
    writePosition = 0;
    totalFrames.store (0, std::memory_order_release);
    frozen.store (false, std::memory_order_release);
    writing.store (false, std::memory_order_release);
}

void RollingArchive::write (const juce::AudioBuffer<float>& input, int numSamples) noexcept
{
    const auto capacity = getCapacityFrames();
    if (capacity <= 0 || numSamples <= 0 || frozen.load (std::memory_order_acquire))
        return;

    numSamples = juce::jmin (numSamples, input.getNumSamples());
    if (numSamples <= 0)
        return;

    writing.store (true, std::memory_order_release);

    const auto firstAbsoluteFrame = totalFrames.load (std::memory_order_relaxed);
    const auto firstRingPosition = writePosition;
    const auto inputChannels = input.getNumChannels();

    int sourceOffset = 0;
    int remaining = numSamples;

    while (remaining > 0)
    {
        const auto chunk = juce::jmin (remaining, static_cast<int> (capacity) - writePosition);

        if (inputChannels == 1)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.copyFrom (ch, writePosition, input, 0, sourceOffset, chunk);
        }
        else
        {
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.copyFrom (ch, writePosition, input, juce::jmin (ch, inputChannels - 1), sourceOffset, chunk);
        }

        writePosition += chunk;
        if (writePosition >= static_cast<int> (capacity))
            writePosition = 0;

        sourceOffset += chunk;
        remaining -= chunk;
    }

    updatePeaks (input, numSamples, firstAbsoluteFrame, firstRingPosition);

    totalFrames.store (firstAbsoluteFrame + numSamples, std::memory_order_release);
    writing.store (false, std::memory_order_release);
}

void RollingArchive::updatePeaks (const juce::AudioBuffer<float>& input,
                                  int numSamples,
                                  int64_t firstAbsoluteFrame,
                                  int firstRingPosition) noexcept
{
    if (peakValues == nullptr)
        return;

    const auto capacity = static_cast<int> (getCapacityFrames());
    if (capacity <= 0)
        return;

    constexpr int stride = 16;
    const auto inputChannels = input.getNumChannels();
    if (inputChannels <= 0)
        return;

    for (int offset = 0; offset < numSamples; offset += stride)
    {
        const auto count = juce::jmin (stride, numSamples - offset);
        float peak = 0.0f;

        for (int ch = 0; ch < inputChannels; ++ch)
        {
            const auto* samples = input.getReadPointer (ch, offset);
            for (int i = 0; i < count; ++i)
                peak = juce::jmax (peak, std::abs (samples[i]));
        }

        const auto absolute = firstAbsoluteFrame + offset;
        const auto ring = (firstRingPosition + offset) % capacity;
        const auto bin = static_cast<int> ((static_cast<int64_t> (ring) * peakBins) / capacity);
        const auto cycle = static_cast<uint32_t> (absolute / capacity);

        auto& storedCycle = peakCycles[static_cast<size_t> (bin)];
        if (storedCycle.load (std::memory_order_relaxed) != cycle)
        {
            storedCycle.store (cycle, std::memory_order_relaxed);
            peakValues[static_cast<size_t> (bin)].store (0.0f, std::memory_order_relaxed);
        }

        auto& storedPeak = peakValues[static_cast<size_t> (bin)];
        const auto previous = storedPeak.load (std::memory_order_relaxed);
        if (peak > previous)
            storedPeak.store (peak, std::memory_order_relaxed);
    }
}

void RollingArchive::setHistorySeconds (double seconds) noexcept
{
    const auto capacitySeconds = getAllocatedHistorySeconds();
    const auto clamped = juce::jlimit (30.0, juce::jmax (30.0, capacitySeconds), seconds);
    requestedHistorySeconds.store (clamped, std::memory_order_relaxed);

    const auto frames = juce::jlimit (int64_t (1),
                                      juce::jmax (int64_t (1), getCapacityFrames()),
                                      static_cast<int64_t> (std::llround (sampleRate * clamped)));
    historyFrames.store (frames, std::memory_order_release);
}

int64_t RollingArchive::getAvailableFrames() const noexcept
{
    return juce::jmin (totalFrames.load (std::memory_order_acquire),
                       historyFrames.load (std::memory_order_acquire));
}

int64_t RollingArchive::getOldestFrame() const noexcept
{
    return juce::jmax (int64_t (0),
                       totalFrames.load (std::memory_order_acquire) - getAvailableFrames());
}

double RollingArchive::getEffectiveHistorySeconds() const noexcept
{
    return sampleRate > 0.0 ? static_cast<double> (getActiveHistoryFrames()) / sampleRate : 0.0;
}

double RollingArchive::getAllocatedHistorySeconds() const noexcept
{
    return sampleRate > 0.0 ? static_cast<double> (getCapacityFrames()) / sampleRate : 0.0;
}

float RollingArchive::readSample (int channel, int64_t absoluteFrame) const noexcept
{
    const auto capacity = getCapacityFrames();
    if (capacity <= 0 || channel < 0 || channel >= numChannels)
        return 0.0f;

    if (absoluteFrame < getOldestFrame() || absoluteFrame >= getWriteFrame())
        return 0.0f;

    return buffer.getSample (channel, static_cast<int> (absoluteFrame % capacity));
}

bool RollingArchive::copyRangeToBuffer (int64_t startFrame,
                                        int numSamples,
                                        juce::AudioBuffer<float>& destination) const
{
    const auto capacity = getCapacityFrames();
    if (capacity <= 0 || numSamples <= 0)
        return false;

    if (startFrame < getOldestFrame() || startFrame + numSamples > getWriteFrame())
        return false;

    if (destination.getNumChannels() < numChannels || destination.getNumSamples() < numSamples)
        return false;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        int written = 0;
        auto sourceFrame = startFrame;

        while (written < numSamples)
        {
            const auto ring = static_cast<int> (sourceFrame % capacity);
            const auto chunk = juce::jmin (numSamples - written, static_cast<int> (capacity) - ring);
            destination.copyFrom (ch, written, buffer, ch, ring, chunk);
            written += chunk;
            sourceFrame += chunk;
        }
    }

    return true;
}

float RollingArchive::getPeakForFrame (int64_t absoluteFrame) const noexcept
{
    const auto capacity = getCapacityFrames();
    if (capacity <= 0 || peakValues == nullptr)
        return 0.0f;

    if (absoluteFrame < getOldestFrame() || absoluteFrame >= getWriteFrame())
        return 0.0f;

    const auto ring = static_cast<int> (absoluteFrame % capacity);
    const auto bin = static_cast<int> ((static_cast<int64_t> (ring) * peakBins) / capacity);
    return peakValues[static_cast<size_t> (bin)].load (std::memory_order_relaxed);
}

float RollingArchive::getFillProportion() const noexcept
{
    const auto active = getActiveHistoryFrames();
    if (active <= 0)
        return 0.0f;

    return static_cast<float> (getAvailableFrames()) / static_cast<float> (active);
}
} // namespace acna

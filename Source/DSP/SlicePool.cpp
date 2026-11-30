#include "SlicePool.h"

#include <algorithm>
#include <cmath>
#include <new>

namespace acna
{
bool SlicePool::prepare (double sampleRate, int newNumChannels)
{
    reset();

    channels = juce::jlimit (1, 2, newNumChannels);
    const auto requestedFrames = static_cast<int> (std::llround (juce::jmax (1.0, sampleRate) * requestedMaxSliceSeconds));
    const auto budgetFrames = static_cast<int> (memoryBudgetBytes
                                                / juce::jmax (int64_t (1),
                                                              static_cast<int64_t> (numSlots)
                                                                  * channels
                                                                  * static_cast<int64_t> (sizeof (float))));
    maxFrames = juce::jmax (1, juce::jmin (requestedFrames, budgetFrames));

    try
    {
        storage.setSize (channels * numSlots, maxFrames, false, true, false);
        storage.clear();
    }
    catch (const std::bad_alloc&)
    {
        storage.setSize (0, 0);
        maxFrames = 0;
        return false;
    }

    return true;
}

void SlicePool::reset() noexcept
{
    pendingSlot = -1;
    pendingWritePos = 0;
    pendingStartFrame = 0;
    pendingSeed = 0;
    pendingPeak = 0.0f;
    storage.clear();
    nextSlot = 0;
    nextSerial = 1;

    for (int i = 0; i < numSlots; ++i)
    {
        active[static_cast<size_t> (i)].store (false, std::memory_order_relaxed);
        sourceStart[static_cast<size_t> (i)].store (0, std::memory_order_relaxed);
        length[static_cast<size_t> (i)].store (0, std::memory_order_relaxed);
        seed[static_cast<size_t> (i)].store (0, std::memory_order_relaxed);
        treatment[static_cast<size_t> (i)].store (-1, std::memory_order_relaxed);
        createdFrame[static_cast<size_t> (i)].store (0, std::memory_order_relaxed);
        peak[static_cast<size_t> (i)].store (0.0f, std::memory_order_relaxed);
        serial[static_cast<size_t> (i)].store (0, std::memory_order_relaxed);
    }
}

int SlicePool::findFreeSlot (uint32_t inUseMask) const noexcept
{
    for (int offset = 0; offset < numSlots; ++offset)
    {
        const auto candidate = (nextSlot + offset) % numSlots;
        if ((inUseMask & (1u << candidate)) == 0 && candidate != pendingSlot)
            return candidate;
    }

    return -1;
}

bool SlicePool::beginCapture (int64_t startFrame,
                              uint32_t newSeed,
                              uint32_t inUseMask,
                              int& slotOut) noexcept
{
    if (maxFrames <= 0 || channels <= 0 || pendingSlot >= 0)
        return false;

    const auto slot = findFreeSlot (inUseMask);
    if (slot < 0)
        return false;

    pendingSlot = slot;
    pendingWritePos = 0;
    pendingStartFrame = startFrame;
    pendingSeed = newSeed;
    pendingPeak = 0.0f;

    active[static_cast<size_t> (slot)].store (false, std::memory_order_release);
    length[static_cast<size_t> (slot)].store (0, std::memory_order_relaxed);

    slotOut = slot;
    return true;
}

bool SlicePool::appendCaptureFromArchive (const RollingArchive& archive,
                                          int64_t startFrame,
                                          int numSamples) noexcept
{
    if (pendingSlot < 0 || numSamples <= 0)
        return false;

    const auto count = juce::jmin (numSamples, maxFrames - pendingWritePos);
    if (count <= 0)
        return false;

    if (startFrame < archive.getOldestFrame() || startFrame + count > archive.getWriteFrame())
        return false;

    for (int ch = 0; ch < channels; ++ch)
    {
        auto* destination = storage.getWritePointer (pendingSlot * channels + ch, pendingWritePos);

        for (int i = 0; i < count; ++i)
        {
            const auto sample = archive.readSample (ch, startFrame + i);
            destination[i] = sample;
            pendingPeak = juce::jmax (pendingPeak, std::abs (sample));
        }
    }

    pendingWritePos += count;
    return true;
}

bool SlicePool::appendCaptureFromBuffer (const juce::AudioBuffer<float>& input,
                                         int sourceOffset,
                                         int numSamples) noexcept
{
    if (pendingSlot < 0 || numSamples <= 0 || input.getNumChannels() <= 0)
        return false;

    if (sourceOffset < 0 || sourceOffset + numSamples > input.getNumSamples())
        return false;

    const auto count = juce::jmin (numSamples, maxFrames - pendingWritePos);
    if (count <= 0)
        return false;

    for (int ch = 0; ch < channels; ++ch)
    {
        const auto sourceChannel = juce::jmin (ch, input.getNumChannels() - 1);
        const auto* source = input.getReadPointer (sourceChannel, sourceOffset);
        auto* destination = storage.getWritePointer (pendingSlot * channels + ch, pendingWritePos);
        juce::FloatVectorOperations::copy (destination, source, count);

        for (int i = 0; i < count; ++i)
            pendingPeak = juce::jmax (pendingPeak, std::abs (source[i]));
    }

    pendingWritePos += count;
    return true;
}

void SlicePool::finishCapture (int64_t endFrame) noexcept
{
    if (pendingSlot < 0)
        return;

    const auto captured = juce::jlimit (0, pendingWritePos,
                                        static_cast<int> (endFrame - pendingStartFrame));

    if (captured <= 0)
    {
        abortCapture();
        return;
    }

    const auto slot = pendingSlot;
    sourceStart[static_cast<size_t> (slot)].store (pendingStartFrame, std::memory_order_relaxed);
    length[static_cast<size_t> (slot)].store (captured, std::memory_order_relaxed);
    seed[static_cast<size_t> (slot)].store (pendingSeed, std::memory_order_relaxed);
    treatment[static_cast<size_t> (slot)].store (-1, std::memory_order_relaxed);
    createdFrame[static_cast<size_t> (slot)].store (pendingStartFrame + captured, std::memory_order_relaxed);
    peak[static_cast<size_t> (slot)].store (pendingPeak, std::memory_order_relaxed);
    serial[static_cast<size_t> (slot)].store (nextSerial++, std::memory_order_relaxed);
    active[static_cast<size_t> (slot)].store (true, std::memory_order_release);

    nextSlot = (slot + 1) % numSlots;
    pendingSlot = -1;
    pendingWritePos = 0;
    pendingPeak = 0.0f;
}

void SlicePool::abortCapture() noexcept
{
    if (pendingSlot >= 0)
    {
        active[static_cast<size_t> (pendingSlot)].store (false, std::memory_order_release);
        length[static_cast<size_t> (pendingSlot)].store (0, std::memory_order_relaxed);
    }

    pendingSlot = -1;
    pendingWritePos = 0;
    pendingPeak = 0.0f;
}

bool SlicePool::capture (const RollingArchive& archive,
                         int64_t startFrame,
                         int numSamples,
                         uint32_t newSeed,
                         uint32_t inUseMask,
                         int& slotOut) noexcept
{
    if (maxFrames <= 0 || channels <= 0 || numSamples <= 0 || pendingSlot >= 0)
        return false;

    numSamples = juce::jmin (numSamples, maxFrames);

    if (startFrame < archive.getOldestFrame()
        || startFrame + numSamples > archive.getWriteFrame())
        return false;

    if (! beginCapture (startFrame, newSeed, inUseMask, slotOut))
        return false;

    if (! appendCaptureFromArchive (archive, startFrame, numSamples))
    {
        abortCapture();
        return false;
    }

    finishCapture (startFrame + numSamples);
    return true;
}

void SlicePool::setTreatment (int slot, int newTreatment) noexcept
{
    if (juce::isPositiveAndBelow (slot, numSlots))
        treatment[static_cast<size_t> (slot)].store (newTreatment, std::memory_order_relaxed);
}

void SlicePool::clearSlot (int slot) noexcept
{
    if (! juce::isPositiveAndBelow (slot, numSlots))
        return;

    active[static_cast<size_t> (slot)].store (false, std::memory_order_release);
    length[static_cast<size_t> (slot)].store (0, std::memory_order_relaxed);
}

float SlicePool::readSample (int slot, int channel, int sampleIndex) const noexcept
{
    if (! juce::isPositiveAndBelow (slot, numSlots) || channel < 0 || channel >= channels)
        return 0.0f;

    const auto sampleCount = length[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    if (sampleIndex < 0 || sampleIndex >= sampleCount)
        return 0.0f;

    return storage.getSample (slot * channels + channel, sampleIndex);
}

SlicePool::Info SlicePool::getInfo (int slot) const noexcept
{
    Info info;

    if (! juce::isPositiveAndBelow (slot, numSlots))
        return info;

    info.active = active[static_cast<size_t> (slot)].load (std::memory_order_acquire);
    info.sourceStart = sourceStart[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    info.length = length[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    info.seed = seed[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    info.treatment = treatment[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    info.createdFrame = createdFrame[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    info.peak = peak[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    info.serial = serial[static_cast<size_t> (slot)].load (std::memory_order_relaxed);
    return info;
}

uint32_t SlicePool::getActiveMask() const noexcept
{
    uint32_t mask = 0;

    for (int i = 0; i < numSlots; ++i)
        if (active[static_cast<size_t> (i)].load (std::memory_order_acquire))
            mask |= (1u << i);

    return mask;
}
} // namespace acna

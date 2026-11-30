#pragma once

#include "RollingArchive.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace acna
{
/**
    Protected copies of captured phrases.

    Slices live outside the rolling archive, so an incoming write can never
    destroy audio that a voice is playing. Metadata is published atomically;
    sample memory is written before the slot becomes active.
*/
class SlicePool
{
public:
    SlicePool() = default;
    static constexpr int numSlots = 16;
    static constexpr double requestedMaxSliceSeconds = 12.0;
    static constexpr int64_t memoryBudgetBytes = 256ll * 1024ll * 1024ll;

    struct Info
    {
        bool active = false;
        int64_t sourceStart = 0;
        int length = 0;
        uint32_t seed = 0;
        int treatment = -1;
        int64_t createdFrame = 0;
        float peak = 0.0f;
        uint32_t serial = 0;
    };

    bool prepare (double sampleRate, int numChannels);
    void reset() noexcept;

    /** Reserves a slot for incremental capture. Audio thread only. */
    bool beginCapture (int64_t startFrame,
                       uint32_t seed,
                       uint32_t inUseMask,
                       int& slotOut) noexcept;

    /** Appends source audio to the reserved slot. Audio thread only. */
    bool appendCaptureFromArchive (const RollingArchive& archive,
                                   int64_t startFrame,
                                   int numSamples) noexcept;
    bool appendCaptureFromBuffer (const juce::AudioBuffer<float>& input,
                                  int sourceOffset,
                                  int numSamples) noexcept;

    /** Publishes or discards the in-progress capture. */
    void finishCapture (int64_t endFrame) noexcept;
    void abortCapture() noexcept;
    bool hasPendingCapture() const noexcept { return pendingSlot >= 0; }

    /** Copies a complete phrase out of the archive. Audio thread only. */
    bool capture (const RollingArchive& archive,
                  int64_t startFrame,
                  int numSamples,
                  uint32_t seed,
                  uint32_t inUseMask,
                  int& slotOut) noexcept;

    void setTreatment (int slot, int treatment) noexcept;
    void clearSlot (int slot) noexcept;

    float readSample (int slot, int channel, int sampleIndex) const noexcept;
    Info getInfo (int slot) const noexcept;
    uint32_t getActiveMask() const noexcept;
    int getMaxSliceFrames() const noexcept { return maxFrames; }
    int getNumChannels() const noexcept { return channels; }

    /** Returns a slot not referenced by any voice, or -1. */
    int findFreeSlot (uint32_t inUseMask) const noexcept;

private:
    juce::AudioBuffer<float> storage;

    std::array<std::atomic<bool>, numSlots> active {};
    std::array<std::atomic<int64_t>, numSlots> sourceStart {};
    std::array<std::atomic<int>, numSlots> length {};
    std::array<std::atomic<uint32_t>, numSlots> seed {};
    std::array<std::atomic<int>, numSlots> treatment {};
    std::array<std::atomic<int64_t>, numSlots> createdFrame {};
    std::array<std::atomic<float>, numSlots> peak {};
    std::array<std::atomic<uint32_t>, numSlots> serial {};

    int channels = 2;
    int maxFrames = 0;
    int nextSlot = 0;
    uint32_t nextSerial = 1;

    int pendingSlot = -1;
    int pendingWritePos = 0;
    int64_t pendingStartFrame = 0;
    uint32_t pendingSeed = 0;
    float pendingPeak = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlicePool)
};
} // namespace acna

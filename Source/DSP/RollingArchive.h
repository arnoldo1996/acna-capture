#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <memory>

namespace acna
{
/**
    A lock-free, continuously overwritten history of the incoming signal.

    Audio-thread responsibility: write() and readSample(). Message-thread
    responsibility: prepare()/reset() and, while frozen, copyRangeToBuffer().
    The waveform peak model is deliberately separate: the UI never walks the
    audio buffer while it is being written.
*/
class RollingArchive
{
public:
    static constexpr int peakBins = 8192;
    static constexpr int64_t memoryBudgetBytes = 512ll * 1024ll * 1024ll;
    static constexpr double maximumHistorySeconds = 600.0;

    RollingArchive() = default;

    bool prepare (double newSampleRate, int newNumChannels, double requestedSeconds);
    void reset() noexcept;

    /** Appends a block. If frozen, the archive clock does not advance. */
    void write (const juce::AudioBuffer<float>& input, int numSamples) noexcept;

    /** Changes the exposed history window without reallocating. */
    void setHistorySeconds (double seconds) noexcept;

    /** Absolute frame number of the next write. */
    int64_t getWriteFrame() const noexcept { return totalFrames.load (std::memory_order_acquire); }

    /** Allocated ring capacity. This is the 10-minute (or budget-capped) ceiling. */
    int64_t getCapacityFrames() const noexcept { return static_cast<int64_t> (buffer.getNumSamples()); }
    int64_t getActiveHistoryFrames() const noexcept { return historyFrames.load (std::memory_order_acquire); }
    int64_t getAvailableFrames() const noexcept;
    int64_t getOldestFrame() const noexcept;
    int64_t getTotalFrames() const noexcept { return totalFrames.load (std::memory_order_acquire); }

    int getNumChannels() const noexcept { return buffer.getNumChannels(); }
    double getSampleRate() const noexcept { return sampleRate; }
    double getEffectiveHistorySeconds() const noexcept;
    double getAllocatedHistorySeconds() const noexcept;
    double getRequestedHistorySeconds() const noexcept { return requestedHistorySeconds.load (std::memory_order_relaxed); }

    bool isPrepared() const noexcept { return getCapacityFrames() > 0; }
    bool isFrozen() const noexcept { return frozen.load (std::memory_order_acquire); }
    bool isWriting() const noexcept { return writing.load (std::memory_order_acquire); }
    void setFrozen (bool shouldFreeze) noexcept { frozen.store (shouldFreeze, std::memory_order_release); }

    /** Reads a frame by absolute frame number. Returns 0 outside the valid history. */
    float readSample (int channel, int64_t absoluteFrame) const noexcept;

    /** Copies an absolute range into a destination buffer. Call only when frozen/stopped. */
    bool copyRangeToBuffer (int64_t startFrame,
                            int numSamples,
                            juce::AudioBuffer<float>& destination) const;

    /** Envelope amplitude for display, absolute frame indexed. */
    float getPeakForFrame (int64_t absoluteFrame) const noexcept;

    /** 0..1 proportion of the configured history currently populated. */
    float getFillProportion() const noexcept;

private:
    void updatePeaks (const juce::AudioBuffer<float>& input,
                      int numSamples,
                      int64_t firstAbsoluteFrame,
                      int firstRingPosition) noexcept;

    juce::AudioBuffer<float> buffer;
    std::unique_ptr<std::atomic<float>[]> peakValues;
    std::unique_ptr<std::atomic<uint32_t>[]> peakCycles;

    std::atomic<int64_t> totalFrames { 0 };
    std::atomic<int64_t> historyFrames { 0 };
    std::atomic<bool> frozen { false };
    std::atomic<bool> writing { false };
    std::atomic<double> requestedHistorySeconds { 300.0 };

    int writePosition = 0;
    int numChannels = 0;
    double sampleRate = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RollingArchive)
};
} // namespace acna

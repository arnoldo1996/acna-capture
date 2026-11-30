#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "DSP/EffectsRack.h"
#include "DSP/PhraseDetector.h"
#include "DSP/PlaybackEngine.h"
#include "DSP/RollingArchive.h"
#include "DSP/SlicePool.h"
#include "Parameters.h"

#include <functional>

namespace acna
{
class ACNACaptureAudioProcessor final : public juce::AudioProcessor
{
public:
    ACNACaptureAudioProcessor();
    ~ACNACaptureAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ACNA CAPTURE"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts; }
    const juce::AudioProcessorValueTreeState& getValueTreeState() const noexcept { return apvts; }

    RollingArchive& getArchive() noexcept { return archive; }
    const RollingArchive& getArchive() const noexcept { return archive; }
    SlicePool& getSlicePool() noexcept { return slices; }
    const SlicePool& getSlicePool() const noexcept { return slices; }
    PlaybackEngine& getPlaybackEngine() noexcept { return playback; }
    const PlaybackEngine& getPlaybackEngine() const noexcept { return playback; }
    PhraseDetector& getPhraseDetector() noexcept { return detector; }
    const PhraseDetector& getPhraseDetector() const noexcept { return detector; }

    int getLatestCapturedSlot() const noexcept { return latestCapturedSlot.load (std::memory_order_relaxed); }
    int getCapturedSliceCount() const noexcept { return capturedSliceCount.load (std::memory_order_relaxed); }
    bool isCapturing() const noexcept { return detector.isCapturing() || gridCapturing.load (std::memory_order_relaxed); }
    bool isGridCapturing() const noexcept { return gridCapturing.load (std::memory_order_relaxed); }
    float getOutputPeak() const noexcept { return outputPeak.load (std::memory_order_relaxed); }
    float getInputPeak() const noexcept { return inputPeak.load (std::memory_order_relaxed); }
    double getHostBpm() const noexcept { return hostBpm.load (std::memory_order_relaxed); }
    double getEffectiveHistorySeconds() const noexcept { return archive.getEffectiveHistorySeconds(); }
    bool isHistoryChangePending() const noexcept;
    bool isExporting() const noexcept { return exporting.load (std::memory_order_acquire); }

    /** Requests a clear on the audio thread. Safe from the message thread. */
    void requestClear() noexcept { clearRequested.store (true, std::memory_order_release); }

    /** Writes the current source range to a 24-bit WAV. Message thread only. */
    bool exportSourceRange (const juce::File& destination, juce::String& errorMessage);

    /** Snapshots the source range, then writes it on a background thread.
        The completion callback is delivered on the message thread. */
    bool beginExportSourceRange (const juce::File& destination,
                                 std::function<void (bool, juce::String)> completion);

    /** Re-weights enabled, unlocked treatments and advances the seed. */
    void randomizeTreatments();

    /** Writes an arbitrary valid archive range. Message thread only. */
    bool exportRange (const juce::File& destination,
                      int64_t startFrame,
                      int64_t lengthInFrames,
                      juce::String& errorMessage);

    void getSourceRange (int64_t& startFrame, int64_t& lengthInFrames) const noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    PlaybackEngine::Settings buildPlaybackSettings() const;
    EffectsRack::Settings buildEffectsSettings() const;
    void processGridCapture (const juce::AudioBuffer<float>& input,
                             int numSamples,
                             int64_t blockStartFrame,
                             double ppqPosition,
                             double bpm,
                             double samplesPerBeat,
                             bool hostPlaying,
                             uint32_t seed) noexcept;

    juce::AudioProcessorValueTreeState apvts;

    RollingArchive archive;
    PhraseDetector detector;
    SlicePool slices;
    PlaybackEngine playback;
    EffectsRack effects;

    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> wetBuffer;

    juce::SmoothedValue<float> dryGain;
    juce::SmoothedValue<float> wetGain;
    juce::SmoothedValue<float> outputGain;
    juce::SmoothedValue<float> widthGain;

    std::atomic<int> latestCapturedSlot { -1 };
    std::atomic<int> capturedSliceCount { 0 };
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<bool> exporting { false };
    std::atomic<bool> wasFrozenLastBlock { false };
    std::atomic<bool> clearRequested { false };

    int activeCaptureSlot = -1;
    int64_t activeCaptureWriteFrame = 0;
    bool captureRejected = false;

    bool gridActive = false;
    int gridSlot = -1;
    int64_t gridWriteFrame = 0;
    int64_t gridCellIndex = 0;
    double gridLastPpq = -1.0;
    std::atomic<bool> gridCapturing { false };

    juce::CriticalSection exportLock;
    double preparedHistorySeconds = 0.0;
    double preparedSampleRate = 0.0;
    int preparedBlockSize = 0;

    bool captureExportSnapshot (int64_t startFrame,
                                int64_t lengthInFrames,
                                juce::AudioBuffer<float>& snapshot,
                                juce::String& errorMessage);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ACNACaptureAudioProcessor)
};
} // namespace acna

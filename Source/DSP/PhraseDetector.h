#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <optional>

namespace acna
{
/**
    Segments incoming audio into phrases using a fast envelope, an attack
    threshold, and a silence hold. Start boundaries include configurable
    pre-roll; endings include a short decay tail.
*/
class PhraseDetector
{
public:
    PhraseDetector() = default;
    struct Config
    {
        float sensitivity = 55.0f;
        float minPhraseMs = 180.0f;
        float preRollMs = 80.0f;
        float silenceMs = 350.0f;
        float releaseTailMs = 120.0f;
        float maxPhraseMs = 12000.0f;
    };

    struct Event
    {
        int64_t startFrame = 0;
        int64_t endFrame = 0;

        int64_t length() const noexcept { return endFrame - startFrame; }
    };

    void prepare (double newSampleRate);
    void reset() noexcept;

    void setConfig (const Config& newConfig) noexcept { config = newConfig; }
    const Config& getConfig() const noexcept { return config; }

    std::optional<Event> process (const juce::AudioBuffer<float>& input,
                                  int numSamples,
                                  int64_t blockStartFrame,
                                  int64_t oldestAvailableFrame) noexcept;

    bool isCapturing() const noexcept { return capturing.load (std::memory_order_relaxed); }
    int64_t getCaptureStartFrame() const noexcept { return phraseStartFrame; }
    int64_t getCaptureLengthFrames() const noexcept;
    float getEnvelope() const noexcept { return displayEnvelope.load (std::memory_order_relaxed); }
    float getInputLevel() const noexcept { return inputLevel.load (std::memory_order_relaxed); }

private:
    float thresholdLinear() const noexcept;
    float stopThresholdLinear() const noexcept;

    Config config;
    double sampleRate = 48000.0;
    float envelope = 0.0f;
    float attackCoefficient = 0.99f;
    float releaseCoefficient = 0.999f;

    std::atomic<bool> capturing { false };
    int64_t phraseStartFrame = 0;
    int64_t lastActiveFrame = 0;
    int64_t silenceFrames = 0;

    std::atomic<float> displayEnvelope { 0.0f };
    std::atomic<float> inputLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhraseDetector)
};
} // namespace acna

#include "TestHarness.h"

#include "DSP/PhraseDetector.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>

void runPhraseDetectorTests()
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;
    constexpr double duration = 2.5;

    acna::PhraseDetector detector;
    detector.prepare (sampleRate);

    acna::PhraseDetector::Config config;
    config.sensitivity = 65.0f;
    config.minPhraseMs = 100.0f;
    config.preRollMs = 50.0f;
    config.silenceMs = 160.0f;
    config.releaseTailMs = 60.0f;
    config.maxPhraseMs = 5000.0f;
    detector.setConfig (config);

    juce::AudioBuffer<float> block (2, blockSize);
    std::optional<acna::PhraseDetector::Event> event;
    bool sawCapturing = false;

    const auto totalFrames = static_cast<int64_t> (sampleRate * duration);

    for (int64_t start = 0; start < totalFrames; start += blockSize)
    {
        const auto count = static_cast<int> (juce::jmin (int64_t (blockSize), totalFrames - start));
        block.clear();

        for (int i = 0; i < count; ++i)
        {
            const auto frame = start + i;
            const auto seconds = static_cast<double> (frame) / sampleRate;

            float sample = 0.0f;
            if (seconds >= 0.15 && seconds < 0.75)
                sample = 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * seconds));

            block.setSample (0, i, sample);
            block.setSample (1, i, sample);
        }

        if (auto result = detector.process (block, count, start, 0))
            event = result;

        sawCapturing = sawCapturing || detector.isCapturing();
    }

    EXPECT_TRUE (sawCapturing);
    EXPECT_TRUE (event.has_value());

    if (event.has_value())
    {
        const auto startSeconds = static_cast<double> (event->startFrame) / sampleRate;
        const auto endSeconds = static_cast<double> (event->endFrame) / sampleRate;

        EXPECT_GT (startSeconds, 0.07);
        EXPECT (startSeconds < 0.17);
        EXPECT_GT (endSeconds, 0.73);
        EXPECT (endSeconds < 1.30);
        EXPECT_GT (event->length(), static_cast<int64_t> (sampleRate * 0.5));
    }

    // After the phrase has closed, a silent block should not create another one.
    block.clear();
    EXPECT_FALSE (detector.process (block, blockSize, totalFrames, 0).has_value());
    EXPECT_FALSE (detector.isCapturing());
}

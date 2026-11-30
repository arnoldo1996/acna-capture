#include "PhraseDetector.h"

#include <cmath>

namespace acna
{
void PhraseDetector::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;

    // 1 ms attack, 80 ms release. These are deliberately musical rather than
    // sample-accurate: the archive, not the detector, is the source of truth.
    attackCoefficient = static_cast<float> (std::exp (-1.0 / (0.001 * sampleRate)));
    releaseCoefficient = static_cast<float> (std::exp (-1.0 / (0.080 * sampleRate)));
    reset();
}

void PhraseDetector::reset() noexcept
{
    envelope = 0.0f;
    capturing = false;
    phraseStartFrame = 0;
    lastActiveFrame = 0;
    silenceFrames = 0;
    displayEnvelope.store (0.0f, std::memory_order_relaxed);
    inputLevel.store (0.0f, std::memory_order_relaxed);
}

int64_t PhraseDetector::getCaptureLengthFrames() const noexcept
{
    if (! capturing)
        return 0;

    return lastActiveFrame > phraseStartFrame ? lastActiveFrame - phraseStartFrame : 0;
}

float PhraseDetector::thresholdLinear() const noexcept
{
    // More sensitivity means a lower threshold. 0 = -18 dB, 100 = -60 dB.
    const auto db = juce::jmap (juce::jlimit (0.0f, 100.0f, config.sensitivity), 0.0f, 100.0f, -18.0f, -60.0f);
    return juce::Decibels::decibelsToGain (db);
}

float PhraseDetector::stopThresholdLinear() const noexcept
{
    // 6 dB of hysteresis keeps low-level tails from re-triggering the detector.
    return thresholdLinear() * 0.5f;
}

std::optional<PhraseDetector::Event> PhraseDetector::process (const juce::AudioBuffer<float>& input,
                                                              int numSamples,
                                                              int64_t blockStartFrame,
                                                              int64_t oldestAvailableFrame) noexcept
{
    if (numSamples <= 0 || input.getNumChannels() <= 0)
        return std::nullopt;

    numSamples = juce::jmin (numSamples, input.getNumSamples());
    if (numSamples <= 0)
        return std::nullopt;

    const auto startThreshold = thresholdLinear();
    const auto stopThreshold = stopThresholdLinear();
    const auto minFrames = juce::jmax (int64_t (1), static_cast<int64_t> (sampleRate * config.minPhraseMs / 1000.0));
    const auto preRollFrames = static_cast<int64_t> (sampleRate * juce::jmax (0.0f, config.preRollMs) / 1000.0);
    const auto silenceHoldFrames = juce::jmax (int64_t (1), static_cast<int64_t> (sampleRate * config.silenceMs / 1000.0));
    const auto releaseFrames = juce::jmax (int64_t (1), static_cast<int64_t> (sampleRate * config.releaseTailMs / 1000.0));
    const auto maxFrames = juce::jmax (minFrames, static_cast<int64_t> (sampleRate * config.maxPhraseMs / 1000.0));

    std::optional<Event> completed;
    float blockPeak = 0.0f;
    float blockLevel = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        float rawLevel = 0.0f;
        for (int ch = 0; ch < input.getNumChannels(); ++ch)
            rawLevel = juce::jmax (rawLevel, std::abs (input.getSample (ch, i)));

        blockPeak = juce::jmax (blockPeak, rawLevel);
        blockLevel += rawLevel;

        if (rawLevel > envelope)
            envelope = attackCoefficient * envelope + (1.0f - attackCoefficient) * rawLevel;
        else
            envelope = releaseCoefficient * envelope + (1.0f - releaseCoefficient) * rawLevel;

        const auto absoluteFrame = blockStartFrame + i;

        if (! capturing)
        {
            if (envelope >= startThreshold)
            {
                capturing = true;
                phraseStartFrame = juce::jmax (oldestAvailableFrame, absoluteFrame - preRollFrames);
                lastActiveFrame = absoluteFrame;
                silenceFrames = 0;
            }

            continue;
        }

        if (envelope >= stopThreshold)
        {
            lastActiveFrame = absoluteFrame;
            silenceFrames = 0;
        }
        else
        {
            ++silenceFrames;
        }

        const auto captureLength = absoluteFrame - phraseStartFrame;
        const bool reachedLimit = captureLength >= maxFrames;
        const bool foundSilence = silenceFrames >= silenceHoldFrames;

        if (reachedLimit || foundSilence)
        {
            auto endFrame = reachedLimit
                              ? absoluteFrame
                              : juce::jmin (absoluteFrame, lastActiveFrame + releaseFrames);

            endFrame = juce::jmax (endFrame, phraseStartFrame + minFrames);
            endFrame = juce::jmin (endFrame, phraseStartFrame + maxFrames);

            if (endFrame - phraseStartFrame >= minFrames)
                completed = Event { phraseStartFrame, endFrame };

            capturing = false;
            silenceFrames = 0;
        }
    }

    displayEnvelope.store (envelope, std::memory_order_relaxed);
    inputLevel.store (blockLevel / static_cast<float> (numSamples), std::memory_order_relaxed);

    if (completed.has_value())
        envelope = 0.0f;

    return completed;
}
} // namespace acna

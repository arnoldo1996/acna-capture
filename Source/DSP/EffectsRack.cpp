#include "EffectsRack.h"

#include <cmath>

namespace acna
{
void EffectsRack::prepare (double newSampleRate, int maximumBlockSize, int newNumChannels)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    channels = juce::jlimit (1, 2, newNumChannels);
    scratchCapacity = juce::jmax (512, maximumBlockSize);
    reverbScratch.setSize (2, scratchCapacity, false, true, false);
    reverbScratch.clear();

    spaceReverb.setSampleRate (sampleRate);
    haloReverb.setSampleRate (sampleRate);

    toneCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 700.0f
                                       / static_cast<float> (sampleRate));
    haloHighpassCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 2500.0f
                                               / static_cast<float> (sampleRate));
    duckAttack = 1.0f - std::exp (-1.0f / (0.005f * static_cast<float> (sampleRate)));
    duckRelease = 1.0f - std::exp (-1.0f / (0.150f * static_cast<float> (sampleRate)));

    reset();
}

void EffectsRack::reset() noexcept
{
    spaceReverb.reset();
    haloReverb.reset();
    reverbScratch.clear();

    for (int ch = 0; ch < 2; ++ch)
    {
        toneLow[ch] = 0.0f;
        tapeLow[ch] = 0.0f;
        haloHighpass[ch] = 0.0f;
    }

    duckEnvelope = 0.0f;
    lastSpace = -1.0f;
    lastSuspend = -1.0f;
    bloomPhase = 0.0;
}

void EffectsRack::process (juce::AudioBuffer<float>& wetBus,
                           const juce::AudioBuffer<float>& dryInput,
                           int numSamples,
                           const Settings& settings) noexcept
{
    if (numSamples <= 0 || wetBus.getNumSamples() < numSamples || wetBus.getNumChannels() < 1)
        return;

    auto* left = wetBus.getWritePointer (0);
    auto* right = wetBus.getNumChannels() > 1 ? wetBus.getWritePointer (1) : nullptr;

    bloomPhase += static_cast<double> (numSamples) / (sampleRate * 30.0);
    bloomPhase -= std::floor (bloomPhase);

    int offset = 0;
    while (offset < numSamples)
    {
        const auto chunk = juce::jmin (scratchCapacity, numSamples - offset);
        processChunk (left + offset, right != nullptr ? right + offset : nullptr, chunk, settings);
        offset += chunk;
    }

    if (settings.duck <= 0.0f || dryInput.getNumSamples() < numSamples || dryInput.getNumChannels() < 1)
        return;

    const auto* dryL = dryInput.getReadPointer (0);
    const auto* dryR = dryInput.getNumChannels() > 1 ? dryInput.getReadPointer (1) : dryL;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto dryLevel = juce::jmax (std::abs (dryL[i]), std::abs (dryR[i]));
        const auto coefficient = dryLevel > duckEnvelope ? duckAttack : duckRelease;
        duckEnvelope += coefficient * (dryLevel - duckEnvelope);

        const auto gain = 1.0f - settings.duck * juce::jlimit (0.0f, 1.0f, duckEnvelope * 4.0f);
        left[i] *= gain;

        if (right != nullptr)
            right[i] *= gain;
    }
}

void EffectsRack::processChunk (float* left,
                                float* right,
                                int numSamples,
                                const Settings& settings) noexcept
{
    if (left == nullptr)
        return;

    const auto tape = juce::jlimit (0.0f, 1.0f, settings.tape);
    const auto space = juce::jlimit (0.0f, 1.0f, settings.space);
    const auto suspend = juce::jlimit (0.0f, 1.0f, settings.suspend);
    const auto halo = juce::jlimit (0.0f, 1.0f, settings.halo);
    const auto tone = juce::jlimit (-1.0f, 1.0f, settings.tone);

    const auto bloomLfo = 0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi
                                                  * static_cast<float> (bloomPhase));
    const auto bloomAmount = juce::jlimit (0.0f, 1.0f, settings.bloom) * bloomLfo;
    const auto effectiveSpace = juce::jlimit (0.0f, 1.0f, space + bloomAmount * 0.32f);
    const auto effectiveHalo = juce::jlimit (0.0f, 1.0f, halo + bloomAmount * 0.22f);

    if (tape > 0.0f)
    {
        const auto drive = 1.0f + tape * 8.0f;
        const auto normalise = 1.0f / std::tanh (drive);
        const auto cutoff = 18000.0f * std::pow (0.16f, tape);
        tapeCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff
                                           / static_cast<float> (sampleRate));

        for (int i = 0; i < numSamples; ++i)
        {
            const auto saturatedL = std::tanh (left[i] * drive) * normalise;
            left[i] = juce::jmap (tape, left[i], saturatedL);
            tapeLow[0] += tapeCoefficient * (left[i] - tapeLow[0]);
            left[i] = tapeLow[0];

            if (right != nullptr)
            {
                const auto saturatedR = std::tanh (right[i] * drive) * normalise;
                right[i] = juce::jmap (tape, right[i], saturatedR);
                tapeLow[1] += tapeCoefficient * (right[i] - tapeLow[1]);
                right[i] = tapeLow[1];
            }
        }
    }

    if (std::abs (tone) > 0.001f)
    {
        const auto highGain = std::pow (2.0f, tone);

        for (int i = 0; i < numSamples; ++i)
        {
            toneLow[0] += toneCoefficient * (left[i] - toneLow[0]);
            left[i] = toneLow[0] + (left[i] - toneLow[0]) * highGain;

            if (right != nullptr)
            {
                toneLow[1] += toneCoefficient * (right[i] - toneLow[1]);
                right[i] = toneLow[1] + (right[i] - toneLow[1]) * highGain;
            }
        }
    }

    if (effectiveSpace > 0.001f || (std::abs (effectiveSpace - lastSpace) > 0.001f) || std::abs (suspend - lastSuspend) > 0.001f)
    {
        juce::Reverb::Parameters parameters;
        parameters.roomSize = 0.55f + effectiveSpace * 0.42f;
        parameters.damping = 0.42f;
        parameters.wetLevel = 1.0f;
        parameters.dryLevel = 0.0f;
        parameters.width = 1.0f;
        parameters.freezeMode = suspend > 0.72f ? 1.0f : 0.0f;
        spaceReverb.setParameters (parameters);
        lastSpace = effectiveSpace;
        lastSuspend = suspend;
    }

    if (effectiveSpace > 0.001f)
    {
        reverbScratch.copyFrom (0, 0, left, numSamples);
        if (right != nullptr)
            reverbScratch.copyFrom (1, 0, right, numSamples);
        else
            reverbScratch.copyFrom (1, 0, left, numSamples);

        spaceReverb.processStereo (reverbScratch.getWritePointer (0),
                                   reverbScratch.getWritePointer (1),
                                   numSamples);

        const auto send = effectiveSpace * 0.85f;
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] += reverbScratch.getSample (0, i) * send;

            if (right != nullptr)
                right[i] += reverbScratch.getSample (1, i) * send;
        }
    }

    if (effectiveHalo > 0.001f)
    {
        if (right == nullptr)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                haloHighpass[0] += haloHighpassCoefficient * (left[i] - haloHighpass[0]);
                reverbScratch.setSample (0, i, left[i] - haloHighpass[0]);
                reverbScratch.setSample (1, i, left[i] - haloHighpass[0]);
            }
        }
        else
        {
            for (int i = 0; i < numSamples; ++i)
            {
                haloHighpass[0] += haloHighpassCoefficient * (left[i] - haloHighpass[0]);
                haloHighpass[1] += haloHighpassCoefficient * (right[i] - haloHighpass[1]);
                reverbScratch.setSample (0, i, left[i] - haloHighpass[0]);
                reverbScratch.setSample (1, i, right[i] - haloHighpass[1]);
            }
        }

        juce::Reverb::Parameters parameters;
        parameters.roomSize = 0.92f;
        parameters.damping = 0.18f;
        parameters.wetLevel = 1.0f;
        parameters.dryLevel = 0.0f;
        parameters.width = 1.0f;
        haloReverb.setParameters (parameters);
        haloReverb.processStereo (reverbScratch.getWritePointer (0),
                                  reverbScratch.getWritePointer (1),
                                  numSamples);

        const auto send = effectiveHalo * 0.55f;
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] += reverbScratch.getSample (0, i) * send;

            if (right != nullptr)
                right[i] += reverbScratch.getSample (1, i) * send;
        }
    }
}
} // namespace acna

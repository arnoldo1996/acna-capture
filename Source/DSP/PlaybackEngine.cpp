#include "PlaybackEngine.h"

#include <algorithm>
#include <cmath>

namespace acna
{
namespace
{
constexpr float twoPi = juce::MathConstants<float>::twoPi;

float equalPowerLeft (float pan) noexcept
{
    const auto angle = (juce::jlimit (-1.0f, 1.0f, pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    return std::cos (angle);
}

float equalPowerRight (float pan) noexcept
{
    const auto angle = (juce::jlimit (-1.0f, 1.0f, pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    return std::sin (angle);
}
} // namespace

void PlaybackEngine::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    for (auto& activity : layerActivity)
        activity.store (0.0f, std::memory_order_relaxed);

    reset();
    samplesToNextTick = 0.0;
    tickCounter = 0;
    lastHostTick = -1;
    usingHostClock = false;
    tidalPhase = 0.0;
    driftPhase = 0.0;
}

void PlaybackEngine::reset() noexcept
{
    for (auto& voice : voices)
        voice = Voice {};

    for (auto& activity : layerActivity)
        activity.store (0.0f, std::memory_order_relaxed);

    sliceSerial.fill (0);
    slicePlayCount.fill (0);
}

uint32_t PlaybackEngine::getSlotsInUse() const noexcept
{
    uint32_t mask = 0;

    for (const auto& voice : voices)
        if (voice.active && voice.slot >= 0 && voice.slot < SlicePool::numSlots)
            mask |= (1u << voice.slot);

    return mask;
}

float PlaybackEngine::getLayerActivity (int layer) const noexcept
{
    if (! juce::isPositiveAndBelow (layer, numLayers))
        return 0.0f;

    return layerActivity[static_cast<size_t> (layer)].load (std::memory_order_relaxed);
}

bool PlaybackEngine::isLayerSounding (int layer) const noexcept
{
    return getLayerActivity (layer) > 0.0005f;
}

float PlaybackEngine::nextVoiceRandom (Voice& voice, float minValue, float maxValue) noexcept
{
    auto state = voice.randomState;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    voice.randomState = state == 0 ? 0x9e3779b9u : state;

    const auto unit = static_cast<float> ((state >> 8) & 0x00ffffffu) / 16777216.0f;
    return minValue + unit * (maxValue - minValue);
}

void PlaybackEngine::seedGrain (Voice& voice, Grain& grain, bool stagger) noexcept
{
    const auto baseLength = sampleRate
                            * (0.035 + (1.0f - voice.plan.grainIntensity) * 0.110);
    const auto variation = nextVoiceRandom (voice, 0.75f, 1.35f);
    grain.length = juce::jlimit (1,
                                 static_cast<int> (sampleRate * 0.5),
                                 static_cast<int> (baseLength * variation));
    grain.counter = stagger
                        ? juce::jlimit (0, grain.length - 1,
                                        static_cast<int> (nextVoiceRandom (voice, 0.0f,
                                                                           static_cast<float> (grain.length - 1))))
                        : 0;
    grain.position = juce::jlimit (0.0,
                                   static_cast<double> (juce::jmax (0, voice.sourceLength - 1)),
                                   static_cast<double> (nextVoiceRandom (voice,
                                                                         0.0f,
                                                                         static_cast<float> (juce::jmax (0, voice.sourceLength - 1)))));
    grain.direction = voice.plan.reverse ? -1 : 1;
    grain.increment = voice.increment * nextVoiceRandom (voice, 0.985f, 1.015f);

    const auto panSpread = 0.3f + voice.plan.grainIntensity * 0.65f;
    const auto pan = nextVoiceRandom (voice, -panSpread, panSpread);
    grain.panLeft = equalPowerLeft (pan);
    grain.panRight = equalPowerRight (pan);
}

PlaybackEngine::Plan PlaybackEngine::choosePlan (const Settings& settings, juce::Random& rng) const noexcept
{
    Plan plan;

    float totalEnabledWeight = 0.0f;
    for (const auto& treatment : settings.treatments)
        if (treatment.enabled)
            totalEnabledWeight += juce::jmax (0.0f, treatment.weight);

    totalEnabledWeight = juce::jmin (100.0f, totalEnabledWeight);
    const auto originalWeight = juce::jmax (0.0f, 100.0f - totalEnabledWeight);

    auto roll = rng.nextFloat() * 100.0f;

    if (roll < originalWeight)
        return plan;

    roll -= originalWeight;
    int chosen = -1;

    for (int i = 0; i < 6; ++i)
    {
        const auto& treatment = settings.treatments[static_cast<size_t> (i)];
        if (! treatment.enabled || treatment.weight <= 0.0f)
            continue;

        roll -= treatment.weight;
        if (roll <= 0.0f)
        {
            chosen = i;
            break;
        }
    }

    if (chosen < 0)
        return plan;

    const auto applyTreatment = [&plan, &settings, &rng] (int index)
    {
        const auto& treatment = settings.treatments[static_cast<size_t> (index)];
        const auto intensity = juce::jlimit (0.0f, 1.0f, treatment.intensity);

        switch (static_cast<Treatment> (index))
        {
            case Treatment::reverse:
                plan.reverse = true;
                break;
            case Treatment::grain:
                plan.grain = true;
                plan.grainIntensity = intensity;
                break;
            case Treatment::harmonics:
                plan.harmonics = true;
                plan.harmonicIntensity = intensity;
                break;
            case Treatment::filter:
                plan.filter = true;
                plan.filterIntensity = intensity;
                break;
            case Treatment::recolor:
                plan.recolor = true;
                plan.recolorIntensity = intensity;
                break;
            case Treatment::octave:
                plan.octaveSemitones = rng.nextBool() ? 12 : -12;
                break;
            case Treatment::original:
            default:
                break;
        }
    };

    plan.primary = static_cast<Treatment> (chosen);
    plan.intensity = settings.treatments[static_cast<size_t> (chosen)].intensity;
    applyTreatment (chosen);

    // Optional stacking. The primary treatment is always applied; stacking
    // adds one compatible secondary treatment, never six independent effects.
    if (settings.stack && rng.nextFloat() < 0.40f)
    {
        float secondaryTotal = 0.0f;

        for (int i = 0; i < 6; ++i)
            if (i != chosen && settings.treatments[static_cast<size_t> (i)].enabled)
                secondaryTotal += juce::jmax (0.0f, settings.treatments[static_cast<size_t> (i)].weight);

        if (secondaryTotal > 0.0f)
        {
            auto secondaryRoll = rng.nextFloat() * secondaryTotal;

            for (int i = 0; i < 6; ++i)
            {
                if (i == chosen || ! settings.treatments[static_cast<size_t> (i)].enabled)
                    continue;

                secondaryRoll -= juce::jmax (0.0f, settings.treatments[static_cast<size_t> (i)].weight);

                if (secondaryRoll <= 0.0f)
                {
                    applyTreatment (i);
                    break;
                }
            }
        }
    }

    return plan;
}

int PlaybackEngine::chooseSlot (const SlicePool& slices,
                                int64_t rangeStart,
                                int64_t rangeEnd,
                                const Settings& settings,
                                juce::Random& rng) const noexcept
{
    std::array<int, SlicePool::numSlots> candidates {};
    std::array<float, SlicePool::numSlots> weights {};
    int count = 0;

    const auto inRange = [rangeStart, rangeEnd] (const SlicePool::Info& info)
    {
        return info.sourceStart >= rangeStart && info.sourceStart <= rangeEnd;
    };

    const auto addCandidate = [&] (const SlicePool::Info& info, int slot)
    {
        const auto span = static_cast<float> (juce::jmax (int64_t (1), rangeEnd - rangeStart));
        const auto age = juce::jlimit (0.0f, 1.0f,
                                       static_cast<float> (rangeEnd - info.sourceStart) / span);

        auto weight = 1.0f;

        if (settings.memory > 0.0f)
            weight *= std::exp (-settings.memory * 4.0f * age);

        if (settings.drift > 0.0f)
        {
            const auto target = 0.5f + 0.5f * std::sin (twoPi * static_cast<float> (driftPhase));
            weight *= std::exp (-settings.drift * 3.0f * std::abs (age - target));
        }

        candidates[static_cast<size_t> (count)] = slot;
        weights[static_cast<size_t> (count)] = weight;
        ++count;
    };

    for (int slot = 0; slot < SlicePool::numSlots; ++slot)
    {
        const auto info = slices.getInfo (slot);
        if (info.active && info.length > 0 && inRange (info))
            addCandidate (info, slot);
    }

    if (count == 0)
    {
        for (int slot = 0; slot < SlicePool::numSlots; ++slot)
        {
            const auto info = slices.getInfo (slot);
            if (info.active && info.length > 0)
                addCandidate (info, slot);
        }
    }

    if (count == 0)
        return -1;

    float totalWeight = 0.0f;
    for (int i = 0; i < count; ++i)
        totalWeight += weights[static_cast<size_t> (i)];

    if (totalWeight <= 0.0f || ! std::isfinite (totalWeight))
        return candidates[static_cast<size_t> (rng.nextInt (count))];

    auto roll = rng.nextFloat() * totalWeight;

    for (int i = 0; i < count; ++i)
    {
        roll -= weights[static_cast<size_t> (i)];
        if (roll <= 0.0f)
            return candidates[static_cast<size_t> (i)];
    }

    return candidates[static_cast<size_t> (count - 1)];
}

void PlaybackEngine::startVoice (int voiceIndex,
                                 int layer,
                                 int slot,
                                 SlicePool& slices,
                                 const SlicePool::Info& info,
                                 const LayerSettings& layerSettings,
                                 const Settings& settings,
                                 uint32_t randomValue) noexcept
{
    if (! juce::isPositiveAndBelow (voiceIndex, numVoices) || info.length <= 0)
        return;

    auto& voice = voices[static_cast<size_t> (voiceIndex)];
    voice = Voice {};
    voice.active = true;
    voice.layer = layer;
    voice.slot = slot;
    voice.sourceLength = info.length;
    juce::Random planRandom (static_cast<juce::int64> (info.seed));
    voice.plan = choosePlan (settings, planRandom);
    slices.setTreatment (slot, static_cast<int> (voice.plan.primary));
    voice.increment = std::pow (2.0, static_cast<double> (voice.plan.octaveSemitones) / 12.0);
    voice.position = voice.plan.reverse ? static_cast<double> (info.length - 1) : 0.0;
    voice.samplesRemaining = juce::jmax (1, static_cast<int> (info.length / voice.increment));
    voice.envelope = 0.0f;
    voice.attackIncrement = static_cast<float> (1.0 / (sampleRate * 0.020));
    voice.level = juce::jlimit (0.0f, 1.0f, layerSettings.level);
    voice.panLeft = equalPowerLeft (layerSettings.pan);
    voice.panRight = equalPowerRight (layerSettings.pan);
    voice.randomState = randomValue | 1u;

    if (juce::isPositiveAndBelow (slot, SlicePool::numSlots))
    {
        auto& lastSerial = sliceSerial[static_cast<size_t> (slot)];
        if (lastSerial != info.serial)
        {
            lastSerial = info.serial;
            slicePlayCount[static_cast<size_t> (slot)] = 0;
        }

        const auto playIndex = slicePlayCount[static_cast<size_t> (slot)]++;
        const auto erosion = settings.erosion
                             * juce::jmin (1.0f, static_cast<float> (playIndex) * 0.14f);

        if (erosion > 0.0f)
        {
            voice.level *= (1.0f - erosion * 0.55f);
            voice.plan.filter = true;
            voice.plan.filterIntensity = juce::jmax (voice.plan.filterIntensity, erosion);
            voice.increment *= std::pow (2.0, static_cast<double> (
                nextVoiceRandom (voice, -0.02f, 0.02f) * erosion));
        }
    }

    if (voice.plan.filter)
    {
        const auto cutoff = juce::jlimit (20.0f,
                                          static_cast<float> (sampleRate * 0.45),
                                          18000.0f * std::pow (0.008333f, voice.plan.filterIntensity));
        const auto q = 0.707f + voice.plan.filterIntensity * 5.3f;
        const auto g = std::tan (juce::MathConstants<float>::pi * cutoff
                                 / static_cast<float> (sampleRate));
        const auto k = 1.0f / q;
        voice.filterA1 = 1.0f / (1.0f + g * (g + k));
        voice.filterA2 = g * voice.filterA1;
        voice.filterA3 = g * voice.filterA2;
    }

    if (voice.plan.recolor)
    {
        const auto cutoff = 1600.0f * std::pow (0.18f, voice.plan.recolorIntensity);
        voice.svfFrequency = juce::jmin (0.45f,
                                         2.0f * std::sin (juce::MathConstants<float>::pi
                                                          * cutoff
                                                          / static_cast<float> (sampleRate)));
        voice.svfQ = 0.7f + voice.plan.recolorIntensity * 5.0f;
    }

    if (voice.plan.harmonics)
        voice.harmonicDrive = 1.0f + voice.plan.harmonicIntensity * 10.0f;

    if (voice.plan.grain)
    {
        voice.samplesRemaining = juce::jmin (voice.samplesRemaining,
                                             static_cast<int> (sampleRate * 8.0));

        for (auto& grain : voice.grains)
            seedGrain (voice, grain, true);
    }
}

void PlaybackEngine::triggerLayer (int layer,
                                   SlicePool& slices,
                                   const Settings& settings,
                                   int64_t sourceRangeStart,
                                   int64_t sourceRangeEnd) noexcept
{
    if (! juce::isPositiveAndBelow (layer, numLayers))
        return;

    const auto& layerSettings = settings.layers[static_cast<size_t> (layer)];
    if (! layerSettings.enabled || layerSettings.mute || layerSettings.hold)
        return;

    bool anySolo = false;
    for (const auto& candidate : settings.layers)
        anySolo = anySolo || (candidate.enabled && candidate.solo);

    if (anySolo && ! layerSettings.solo)
        return;

    if (random.nextFloat() > settings.probability
                                      * juce::jlimit (0.0f, 1.0f, layerSettings.density)
                                      * (1.0f - settings.tidal * 0.75f
                                                   * (0.5f - 0.5f * std::cos (twoPi * static_cast<float> (tidalPhase)))))
        return;

    int voiceIndex = -1;
    for (int i = 0; i < voicesPerLayer; ++i)
    {
        const auto index = layer * voicesPerLayer + i;
        if (! voices[static_cast<size_t> (index)].active)
        {
            voiceIndex = index;
            break;
        }
    }

    if (voiceIndex < 0)
        return;

    const auto slot = chooseSlot (slices, sourceRangeStart, sourceRangeEnd, settings, random);
    if (slot < 0)
        return;

    const auto info = slices.getInfo (slot);
    if (! info.active || info.length <= 0)
        return;

    startVoice (voiceIndex,
                layer,
                slot,
                slices,
                info,
                layerSettings,
                settings,
                static_cast<uint32_t> (random.nextInt()));
}

void PlaybackEngine::triggerTick (SlicePool& slices,
                                  const Settings& settings,
                                  int64_t sourceRangeStart,
                                  int64_t sourceRangeEnd) noexcept
{
    ++tickCounter;

    for (int layer = 0; layer < numLayers; ++layer)
        triggerLayer (layer, slices, settings, sourceRangeStart, sourceRangeEnd);
}

void PlaybackEngine::renderVoiceSample (Voice& voice,
                                        const SlicePool& slices,
                                        float* left,
                                        float* right,
                                        int sampleIndex,
                                        std::array<float, numLayers>& activity) noexcept
{
    if (! voice.active || voice.slot < 0 || voice.sourceLength <= 0)
        return;

    float sampleL = 0.0f;
    float sampleR = 0.0f;

    if (voice.plan.grain)
    {
        constexpr auto grainGain = 0.577350269f; // 1 / sqrt(3)

        for (auto& grain : voice.grains)
        {
            if (grain.counter >= grain.length
                || grain.position < 0.0
                || grain.position >= static_cast<double> (voice.sourceLength))
                seedGrain (voice, grain, false);

            const auto index = juce::jlimit (0,
                                             voice.sourceLength - 1,
                                             static_cast<int> (grain.position));
            const auto phase = (static_cast<float> (grain.counter) + 0.5f)
                               / static_cast<float> (juce::jmax (1, grain.length));
            const auto window = 0.5f - 0.5f * std::cos (twoPi * phase);

            sampleL += slices.readSample (voice.slot, 0, index) * window * grain.panLeft * grainGain;
            sampleR += slices.readSample (voice.slot, 1, index) * window * grain.panRight * grainGain;

            grain.position += grain.increment * static_cast<double> (grain.direction);
            ++grain.counter;
        }
    }
    else
    {
        const auto sourceIndex = juce::jlimit (0,
                                               voice.sourceLength - 1,
                                               static_cast<int> (voice.position));
        sampleL = slices.readSample (voice.slot, 0, sourceIndex);
        sampleR = slices.readSample (voice.slot, 1, sourceIndex);
    }

    if (voice.plan.filter)
    {
        const auto filterSample = [&voice] (float input, int channel)
        {
            auto& ic1 = voice.filterIc1[static_cast<size_t> (channel)];
            auto& ic2 = voice.filterIc2[static_cast<size_t> (channel)];

            const auto v3 = input - ic2;
            const auto v1 = voice.filterA1 * ic1 + voice.filterA2 * v3;
            const auto v2 = ic2 + voice.filterA2 * ic1 + voice.filterA3 * v3;

            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;

            return v2;
        };

        sampleL = filterSample (sampleL, 0);
        sampleR = filterSample (sampleR, 1);
    }

    if (voice.plan.recolor)
    {
        const auto recolour = [this, &voice] (float input, int channel)
        {
            auto& low = voice.svfLow[static_cast<size_t> (channel)];
            auto& band = voice.svfBand[static_cast<size_t> (channel)];

            low += voice.svfFrequency * band;
            const auto high = input - low - voice.svfQ * band;
            band += voice.svfFrequency * high;

            return low + band * (0.4f + voice.plan.recolorIntensity);
        };

        sampleL = recolour (sampleL, 0);
        sampleR = recolour (sampleR, 1);
    }

    if (voice.plan.harmonics)
    {
        const auto drivenL = std::tanh (sampleL * voice.harmonicDrive) * 0.7f;
        const auto drivenR = std::tanh (sampleR * voice.harmonicDrive) * 0.7f;
        sampleL = juce::jmap (voice.plan.harmonicIntensity, sampleL, drivenL);
        sampleR = juce::jmap (voice.plan.harmonicIntensity, sampleR, drivenR);
    }

    voice.envelope = juce::jmin (1.0f, voice.envelope + voice.attackIncrement);

    const auto releaseSamples = juce::jmax (1.0f, static_cast<float> (sampleRate * 0.060));
    const auto fade = juce::jlimit (0.0f, 1.0f, static_cast<float> (voice.samplesRemaining) / releaseSamples);
    const auto gain = voice.envelope * fade * voice.level;

    const auto outL = sampleL * gain * voice.panLeft;
    const auto outR = sampleR * gain * voice.panRight;

    if (right != nullptr)
    {
        left[sampleIndex] += outL;
        right[sampleIndex] += outR;
    }
    else
    {
        left[sampleIndex] += (outL + outR) * 0.5f;
    }

    auto& layerValue = activity[static_cast<size_t> (voice.layer)];
    layerValue = juce::jmax (layerValue, std::abs (sampleL) * gain + std::abs (sampleR) * gain);

    if (! voice.plan.grain)
    {
        voice.position += voice.increment
                          * static_cast<double> (voice.plan.reverse ? -1 : 1);
    }

    --voice.samplesRemaining;

    if (voice.samplesRemaining <= 0
        || (! voice.plan.grain
            && (voice.position < 0.0 || voice.position >= static_cast<double> (voice.sourceLength))))
    {
        voice.active = false;
    }
}

void PlaybackEngine::process (juce::AudioBuffer<float>& wetBus,
                              int numSamples,
                              SlicePool& slices,
                              const Settings& settings,
                              int64_t sourceRangeStart,
                              int64_t sourceRangeEnd,
                              bool inputSilent) noexcept
{
    if (numSamples <= 0 || wetBus.getNumSamples() < numSamples)
        return;

    if (seed != settings.seed)
    {
        seed = settings.seed;
        random.setSeed (static_cast<juce::int64> (seed));
    }

    const auto beats = settings.shuffleMode == 1 ? 4.0 : juce::jmax (0.0625, settings.divisionBeats);
    const auto bpm = juce::jlimit (20.0, 300.0, settings.bpm);
    const auto samplesPerTick = juce::jmax (1.0, sampleRate * 60.0 / bpm * beats);

    tidalPhase += static_cast<double> (numSamples) / (sampleRate * 60.0);
    driftPhase += static_cast<double> (numSamples) / (sampleRate * 120.0);
    tidalPhase -= std::floor (tidalPhase);
    driftPhase -= std::floor (driftPhase);

    const auto useHostClock = settings.ppqValid && settings.hostPlaying;

    if (useHostClock != usingHostClock)
    {
        usingHostClock = useHostClock;
        lastHostTick = -1;
        samplesToNextTick = 0.0;
    }

    const auto ppqPerSample = bpm / (60.0 * sampleRate);

    auto* left = wetBus.getWritePointer (0);
    auto* right = wetBus.getNumChannels() > 1 ? wetBus.getWritePointer (1) : nullptr;

    std::array<float, numLayers> blockActivity {};
    blockActivity.fill (0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        if (settings.autoplay && ! settings.globalHold)
        {
            bool triggerNow = false;

            if (useHostClock)
            {
                const auto ppq = settings.ppqPosition + static_cast<double> (i) * ppqPerSample;
                const auto hostTick = static_cast<int64_t> (std::floor (ppq / beats));

                if (lastHostTick < 0)
                {
                    lastHostTick = hostTick;
                }
                else if (hostTick != lastHostTick)
                {
                    if (hostTick < lastHostTick || hostTick > lastHostTick + 8)
                    {
                        // Transport jump or loop: resynchronise without firing a
                        // burst of catch-up triggers.
                        lastHostTick = hostTick;
                    }
                    else
                    {
                        lastHostTick = hostTick;
                        triggerNow = true;
                    }
                }
            }
            else
            {
                if (samplesToNextTick <= 0.0)
                {
                    triggerNow = true;
                    samplesToNextTick += samplesPerTick;

                    if (samplesToNextTick <= 0.0)
                        samplesToNextTick = samplesPerTick;
                }

                samplesToNextTick -= 1.0;
            }

            if (triggerNow)
            {
                if (settings.shuffleMode != 2 || inputSilent)
                    triggerTick (slices, settings, sourceRangeStart, sourceRangeEnd);
            }
        }

        for (auto& voice : voices)
            renderVoiceSample (voice, slices, left, right, i, blockActivity);
    }

    for (int layer = 0; layer < numLayers; ++layer)
        layerActivity[static_cast<size_t> (layer)].store (blockActivity[static_cast<size_t> (layer)],
                                                          std::memory_order_relaxed);
}
} // namespace acna

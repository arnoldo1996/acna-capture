#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace acna
{
/**
    Ambient treatment for the wet (generated) bus.

    This is the foundation of the Stage 4 rack, not the final algorithm set:
    Space is a diffuse reverb, Suspend freezes its tail, Halo adds a
    high-frequency diffuse layer, Tape adds saturation/bandwidth loss, Tone is
    a tilt EQ, and Duck is a dry-input envelope follower.
*/
class EffectsRack
{
public:
    EffectsRack() = default;
    struct Settings
    {
        float tape = 0.15f;
        float space = 0.25f;
        float suspend = 0.0f;
        float halo = 0.0f;
        float tone = 0.0f; // -1..1
        float duck = 0.0f;
        float bloom = 0.0f;
    };

    void prepare (double sampleRate, int maximumBlockSize, int numChannels);
    void reset() noexcept;

    void process (juce::AudioBuffer<float>& wetBus,
                  const juce::AudioBuffer<float>& dryInput,
                  int numSamples,
                  const Settings& settings) noexcept;

private:
    void processChunk (float* left,
                       float* right,
                       int numSamples,
                       const Settings& settings) noexcept;

    juce::Reverb spaceReverb;
    juce::Reverb haloReverb;
    juce::AudioBuffer<float> reverbScratch;

    double sampleRate = 48000.0;
    int channels = 2;
    int scratchCapacity = 0;

    float toneLow[2] { 0.0f, 0.0f };
    float toneCoefficient = 0.05f;
    float tapeLow[2] { 0.0f, 0.0f };
    float tapeCoefficient = 0.5f;
    float haloHighpass[2] { 0.0f, 0.0f };
    float haloHighpassCoefficient = 0.95f;
    float duckEnvelope = 0.0f;
    float duckAttack = 0.001f;
    float duckRelease = 0.0002f;
    float lastSpace = -1.0f;
    float lastSuspend = -1.0f;
    double bloomPhase = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EffectsRack)
};
} // namespace acna

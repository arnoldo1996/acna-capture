#pragma once

#include "SlicePool.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace acna
{
/**
    Eight-layer, sixteen-voice generative playback engine.

    The scheduler is deliberately simple in this milestone: it free-runs from
    host BPM (or a standalone fallback), triggers slices with a weighted
    treatment lottery, and lets each layer overlap two voices. Host-position
    locking and transport jumps are added in the generative-engine milestone.
*/
class PlaybackEngine
{
public:
    PlaybackEngine() = default;
    static constexpr int numLayers = 8;
    static constexpr int voicesPerLayer = 2;
    static constexpr int numVoices = numLayers * voicesPerLayer;

    struct LayerSettings
    {
        bool enabled = false;
        bool mute = false;
        bool solo = false;
        bool hold = false;
        float level = 0.7f;
        float pan = 0.0f;
        float density = 0.7f;
    };

    struct TreatmentSettings
    {
        bool enabled = true;
        float weight = 0.0f;
        float intensity = 0.5f;
        bool lock = false;
    };

    struct Settings
    {
        bool autoplay = true;
        int shuffleMode = 0; // 0 continuous, 1 bar, 2 silence
        double divisionBeats = 1.0;
        float probability = 0.55f;
        bool globalHold = false;
        bool stack = false;
        double bpm = 90.0;
        int seed = 12345;
        double ppqPosition = 0.0;
        bool ppqValid = false;
        bool hostPlaying = false;
        float drift = 0.0f;
        float tidal = 0.0f;
        float memory = 0.0f;
        float erosion = 0.0f;
        std::array<LayerSettings, numLayers> layers {};
        std::array<TreatmentSettings, 6> treatments {};
    };

    void prepare (double sampleRate);
    void reset() noexcept;

    void process (juce::AudioBuffer<float>& wetBus,
                  int numSamples,
                  SlicePool& slices,
                  const Settings& settings,
                  int64_t sourceRangeStart,
                  int64_t sourceRangeEnd,
                  bool inputSilent) noexcept;

    uint32_t getSlotsInUse() const noexcept;
    float getLayerActivity (int layer) const noexcept;
    bool isLayerSounding (int layer) const noexcept;
    uint64_t getTriggerTickCount() const noexcept { return tickCounter; }

private:
    enum class Treatment
    {
        original = -1,
        reverse = 0,
        grain = 1,
        harmonics = 2,
        filter = 3,
        recolor = 4,
        octave = 5
    };

    struct Plan
    {
        Treatment primary = Treatment::original;
        float intensity = 0.0f;
        bool reverse = false;
        bool grain = false;
        bool harmonics = false;
        bool filter = false;
        bool recolor = false;
        int octaveSemitones = 0;
        float grainIntensity = 0.0f;
        float harmonicIntensity = 0.0f;
        float filterIntensity = 0.0f;
        float recolorIntensity = 0.0f;
    };

    struct Grain
    {
        double position = 0.0;
        double increment = 1.0;
        int counter = 0;
        int length = 1;
        int direction = 1;
        float panLeft = 0.707f;
        float panRight = 0.707f;
    };

    struct Voice
    {
        bool active = false;
        int layer = 0;
        int slot = -1;
        int sourceLength = 0;
        double position = 0.0;
        double increment = 1.0;
        int samplesRemaining = 0;
        float envelope = 0.0f;
        float attackIncrement = 0.005f;
        float level = 1.0f;
        float panLeft = 0.707f;
        float panRight = 0.707f;
        Plan plan;
        float filterIc1[2] { 0.0f, 0.0f };
        float filterIc2[2] { 0.0f, 0.0f };
        float filterA1 = 1.0f;
        float filterA2 = 0.0f;
        float filterA3 = 0.0f;
        float svfLow[2] { 0.0f, 0.0f };
        float svfBand[2] { 0.0f, 0.0f };
        float svfFrequency = 0.1f;
        float svfQ = 1.0f;
        float harmonicDrive = 1.0f;
        std::array<Grain, 3> grains {};
        uint32_t randomState = 0x12345678u;
    };

    void triggerTick (SlicePool& slices,
                      const Settings& settings,
                      int64_t sourceRangeStart,
                      int64_t sourceRangeEnd) noexcept;
    void triggerLayer (int layer,
                       SlicePool& slices,
                       const Settings& settings,
                       int64_t sourceRangeStart,
                       int64_t sourceRangeEnd) noexcept;
    void startVoice (int voiceIndex,
                     int layer,
                     int slot,
                     SlicePool& slices,
                     const SlicePool::Info& info,
                     const LayerSettings& layerSettings,
                     const Settings& settings,
                     uint32_t randomValue) noexcept;

    Plan choosePlan (const Settings& settings, juce::Random& random) const noexcept;
    int chooseSlot (const SlicePool& slices,
                    int64_t rangeStart,
                    int64_t rangeEnd,
                    const Settings& settings,
                    juce::Random& random) const noexcept;
    float nextVoiceRandom (Voice& voice, float minValue, float maxValue) noexcept;
    void seedGrain (Voice& voice, Grain& grain, bool stagger) noexcept;
    void renderVoiceSample (Voice& voice,
                            const SlicePool& slices,
                            float* left,
                            float* right,
                            int sampleIndex,
                            std::array<float, numLayers>& activity) noexcept;

    std::array<Voice, numVoices> voices;
    std::array<std::atomic<float>, numLayers> layerActivity {};
    juce::Random random;

    double sampleRate = 48000.0;
    double samplesToNextTick = 0.0;
    int seed = 12345;
    uint64_t tickCounter = 0;
    int64_t lastHostTick = -1;
    bool usingHostClock = false;
    double tidalPhase = 0.0;
    double driftPhase = 0.0;
    std::array<uint32_t, SlicePool::numSlots> sliceSerial {};
    std::array<uint32_t, SlicePool::numSlots> slicePlayCount {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlaybackEngine)
};
} // namespace acna

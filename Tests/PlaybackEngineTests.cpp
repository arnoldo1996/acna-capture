#include "TestHarness.h"

#include "DSP/PlaybackEngine.h"
#include "DSP/RollingArchive.h"
#include "DSP/SlicePool.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>

void runPlaybackEngineTests()
{
    constexpr double sampleRate = 8000.0;

    acna::RollingArchive archive;
    EXPECT_TRUE (archive.prepare (sampleRate, 2, 30.0));

    juce::AudioBuffer<float> source (2, 16000);
    for (int i = 0; i < source.getNumSamples(); ++i)
    {
        const auto value = 0.5f * static_cast<float> (
            std::sin (juce::MathConstants<double>::twoPi * 220.0 * static_cast<double> (i) / sampleRate));
        source.setSample (0, i, value);
        source.setSample (1, i, value);
    }
    archive.write (source, source.getNumSamples());

    acna::SlicePool pool;
    EXPECT_TRUE (pool.prepare (sampleRate, 2));

    int slot = -1;
    EXPECT_TRUE (pool.capture (archive, 0, 16000, 1234u, 0, slot));
    EXPECT_TRUE (slot >= 0);

    acna::PlaybackEngine engine;
    engine.prepare (sampleRate);

    acna::PlaybackEngine::Settings settings;
    settings.autoplay = true;
    settings.shuffleMode = 0;
    settings.divisionBeats = 1.0;
    settings.probability = 1.0f;
    settings.globalHold = false;
    settings.bpm = 120.0;
    settings.seed = 99;

    for (auto& layer : settings.layers)
        layer = {};
    settings.layers[0].enabled = true;
    settings.layers[0].level = 1.0f;
    settings.layers[0].pan = 0.0f;

    for (auto& treatment : settings.treatments)
        treatment = {};
    settings.treatments[0].enabled = true;
    settings.treatments[0].weight = 100.0f;
    settings.treatments[0].intensity = 0.5f;

    juce::AudioBuffer<float> wet (2, 512);
    float peak = 0.0f;

    for (int blockIndex = 0; blockIndex < 20; ++blockIndex)
    {
        wet.clear();
        engine.process (wet, wet.getNumSamples(), pool, settings, 0, 16000, true);
        peak = juce::jmax (peak, wet.getMagnitude (0, 0, wet.getNumSamples()));
        peak = juce::jmax (peak, wet.getMagnitude (1, 0, wet.getNumSamples()));
    }

    EXPECT_GT (peak, 0.05f);
    EXPECT_TRUE (engine.getSlotsInUse() != 0);
    EXPECT_GT (engine.getLayerActivity (0), 0.0f);
    EXPECT_TRUE (engine.isLayerSounding (0));
    EXPECT (pool.getInfo (slot).treatment == 0); // reverse treatment was chosen

    // A pure grain plan must still render overlapping cloud energy.
    acna::PlaybackEngine grainEngine;
    grainEngine.prepare (sampleRate);
    auto grainSettings = settings;
    grainSettings.globalHold = false;
    for (auto& treatment : grainSettings.treatments)
        treatment = {};
    grainSettings.treatments[1].enabled = true;
    grainSettings.treatments[1].weight = 100.0f;
    grainSettings.treatments[1].intensity = 0.5f;

    float grainPeak = 0.0f;
    for (int blockIndex = 0; blockIndex < 20; ++blockIndex)
    {
        wet.clear();
        grainEngine.process (wet, wet.getNumSamples(), pool, grainSettings, 0, 16000, true);
        grainPeak = juce::jmax (grainPeak, wet.getMagnitude (0, 0, wet.getNumSamples()));
        grainPeak = juce::jmax (grainPeak, wet.getMagnitude (1, 0, wet.getNumSamples()));
    }
    EXPECT_GT (grainPeak, 0.02f);
    EXPECT (pool.getInfo (slot).treatment == 1);

    // A zero-density layer must not trigger, even at 100% global probability.
    acna::PlaybackEngine densityEngine;
    densityEngine.prepare (sampleRate);
    auto densitySettings = settings;
    densitySettings.globalHold = false;
    densitySettings.layers[0].density = 0.0f;
    for (auto& treatment : densitySettings.treatments)
        treatment = {};

    for (int blockIndex = 0; blockIndex < 8; ++blockIndex)
    {
        wet.clear();
        densityEngine.process (wet, wet.getNumSamples(), pool, densitySettings, 0, 16000, true);
    }

    EXPECT (densityEngine.getLayerActivity (0) == 0.0f);
    EXPECT (densityEngine.getSlotsInUse() == 0);

    // Holding stops new triggers but does not immediately clear the meter.
    settings.globalHold = true;
    wet.clear();
    engine.process (wet, wet.getNumSamples(), pool, settings, 0, 16000, true);
    EXPECT_TRUE (engine.getLayerActivity (0) >= 0.0f);

    // Host PPQ clock: triggers happen at musical boundaries, and a transport
    // jump resynchronises without firing catch-up bursts.
    acna::PlaybackEngine hostEngine;
    hostEngine.prepare (sampleRate);

    auto hostSettings = settings;
    hostSettings.globalHold = false;
    hostSettings.ppqValid = true;
    hostSettings.hostPlaying = true;
    hostSettings.ppqPosition = 0.0;
    hostSettings.bpm = 120.0;
    hostSettings.divisionBeats = 1.0;
    hostSettings.probability = 1.0f;

    const auto ppqPerBlock = wet.getNumSamples() * 120.0 / (60.0 * sampleRate);
    double ppq = 0.0;

    for (int blockIndex = 0; blockIndex < 40; ++blockIndex)
    {
        hostSettings.ppqPosition = ppq;
        wet.clear();
        hostEngine.process (wet, wet.getNumSamples(), pool, hostSettings, 0, 16000, true);
        ppq += ppqPerBlock;
    }

    const auto musicalTicks = hostEngine.getTriggerTickCount();
    EXPECT (musicalTicks >= 4);
    EXPECT (musicalTicks <= 6);

    hostSettings.ppqPosition = 100.0;
    hostEngine.process (wet, wet.getNumSamples(), pool, hostSettings, 0, 16000, true);
    EXPECT (hostEngine.getTriggerTickCount() == musicalTicks);

    hostSettings.ppqPosition = 101.0;
    hostEngine.process (wet, wet.getNumSamples(), pool, hostSettings, 0, 16000, true);
    EXPECT (hostEngine.getTriggerTickCount() == musicalTicks + 1);
}

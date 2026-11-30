#include "Parameters.h"

namespace acna::params
{
namespace
{
using APVTS = juce::AudioProcessorValueTreeState;

std::unique_ptr<juce::AudioParameterFloat> floatParam (const char* parameterID,
                                                       const char* name,
                                                       juce::NormalisableRange<float> range,
                                                       float defaultValue,
                                                       const char* label = "")
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { parameterID, versionHint },
        name,
        range,
        defaultValue,
        juce::AudioParameterFloatAttributes().withLabel (label));
}

std::unique_ptr<juce::AudioParameterFloat> percentParam (const char* parameterID,
                                                         const char* name,
                                                         float defaultValue)
{
    return floatParam (parameterID, name, { 0.0f, 100.0f, 0.1f }, defaultValue, "%");
}

std::unique_ptr<juce::AudioParameterBool> boolParam (const char* parameterID,
                                                     const char* name,
                                                     bool defaultValue)
{
    return std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { parameterID, versionHint }, name, defaultValue);
}

std::unique_ptr<juce::AudioParameterChoice> choiceParam (const char* parameterID,
                                                         const char* name,
                                                         std::initializer_list<const char*> choices,
                                                         int defaultIndex)
{
    juce::StringArray strings;
    for (const auto* choice : choices)
        strings.add (choice);

    return std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { parameterID, versionHint }, name, strings, defaultIndex);
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto archive = std::make_unique<juce::AudioProcessorParameterGroup> ("archive", "ARCHIVE", " / ");
    archive->addChild (floatParam (id::historySeconds,
                                   "History",
                                   { 30.0f, 600.0f, 1.0f },
                                   300.0f,
                                   "s"));
    archive->addChild (boolParam (id::freeze, "Freeze", false));
    archive->addChild (floatParam (id::sourceStart, "Source Start", { 0.0f, 1.0f, 0.0001f }, 0.0f));
    archive->addChild (floatParam (id::sourceLength, "Source Length", { 0.01f, 1.0f, 0.0001f }, 1.0f));
    layout.add (std::move (archive));

    auto capture = std::make_unique<juce::AudioProcessorParameterGroup> ("capture", "CAPTURE", " / ");
    capture->addChild (choiceParam (id::captureMode, "Capture Mode", { "Gesture", "Grid" }, 0));
    capture->addChild (percentParam (id::sensitivity, "Sensitivity", 55.0f));
    capture->addChild (floatParam (id::minPhraseMs, "Minimum Phrase", { 80.0f, 2000.0f, 1.0f }, 180.0f, "ms"));
    capture->addChild (floatParam (id::preRollMs, "Pre-roll", { 0.0f, 1000.0f, 1.0f }, 80.0f, "ms"));
    capture->addChild (floatParam (id::silenceMs, "Silence", { 40.0f, 3000.0f, 1.0f }, 350.0f, "ms"));
    capture->addChild (choiceParam (id::gridDivision, "Grid Division", { "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" }, 2));
    capture->addChild (boolParam (id::quantize, "Quantize", true));
    layout.add (std::move (capture));

    auto tempo = std::make_unique<juce::AudioProcessorParameterGroup> ("tempo", "TEMPO", " / ");
    tempo->addChild (boolParam (id::tempoSync, "Sync to Host", true));
    tempo->addChild (floatParam (id::tempoBpm, "Tempo", { 40.0f, 240.0f, 0.01f }, 90.0f, "BPM"));
    layout.add (std::move (tempo));

    auto playback = std::make_unique<juce::AudioProcessorParameterGroup> ("playback", "PLAYBACK", " / ");
    playback->addChild (boolParam (id::autoplay, "Autoplay", true));
    playback->addChild (choiceParam (id::shuffleMode, "Shuffle", { "Continuous", "Bar", "Silence" }, 0));
    playback->addChild (choiceParam (id::shuffleDivision, "Division", { "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars" }, 2));
    playback->addChild (percentParam (id::shuffleProbability, "Probability", 55.0f));
    playback->addChild (boolParam (id::shuffleHold, "Hold", false));
    layout.add (std::move (playback));

    auto mix = std::make_unique<juce::AudioProcessorParameterGroup> ("mix", "MIX", " / ");
    mix->addChild (percentParam (id::mixDry, "Dry", 100.0f));
    mix->addChild (percentParam (id::mixWet, "Wet", 65.0f));
    mix->addChild (percentParam (id::mixWidth, "Width", 100.0f));
    mix->addChild (floatParam (id::mixOutput, "Output", { -60.0f, 6.0f, 0.1f }, -3.0f, "dB"));
    layout.add (std::move (mix));

    auto treatmentsGroup = std::make_unique<juce::AudioProcessorParameterGroup> ("treatments", "TREATMENTS", " / ");
    for (int i = 0; i < static_cast<int> (treatments.size()); ++i)
    {
        const auto& treatment = treatments[static_cast<size_t> (i)];
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> (
            juce::String ("treatment.") + treatment.key, treatment.name, " / ");

        group->addChild (boolParam (treatmentID (i, "enabled").toRawUTF8(), "Enabled", true));
        group->addChild (percentParam (treatmentID (i, "weight").toRawUTF8(),
                                       "Weight",
                                       treatment.defaultWeight));
        group->addChild (percentParam (treatmentID (i, "intensity").toRawUTF8(),
                                       "Intensity",
                                       50.0f));
        group->addChild (boolParam (treatmentID (i, "lock").toRawUTF8(), "Lock", false));
        treatmentsGroup->addChild (std::move (group));
    }
    treatmentsGroup->addChild (boolParam (id::treatmentStack, "Stack Treatments", false));
    layout.add (std::move (treatmentsGroup));

    auto layersGroup = std::make_unique<juce::AudioProcessorParameterGroup> ("layers", "LAYERS", " / ");
    const std::array<float, numLayers> panDefaults { -35.0f, 35.0f, -15.0f, 15.0f, -50.0f, 50.0f, 0.0f, 0.0f };
    for (int i = 0; i < numLayers; ++i)
    {
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> (
            "layer" + juce::String (i + 1), "Layer " + juce::String (i + 1), " / ");

        group->addChild (boolParam (layerID (i, "enabled").toRawUTF8(), "Enabled", i < 4));
        group->addChild (percentParam (layerID (i, "level").toRawUTF8(), "Level", 70.0f));
        group->addChild (percentParam (layerID (i, "density").toRawUTF8(), "Density", 70.0f));
        group->addChild (floatParam (layerID (i, "pan").toRawUTF8(),
                                     "Pan",
                                     { -100.0f, 100.0f, 0.1f },
                                     panDefaults[static_cast<size_t> (i)]));
        group->addChild (boolParam (layerID (i, "mute").toRawUTF8(), "Mute", false));
        group->addChild (boolParam (layerID (i, "solo").toRawUTF8(), "Solo", false));
        group->addChild (boolParam (layerID (i, "hold").toRawUTF8(), "Hold", false));
        layersGroup->addChild (std::move (group));
    }
    layout.add (std::move (layersGroup));

    auto effects = std::make_unique<juce::AudioProcessorParameterGroup> ("fx", "EFFECTS", " / ");
    effects->addChild (percentParam (id::fxTape, "Tape", 15.0f));
    effects->addChild (percentParam (id::fxSpace, "Space", 25.0f));
    effects->addChild (percentParam (id::fxSuspend, "Suspend", 0.0f));
    effects->addChild (percentParam (id::fxHalo, "Halo", 0.0f));
    effects->addChild (floatParam (id::fxTone, "Tone", { -100.0f, 100.0f, 0.1f }, 0.0f));
    effects->addChild (percentParam (id::fxDuck, "Duck", 0.0f));
    layout.add (std::move (effects));

    auto modulation = std::make_unique<juce::AudioProcessorParameterGroup> ("modulation", "MODULATION", " / ");
    modulation->addChild (percentParam (id::modDrift, "Drift", 0.0f));
    modulation->addChild (percentParam (id::modBloom, "Bloom", 0.0f));
    modulation->addChild (percentParam (id::modErosion, "Erosion", 0.0f));
    modulation->addChild (percentParam (id::modMemory, "Memory", 0.0f));
    modulation->addChild (percentParam (id::modTidal, "Tidal", 0.0f));
    layout.add (std::move (modulation));

    auto performance = std::make_unique<juce::AudioProcessorParameterGroup> ("performance", "PERFORMANCE", " / ");
    performance->addChild (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { id::seed, versionHint }, "Seed", 0, 999999, 12345));
    layout.add (std::move (performance));

    return layout;
}

double shuffleDivisionInBeats (int choiceIndex)
{
    static constexpr std::array<double, 6> beats { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 };
    return beats[static_cast<size_t> (juce::jlimit (0, 5, choiceIndex))];
}

double gridDivisionInBars (int choiceIndex)
{
    static constexpr std::array<double, 5> bars { 0.25, 0.5, 1.0, 2.0, 4.0 };
    return bars[static_cast<size_t> (juce::jlimit (0, 4, choiceIndex))];
}
} // namespace acna::params

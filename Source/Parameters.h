#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

namespace acna::params
{
inline constexpr int versionHint = 1;
inline constexpr int numLayers = 8;

struct TreatmentDefinition
{
    const char* key;
    const char* name;
    const char* shortName;
    float defaultWeight;
};

inline constexpr std::array<TreatmentDefinition, 6> treatments {{
    { "reverse",   "REVERSE",   "REV", 20.0f },
    { "grain",     "GRAIN",     "GRN", 15.0f },
    { "harmonics", "HARMONICS", "HRM", 10.0f },
    { "filter",    "FILTER",    "FLT", 10.0f },
    { "recolor",   "RE-COLOR",  "CLR",  5.0f },
    { "octave",    "OCTAVE",    "OCT",  5.0f },
}};

namespace id
{
inline constexpr auto historySeconds = "archive.historySeconds";
inline constexpr auto freeze         = "archive.freeze";
inline constexpr auto sourceStart    = "archive.sourceStart";
inline constexpr auto sourceLength   = "archive.sourceLength";

inline constexpr auto captureMode       = "capture.mode";
inline constexpr auto sensitivity       = "capture.sensitivity";
inline constexpr auto minPhraseMs       = "capture.minPhraseMs";
inline constexpr auto preRollMs         = "capture.preRollMs";
inline constexpr auto silenceMs         = "capture.silenceMs";
inline constexpr auto gridDivision      = "capture.gridDivision";
inline constexpr auto quantize          = "capture.quantize";

inline constexpr auto tempoSync         = "tempo.sync";
inline constexpr auto tempoBpm          = "tempo.bpm";

inline constexpr auto autoplay          = "playback.autoplay";
inline constexpr auto shuffleMode       = "shuffle.mode";
inline constexpr auto shuffleDivision   = "shuffle.division";
inline constexpr auto shuffleProbability= "shuffle.probability";
inline constexpr auto shuffleHold       = "shuffle.hold";

inline constexpr auto mixDry            = "mix.dry";
inline constexpr auto mixWet            = "mix.wet";
inline constexpr auto mixWidth          = "mix.width";
inline constexpr auto mixOutput         = "mix.output";

inline constexpr auto fxTape            = "fx.tape";
inline constexpr auto fxSpace           = "fx.space";
inline constexpr auto fxSuspend         = "fx.suspend";
inline constexpr auto fxHalo            = "fx.halo";
inline constexpr auto fxTone            = "fx.tone";
inline constexpr auto fxDuck            = "fx.duck";

inline constexpr auto modDrift          = "mod.drift";
inline constexpr auto modBloom          = "mod.bloom";
inline constexpr auto modErosion        = "mod.erosion";
inline constexpr auto modMemory         = "mod.memory";
inline constexpr auto modTidal          = "mod.tidal";

inline constexpr auto treatmentStack    = "treatment.stack";
inline constexpr auto seed              = "perf.seed";
} // namespace id

inline juce::String treatmentID (int treatmentIndex, const char* property)
{
    const auto& treatment = treatments[static_cast<size_t> (treatmentIndex)];
    return juce::String ("treatment.") + treatment.key + "." + property;
}

inline juce::String layerID (int layerIndex, const char* property)
{
    return "layer" + juce::String (layerIndex + 1) + "." + property;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/** Human-readable beat length for a shuffle division choice. */
double shuffleDivisionInBeats (int choiceIndex);

/** Human-readable bar length for a grid capture division choice. */
double gridDivisionInBars (int choiceIndex);
} // namespace acna::params

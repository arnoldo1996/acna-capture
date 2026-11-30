#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <limits>
#include <new>

namespace acna
{
namespace
{
std::atomic<float>* raw (const juce::AudioProcessorValueTreeState& state, const char* id)
{
    auto* value = state.getRawParameterValue (id);
    jassert (value != nullptr);
    return value;
}

float rawValue (const juce::AudioProcessorValueTreeState& state, const char* id)
{
    auto* value = raw (state, id);
    return value != nullptr ? value->load (std::memory_order_relaxed) : 0.0f;
}

bool rawBool (const juce::AudioProcessorValueTreeState& state, const char* id)
{
    return rawValue (state, id) > 0.5f;
}

int rawChoice (const juce::AudioProcessorValueTreeState& state, const char* id)
{
    return juce::roundToInt (rawValue (state, id));
}

bool writeWavFile (const juce::File& destination,
                   const juce::AudioBuffer<float>& snapshot,
                   double sampleRate,
                   juce::String& errorMessage)
{
    destination.getParentDirectory().createDirectory();

    auto* stream = new juce::FileOutputStream (destination);
    if (! stream->openedOk())
    {
        delete stream;
        errorMessage = "Could not open " + destination.getFullPathName() + " for writing.";
        return false;
    }

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        format.createWriterFor (stream, sampleRate, 2, 24, {}, 0));

    if (writer == nullptr)
    {
        delete stream;
        errorMessage = "Could not create a 24-bit WAV writer.";
        return false;
    }

    if (! writer->writeFromAudioSampleBuffer (snapshot, 0, snapshot.getNumSamples()))
    {
        errorMessage = "The WAV writer reported a failure.";
        return false;
    }

    errorMessage.clear();
    return true;
}
} // namespace

ACNACaptureAudioProcessor::ACNACaptureAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ACNA_CAPTURE", params::createLayout())
{
    dryGain.reset (48000.0, 0.02);
    wetGain.reset (48000.0, 0.02);
    outputGain.reset (48000.0, 0.02);
    widthGain.reset (48000.0, 0.02);
}

juce::AudioProcessorValueTreeState::ParameterLayout ACNACaptureAudioProcessor::createParameterLayout()
{
    return params::createLayout();
}

void ACNACaptureAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    preparedBlockSize = juce::jmax (1024, samplesPerBlock);

    preparedHistorySeconds = juce::jlimit (30.0f, 600.0f, rawValue (apvts, params::id::historySeconds));

    archive.prepare (preparedSampleRate, 2, preparedHistorySeconds);
    slices.prepare (preparedSampleRate, 2);

    detector.prepare (preparedSampleRate);
    PhraseDetector::Config detectorConfig;
    detectorConfig.maxPhraseMs = slices.getMaxSliceFrames() > 0
                                     ? static_cast<float> (slices.getMaxSliceFrames() * 1000.0 / preparedSampleRate)
                                     : 12000.0f;
    detector.setConfig (detectorConfig);

    playback.prepare (preparedSampleRate);
    effects.prepare (preparedSampleRate, preparedBlockSize, 2);

    dryBuffer.setSize (2, preparedBlockSize, false, true, false);
    wetBuffer.setSize (2, preparedBlockSize, false, true, false);
    dryBuffer.clear();
    wetBuffer.clear();

    dryGain.reset (preparedSampleRate, 0.02);
    wetGain.reset (preparedSampleRate, 0.02);
    outputGain.reset (preparedSampleRate, 0.02);
    widthGain.reset (preparedSampleRate, 0.02);

    dryGain.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, rawValue (apvts, params::id::mixDry) / 100.0f));
    wetGain.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, rawValue (apvts, params::id::mixWet) / 100.0f));
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (rawValue (apvts, params::id::mixOutput), -60.0f));
    widthGain.setCurrentAndTargetValue (juce::jlimit (0.0f, 2.0f, rawValue (apvts, params::id::mixWidth) / 100.0f));

    latestCapturedSlot.store (-1);
    capturedSliceCount.store (0);
    outputPeak.store (0.0f);
    inputPeak.store (0.0f);
    wasFrozenLastBlock.store (false);
    exporting.store (false);
    activeCaptureSlot = -1;
    activeCaptureWriteFrame = 0;
    captureRejected = false;
    gridActive = false;
    gridSlot = -1;
    gridWriteFrame = 0;
    gridCellIndex = 0;
    gridLastPpq = -1.0;
    gridCapturing.store (false, std::memory_order_relaxed);
}

void ACNACaptureAudioProcessor::releaseResources()
{
    // Keep the archive alive across transport stops. Hosts may call prepare
    // again when the sample rate or block size changes.
}

juce::AudioProcessorEditor* ACNACaptureAudioProcessor::createEditor()
{
    return new ACNACaptureAudioProcessorEditor (*this);
}

void ACNACaptureAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    const auto numInputs = getTotalNumInputChannels();
    const auto numOutputs = getTotalNumOutputChannels();

    for (int ch = numInputs; ch < numOutputs; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0 || numSamples > preparedBlockSize)
        return;

    if (clearRequested.exchange (false, std::memory_order_acquire))
    {
        slices.abortCapture();
        activeCaptureSlot = -1;
        captureRejected = false;
        gridActive = false;
        gridSlot = -1;
        gridLastPpq = -1.0;
        gridCapturing.store (false, std::memory_order_relaxed);
        archive.reset();
        detector.reset();
        slices.reset();
        playback.reset();
        latestCapturedSlot.store (-1);
        capturedSliceCount.store (0);
    }

    archive.setHistorySeconds (rawValue (apvts, params::id::historySeconds));

    dryBuffer.clear();
    wetBuffer.clear();

    for (int ch = 0; ch < 2; ++ch)
    {
        if (numInputs > 0)
            dryBuffer.copyFrom (ch, 0, buffer, juce::jmin (ch, numInputs - 1), 0, numSamples);
        else
            dryBuffer.clear (ch, 0, numSamples);
    }

    const auto inputMagnitude = juce::jmax (dryBuffer.getMagnitude (0, 0, numSamples),
                                            dryBuffer.getMagnitude (1, 0, numSamples));
    inputPeak.store (inputMagnitude, std::memory_order_relaxed);

    double hostPpq = 0.0;
    bool hostPpqValid = false;
    bool hostPlaying = false;

    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm())
                hostBpm.store (*bpm, std::memory_order_relaxed);

            if (const auto ppq = position->getPpqPosition())
            {
                hostPpq = *ppq;
                hostPpqValid = true;
            }

            hostPlaying = position->getIsPlaying();
        }
    }

    const auto freezeRequested = rawBool (apvts, params::id::freeze)
                                 || exporting.load (std::memory_order_acquire);

    if (freezeRequested != wasFrozenLastBlock.exchange (freezeRequested))
        if (freezeRequested)
        {
            detector.reset();
            slices.abortCapture();
            activeCaptureSlot = -1;
            captureRejected = false;
            gridActive = false;
            gridSlot = -1;
            gridLastPpq = -1.0;
            gridCapturing.store (false, std::memory_order_relaxed);
        }

    archive.setFrozen (freezeRequested);

    const auto blockStartFrame = archive.getWriteFrame();

    if (! freezeRequested && archive.isPrepared())
    {
        archive.write (dryBuffer, numSamples);

        const auto blockEndFrame = blockStartFrame + numSamples;
        const auto gridMode = rawChoice (apvts, params::id::captureMode) == 1;
        const auto baseSeed = static_cast<uint32_t> (juce::roundToInt (rawValue (apvts, params::id::seed)));
        const auto seedFor = [baseSeed] (int64_t startFrame)
        {
            return baseSeed ^ static_cast<uint32_t> (startFrame * 2654435761ull);
        };

        if (gridMode)
        {
            if (activeCaptureSlot >= 0)
            {
                slices.abortCapture();
                activeCaptureSlot = -1;
                captureRejected = false;
            }

            detector.reset();
            const auto bpmForGrid = hostBpm.load (std::memory_order_relaxed) > 0.0
                                        ? hostBpm.load (std::memory_order_relaxed)
                                        : static_cast<double> (rawValue (apvts, params::id::tempoBpm));
            const auto samplesPerBeat = bpmForGrid > 0.0
                                            ? 60.0 / bpmForGrid * preparedSampleRate
                                            : preparedSampleRate;
            processGridCapture (dryBuffer,
                                numSamples,
                                blockStartFrame,
                                hostPpq,
                                bpmForGrid,
                                samplesPerBeat,
                                hostPlaying && hostPpqValid,
                                baseSeed);
        }
        else
        {
            if (gridActive)
            {
                slices.abortCapture();
                gridActive = false;
                gridSlot = -1;
                gridLastPpq = -1.0;
                gridCapturing.store (false, std::memory_order_relaxed);
            }

            // Continue an in-progress phrase incrementally. This keeps the
            // audio-thread cost proportional to one block, never to phrase length.
            if (activeCaptureSlot >= 0 && activeCaptureWriteFrame < blockEndFrame)
            {
                const auto appendStart = activeCaptureWriteFrame;
                const auto count = static_cast<int> (blockEndFrame - appendStart);

                if (appendStart >= blockStartFrame)
                {
                    slices.appendCaptureFromBuffer (dryBuffer,
                                                    static_cast<int> (appendStart - blockStartFrame),
                                                    count);
                }
                else
                {
                    slices.appendCaptureFromArchive (archive, appendStart, count);
                }

                activeCaptureWriteFrame = blockEndFrame;
            }

            PhraseDetector::Config detectorConfig;
            detectorConfig.sensitivity = rawValue (apvts, params::id::sensitivity);
            detectorConfig.minPhraseMs = rawValue (apvts, params::id::minPhraseMs);
            detectorConfig.preRollMs = rawValue (apvts, params::id::preRollMs);
            detectorConfig.silenceMs = rawValue (apvts, params::id::silenceMs);
            detectorConfig.maxPhraseMs = slices.getMaxSliceFrames() > 0
                                             ? static_cast<float> (slices.getMaxSliceFrames() * 1000.0 / preparedSampleRate)
                                             : 12000.0f;
            detector.setConfig (detectorConfig);

            const auto event = detector.process (dryBuffer,
                                                 numSamples,
                                                 blockStartFrame,
                                                 archive.getOldestFrame());

            if (event.has_value())
            {
                if (activeCaptureSlot >= 0)
                {
                    slices.finishCapture (event->endFrame);
                    latestCapturedSlot.store (activeCaptureSlot, std::memory_order_relaxed);
                    capturedSliceCount.fetch_add (1, std::memory_order_relaxed);
                    activeCaptureSlot = -1;
                }
                else if (! captureRejected)
                {
                    int slot = -1;
                    if (slices.capture (archive,
                                        event->startFrame,
                                        static_cast<int> (event->length()),
                                        seedFor (event->startFrame),
                                        playback.getSlotsInUse(),
                                        slot))
                    {
                        latestCapturedSlot.store (slot, std::memory_order_relaxed);
                        capturedSliceCount.fetch_add (1, std::memory_order_relaxed);
                    }
                }

                captureRejected = false;
            }

            if (detector.isCapturing())
            {
                if (activeCaptureSlot < 0 && ! captureRejected)
                {
                    const auto startFrame = detector.getCaptureStartFrame();
                    int slot = -1;

                    if (slices.beginCapture (startFrame,
                                             seedFor (startFrame),
                                             playback.getSlotsInUse(),
                                             slot))
                    {
                        activeCaptureSlot = slot;
                        activeCaptureWriteFrame = startFrame;

                        const auto count = static_cast<int> (blockEndFrame - startFrame);
                        if (! slices.appendCaptureFromArchive (archive, startFrame, count))
                        {
                            slices.abortCapture();
                            activeCaptureSlot = -1;
                            captureRejected = true;
                        }
                        else
                        {
                            activeCaptureWriteFrame = blockEndFrame;
                        }
                    }
                    else
                    {
                        captureRejected = true;
                    }
                }
            }
            else if (! event.has_value() && activeCaptureSlot >= 0)
            {
                slices.abortCapture();
                activeCaptureSlot = -1;
            }

            if (! detector.isCapturing() && ! event.has_value())
                captureRejected = false;
        }
    }

    int64_t rangeStart = 0;
    int64_t rangeLength = 0;
    getSourceRange (rangeStart, rangeLength);

    auto playbackSettings = buildPlaybackSettings();
    playbackSettings.ppqPosition = hostPpq;
    playbackSettings.ppqValid = hostPpqValid && rawBool (apvts, params::id::tempoSync);
    playbackSettings.hostPlaying = hostPlaying;
    const auto inputSilent = inputMagnitude < 0.0015f;

    playback.process (wetBuffer,
                      numSamples,
                      slices,
                      playbackSettings,
                      rangeStart,
                      rangeStart + rangeLength,
                      inputSilent);

    effects.process (wetBuffer, dryBuffer, numSamples, buildEffectsSettings());

    dryGain.setTargetValue (juce::jlimit (0.0f, 1.0f, rawValue (apvts, params::id::mixDry) / 100.0f));
    wetGain.setTargetValue (juce::jlimit (0.0f, 1.0f, rawValue (apvts, params::id::mixWet) / 100.0f));
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (rawValue (apvts, params::id::mixOutput), -60.0f));
    widthGain.setTargetValue (juce::jlimit (0.0f, 2.0f, rawValue (apvts, params::id::mixWidth) / 100.0f));

    auto* dryL = dryBuffer.getWritePointer (0);
    auto* dryR = dryBuffer.getWritePointer (1);
    const auto* wetL = wetBuffer.getReadPointer (0);
    const auto* wetR = wetBuffer.getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto dryAmount = dryGain.getNextValue();
        const auto wetAmount = wetGain.getNextValue();
        const auto width = widthGain.getNextValue();
        const auto output = outputGain.getNextValue();

        const auto mid = (wetL[i] + wetR[i]) * 0.5f;
        const auto side = (wetL[i] - wetR[i]) * 0.5f * width;
        const auto widenedL = mid + side;
        const auto widenedR = mid - side;

        const auto left = (dryL[i] * dryAmount + widenedL * wetAmount) * output;
        const auto right = (dryR[i] * dryAmount + widenedR * wetAmount) * output;

        dryL[i] = left;
        dryR[i] = right;
    }

    outputPeak.store (juce::jmax (dryBuffer.getMagnitude (0, 0, numSamples),
                                  dryBuffer.getMagnitude (1, 0, numSamples)),
                      std::memory_order_relaxed);

    for (int ch = 0; ch < numOutputs; ++ch)
        buffer.copyFrom (ch, 0, dryBuffer, juce::jmin (ch, 1), 0, numSamples);
}

PlaybackEngine::Settings ACNACaptureAudioProcessor::buildPlaybackSettings() const
{
    PlaybackEngine::Settings settings;
    const auto& mutableState = apvts;

    settings.autoplay = rawBool (mutableState, params::id::autoplay);
    settings.shuffleMode = rawChoice (mutableState, params::id::shuffleMode);
    settings.divisionBeats = params::shuffleDivisionInBeats (rawChoice (mutableState, params::id::shuffleDivision));
    settings.probability = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::shuffleProbability) / 100.0f);
    settings.globalHold = rawBool (mutableState, params::id::shuffleHold);
    settings.seed = juce::roundToInt (rawValue (mutableState, params::id::seed));
    settings.stack = rawBool (mutableState, params::id::treatmentStack);
    settings.drift = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::modDrift) / 100.0f);
    settings.tidal = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::modTidal) / 100.0f);
    settings.memory = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::modMemory) / 100.0f);
    settings.erosion = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::modErosion) / 100.0f);

    const auto sync = rawBool (mutableState, params::id::tempoSync);
    const auto host = hostBpm.load (std::memory_order_relaxed);
    settings.bpm = sync && host > 0.0 ? host : rawValue (mutableState, params::id::tempoBpm);

    for (int i = 0; i < params::numLayers; ++i)
    {
        auto& layer = settings.layers[static_cast<size_t> (i)];
        layer.enabled = rawBool (mutableState, params::layerID (i, "enabled").toRawUTF8());
        layer.mute = rawBool (mutableState, params::layerID (i, "mute").toRawUTF8());
        layer.solo = rawBool (mutableState, params::layerID (i, "solo").toRawUTF8());
        layer.hold = rawBool (mutableState, params::layerID (i, "hold").toRawUTF8());
        layer.level = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::layerID (i, "level").toRawUTF8()) / 100.0f);
        layer.density = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::layerID (i, "density").toRawUTF8()) / 100.0f);
        layer.pan = juce::jlimit (-1.0f, 1.0f, rawValue (mutableState, params::layerID (i, "pan").toRawUTF8()) / 100.0f);
    }

    for (int i = 0; i < static_cast<int> (params::treatments.size()); ++i)
    {
        auto& treatment = settings.treatments[static_cast<size_t> (i)];
        treatment.enabled = rawBool (mutableState, params::treatmentID (i, "enabled").toRawUTF8());
        treatment.weight = rawValue (mutableState, params::treatmentID (i, "weight").toRawUTF8());
        treatment.intensity = juce::jlimit (0.0f, 1.0f,
                                            rawValue (mutableState, params::treatmentID (i, "intensity").toRawUTF8()) / 100.0f);
        treatment.lock = rawBool (mutableState, params::treatmentID (i, "lock").toRawUTF8());
    }

    return settings;
}

EffectsRack::Settings ACNACaptureAudioProcessor::buildEffectsSettings() const
{
    EffectsRack::Settings settings;
    const auto& mutableState = apvts;

    settings.tape = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::fxTape) / 100.0f);
    settings.space = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::fxSpace) / 100.0f);
    settings.suspend = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::fxSuspend) / 100.0f);
    settings.halo = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::fxHalo) / 100.0f);
    settings.tone = juce::jlimit (-1.0f, 1.0f, rawValue (mutableState, params::id::fxTone) / 100.0f);
    settings.duck = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::fxDuck) / 100.0f);
    settings.bloom = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::modBloom) / 100.0f);
    return settings;
}

void ACNACaptureAudioProcessor::getSourceRange (int64_t& startFrame, int64_t& lengthInFrames) const noexcept
{
    const auto& mutableState = apvts;
    const auto available = archive.getAvailableFrames();
    if (available <= 0)
    {
        startFrame = 0;
        lengthInFrames = 0;
        return;
    }

    const auto normalisedStart = juce::jlimit (0.0f, 1.0f, rawValue (mutableState, params::id::sourceStart));
    const auto normalisedLength = juce::jlimit (0.01f, 1.0f, rawValue (mutableState, params::id::sourceLength));

    startFrame = archive.getOldestFrame() + static_cast<int64_t> (normalisedStart * static_cast<float> (available));
    lengthInFrames = static_cast<int64_t> (normalisedLength * static_cast<float> (available));
    lengthInFrames = juce::jlimit (int64_t (1), available, lengthInFrames);
    startFrame = juce::jlimit (archive.getOldestFrame(),
                               archive.getOldestFrame() + available - lengthInFrames,
                               startFrame);
}

bool ACNACaptureAudioProcessor::isHistoryChangePending() const noexcept
{
    return false;
}

void ACNACaptureAudioProcessor::randomizeTreatments()
{
    using namespace params;

    auto& state = apvts;
    static std::atomic<int> randomCounter { 0 };

    juce::Random random (static_cast<juce::int64> (
        juce::Time::getMillisecondCounterHiRes() + randomCounter.fetch_add (1)));

    const auto setValue = [&state] (const char* parameterID, float value)
    {
        if (auto* parameter = state.getParameter (parameterID))
            parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (value));
    };

    std::array<bool, treatments.size()> enabled {};
    std::array<bool, treatments.size()> locked {};
    std::array<float, treatments.size()> weights {};
    float lockedTotal = 0.0f;
    int unlockedCount = 0;

    for (int i = 0; i < static_cast<int> (treatments.size()); ++i)
    {
        enabled[static_cast<size_t> (i)] = rawBool (state, treatmentID (i, "enabled").toRawUTF8());
        locked[static_cast<size_t> (i)] = rawBool (state, treatmentID (i, "lock").toRawUTF8());
        weights[static_cast<size_t> (i)] = rawValue (state, treatmentID (i, "weight").toRawUTF8());

        if (enabled[static_cast<size_t> (i)])
        {
            if (locked[static_cast<size_t> (i)])
                lockedTotal += weights[static_cast<size_t> (i)];
            else
                ++unlockedCount;
        }
    }

    if (unlockedCount > 0)
    {
        std::array<float, treatments.size()> generated {};
        float generatedTotal = 0.0f;

        for (int i = 0; i < static_cast<int> (treatments.size()); ++i)
        {
            if (enabled[static_cast<size_t> (i)] && ! locked[static_cast<size_t> (i)])
            {
                generated[static_cast<size_t> (i)] = 0.15f + random.nextFloat();
                generatedTotal += generated[static_cast<size_t> (i)];
            }
        }

        const auto targetTotal = juce::jmax (lockedTotal,
                                             juce::jmin (85.0f, 35.0f + random.nextFloat() * 40.0f));
        const auto available = juce::jmax (0.0f, targetTotal - lockedTotal);
        const auto scale = generatedTotal > 0.0f ? available / generatedTotal : 0.0f;

        for (int i = 0; i < static_cast<int> (treatments.size()); ++i)
        {
            if (enabled[static_cast<size_t> (i)] && ! locked[static_cast<size_t> (i)])
            {
                const auto weight = juce::jlimit (0.0f, 100.0f,
                                                  generated[static_cast<size_t> (i)] * scale);
                setValue (treatmentID (i, "weight").toRawUTF8(), weight);
            }
        }
    }

    setValue (id::seed, static_cast<float> (random.nextInt (1000000)));
}

void ACNACaptureAudioProcessor::processGridCapture (const juce::AudioBuffer<float>& input,
                                                     int numSamples,
                                                     int64_t blockStartFrame,
                                                     double ppqPosition,
                                                     double bpm,
                                                     double samplesPerBeat,
                                                     bool hostPlaying,
                                                     uint32_t baseSeed) noexcept
{
    if (! hostPlaying || bpm <= 0.0 || samplesPerBeat <= 0.0)
    {
        if (gridActive)
        {
            slices.abortCapture();
            gridActive = false;
            gridSlot = -1;
            gridCapturing.store (false, std::memory_order_relaxed);
        }

        gridLastPpq = -1.0;
        return;
    }

    const auto ppqEnd = ppqPosition + static_cast<double> (numSamples) / samplesPerBeat;
    const auto expectedAdvance = static_cast<double> (numSamples) / samplesPerBeat;
    const auto previousGridPpq = gridLastPpq;
    gridLastPpq = ppqEnd;

    if (gridActive
        && previousGridPpq >= 0.0
        && std::abs (ppqPosition - previousGridPpq) > expectedAdvance * 2.0 + 0.01)
    {
        // Host jump or loop. Never splice discontinuous audio into one cell.
        slices.abortCapture();
        gridActive = false;
        gridSlot = -1;
        gridCapturing.store (false, std::memory_order_relaxed);
    }

    const auto gridBeats = juce::jmax (0.25,
                                       params::gridDivisionInBars (rawChoice (apvts, params::id::gridDivision))
                                           * 4.0);

    const auto appendRange = [this, &input, blockStartFrame] (int fromSample, int toSample)
    {
        if (! gridActive || toSample <= fromSample)
            return;

        const auto absoluteStart = blockStartFrame + fromSample;
        const auto absoluteEnd = blockStartFrame + toSample;

        if (gridWriteFrame < absoluteStart)
        {
            slices.appendCaptureFromArchive (archive,
                                             gridWriteFrame,
                                             static_cast<int> (absoluteEnd - gridWriteFrame));
        }
        else
        {
            const auto sourceOffset = juce::jmax (fromSample,
                                                  static_cast<int> (gridWriteFrame - blockStartFrame));
            if (toSample > sourceOffset)
                slices.appendCaptureFromBuffer (input, sourceOffset, toSample - sourceOffset);
        }

        gridWriteFrame = absoluteEnd;
    };

    const auto finishCell = [this, blockStartFrame] (int offset)
    {
        if (! gridActive)
            return;

        slices.finishCapture (blockStartFrame + offset);
        latestCapturedSlot.store (gridSlot, std::memory_order_relaxed);
        capturedSliceCount.fetch_add (1, std::memory_order_relaxed);
        gridActive = false;
        gridSlot = -1;
        gridCapturing.store (false, std::memory_order_relaxed);
    };

    const auto startCell = [this, &appendRange, blockStartFrame, numSamples, baseSeed] (int offset,
                                                                                       int64_t cellIndex)
    {
        const auto startFrame = blockStartFrame + offset;
        const auto cellSeed = baseSeed ^ static_cast<uint32_t> (startFrame * 2654435761ull);
        int slot = -1;

        if (! slices.beginCapture (startFrame,
                                   cellSeed,
                                   playback.getSlotsInUse(),
                                   slot))
            return false;

        gridSlot = slot;
        gridCellIndex = cellIndex;
        gridActive = true;
        gridWriteFrame = startFrame;
        gridCapturing.store (true, std::memory_order_relaxed);
        return true;
    };

    if (gridActive)
    {
        const auto boundaryPpq = static_cast<double> (gridCellIndex + 1) * gridBeats;

        if (boundaryPpq < ppqPosition - 1.0e-6)
        {
            // Transport jumped or looped past the expected boundary. Drop the
            // incomplete cell and wait for the next clean boundary.
            slices.abortCapture();
            gridActive = false;
            gridSlot = -1;
            gridLastPpq = -1.0;
            gridCapturing.store (false, std::memory_order_relaxed);
        }
        else if (boundaryPpq <= ppqEnd + 1.0e-6)
        {
            auto offset = juce::roundToInt ((boundaryPpq - ppqPosition) * samplesPerBeat);
            offset = juce::jlimit (0, numSamples, offset);

            appendRange (0, offset);
            finishCell (offset);

            const auto nextCell = gridCellIndex + 1;
            if (startCell (offset, nextCell))
                appendRange (offset, numSamples);

            return;
        }
        else
        {
            appendRange (0, numSamples);
            return;
        }
    }

    auto nextCellIndex = static_cast<int64_t> (std::floor (ppqPosition / gridBeats));
    auto nextBoundary = static_cast<double> (nextCellIndex) * gridBeats;

    if (nextBoundary < ppqPosition - 1.0e-6)
    {
        ++nextCellIndex;
        nextBoundary = static_cast<double> (nextCellIndex) * gridBeats;
    }

    auto offset = juce::roundToInt ((nextBoundary - ppqPosition) * samplesPerBeat);

    if (offset < 0)
        offset = 0;
    if (offset > numSamples)
        return;

    if (startCell (offset, nextCellIndex))
        appendRange (offset, numSamples);
}

void ACNACaptureAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", 1, nullptr);
    state.setProperty ("preparedHistorySeconds", preparedHistorySeconds, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ACNACaptureAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.isValid())
                apvts.replaceState (tree);
        }
    }
}

bool ACNACaptureAudioProcessor::exportSourceRange (const juce::File& destination, juce::String& errorMessage)
{
    int64_t start = 0;
    int64_t length = 0;
    getSourceRange (start, length);
    return exportRange (destination, start, length, errorMessage);
}

bool ACNACaptureAudioProcessor::captureExportSnapshot (int64_t startFrame,
                                                        int64_t lengthInFrames,
                                                        juce::AudioBuffer<float>& snapshot,
                                                        juce::String& errorMessage)
{
    if (archive.getAvailableFrames() <= 0 || lengthInFrames <= 0)
    {
        errorMessage = "Nothing has been captured yet.";
        return false;
    }

    startFrame = juce::jmax (startFrame, archive.getOldestFrame());
    const auto endFrame = juce::jmin (startFrame + lengthInFrames, archive.getWriteFrame());
    lengthInFrames = endFrame - startFrame;

    if (lengthInFrames <= 0)
    {
        errorMessage = "The selected range contains no captured audio.";
        return false;
    }

    if (lengthInFrames > std::numeric_limits<int>::max())
    {
        errorMessage = "The selected range is too long to export.";
        return false;
    }

    exporting.store (true, std::memory_order_release);

    // Give the audio thread a chance to observe the freeze request and finish
    // any block that had already started. Once frozen, this thread is the only
    // reader of the archive.
    auto framesBefore = archive.getWriteFrame();
    for (int attempt = 0; attempt < 24; ++attempt)
    {
        juce::Thread::sleep (5);
        const auto framesNow = archive.getWriteFrame();
        if (! archive.isWriting() && framesNow == framesBefore)
            break;
        framesBefore = framesNow;
    }

    if (archive.isWriting())
    {
        exporting.store (false, std::memory_order_release);
        errorMessage = "The audio engine did not stop in time. Try Freeze, then export again.";
        return false;
    }

    try
    {
        snapshot.setSize (2, static_cast<int> (lengthInFrames), false, true, false);
        snapshot.clear();
    }
    catch (const std::bad_alloc&)
    {
        exporting.store (false, std::memory_order_release);
        errorMessage = "Not enough memory to snapshot the export range.";
        return false;
    }

    if (! archive.copyRangeToBuffer (startFrame, static_cast<int> (lengthInFrames), snapshot))
    {
        exporting.store (false, std::memory_order_release);
        errorMessage = "The selected range is no longer in the rolling archive.";
        return false;
    }

    exporting.store (false, std::memory_order_release);
    errorMessage.clear();
    return true;
}

bool ACNACaptureAudioProcessor::exportRange (const juce::File& destination,
                                             int64_t startFrame,
                                             int64_t lengthInFrames,
                                             juce::String& errorMessage)
{
    const juce::ScopedLock lock (exportLock);

    juce::AudioBuffer<float> snapshot;
    if (! captureExportSnapshot (startFrame, lengthInFrames, snapshot, errorMessage))
        return false;

    return writeWavFile (destination, snapshot, preparedSampleRate, errorMessage);
}

bool ACNACaptureAudioProcessor::beginExportSourceRange (
    const juce::File& destination,
    std::function<void (bool, juce::String)> completion)
{
    int64_t startFrame = 0;
    int64_t lengthInFrames = 0;
    getSourceRange (startFrame, lengthInFrames);

    auto snapshot = std::make_shared<juce::AudioBuffer<float>>();
    juce::String error;

    {
        const juce::ScopedLock lock (exportLock);
        if (! captureExportSnapshot (startFrame, lengthInFrames, *snapshot, error))
        {
            if (completion)
                completion (false, error);
            return false;
        }
    }

    const auto sampleRate = preparedSampleRate;
    auto callback = completion;

    const auto launched = juce::Thread::launch (
        [snapshot, destination, sampleRate, callback = std::move (callback)]
        {
            juce::String writeError;
            const auto success = writeWavFile (destination, *snapshot, sampleRate, writeError);

            if (callback)
            {
                juce::MessageManager::callAsync (
                    [callback, success, writeError]
                    {
                        callback (success, writeError);
                    });
            }
        });

    if (! launched)
    {
        if (completion)
            completion (false, "Could not start the export thread.");
        return false;
    }

    return true;
}
} // namespace acna

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new acna::ACNACaptureAudioProcessor();
}

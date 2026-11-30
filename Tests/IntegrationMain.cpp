#include "TestHarness.h"

#include "PluginProcessor.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_events/juce_events.h>

#include <cmath>

namespace
{
struct FakePlayHead final : juce::AudioPlayHead
{
    PositionInfo positionInfo;

    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override { return positionInfo; }
};

void setParameter (acna::ACNACaptureAudioProcessor& processor, const char* id, float value)
{
    if (auto* parameter = processor.getValueTreeState().getParameter (id))
    {
        const auto& range = parameter->getNormalisableRange();
        parameter->setValueNotifyingHost (range.convertTo0to1 (value));
    }
}

void processBlocks (acna::ACNACaptureAudioProcessor& processor,
                    int blockSize,
                    double sampleRate,
                    double seconds,
                    bool sine,
                    float& peak)
{
    const auto totalFrames = static_cast<int> (seconds * sampleRate);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int start = 0; start < totalFrames; start += blockSize)
    {
        const auto count = juce::jmin (blockSize, totalFrames - start);
        buffer.clear();

        for (int i = 0; i < count; ++i)
        {
            float value = 0.0f;
            if (sine)
            {
                const auto t = static_cast<double> (start + i) / sampleRate;
                value = 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * t));
            }

            buffer.setSample (0, i, value);
            buffer.setSample (1, i, value);
        }

        processor.processBlock (buffer, midi);
        peak = juce::jmax (peak, buffer.getMagnitude (0, 0, count));
        peak = juce::jmax (peak, buffer.getMagnitude (1, 0, count));
    }
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    std::cout << "ACNA CAPTURE integration tests" << std::endl;

    acna::ACNACaptureAudioProcessor processor;

    setParameter (processor, acna::params::id::historySeconds, 30.0f);
    setParameter (processor, acna::params::id::sensitivity, 90.0f);
    setParameter (processor, acna::params::id::minPhraseMs, 80.0f);
    setParameter (processor, acna::params::id::preRollMs, 20.0f);
    setParameter (processor, acna::params::id::silenceMs, 100.0f);
    setParameter (processor, acna::params::id::autoplay, 1.0f);
    setParameter (processor, acna::params::id::shuffleMode, 0.0f);
    setParameter (processor, acna::params::id::shuffleDivision, 0.0f);
    setParameter (processor, acna::params::id::shuffleProbability, 100.0f);
    setParameter (processor, acna::params::id::tempoBpm, 120.0f);
    setParameter (processor, acna::params::id::mixDry, 0.0f);
    setParameter (processor, acna::params::id::mixWet, 100.0f);
    setParameter (processor, acna::params::id::mixOutput, 0.0f);
    setParameter (processor, acna::params::id::fxTape, 0.0f);
    setParameter (processor, acna::params::id::fxSpace, 0.0f);
    setParameter (processor, acna::params::id::fxSuspend, 0.0f);
    setParameter (processor, acna::params::id::fxHalo, 0.0f);
    setParameter (processor, acna::params::id::fxDuck, 0.0f);

    for (int layer = 1; layer < acna::params::numLayers; ++layer)
        setParameter (processor, acna::params::layerID (layer, "enabled").toRawUTF8(), 0.0f);

    processor.prepareToPlay (44100.0, 512);

    float peak = 0.0f;
    processBlocks (processor, 512, 44100.0, 1.2, true, peak);
    const auto capturedAfterInput = processor.getCapturedSliceCount();
    processBlocks (processor, 512, 44100.0, 2.0, false, peak);

    // The phrase only closes after the silence hold, so no slice exists during
    // the sustained input itself.
    EXPECT (capturedAfterInput == 0);
    EXPECT_GT (processor.getArchive().getAvailableFrames(), 0);
    EXPECT_GT (processor.getCapturedSliceCount(), 0);
    EXPECT_GT (peak, 0.001f);

    juce::MemoryBlock state;
    processor.getStateInformation (state);
    EXPECT_GT (static_cast<int> (state.getSize()), 100);

    acna::ACNACaptureAudioProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    if (auto* sensitivity = restored.getValueTreeState().getRawParameterValue (acna::params::id::sensitivity))
        EXPECT_NEAR (sensitivity->load(), 90.0f, 0.1f);

    // Randomisation respects locks and keeps the residual Original weight sane.
    setParameter (processor, acna::params::treatmentID (0, "weight").toRawUTF8(), 20.0f);
    setParameter (processor, acna::params::treatmentID (0, "lock").toRawUTF8(), 1.0f);
    setParameter (processor, acna::params::treatmentID (1, "weight").toRawUTF8(), 15.0f);
    setParameter (processor, acna::params::treatmentID (2, "weight").toRawUTF8(), 10.0f);
    processor.randomizeTreatments();

    float totalWeight = 0.0f;
    if (auto* lockedWeight = processor.getValueTreeState().getRawParameterValue (
            acna::params::treatmentID (0, "weight").toRawUTF8()))
        EXPECT_NEAR (lockedWeight->load(), 20.0f, 0.1f);

    for (int i = 0; i < 6; ++i)
        if (auto* weight = processor.getValueTreeState().getRawParameterValue (
                acna::params::treatmentID (i, "weight").toRawUTF8()))
            totalWeight += weight->load();

    EXPECT (totalWeight <= 85.5f);

    const auto exportFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getNonexistentChildFile ("acna_capture_test", ".wav", false);
    juce::String exportError;
    EXPECT_TRUE (processor.exportSourceRange (exportFile, exportError));
    EXPECT_TRUE (exportFile.existsAsFile());
    EXPECT_GT (static_cast<int> (exportFile.getSize()), 1000);
    exportFile.deleteFile();

    // Grid capture: with a host clock at 120 BPM and a one-beat grid, a 1.5 s
    // sine burst should produce at least two complete aligned cells.
    processor.requestClear();
    {
        juce::AudioBuffer<float> silence (2, 512);
        silence.clear();
        juce::MidiBuffer midi;
        processor.processBlock (silence, midi);
    }

    setParameter (processor, acna::params::id::captureMode, 1.0f);
    setParameter (processor, acna::params::id::gridDivision, 0.0f);
    setParameter (processor, acna::params::id::tempoSync, 1.0f);

    FakePlayHead playHead;
    playHead.positionInfo.setBpm (120.0);
    playHead.positionInfo.setIsPlaying (true);
    processor.setPlayHead (&playHead);

    {
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        auto ppq = 0.0;
        const auto ppqPerBlock = 512.0 * 120.0 / (60.0 * 44100.0);
        const auto blocks = static_cast<int> (1.5 * 44100.0 / 512.0);

        for (int block = 0; block < blocks; ++block)
        {
            buffer.clear();
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const auto t = (static_cast<double> (block) * 512.0 + i) / 44100.0;
                const auto value = 0.5f * static_cast<float> (
                    std::sin (juce::MathConstants<double>::twoPi * 440.0 * t));
                buffer.setSample (0, i, value);
                buffer.setSample (1, i, value);
            }

            playHead.positionInfo.setPpqPosition (ppq);
            processor.processBlock (buffer, midi);
            ppq += ppqPerBlock;
        }
    }

    EXPECT_GT (processor.getCapturedSliceCount(), 1);
    processor.setPlayHead (nullptr);

    processor.releaseResources();

    std::cout << "captured=" << processor.getCapturedSliceCount()
              << " peak=" << peak
              << " assertions=" << test::assertionCount
              << " failures=" << test::failureCount << std::endl;

    return test::failureCount == 0 ? 0 : 1;
}

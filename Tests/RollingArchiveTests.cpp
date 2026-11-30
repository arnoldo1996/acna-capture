#include "TestHarness.h"

#include "DSP/RollingArchive.h"

#include <juce_audio_basics/juce_audio_basics.h>

void runRollingArchiveTests()
{
    acna::RollingArchive archive;
    EXPECT_TRUE (archive.prepare (1000.0, 2, 30.0));
    EXPECT_TRUE (archive.isPrepared());
    EXPECT (archive.getCapacityFrames() == 600000);
    EXPECT (archive.getActiveHistoryFrames() == 30000);
    EXPECT_NEAR (archive.getEffectiveHistorySeconds(), 30.0, 0.01);
    EXPECT_NEAR (archive.getAllocatedHistorySeconds(), 600.0, 0.01);

    juce::AudioBuffer<float> block (2, 500);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* samples = block.getWritePointer (ch);
        for (int i = 0; i < block.getNumSamples(); ++i)
            samples[i] = ch == 0 ? 0.25f : -0.5f;
    }

    for (int i = 0; i < 60; ++i)
        archive.write (block, block.getNumSamples());

    EXPECT (archive.getTotalFrames() == 30000);
    EXPECT (archive.getAvailableFrames() == 30000);
    EXPECT_NEAR (archive.readSample (0, 0), 0.25f, 1.0e-6f);
    EXPECT_NEAR (archive.readSample (1, 29999), -0.5f, 1.0e-6f);

    // Write past the capacity and verify the oldest data moved.
    for (int i = 0; i < 5; ++i)
        archive.write (block, block.getNumSamples());

    EXPECT (archive.getTotalFrames() == 32500);
    EXPECT (archive.getOldestFrame() == 2500);
    EXPECT_NEAR (archive.readSample (0, 2499), 0.0f, 1.0e-6f);
    EXPECT_NEAR (archive.readSample (0, 2500), 0.25f, 1.0e-6f);

    const auto peak = archive.getPeakForFrame (5000);
    EXPECT_GT (peak, 0.2f);

    // The allocation is the 10-minute ceiling; the exposed history window can
    // grow and shrink live without losing the retained audio.
    archive.setHistorySeconds (60.0);
    EXPECT (archive.getAvailableFrames() == 32500);
    EXPECT (archive.getOldestFrame() == 0);
    EXPECT_NEAR (archive.readSample (0, 0), 0.25f, 1.0e-6f);

    archive.setHistorySeconds (30.0);
    EXPECT (archive.getAvailableFrames() == 30000);
    EXPECT (archive.getOldestFrame() == 2500);
    EXPECT_NEAR (archive.readSample (0, 2499), 0.0f, 1.0e-6f);

    // Exercise a ring position above 2^31 / peakBins. The bin interpolation
    // must use 64-bit intermediates or it corrupts memory in the UI thread.
    archive.setHistorySeconds (600.0);
    for (int i = 0; i < 800; ++i)
        archive.write (block, block.getNumSamples());

    EXPECT (archive.getTotalFrames() > 400000);
    EXPECT_GT (archive.getPeakForFrame (350000), 0.2f);

    archive.setFrozen (true);
    const auto frozenFrames = archive.getTotalFrames();
    archive.write (block, block.getNumSamples());
    EXPECT (archive.getTotalFrames() == frozenFrames);
    EXPECT_FALSE (archive.isWriting());

    juce::AudioBuffer<float> copy (2, 1000);
    EXPECT_TRUE (archive.copyRangeToBuffer (archive.getOldestFrame(), 1000, copy));
    EXPECT_NEAR (copy.getSample (0, 0), 0.25f, 1.0e-6f);
    EXPECT_NEAR (copy.getSample (1, 999), -0.5f, 1.0e-6f);

    EXPECT_FALSE (archive.copyRangeToBuffer (archive.getOldestFrame() - 1, 1000, copy));
    EXPECT_FALSE (archive.copyRangeToBuffer (archive.getOldestFrame(), 31000, copy));

    archive.reset();
    EXPECT (archive.getTotalFrames() == 0);
    EXPECT (archive.getAvailableFrames() == 0);
    EXPECT_FALSE (archive.isFrozen());
}

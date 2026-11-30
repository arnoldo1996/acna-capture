#include "TestHarness.h"

#include "DSP/RollingArchive.h"
#include "DSP/SlicePool.h"

#include <juce_audio_basics/juce_audio_basics.h>

void runSlicePoolTests()
{
    constexpr double sampleRate = 8000.0;

    acna::RollingArchive archive;
    EXPECT_TRUE (archive.prepare (sampleRate, 2, 30.0));

    juce::AudioBuffer<float> block (2, 16000);
    for (int i = 0; i < block.getNumSamples(); ++i)
    {
        block.setSample (0, i, 0.25f);
        block.setSample (1, i, -0.25f);
    }
    archive.write (block, block.getNumSamples());

    acna::SlicePool pool;
    EXPECT_TRUE (pool.prepare (sampleRate, 2));
    EXPECT (pool.getMaxSliceFrames() > 0);

    EXPECT (pool.findFreeSlot (0xffffu) == -1);

    const auto maskBefore = pool.getActiveMask();
    EXPECT (maskBefore == 0);

    int slot = -1;
    EXPECT_TRUE (pool.capture (archive, 2000, 4000, 0xabcdef01u, maskBefore, slot));
    EXPECT (slot >= 0);

    const auto info = pool.getInfo (slot);
    EXPECT_TRUE (info.active);
    EXPECT (info.length == 4000);
    EXPECT (info.sourceStart == 2000);
    EXPECT (info.seed == 0xabcdef01u);
    EXPECT_NEAR (pool.readSample (slot, 0, 0), 0.25f, 1.0e-6f);
    EXPECT_NEAR (pool.readSample (slot, 1, 3999), -0.25f, 1.0e-6f);
    EXPECT_NEAR (pool.readSample (slot, 0, 4000), 0.0f, 1.0e-6f);

    pool.setTreatment (slot, 3);
    EXPECT (pool.getInfo (slot).treatment == 3);

    EXPECT (pool.getActiveMask() == (1u << slot));
    EXPECT (pool.findFreeSlot (pool.getActiveMask()) != slot);

    // Incremental capture: same result without a long audio-thread copy.
    int pendingSlot = -1;
    EXPECT_TRUE (pool.beginCapture (5000, 77u, pool.getActiveMask(), pendingSlot));
    EXPECT_TRUE (pool.hasPendingCapture());
    EXPECT_TRUE (pool.appendCaptureFromArchive (archive, 5000, 1000));

    juce::AudioBuffer<float> tail (2, 500);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < tail.getNumSamples(); ++i)
            tail.setSample (ch, i, ch == 0 ? 0.5f : -0.5f);
    EXPECT_TRUE (pool.appendCaptureFromBuffer (tail, 0, tail.getNumSamples()));
    pool.finishCapture (6500);

    EXPECT_FALSE (pool.hasPendingCapture());
    const auto pendingInfo = pool.getInfo (pendingSlot);
    EXPECT_TRUE (pendingInfo.active);
    EXPECT (pendingInfo.length == 1500);
    EXPECT_NEAR (pool.readSample (pendingSlot, 0, 0), 0.25f, 1.0e-6f);
    EXPECT_NEAR (pool.readSample (pendingSlot, 0, 1200), 0.5f, 1.0e-6f);

    pool.clearSlot (slot);
    pool.clearSlot (pendingSlot);
    EXPECT (pool.getActiveMask() == 0);

    EXPECT_FALSE (pool.capture (archive, 100, 999999, 1, 0, slot));
}

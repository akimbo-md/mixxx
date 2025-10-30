#include <gtest/gtest.h>

#include "analyzer/beatphasecorrector.h"
#include "track/beats.h"

using namespace mixxx;

TEST(BeatPhaseCorrectorTest, PlaceholderNoOp) {
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    const auto sampleRate = audio::SampleRate(48000);
    const auto bpm = Bpm(125.0);
    const auto firstBeat = audio::FramePos(0);
    auto pBeats = Beats::fromConstTempo(sampleRate, firstBeat, bpm);
    ASSERT_NE(nullptr, pBeats);
    BeatDetectionSettings dummy(nullptr);
    const auto result = BeatPhaseCorrector::Run(pBeats, bpm.value(), sampleRate, dummy);
    EXPECT_FALSE(result.applied);
#endif
}



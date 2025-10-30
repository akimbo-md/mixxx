#include <gtest/gtest.h>

#include "analyzer/beatphasecorrector.h"
#include "analyzer/feature/envelopecache.h"
#include "track/beats.h"

using namespace mixxx;

TEST(BeatPhaseCorrectorTest, PlaceholderNoOp) {
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    const auto sampleRate = audio::SampleRate(48000);
    const auto bpm = Bpm(125.0);
    const auto firstBeat = audio::FramePos(0);
    auto pBeats = Beats::fromConstTempo(sampleRate, firstBeat, bpm);
    ASSERT_NE(nullptr, pBeats);
    EnvelopeCache env;
    // Minimal envelope: zeros
    for (int i = 0; i < 48000; ++i) env.append(0.0f);
    BeatPhasePrefs prefs; // defaults enabled/threshold
    const auto result = BeatPhaseCorrector::Run(env, pBeats, bpm.value(), sampleRate, prefs);
    // With zero envelopes, no shift should be applied
    EXPECT_FALSE(result.applied);
#endif
}

TEST(EnvelopeCacheTest, SeparatesBands) {
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    EnvelopeCache env(256);
    const double sr = 48000.0;
    const double durSec = 1.0;
    const int n = static_cast<int>(durSec * sr);
    // Alternate 10ms low (100 Hz) burst then 10ms mid-high (1500 Hz) burst
    int segment = static_cast<int>(0.01 * sr);
    double phaseLow = 0.0, phaseMid = 0.0;
    for (int i = 0; i < n; ++i) {
        int seg = (i / segment) % 2;
        float s = 0.0f;
        if (seg == 0) {
            s = static_cast<float>(0.8 * std::sin(2 * M_PI * 100.0 * (i / sr)));
        } else {
            s = static_cast<float>(0.8 * std::sin(2 * M_PI * 1500.0 * (i / sr)));
        }
        env.append(s);
    }
    // Sample near 0.05s (low burst) and 0.06s (mid burst)
    EXPECT_GT(env.lowAt(0.05, sr), env.midhiAt(0.05, sr));
    EXPECT_GT(env.midhiAt(0.06, sr), env.lowAt(0.06, sr));
#endif
}



#include <gtest/gtest.h>

#include "analyzer/beatphasecorrector.h"
#include "analyzer/feature/envelopecache.h"
#include "analyzer/feature/sectionscorer.h"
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

#if MIXXX_DOWNBEAT_PHASE_CORRECTION
// Synthetic helper: fill EnvelopeCache with pulse pattern
void fillGroove(EnvelopeCache& env, double sr, double bpm, int nBeats, float shift=0.0f, bool noisyMid=false) {
    const double Tb = 60.0 / bpm;
    const double hopSec = double(env.hopSize()) / sr;
    int nSamples = int(nBeats * Tb * sr);
    for (int i = 0; i < nSamples; ++i) {
        double t = double(i)/sr;
        // Base: pulse at every Tb (strong on even beats)
        int beatIdx = int(std::floor((t/Tb)-shift+0.5));
        float base = 0.f;
        float hat = 0.f;
        if (((t/Tb)-shift)-beatIdx < 0.03) base = 1.0f; // tight kick
        if (std::fmod((t/Tb)-shift,1.0) > 0.45 && std::fmod((t/Tb)-shift,1.0)<0.55) hat = 0.3f; // hat
        // Optionally: random noise in mid for mid-track
        float s = base;
        if (noisyMid && t > Tb*8 && t < Tb*(nBeats-8)) s += float(rand())/float(RAND_MAX)*0.7f;
        env.append(s+hat);
    }
}

TEST(BeatPhaseCorrectorIntegration, KickOnDownbeatsNoShift) {
    const auto sampleRate = audio::SampleRate(48000);
    const double bpm = 128.0;
    EnvelopeCache env(256);
    fillGroove(env, sampleRate.value(), bpm, 32);
    SectionScorer scorer(env, sampleRate.value(), bpm);
    auto pBeats = Beats::fromConstTempo(sampleRate, audio::FramePos(0), Bpm(bpm));
    BeatPhasePrefs prefs;
    prefs.threshold = 0.20; // lower for this synthetic
    auto result = BeatPhaseCorrector::Run(env, scorer, pBeats, bpm, sampleRate, prefs);
    EXPECT_TRUE(result.confidence > 0.20);
    EXPECT_NEAR(result.phaseBeats, 0.0, 0.02);
}

TEST(BeatPhaseCorrectorIntegration, KickShiftedByHalf) {
    const auto sampleRate = audio::SampleRate(48000);
    const double bpm = 128.0;
    EnvelopeCache env(256);
    fillGroove(env, sampleRate.value(), bpm, 32, 0.5f/*shift*/);
    SectionScorer scorer(env, sampleRate.value(), bpm);
    auto pBeats = Beats::fromConstTempo(sampleRate, audio::FramePos(0), Bpm(bpm));
    BeatPhasePrefs prefs;
    prefs.threshold = 0.20;
    auto result = BeatPhaseCorrector::Run(env, scorer, pBeats, bpm, sampleRate, prefs);
    EXPECT_TRUE(result.confidence > 0.20);
    EXPECT_NEAR(std::fabs(result.phaseBeats), 0.5, 0.02);
}

TEST(BeatPhaseCorrectorIntegration, NoisyBreakdownSteadyIntroOutro) {
    const auto sampleRate = audio::SampleRate(48000);
    double bpm = 128.0;
    EnvelopeCache env(256);
    fillGroove(env, sampleRate.value(), bpm, 32, 0.5f, true/*noisy mid*/);
    SectionScorer scorer(env, sampleRate.value(), bpm);
    auto pBeats = Beats::fromConstTempo(sampleRate, audio::FramePos(0), Bpm(bpm));
    BeatPhasePrefs prefs;
    prefs.threshold = 0.10; // lower, to catch corrections with partial coverage
    auto result = BeatPhaseCorrector::Run(env, scorer, pBeats, bpm, sampleRate, prefs);
    // Should prioritize clean intro/outro = correct phase
    EXPECT_TRUE(result.confidence > 0.10);
    EXPECT_NEAR(std::fabs(result.phaseBeats), 0.5, 0.15);
}
#endif



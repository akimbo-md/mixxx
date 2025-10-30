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
    for (int i = 0; i < 48000; ++i) env.append(0.0f);
    BeatPhasePrefs prefs;
    const auto result = BeatPhaseCorrector::Run(env, pBeats, bpm.value(), sampleRate, prefs);
    EXPECT_FALSE(result.applied);
#endif
}

TEST(EnvelopeCacheTest, SeparatesBands) {
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    EnvelopeCache env(256);
    const double sr = 48000.0;
    const double durSec = 1.0;
    const int n = static_cast<int>(durSec * sr);
    int segment = static_cast<int>(0.01 * sr);
    for (int i = 0; i < n; ++i) {
        int seg = (i / segment) % 2;
        float s = 0.0f;
        if (seg == 0) s = static_cast<float>(0.8 * std::sin(2 * M_PI * 100.0 * (i / sr)));
        else          s = static_cast<float>(0.8 * std::sin(2 * M_PI * 1500.0 * (i / sr)));
        env.append(s);
    }
    EXPECT_GT(env.lowAt(0.05, sr), env.midhiAt(0.05, sr));
    EXPECT_GT(env.midhiAt(0.06, sr), env.lowAt(0.06, sr));
#endif
}

#if MIXXX_DOWNBEAT_PHASE_CORRECTION
static void synthGroove(EnvelopeCache& env, double sr, double bpm, int nBeats, double shiftBeats=0.0, bool noisyMid=false) {
    double Tb = 60.0 / bpm;
    int nSamp = int(nBeats*Tb*sr);
    for (int i=0;i<nSamp;++i){
        double t = i/sr; double beatp = (t/Tb)-shiftBeats;
        float s=0.f; if (std::fmod(beatp,1.0) < 0.03) s += 1.0f; // kick
        if (noisyMid && t> (8*Tb) && t<(nBeats-8)*Tb) s += float(rand())/float(RAND_MAX)*0.7f;
        env.append(s);
    }
}
#endif

TEST(BeatPhaseCorrectorIntegration, MicroTempoMisSetPrefersScale) {
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    const auto sr = audio::SampleRate(48000);
    double bpmTrue = 128.3; // slightly off
    double bpmAssume = 128.0;
    EnvelopeCache env(256);
    synthGroove(env, sr.value(), bpmTrue, 64);
    auto pBeats = Beats::fromConstTempo(sr, audio::FramePos(0), Bpm(bpmAssume));
    SectionScorer scorer(env, sr.value(), bpmAssume);
    BeatPhasePrefs prefs; prefs.threshold = 0.05;
    auto res = BeatPhaseCorrector::Run(env, scorer, pBeats, bpmAssume, sr, prefs);
    EXPECT_TRUE(res.confidence >= 0.05);
    EXPECT_NEAR(res.scale, 0.995, 0.01);
#endif
}

TEST(BeatPhaseCorrectorIntegration, HalfBeatShiftChoosesHalf) {
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    const auto sr = audio::SampleRate(48000);
    double bpm = 128.0;
    EnvelopeCache env(256);
    synthGroove(env, sr.value(), bpm, 64, 0.5);
    auto pBeats = Beats::fromConstTempo(sr, audio::FramePos(0), Bpm(bpm));
    SectionScorer scorer(env, sr.value(), bpm);
    BeatPhasePrefs prefs; prefs.threshold = 0.05;
    auto res = BeatPhaseCorrector::Run(env, scorer, pBeats, bpm, sr, prefs);
    EXPECT_TRUE(res.confidence >= 0.05);
    EXPECT_NEAR(std::fabs(res.phaseBeats), 0.5, 0.05);
#endif
}

TEST(BeatPhaseCorrectorIntegration, IntroAnchoredBias) {
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    const auto sr = audio::SampleRate(48000);
    double bpm = 128.0;
    EnvelopeCache env(256);
    synthGroove(env, sr.value(), bpm, 64, 0.5, true);
    auto pBeats = Beats::fromConstTempo(sr, audio::FramePos(0), Bpm(bpm));
    SectionScorer scorer(env, sr.value(), bpm);
    BeatPhasePrefs prefs; prefs.threshold = 0.05;
    BeatPhaseCorrector::IntroRange intro{0.0, 10.0};
    auto res = BeatPhaseCorrector::Run(env, scorer, pBeats, bpm, sr, prefs, intro);
    EXPECT_TRUE(res.confidence >= 0.05);
    EXPECT_NEAR(std::fabs(res.phaseBeats), 0.5, 0.15);
#endif
}



#pragma once

#include "track/beats.h"
#include "analyzer/feature/envelopecache.h"
#include "analyzer/beatphaseprefs.h"
#include <optional>

class SectionScorer;

class BeatPhaseCorrector final {
  public:
    struct Result {
        bool applied{false};
        double phaseBeats{0.0};
        double confidence{0.0};
        double scale{1.0};
    };

    struct IntroRange {
        double t0{0.0};
        double t1{0.0};
    };

    static Result Run(
            const EnvelopeCache& env,
            const mixxx::BeatsPointer& beats,
            double bpm,
            mixxx::audio::SampleRate sampleRate,
            const BeatPhasePrefs& prefs);

    static Result Run(
            const EnvelopeCache& env,
            const SectionScorer& scorer,
            const mixxx::BeatsPointer& beats,
            double bpm,
            mixxx::audio::SampleRate sampleRate,
            const BeatPhasePrefs& prefs,
            std::optional<IntroRange> intro = std::nullopt);
};



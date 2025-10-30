#pragma once

#include "track/beats.h"
#include "analyzer/feature/envelopecache.h"
#include "analyzer/beatphaseprefs.h"

class BeatPhaseCorrector final {
  public:
    struct Result {
        bool applied{false};
        double phaseBeats{0.0};
        double confidence{0.0};
    };

    static Result Run(
            const EnvelopeCache& env,
            const mixxx::BeatsPointer& beats,
            double bpm,
            mixxx::audio::SampleRate sampleRate,
            const BeatPhasePrefs& prefs);
};



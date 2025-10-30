#pragma once

#include "track/beats.h"
#include "analyzer/feature/envelopecache.h"
#include "audio/types.h"

struct BeatPhasePrefs {
    bool enabled{true};
    double threshold{0.40};
    int bpmMin{100};
    int bpmMax{150};
};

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



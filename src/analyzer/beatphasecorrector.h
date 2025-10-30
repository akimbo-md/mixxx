#pragma once

#include "track/beats.h"
#include "preferences/beatdetectionsettings.h"
#include "audio/types.h"

class BeatPhaseCorrector final {
  public:
    struct Result {
        bool applied{false};
        double phaseBeats{0.0};
        double confidence{0.0};
    };

    static Result Run(
            const mixxx::BeatsPointer& beats,
            double bpm,
            mixxx::audio::SampleRate sampleRate,
            const BeatDetectionSettings& prefs);
};



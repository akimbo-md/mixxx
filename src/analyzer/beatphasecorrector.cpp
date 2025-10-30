#include "analyzer/beatphasecorrector.h"

#if MIXXX_DOWNBEAT_PHASE_CORRECTION

BeatPhaseCorrector::Result BeatPhaseCorrector::Run(
        const mixxx::BeatsPointer& /*beats*/,
        double /*bpm*/,
        mixxx::audio::SampleRate /*sampleRate*/,
        const BeatDetectionSettings& /*prefs*/) {
    // Placeholder: no change
    return {};
}

#endif



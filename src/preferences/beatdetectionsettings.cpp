#include "preferences/beatdetectionsettings.h"
#include "analyzer/beatphaseprefs.h"

BeatPhasePrefs BeatDetectionSettings::toBeatPhasePrefs() const {
    BeatPhasePrefs p;
    p.enabled = getDownbeatPhaseCorrectionEnabled();
    p.threshold = getDownbeatPhaseThreshold();
    p.bpmMin = getDownbeatPhaseBpmMin();
    p.bpmMax = getDownbeatPhaseBpmMax();
    return p;
}

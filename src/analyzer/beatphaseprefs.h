#pragma once
#include <cstdint>

// Lightweight config struct for phase correction; no analyzer deps here.
struct BeatPhasePrefs {
    bool   enabled{true};
    double threshold{0.40}; // normalized improvement threshold
    int    bpmMin{100};
    int    bpmMax{150};
};

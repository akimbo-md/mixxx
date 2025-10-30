Hook Points & Plan

- Analyzer hook: `src/analyzer/analyzerbeats.cpp: void AnalyzerBeats::storeResults(TrackPointer pTrack)`.
  - After:
    - `BeatFactory::makePreferredBeats(...)` returns `pBeats`.
  - Before:
    - `pTrack->trySetBeats(pBeats)` persists updates.
  - Action:
    - If prefs enabled and BPM in range, call `BeatPhaseCorrector::Run(...)` and, if applied, shift with `pBeats->tryTranslateBeats(±0.5/±1.0)`.

- Shifting API:
  - `src/track/beats.h`: `std::optional<BeatsPointer> tryTranslateBeats(double xBeats)`, `tryTranslate(FrameDiff_t)`.

- Sub-version tagging:
  - Append `phase_corrected=1;phase_confidence=NN` to `beats_sub_version` when applied.

- Preferences plumbing:
  - Add keys to `BeatDetectionSettings` under `[BPM]` and a checkbox + advanced fields in `DlgPrefBeats`.

- Build flag:
  - CMake option `MIXXX_DOWNBEAT_PHASE_CORRECTION` and `target_compile_definitions(mixxx-lib ...)`.

- Scoring (parity method):
  - Compute envelopes with `EnvelopeCache` (low 30–150 Hz, mid-high 700–4000 Hz).
  - For φ ∈ {0, ±0.5, ±1.0} beats, at each beat time t+φ·T compute r = low/(low+midhi).
  - Score S(φ) = |meanEven(r) − meanOdd(r)| / sdAll(r). Apply shift if |φ|∈{0.5,1.0} and S(φ)−S(0) ≥ threshold.


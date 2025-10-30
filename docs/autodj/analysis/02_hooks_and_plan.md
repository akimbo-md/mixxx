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
  - Prefer passing extra `phase_*` key/value into `BeatFactory::getPreferredSubVersion(...)` (e.g., `phase_corrected=1`, `phase_confidence=0.87`).
  - If not convenient in v1, skip tagging and add later.

- Preferences plumbing:
  - Add keys to `BeatDetectionSettings` under `[BPM]` and a checkbox + advanced fields in `DlgPrefBeats`.

- Build flag:
  - CMake option `MIXXX_DOWNBEAT_PHASE_CORRECTION` and `target_compile_definitions(mixxx-lib ...)`.


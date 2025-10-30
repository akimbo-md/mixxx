Test Pointers

- Unit tests to mimic: `src/test/beatstest.cpp` (Beats iteration, BPM queries, serialization) and `src/test/beatmaptest.cpp`.
- New skeleton: `src/test/beatphasecorrector_test.cpp` — construct a simple constant-tempo `Beats`, call `BeatPhaseCorrector::Run(...)`, expect `applied == false` (placeholder behavior).
- Add later: integration test to run `AnalyzerBeats` with QM on a short fixture, then run the corrector and verify `tryTranslateBeats(±0.5)` effect on first beat and round-trip serialization.


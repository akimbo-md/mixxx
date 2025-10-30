Test Pointers

- Unit tests to mimic: `src/test/beatstest.cpp` (Beats iteration, BPM queries, serialization) and `src/test/beatmaptest.cpp`.
- New skeleton: `src/test/beatphasecorrector_test.cpp` — construct a simple constant-tempo `Beats`, call `BeatPhaseCorrector::Run(...)`, expect `applied == false` (placeholder behavior).
- EnvelopeCache test: feed alternating low and mid-high bursts; assert low>mid on kicks and mid>low on snares.
- Corrector test: build 120 BPM beats, synthesize envelopes with true downbeat at +1 beat; expect applied, phaseBeats≈+1, confidence≥threshold.
- Optional integration: run `AnalyzerBeats` with a short percussive fixture and verify shift and persistence.


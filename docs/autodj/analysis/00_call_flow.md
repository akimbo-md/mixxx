Call Flow Overview

- Player loads track → `TrackAnalysisScheduler` enqueues analysis.
- `AnalyzerThread` builds analyzers (Waveform, Gain, EBU, Beats, Key, Silence), opens `SoundSource`, and streams PCM chunks.
- Beats: `AnalyzerBeats` selects QM plugin → `AnalyzerQueenMaryBeats` outputs beat positions or constant BPM.
- Grid creation: `AnalyzerBeats::storeResults` calls `BeatFactory::makePreferredBeats` (fixed-tempo optional), producing `Beats`.
- Phase correction hook: Run `BeatPhaseCorrector` after grid creation, before `Track::trySetBeats`.
- Persistence: `Track::trySetBeats` triggers DAO write of `beats_version`, `beats_sub_version`, and `beats` blob.


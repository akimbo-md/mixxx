- src/analyzer/analyzerthread.cpp — Orchestrates analyzer execution in a worker thread; opens audio, streams chunks, finalizes and stores results.
  - Key APIs: doRun(), analyzeAudioSource(const mixxx::AudioSourcePointer&)
  - Calls / Called by: Calls each Analyzer’s initialize/processSamples/storeResults; driven by TrackAnalysisScheduler.
  - Prefs/Config: UserSettings passed to analyzers.
  - Notes: Multithreaded; stereo proxy for odd channel counts.

- src/analyzer/analyzerbeats.cpp — Beats/BPM orchestrator; selects QM plugin; applies prefs; creates beat grids and stores to `Track`.
  - Key APIs: initialize(...), processSamples(...), storeResults(TrackPointer)
  - Calls / Called by: Uses AnalyzerQueenMaryBeats, BeatFactory, BeatUtils.
  - Prefs/Config: BPM enabled, Fixed tempo, Fast analysis, Reanalyze.
  - Notes: Hook `BeatPhaseCorrector` here.

- src/analyzer/plugins/analyzerqueenmarybeats.{h,cpp} — QM-DSP beat tracker integration.
  - Key APIs: initialize, processSamples, finalize, getBeats()
  - Calls / Called by: Uses DetectionFunction; called by AnalyzerBeats.
  - Notes: Downmix/overlap helper.

- src/track/beatfactory.{h,cpp} — Builds `Beats` (BeatGrid/BeatMap) and phase-adjusts via `BeatUtils`.
  - Key APIs: makePreferredBeats(...), getPreferred(Sub)Version(...)
  - Calls / Called by: Called by AnalyzerBeats::storeResults.
  - Notes: Accepts extra sub-version info for metadata tagging.

- src/track/beatutils.{h,cpp} — Phase alignment and constant-region detection utilities.
  - Key APIs: adjustPhase(...)
  - Calls / Called by: Used by BeatFactory.
  - Notes: Reusable for downbeat alignment.

- src/track/beats.{h,cpp} — Beat model, mutation, serialization.
  - Key APIs: tryTranslateBeats(double), tryTranslate(FrameDiff), fromConstTempo, fromBeatPositions, toByteArray
  - Calls / Called by: Used by Track, DAO, analyzer.
  - Notes: Shifting helpers we’ll call.

- src/library/dao/trackdao.cpp — Persists beats to DB columns and loads them.
  - Key APIs: bindTrackLibraryValues(...), setTrackBeats(...)
  - Calls / Called by: TrackCollection save/load.
  - Notes: Uses beats_version/sub_version BLOB.

- res/schema.xml — DB schema and migrations (beats columns, bpm_lock, track_analysis table).

- src/preferences/beatdetectionsettings.h — Beat prefs definitions and helpers.
  - Key APIs: get/set for BPM detection, Fixed tempo, Fast analysis.

- src/preferences/dialog/dlgprefbeats.{ui,cpp} — UI for beat detection settings.
  - Key APIs: slotApply() writes prefs; plugin selection.

- src/library/autodj/autodjprocessor.{h,cpp} — Auto DJ transitions; future phrase integration.


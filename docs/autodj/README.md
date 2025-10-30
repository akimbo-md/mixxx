Auto-DJ Plan Overview

We will enhance Mixxx’s analysis with a post-analysis downbeat/phase correction step layered on top of the Queen Mary (QM-DSP) beat detection. The corrector will detect downbeat phase (kick alignment) and, when confident, shift the grid by ±1/2 or ±1 beat. This will be controllable via preferences and encoded into the beatgrid sub-version metadata.

Near-term goals (phase):
- Add a license-friendly BeatPhaseCorrector that runs after QM and before persistence.
- Use existing `Beats::tryTranslateBeats` to apply ±0.5/±1 shifts only when confidence is high.
- Provide preferences: enable flag, confidence threshold, and a BPM range to reduce false positives.

Later (phrase-aware Auto DJ):
- Add phrase/structure detection (intros, drops, buildups, outros) and confidence.
- Feed phrase data to Auto DJ for phrase-aware transitions and hotcue strategies.

Constraints:
- Focus on Mixxx 2.6 code paths.
- Avoid third-party/vendor edits; use existing analyzer hooks, prefs, and DAO.
- Persist metadata using current DB schema; annotate via beatgrid sub-version where possible.


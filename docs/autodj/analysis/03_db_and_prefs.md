DB & Prefs Wiring

- DB columns (table `Library`):
  - `beats` (BLOB), `beats_version` (TEXT), `beats_sub_version` (TEXT), `bpm_lock` (INTEGER)
  - Handled in `src/library/dao/trackdao.cpp` (`bindTrackLibraryValues`, `setTrackBeats`).
  - Schema/migrations in `res/schema.xml` (rev 17 adds beats_sub_version and bpm_lock).

- Persistence path:
  - Analyzer sets beats via `Track::trySetBeats` → DAO writes version/sub-version/blob → loaded via `Beats::fromByteArray`.

- Sub-version tagging:
  - Encode `phase_corrected=1` and `phase_confidence=0.xx` in `beats_sub_version` (no migration needed).

- Preferences (under `[BPM]`):
  - `DownbeatPhaseCorrectionEnabled` (bool, default true)
  - `DownbeatPhaseThreshold` (double, default 0.40)
  - `DownbeatPhaseBpmMin` (int, default 100)
  - `DownbeatPhaseBpmMax` (int, default 150)
  - Getters/setters in `src/preferences/beatdetectionsettings.h`; UI in `src/preferences/dialog/dlgprefbeatsdlg.ui`/`.cpp`.


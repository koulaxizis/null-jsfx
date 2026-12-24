### 2026-12-24 — tests — The weekly REAPER round can pause (first pause 2026-12-28 to 2027-01-03)
- **Why:** Christos asked on 2026-12-24 that the weekly round not run from 2026-12-28 to 2027-01-03, even with the scheduled task installed, and resume on 2027-01-04.
- **Changes:** new `tests/reaper_round/weekly/pause.txt` (date ranges, inclusive); `weekly.ps1` reads it from the pack first and, inside a range, writes only a SKIPPED report ("paused from ... to ...") without touching REAPER, the downloads or the round folder. The Monday routine ends at once on those dates.
- **Files:** `tests/reaper_round/weekly/{pause.txt,weekly.ps1}`, `tests/reaper_round/README.md`; this fragment.
- **Tests:** run on Linux: `weekly.ps1` parses with PowerShell 7.4; the date check on 2026-12-29 against `pause.txt` gives True. Not run on Windows (Bible VIII C66).
- **Version:** 4.7 (no change; tooling only).

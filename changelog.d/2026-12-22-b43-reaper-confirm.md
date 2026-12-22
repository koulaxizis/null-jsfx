### 2026-12-22 — Bible — B43 confirmed in REAPER
- **Why:** the instruments fix (PR #343) was only tested outside REAPER.
- **Changes:** Bible VIII B43: the confirmation in a portable REAPER 7.86 on Christos's PC with the CI build of PR #343 (head f00f49d, `Documents\Claude-Audio\b43-confirm\results\SUMMARY.md`): the 20 instruments, Note Echo and MIDI LFO, JSFX, GFX, CLAP and VST3, at the defaults and two factory presets: a render right after, after Play and after a seek equal the clean render exactly (0, 792 comparisons; up to 1.9 before). MIDI LFO's CLAP sends one CC per LFO cycle 60 to 64 samples early in two presets (CLAP MIDI timing, stable round 1 finding 3, its own thread).
- **Files:** `NULL_JSFX_BIBLE.md`, this fragment.
- **Tests:** none changed; the REAPER run above (no silent render, 0 reruns).
- **Version:** 4.6 (no change; for 4.6.1).

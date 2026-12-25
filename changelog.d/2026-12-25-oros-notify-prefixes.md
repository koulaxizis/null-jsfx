### 2026-12-25 — CI — orOS notices start with fixed words per event
- **Why:** orOS's Automations rules match the start of a notice's text, and orOS asked for fixed openings (via the coordinator, 2026-12-25).
- **Changes:** `tools/oros_notify.py` now opens the release notice with `[NULL JSFX] Έτοιμη η έκδοση <v>` and the beta notice with `[NULL JSFX] Beta plugin <name>:` (`Beta plugins <names>:` for several); the rest of each text and the link are unchanged. II.18 names the openings.
- **Files:** `tools/oros_notify.py`, `tests/oros_notify_test.py`, `NULL_JSFX_BIBLE.md` (II.18); this fragment.
- **Tests:** `python3 tests/oros_notify_test.py` (checks both openings, one and several plugins, the cut text keeps its opening); `tools/changelog.py --check`.
- **Version:** 4.7 (no change).

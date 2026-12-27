### 2026-12-27 — Bible — 4.8 published, VI.3 row
- **Why:** Christos approved the Release run of 4.8 on 2026-12-27; it merged PR #432 and published the release at 16:33 UTC. VI.2 step 4 asks for the post-release checks and the VI.3 row.
- **Checks (run):** 20 assets on the release; the published `NULL-JSFX-Catalog.json` (version 4.8, date 2026-12-27) carries the sha256 of the 19 other assets and all match GitHub's digests; the run's `publish` and `smoke` jobs passed; `NULL-JSFX-JSFX.zip` holds 1633 files, 410 `.jsfx`, every one with the v4.8 footer; the 19 `releases/latest/download/` links of nulljsfx.tech all name assets of the release. The run needed four attempts because GitHub acquired no macOS runner for its macOS jobs three times; no code failed. The full release check (downloads, installers, F-Droid, upgrade path) runs as its own task.
- **Files:** `NULL_JSFX_BIBLE.md` (VI.3); this fragment.
- **Tests:** `python3 tools/changelog.py --check`, `python3 tests/bible_order.py`.
- **Version:** 4.8 (no change).

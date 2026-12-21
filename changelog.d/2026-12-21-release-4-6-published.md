### 2026-12-21 — Bible — 4.6 published, VI.3 row
- **Why:** Christos published 4.6 on 2026-12-21 at 08:37 UTC; VI.2 step 4 asks for the post-release checks and the VI.3 row.
- **Checks (run):** 20 assets on the release; the published `NULL-JSFX-Catalog.json` (version 4.6, date 2026-12-21) carries the sha256 of the 19 other assets and all match GitHub's digests; `hub/tests/release_smoke.sh 4.6` ok; `NULL-JSFX-JSFX.zip` holds 1053 files, 382 `.jsfx`, with the v4.6 footer; nulljsfx.tech shows v4.6 and "Released: 21/12/26", and its 19 `releases/latest/download/` links all name assets of the release; the F-Droid repo (GitHub Pages index) lists both remotes at 4.6 (40600); the release-event runs of `hub.yml` (catalog), `fdroid` and `downloads` passed. Before the release, the main run of `test.yml` hit its 30-minute job timeout once (`tests/run.sh` took 24 minutes) and passed on its re-run.
- **Files:** `NULL_JSFX_BIBLE.md` (VI.3 row 4.6), this fragment.
- **Version:** 4.6 (no change).

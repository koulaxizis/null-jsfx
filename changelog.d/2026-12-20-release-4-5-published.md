### 2026-12-20 — Bible — 4.5 published, VI.3 row
- **Why:** Christos published 4.5 on 2026-12-20 at 09:52 UTC; VI.2 step 4 asks for the post-release checks and the VI.3 row.
- **Checks (run):** 20 assets on the release; the published `NULL-JSFX-Catalog.json` (version 4.5, date 2026-12-20) carries the sha256 of the 19 other assets and all match GitHub's digests; `hub/tests/release_smoke.sh 4.5` ok; `NULL-JSFX-JSFX.zip` holds 1049 files, 380 `.jsfx`, with the v4.5 footer; nulljsfx.tech shows v4.5 and "Released: 20/12/26", and its 19 `releases/latest/download/` links all name assets of the release; the F-Droid repo (GitHub Pages index) lists both remotes at 4.5 (40500); the release-event runs of `hub.yml` (catalog) and `fdroid` passed.
- **Files:** `NULL_JSFX_BIBLE.md` (VI.3 row 4.5), this fragment.
- **Version:** 4.5 (no change).

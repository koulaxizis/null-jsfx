### 2026-12-23 — Bible — 4.7 published, VI.3 row
- **Why:** Christos published 4.7 on 2026-12-23 at 20:31 UTC; VI.2 step 4 asks for the post-release checks and the VI.3 row.
- **Checks (run):** 20 assets on the release; the published `NULL-JSFX-Catalog.json` (version 4.7, date 2026-12-23) carries the sha256 of the 19 other assets and all match GitHub's digests; `hub/tests/release_smoke.sh 4.7` ok; `NULL-JSFX-JSFX.zip` holds 1057 files, 384 `.jsfx`, every one with the v4.7 footer; nulljsfx.tech shows v4.7 and "Released: 23/12/26", and its 19 `releases/latest/download/` links all name assets of the release; the release-event runs of `hub.yml` (catalog) and `downloads` passed. The release run (51381581643) needed three attempts: GitHub cancelled its macOS jobs twice because no macOS runner was acquired.
- **Files:** `NULL_JSFX_BIBLE.md` (VI.3), this fragment.
- **Tests:** `tools/changelog.py --check`, `tests/bible_order.py`. Docs only.
- **Version:** 4.7 (no change).

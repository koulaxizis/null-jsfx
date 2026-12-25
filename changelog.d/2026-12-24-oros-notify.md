### 2026-12-24 — CI — Notices to orOS when a release is ready and when a beta plugin changes
- **Why:** Christos wants orOS Automations told when a release PR waits for his merge and when a merged PR changes a beta plugin, so he knows a listening check is due (Koulaxizis project, 2026-12-24).
- **Changes:** new workflow `oros-notify.yml` and `tools/oros_notify.py` (II.18): after a green Release run on a `release/<v>` branch with an open PR, and after a merged non-release PR that changes a beta plugin's `.jsfx`, native code or presets, it posts `{"text": "[NULL JSFX] ..."}` (Greek, with the link, at most 4 KB) to the secret `OROS_WEBHOOK_URL`; without the secret it sends nothing and stays green, and it never prints the address. New test in `test.yml` job `checks`; V.1 and V.2 rows.
- **Files:** `.github/workflows/oros-notify.yml`, `tools/oros_notify.py`, `tests/oros_notify_test.py`, `.github/workflows/test.yml`, `NULL_JSFX_BIBLE.md` (II.18, V.1, V.2); this fragment.
- **Tests:** `python3 tests/oros_notify_test.py` (paths, beta lookup, texts, 4 KB, quiet skip, a POST to a local server, the address hidden on errors); actionlint and zizmor on the workflow. No live call: the secret is not set yet.
- **Version:** 4.7 (no change).
<!-- Part VII -->
- **2026-12-24 · Notices to orOS** — NULL JSFX notifies orOS Automations of two events only, a release ready for the merge and a merged change of a beta plugin, through the secret `OROS_WEBHOOK_URL`, which Christos sets himself. (Christos, Koulaxizis project, 2026-12-24 21:18Z.)

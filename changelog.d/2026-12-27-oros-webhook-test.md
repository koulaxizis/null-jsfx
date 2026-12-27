### 2026-12-27 — CI — Hand-run ΔΟΚΙΜΗ notice to orOS
- **Why:** Christos set the secret `OROS_WEBHOOK_URL` and asked for a test of the orOS webhook without a build, beta or release; the workflow had no test mode.
- **Changes:** `oros-notify.yml` gets `workflow_dispatch` with input `webhook_test` and job `webhook-test`; `tools/oros_notify.py` gets subcommand `test` (text `[NULL JSFX] Beta ΔΟΚΙΜΗ: …` plus the run's link, so orOS's beta rule fires). II.18, V.1 and V.2 rows.
- **Files:** `.github/workflows/oros-notify.yml`, `tools/oros_notify.py`, `tests/oros_notify_test.py`, `NULL_JSFX_BIBLE.md` (II.18, V.1, V.2); this fragment.
- **Tests:** `python3 tests/oros_notify_test.py`; live run 52133770330 from the branch on 2026-12-27: HTTP 202, orOS rule "NULL JSFX: άκου στο REAPER" ran at 17:59 Athens and showed the notice.
- **Version:** none (CI only).

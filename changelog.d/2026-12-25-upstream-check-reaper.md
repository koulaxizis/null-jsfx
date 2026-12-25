### 2026-12-25 — CI — Upstream check reads REAPER's current version
- **Why:** the first run of `dependabot-gate.yml` on main (dry run, 2026-12-25) read REAPER 4.75 from reaper.fm's download page, which also names old versions for old systems.
- **Changes:** `tools/upstream_check.py` takes the highest REAPER version on the page; a self-test case for it.
- **Files:** `tools/upstream_check.py`.
- **Tests:** `python3 tools/upstream_check.py --self-test`; the workflow's dry run on this PR.
- **Version:** none.

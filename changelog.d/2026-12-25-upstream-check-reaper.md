### 2026-12-25 — CI — Dependabot config accepted; upstream check reads REAPER's current version
- **Why:** Dependabot's own check rejected `.github/dependabot.yml` on main ("semver-major-days is not supported for the package ecosystem github-actions"), a red check on every PR; and the first run of `dependabot-gate.yml` on main (dry run, 2026-12-25) read REAPER 4.75 from reaper.fm's download page, which also names old versions for old systems.
- **Changes:** the github-actions entry keeps only `default-days: 7`; `tools/upstream_check.py` takes the highest REAPER version on the page; a self-test case for it.
- **Files:** `.github/dependabot.yml`, `tools/upstream_check.py`.
- **Tests:** `python3 tools/upstream_check.py --self-test`; the workflow's dry run on this PR.
- **Version:** none.

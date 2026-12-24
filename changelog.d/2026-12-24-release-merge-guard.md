### 2026-12-24 — release process — what the owner check of publish.yml can and cannot stop
- **Why:** the Waymark project found, and PR #390 confirms (`merged_by` `koulaxizis` for a merge made by a Claude session), that Claude's sessions act on GitHub as Christos's account, so the check "merged by the owner" in `publish.yml` cannot tell their merge from his. The texts of 2026-12-24 said a Claude merge would publish nothing; that was wrong.
- **Changes:** `publish.yml`'s header and Bible R20 and VI.2 now say what the check does (it stops other accounts and bots) and that "Claude never merges a release PR" is a rule, not a lock; new open item C71 for a real lock (a protected Environment `release`, the common line the Waymark project drafts, Christos's decision after one Waymark release).
- **Files:** `.github/workflows/publish.yml` (comment only), this Bible (R20, VI.2, C71).
- **Tests:** actionlint on `publish.yml`; `tools/changelog.py --check`; read only otherwise (no behaviour changed).
- **Version:** v4.7 (no change).

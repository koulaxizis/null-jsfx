# changelog.d — changelog fragments (Bible R29)

Every pull request adds ONE file here instead of editing Part X (and the top of Part VII) of
`NULL_JSFX_BIBLE.md`. Parallel PRs then never conflict in the Bible.

Name: `YYYY-MM-DD-<slug>.md` (lowercase, digits, hyphens; the date is the heading's date),
for example `2026-12-15-changelog-fragments.md`.

Content: exactly one Part X entry in the usual format (Part X, "Format"), and optionally, after
a line that reads exactly `<!-- Part VII -->`, the Part VII decisions of the same delivery:

```
### 2026-12-15 — <area> <version or PR> — <title>
- **Why:** ...
- **Changes:** ...
- **Files:** ...
- **Tests:** ...
- **Version:** ...
<!-- Part VII -->
- **2026-12-15 · <topic>** — the decision. (Who approved it, and the source.)
```

Other Bible deltas (a rule, a V.1 row, an open item in Part VIII) are still edited in their
own Part of the Bible in the same PR.

Check: `python3 tools/changelog.py --check` (CI also runs `--check-pr origin/main`).
Fold (the release's version bump PR, Bible VI.2): `python3 tools/changelog.py --fold` appends
the entries to Part X oldest first, puts the decisions into Part VII newest first and deletes
the fragments. Until then these files are part of the Bible: read them at session start.

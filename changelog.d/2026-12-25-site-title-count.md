### 2026-12-25 — Site — The site title and the README name the live plugin count again
- **Why:** the `<title>` of `index.html` said "195 free plugins" (later set by hand to 197) and the README's first line "191 audio plugins" while the site said 196: `tools/build_site.py` rewrote only "N professional audio plugins" and "N free audio plugins", so these two counts drifted at every new plugin.
- **Changes:** `build_site.py` also rewrites "N free plugins for" and "N audio plugins for"; it now exits with an error when any count of plugins in the `<head>` of `index.html` differs from the live count, so a new wording there cannot drift silently. Regenerated `index.html` and `README.md`.
- **Files:** `tools/build_site.py`, `index.html`, `README.md`.
- **Tests:** `tools/build_site.py --check` before (out of date) and after the regeneration (up to date, 197 plugins after merging main); the new guard's pattern tried on a sample head; `tests/lint.py`; `tools/changelog.py --check`.
- **Version:** none.

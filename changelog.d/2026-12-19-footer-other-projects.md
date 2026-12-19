### 2026-12-19 — site (no version change) — Footer: «More free projects»
- **Why:** Soffitta asked (shared inbox, soffitta-20261219-integrate-nulljsfx-2) to be listed wherever Christos's other projects appear on nulljsfx.tech; the site had no such list (only `/media-kit/`). Offered as a proposal and approved by Christos on 2026-12-19 («Ναι σε όλα»).
- **Changes:** every footer gains a line «More free projects: orOS · Noxpress · Waymark · Soffitta» (useoros.online, noxpress.tech, waymarked.site, soffitta.site; new tab, a one-line `title` each; Waymark's says «in testing»). `/support/` and `/privacy/` show it in English and Greek. New class `.footer-projects` (4 px above). Bible Part V.5 "Other projects".
- **Files:** `tools/chain_pages.py` (`FOOTER`, also used by `product_pages.py` and `not_found_page.py`), `tools/build_site.py`, `index.html`, `404.html`, `media-kit/index.html`, `support/index.html`, `privacy/index.html`, `assets/css/style.css`, the regenerated plugin, chain and product pages, this Bible, this fragment.
- **Tests:** run: `tools/build_site.py` then `--check` (up to date, 190 plugins), `tools/changelog.py --check`, `tests/bible_order.py`, `tools/build_bible.py --check`; footers of the homepage (desktop and 390 px), `/support/` and a plugin page screenshotted in Chromium.
- **Version:** no change.
<!-- Part VII -->
- **2026-12-19 · Other projects in the footer** — nulljsfx.tech lists Christos's other free projects (orOS, Noxpress, Waymark, Soffitta) in every footer. (Christos, 2026-12-19, «Ναι σε όλα».)

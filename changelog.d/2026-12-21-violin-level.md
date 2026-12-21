### 2026-12-21 — Violin after 4.6 — 11 dB lower, at the suite's level (beta)
- **Why:** a render check in REAPER 7.86 (4.6 packages) measured NULL Violin at -8.2 LUFS with its defaults, about 11 LU above the suite's instrument median (about -19 LUFS). Christos chose the suite's level (decision card, 2026-12-21).
- **Changes:** the output is 11 dB lower in every form: `vol = 10 ^ ((slider13 - 11) / 20)`. The Volume slider keeps its range (-24 to +12 dB) and its default of 0. Saved projects and presets play 11 dB lower. A sound change with a reason (R17).
- **Files:** `DATA/Effects/null_jsfx/violin.jsfx`, `DATA/Effects/null_jsfx/gfx/violin_gfx.jsfx`, `native/plugins/violin/ViolinDSP.hpp`; generated `web/fx/violin.js`.
- **Tests:** JSFX vs CLAP PASS at 1e-5, GFX vs JSFX at 0, the web runtime 0 of 2 differ, `tests/run.sh` on both files 0 failed (17 presets). R17: a copy of the new file without the 11 dB matches the old one at tolerance 0, so the gain is the only change.
- **Version:** after 4.6 (beta).
<!-- Part VII -->
- **2026-12-21 · Violin level** — Christos chose «Ναι, στο επίπεδο της σουίτας» on the card: NULL Violin 11 dB lower, at the level of the suite's other instruments.

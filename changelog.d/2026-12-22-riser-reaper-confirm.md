### 2026-12-22 — Bible — Riser's start fix confirmed in REAPER (C51 closed)
- **Why:** the Riser fix (#348) was checked under ysfx, the web runtime and the CLAP only; C51 asked for the REAPER sweep of the stable round with a build that carries it.
- **Changes:** Part VIII C51 closed with the numbers: in a portable REAPER 7.86 on Christos's PC, JSFX vs CLAP and vs VST3 0 in the first 0.36 s (before 0.095 with Build Start, 0.21 with Build Middle) and 4.6e-13 after it, GFX 0, every CLAP and VST3 render equal to every other (before up to 0.0175 and 0.032), 96 renders, none silent.
- **Files:** `NULL_JSFX_BIBLE.md` (VIII C51), this fragment.
- **Tests:** `sweep.lua riser` of the stable round, run twice in two REAPER launches (results `Documents\Claude-Audio\stable-round\results\riser-fix\SUMMARY.md` on Christos's PC). No code changed.
- **Version:** 4.6 (no change; for 4.6.1).

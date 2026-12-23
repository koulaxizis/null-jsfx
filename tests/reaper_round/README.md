# REAPER round: the whole suite in a real REAPER (Windows)

The scripted "REAPER round" of the development plan (P1, 2026-12-22): every plugin in JSFX, GFX, CLAP and VST3 in a
portable REAPER, compared form against form and render against render. It runs on a Windows PC with REAPER installed,
never inside the user's own REAPER, and is not part of CI.

## Layout of a round folder (`<ROUND>`, e.g. `Documents\Claude-Audio\stable-round`)

- `harness\` = this folder; `harness\seed\` holds the portable REAPER's `reaper.ini` (replace `<ROUND>` with the round
  folder) and `Scripts\__startup.lua`, which runs a case only when REAPER's resource path ends in `stable-round\portable`.
- `template\`: a copy of the installed REAPER program without `reaper-install.ini`, plus `seed\`, plus the packages under
  test: `Effects\null_jsfx` (with `gfx`), `Scripts\null_jsfx`, the REAPER `.ini` presets; `plugins\VST3` and
  `plugins\CLAP` beside it.
- `portable\`: a fresh `robocopy /MIR` of `template\` for every case (`run.ps1`), started with `-cfgfile -newinst
  -nosplash -new`; only that process is ended.
- `results\`: `src\` (`make_src.py`, `make_vocal.py`), `fxnames.txt` (`probe.lua`), `sweep\<plugin>\`, `sweep.csv`,
  `partb\`, `logs\`, `SUMMARY.md`.

## Steps

1. `run.ps1 probe probe.lua` lists the NULL JSFX FX names REAPER sees (`results\fxnames.txt`).
2. `python -I make_src.py <ROUND>\results\src` and `make_vocal.py` write the inputs.
3. Part A: `sweep_all.ps1 list-priority.txt`, then `list-rest.txt`: per plugin `sweep.lua` (defaults and the first two
   factory presets; one track per form; renders s1 clean, s2 again, s3 after Play 0-6 s, s4 after a seek while playing),
   `silent_check.py` (a fully silent render while another step is not: run again), `analyse.py` (rows of `sweep.csv`).
4. Part B: `run.ps1 <case> partb.lua <c48|c49|c38|c43>`, then `partb_analyse.py`.
5. `python -I summarize.py <ROUND>\results > results\sweep-tables.md`; `where.py a.wav b.wav` finds where two renders part.

## Pass rule

GFX = JSFX exactly; CLAP and VST3 within 1e-5 of the JSFX (exceptions as in `tests/compare_args.txt`); s2-s4 equal s1
(native 1e-5), except plugins whose state is meant to carry (`CARRY` in `analyse.py`: reported, not failed); no NaN or inf.
Record the mtimes of `%APPDATA%\REAPER` before and after: the user's REAPER must stay untouched.

A preset is loaded `M.PRESET_WAIT` (0.5 s, `lib.lua`) after the JSFX was added: REAPER 7.86 corrupts its heap on a
preset load into a JSFX it is still starting (crash thread, 2026-12-22: 0 crashes in 10 runs with the wait).

Round 1 (2026-12-22, main b1d0de5), round 2 (2026-12-22, main 0ee19a8, 191 of 191 pass) and round 3 (2026-12-23,
main b6742ca, 191 of 191 pass, every row as round 2, no crash): Bible Part X and Part
VIII; results stay on the PC.

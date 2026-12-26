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

1. `run.ps1 probe probe.lua` lists the NULL JSFX FX names REAPER sees (`results\fxnames.txt`). A fresh portable REAPER
   first scans every VST3 and CLAP, so `run.ps1` waits up to `-start` seconds (180) for it to start; the weekly round
   gives the probe 300 s and 3 tries and copies its plugin scan into the template. `sweep_all.ps1` refuses to start
   without `fxnames.txt`, and a case whose files are missing ends with FAILED in its log (`lib.lua` `M.need`) instead
   of a ReaScript error dialog.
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

## Weekly round (2026-12-24)

The same round every week on Christos's PC, unattended (Bible Part 0, light routines; V.1 "REAPER round"):

1. Sunday 20:00 UTC, Actions `reaper-weekly.yml`: the artifact `NULL-JSFX-REAPER-Weekly` = this folder of main
   (`harness\`, with `beta.txt` made from `tools/site_content.json`), `cloud\` (`weekly/cloud_render.py`: every stereo
   effect at its defaults through the JSFX in ysfx on `make_src.py`'s input plus 3 s), `plugins.tsv` and `changed.txt`
   (`weekly/pack_lists.py`: the plugins whose JSFX, GFX or native files changed in 8 days, the version footer left
   out), `sha.txt`. Its job `fresh` starts the "VST3 and CLAP" workflow on main when its newest successful run there is
   older than 7 days, so that a build with artifacts (kept 14 days) is always there.
2. Monday 02:00, the scheduled task "NULL JSFX weekly REAPER round" (`weekly/install_task.cmd`, once by double-click:
   it installs the gh CLI, asks for one GitHub sign-in and registers the task; runs as soon as possible when missed,
   may wake the PC, only while Christos is signed in to Windows) runs `%USERPROFILE%\Dev\Claude-Audio\weekly\
   bootstrap.ps1`: it downloads the newest pack and starts its `weekly/weekly.ps1`, which
   - waits up to 3 h while Christos's own REAPER is open, records `%APPDATA%\REAPER` before and after;
   - downloads the newest main build of "VST3 and CLAP" that still has its artifacts and the latest release's Sounds;
   - builds `weekly\stable-round\template\` (the installed REAPER without `reaper-install.ini`, the seed, the packages);
   - runs Part A (`sweep_all.ps1 -cloud -until`): the changed plugins first, then those measured longest ago
     (`last-measured.tsv`), for at most 6 hours; `weekly/compare_cloud.py` sets each plugin's `s1\def-jsfx.wav`
     against its cloud render (also shifted by the JSFX's pdc) before `analyse.py` deletes passing renders; then Part B
     (`weekly/partb.txt`) when less than an hour over the limit;
   - runs `weekly/shots.ps1`: `weekly/shots.lua` opens every GFX and CLAP window in turn, the script captures it
     (PrintWindow); `weekly/compare_shots.py` sets them against the last run's;
   - writes `reports\<date>\SUMMARY.md` and `status.json` (`weekly/weekly_summary.py`, against last week's) and
     `reports\latest.txt`, moves the results to `runs\<date>\`, deletes reports and runs older than 28 days.
3. Monday 09:13 Athens, a Claude routine reads `reports\latest.txt` and the report through the orOS Gate: a failure
   opens a fix thread; Christos hears only of a failure, a run missing by Tuesday, or the week's plugins to listen to
   (changed effects), play (changed instruments and MIDI effects) or look at (changed windows, `changed.png`).

Pauses: `weekly/pause.txt` lists date ranges when nothing runs (the first: 2026-12-28 to 2027-01-03, Christos's
request). `bootstrap.ps1` reads it from main (and a `pause.txt` in the weekly folder, if there is one) before it
downloads anything, `weekly.ps1` reads the pack's copy and the local one again; either writes only a SKIPPED report,
and the Monday routine stays silent. The task's Last Result is 0 for PASS and SKIPPED, 1 for FAIL and INCOMPLETE.
`tests/reaper_weekly_test.py` (CI) runs both scripts with pwsh on Linux: no function named like a program it calls
(`function Gh { & gh ... }` called itself), the pauses, the exit codes.

Verdicts in `status.json`: PASS, FAIL (a plugin failed, a planned plugin could not be run, or `%APPDATA%\REAPER`
changed), INCOMPLETE (the run stopped: `error`), SKIPPED (a pause, or Christos's REAPER stayed open). Cloud differences and changed
screenshots are reported, not failed (Bible VIII C66). The weekly folder is under `Dev`, never in Documents.

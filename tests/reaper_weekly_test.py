#!/usr/bin/env python3
"""Tests of the PowerShell half of the weekly REAPER round (tests/reaper_round/weekly, Bible V.1 "REAPER round").

1. No function of a script under tests/reaper_round has the name of a program the scripts call. PowerShell names are
   case-insensitive and a function wins over a program, so `function Gh { & gh @args }` called itself until "call
   depth overflow" (the first round on Christos's PC, 2026-12-25).
2. With pwsh on PATH (the ubuntu runners have it): bootstrap.ps1 and weekly.ps1 on Linux, the Windows paths turned
   into '/', with a fake gh: a pause (weekly/pause.txt of the pack or a pause.txt in the weekly folder) writes a
   SKIPPED report and exits 0 before anything is downloaded; a round that cannot run writes INCOMPLETE and exits 1.
   Without pwsh this part is skipped (and says so)."""

import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RR = ROOT / 'tests' / 'reaper_round'
# programs the scripts start that are not written with & in front
PROGRAMS = {'gh', 'python', 'robocopy', 'winget', 'powershell', 'pwsh', 'reaper', 'lua', 'cmd'}
fails = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails.append(what)


def name_clashes():
    scripts = sorted(RR.rglob('*.ps1')) + sorted(RR.rglob('*.cmd'))
    for p in scripts:
        s = p.read_text(encoding='utf-8', errors='replace')
        funcs = {m.lower() for m in re.findall(r'(?im)^\s*function\s+([\w-]+)', s)}
        called = {m.lower() for m in re.findall(r'&\s*([A-Za-z][\w.-]*)', s)} | PROGRAMS
        clash = sorted(funcs & called)
        check(not clash, f'{p.relative_to(ROOT)}: no function named like a program it calls {clash or ""}')


def to_linux(src, dst):
    # Windows paths to '/', but not the regex escapes \d and \s+ of the pause lines
    s = src.read_text(encoding='utf-8')
    dst.write_text(re.sub(r"\\(?!d[{\\\-']|s\+)", '/', s), encoding='utf-8')


def scenarios(pwsh):
    today = date.today().isoformat()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        fake = tmp / 'bin'
        fake.mkdir()
        gh = fake / 'gh'
        gh.write_text('#!/bin/sh\necho "fake gh $*" >> "$FAKE_GH_LOG"\nexit 1\n')
        gh.chmod(gh.stat().st_mode | stat.S_IEXEC)
        py = shutil.which('python3')
        (fake / 'python').symlink_to(py)

        def setup():
            for d in ('pack', 'base'):
                shutil.rmtree(tmp / d, ignore_errors=True)
            pack = tmp / 'pack'
            shutil.copytree(RR, pack / 'harness')
            for f in ('weekly.ps1', 'bootstrap.ps1'):
                to_linux(RR / 'weekly' / f, pack / 'harness' / 'weekly' / f)
            (pack / 'sha.txt').write_text('abcdef1234\n')
            (pack / 'plugins.tsv').write_text('tilt\tOne Slider\t0\n')
            (pack / 'changed.txt').write_text('')
            (tmp / 'base').mkdir()
            return pack, tmp / 'base'

        def run(script, args, path):
            env = dict(os.environ, PATH=path, POWERSHELL_TELEMETRY_OPTOUT='1', FAKE_GH_LOG=str(tmp / 'gh.log'))
            (tmp / 'gh.log').write_text('')
            r = subprocess.run([pwsh, '-NoProfile', '-NonInteractive', '-File', str(script)] + args, env=env,
                               capture_output=True, text=True, timeout=120, cwd=tmp)
            return r.returncode

        def status(base):
            f = base / 'reports' / today / 'status.json'
            return json.loads(f.read_text(encoding='utf-8-sig')) if f.exists() else {}

        path = f'{fake}:/usr/bin:/bin'
        pack, base = setup()
        with open(pack / 'harness' / 'weekly' / 'pause.txt', 'a') as f:
            f.write(f'{today} {today}\n')
        rc = run(pack / 'harness' / 'weekly' / 'weekly.ps1', ['-Pack', str(pack), '-Base', str(base)], path)
        st = status(base)
        check(rc == 0 and st.get('verdict') == 'SKIPPED' and 'paused' in st.get('error', ''),
              f'weekly.ps1, pause in the pack: SKIPPED, exit 0 (got {st.get("verdict")}, {rc})')
        check((tmp / 'gh.log').read_text() == '', 'weekly.ps1, pause: gh never called')

        pack, base = setup()
        (base / 'pause.txt').write_text(f'{today} {today}\n')
        rc = run(pack / 'harness' / 'weekly' / 'weekly.ps1', ['-Pack', str(pack), '-Base', str(base)], path)
        st = status(base)
        check(rc == 0 and st.get('verdict') == 'SKIPPED', f'weekly.ps1, local pause.txt: SKIPPED, exit 0 (got {st.get("verdict")}, {rc})')

        pack, base = setup()
        rc = run(pack / 'harness' / 'weekly' / 'weekly.ps1', ['-Pack', str(pack), '-Base', str(base)], path)
        st = status(base)
        check(rc == 1 and st.get('verdict') == 'INCOMPLETE' and 'call depth' not in st.get('error', ''),
              f'weekly.ps1, no REAPER: INCOMPLETE, exit 1 (got {st.get("verdict")}, {rc}, {st.get("error")})')

        # with a REAPER: GhRun reaches the gh program, whose failure stops the round, instead of calling itself
        pack, base = setup()
        exe = tmp / 'REAPER' / 'reaper.exe'
        exe.parent.mkdir(parents=True)
        exe.write_text('')
        rc = run(pack / 'harness' / 'weekly' / 'weekly.ps1', ['-Pack', str(pack), '-Base', str(base), '-Reaper', str(exe.parent)], path)
        st = status(base)
        check(rc == 1 and st.get('verdict') == 'INCOMPLETE' and st.get('error', '').startswith('gh run list')
              and 'fake gh run list -R koulaxizis/null-jsfx -w native.yml -b main -s success -L 20 --json databaseId,headSha,createdAt\n'
              == (tmp / 'gh.log').read_text(),
              f'weekly.ps1, gh fails: the gh program is called, INCOMPLETE, exit 1 (got {st.get("verdict")}, {rc}, {st.get("error")})')

        pack, base = setup()
        (base / 'pause.txt').write_text(f'# a comment\n{today} {today}\n')
        rc = run(pack / 'harness' / 'weekly' / 'bootstrap.ps1', ['-Base', str(base), '-PauseUrl', ''], path)
        st = status(base)
        check(rc == 0 and st.get('verdict') == 'SKIPPED', f'bootstrap.ps1, pause: SKIPPED, exit 0 (got {st.get("verdict")}, {rc})')
        check((tmp / 'gh.log').read_text() == '' and not (base / 'pack').exists(), 'bootstrap.ps1, pause: nothing downloaded')
        check(not (base / 'running.txt').exists(), 'bootstrap.ps1: running.txt removed')

        pack, base = setup()
        (base / 'pause.txt').write_text('2000-01-01 2000-01-07\n')
        rc = run(pack / 'harness' / 'weekly' / 'bootstrap.ps1', ['-Base', str(base), '-PauseUrl', ''], path)
        st = status(base)
        check(rc == 1 and st.get('verdict') == 'INCOMPLETE' and 'fake gh' in (tmp / 'gh.log').read_text(),
              f'bootstrap.ps1, past pause, gh fails: gh called, INCOMPLETE, exit 1 (got {st.get("verdict")}, {rc})')

        pack, base = setup()
        rc = run(pack / 'harness' / 'weekly' / 'bootstrap.ps1', ['-Base', str(base), '-PauseUrl', ''], '/usr/bin:/bin')
        st = status(base)
        check(rc == 1 and 'gh CLI' in st.get('error', ''), f'bootstrap.ps1, no gh: INCOMPLETE, exit 1 (got {st.get("verdict")}, {rc})')


def main():
    name_clashes()
    pwsh = os.environ.get('PWSH') or shutil.which('pwsh')
    if pwsh:
        scenarios(pwsh)
    else:
        print('skip PowerShell scenarios: no pwsh on PATH (set PWSH=<path> to run them)')
    if fails:
        print(f'{len(fails)} failed')
        sys.exit(1)
    print('all passed')


main()

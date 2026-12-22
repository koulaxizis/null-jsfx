# Tables for SUMMARY.md from results/sweep.csv: python -I summarize.py <results dir> > results/sweep-tables.md
import csv, sys, os, collections
RES = sys.argv[1]
rows = list(csv.DictReader(open(os.path.join(RES, 'sweep.csv'), encoding='utf-8')))
beta = set(open(os.path.join(os.path.dirname(RES), 'harness', 'beta.txt')).read().split()[1:])
by = collections.OrderedDict()
for r in rows: by.setdefault(r['plugin'], []).append(r)
def fl(x):
    try: return float(x)
    except: return float('nan')
def mx(rs, k): v = [fl(r[k]) for r in rs if r[k] not in ('', 'nan')]; return max(v) if v else float('nan')
def g(x): return '0' if x == 0 else ('-' if x != x else f'{x:.2g}')

print(f'Plugins measured: {len(by)}; rows: {len(rows)}\n')
cnt = collections.Counter()
print('| Plugin | Kind | Beta | Verdict | GFX vs JSFX (s1) | CLAP vs JSFX (s1) | VST3 vs JSFX (s1) | s2-s4 vs own s1 (max, JSFX / CLAP / VST3) | Peak dBFS (max) | Notes |')
print('|---|---|---|---|---|---|---|---|---|---|')
fails = []
for p, rs in by.items():
    v = 'FAIL' if any(r['verdict'] == 'FAIL' for r in rs) else 'REPORT' if any(r['verdict'] == 'REPORT' for r in rs) else 'PASS'
    cnt[v] += 1
    s1 = lambda f: mx([r for r in rs if r['form'] == f and r['step'] == 's1'], 'maxdiff_vs_jsfx_s1')
    st = lambda f: mx([r for r in rs if r['form'] == f and r['step'] != 's1'], 'maxdiff_vs_own_s1')
    notes = sorted({r['why'] for r in rs if r['verdict'] == 'FAIL' and r['why']})
    over = sum(int(r['samples_over_0dbfs'] or 0) for r in rs if r['step'] == 's1')
    extra = []
    if over: extra.append(f'{over} samples > 0 dBFS (s1, all forms/settings)')
    if any('silent' in r['why'] for r in rs): extra.append('silent at s1')
    nan = sum(int(r['nan_inf'] or 0) for r in rs)
    if nan: extra.append(f'{nan} NaN/inf')
    print(f"| {p} | {rs[0]['kind']} | {'beta' if p in beta else ''} | {v} | {g(s1('gfx'))} | {g(s1('clap'))} | {g(s1('vst3'))} | {g(st('jsfx'))} / {g(st('clap'))} / {g(st('vst3'))} | {mx(rs, 'peak_dbfs'):.1f} | {'; '.join(notes + extra)[:300]} |")
    if v == 'FAIL': fails.append((p, [r for r in rs if r['verdict'] == 'FAIL']))
print(f'\nTotals: {dict(cnt)}\n')
print('## Failing rows\n')
for p, rs in fails:
    print(f'- **{p}**: ' + '; '.join(f"{r['setting']}{' (' + r['preset'] + ')' if r['preset'] else ''} {r['form']} {r['step']}: {r['why']} (vs JSFX {r['maxdiff_vs_jsfx_s1']}, vs own s1 {r['maxdiff_vs_own_s1']})" for r in rs[:6]) + (f' ... ({len(rs)} rows)' if len(rs) > 6 else ''))
print('\n## B43 / C47 / B44: steps 2-4 against the clean render, per form (max over the settings)\n')
print('| Plugin | Kind | s2 JSFX/GFX/CLAP/VST3 | s3 (after Play) | s4 (after seek) |')
print('|---|---|---|---|---|')
for p, rs in by.items():
    cells = []
    for s in ('s2', 's3', 's4'):
        cells.append(' / '.join(g(mx([r for r in rs if r['form'] == f and r['step'] == s], 'maxdiff_vs_own_s1')) for f in ('jsfx', 'gfx', 'clap', 'vst3')))
    if rs[0]['kind'] in ('inst', 'midi') or any(c.replace('0', '').replace(' / ', '').strip() for c in cells):
        print(f"| {p} | {rs[0]['kind']} | " + ' | '.join(cells) + ' |')

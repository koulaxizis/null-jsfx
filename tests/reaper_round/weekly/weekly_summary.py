# Weekly round: SUMMARY.md and status.json of one run, compared with last week's status.json.
# Reads run.json (written by weekly.ps1: date, sha, REAPER version, times, the plugins planned and not reached, the
# check of the user's REAPER folder), results/sweep.csv (Part A), results/cloud.csv, results/shots/compare.csv,
# results/partb/ logs, and the pack's changed.txt and plugins.tsv (name, category, beta).
# status.json is what the Monday routine reads: verdict PASS (nothing to do), FAIL (a plugin failed or the user's
# REAPER folder changed: a fix thread), INCOMPLETE (the run could not finish) or SKIPPED; and the lists for Chris.
# python -I weekly_summary.py <run.json> <results dir> <pack dir> <report dir> [<last week's report dir>]
import csv, json, os, subprocess, sys

def rows(p):
    return list(csv.DictReader(open(p, encoding='utf-8-sig'))) if os.path.exists(p) else []

def main():
    run = json.load(open(sys.argv[1], encoding='utf-8-sig'))
    res, pack, rep = sys.argv[2:5]
    last = sys.argv[5] if len(sys.argv) > 5 else ''
    os.makedirs(rep, exist_ok=True)
    prev = {}
    if last and os.path.exists(os.path.join(last, 'status.json')):
        prev = json.load(open(os.path.join(last, 'status.json'), encoding='utf-8'))
    info = {}
    for line in open(os.path.join(pack, 'plugins.tsv'), encoding='utf-8'):
        f = line.rstrip('\n').split('\t')
        if len(f) >= 3: info[f[0]] = {'category': f[1], 'beta': f[2] == '1'}
    changed = [l.strip() for l in open(os.path.join(pack, 'changed.txt'), encoding='utf-8') if l.strip() in info] \
        if os.path.exists(os.path.join(pack, 'changed.txt')) else []

    sweep = rows(os.path.join(res, 'sweep.csv'))
    measured = sorted({r['plugin'] for r in sweep})
    failed = sorted({r['plugin'] for r in sweep if r['verdict'] == 'FAIL'})
    reported = sorted({r['plugin'] for r in sweep if r['verdict'] == 'REPORT'} - set(failed))
    cloud = rows(os.path.join(res, 'cloud.csv'))
    cloud_rep = [r for r in cloud if r['verdict'] != 'PASS']
    shots = rows(os.path.join(res, 'shots', 'compare.csv'))
    by = lambda s: [r['name'] for r in shots if r['status'] == s]
    shots_changed, shots_blank = by('changed'), by('blank')
    shots_fail = by('fail')
    missing = [p for p in run.get('planned', []) if p not in measured and p not in run.get('not_reached', [])]

    if run.get('skipped'): verdict = 'SKIPPED'
    elif run.get('error'): verdict = 'INCOMPLETE'
    elif failed or missing or not run.get('appdata_ok', False): verdict = 'FAIL'
    else: verdict = 'PASS'
    pf = set(prev.get('failed', []))
    status = {
        'date': run.get('date'), 'sha': run.get('sha'), 'reaper': run.get('reaper'), 'verdict': verdict,
        'error': run.get('error', ''), 'minutes': run.get('minutes'),
        'measured': len(measured), 'planned': len(run.get('planned', [])), 'not_reached': run.get('not_reached', []),
        'failed': failed, 'new_failures': sorted(set(failed) - pf), 'fixed_since_last': sorted((pf - set(failed)) & set(measured)),
        'reported': reported, 'missing': missing, 'appdata_ok': run.get('appdata_ok', False),
        'cloud': {'compared': len(cloud), 'pass': len(cloud) - len(cloud_rep), 'report': [r['plugin'] for r in cloud_rep]},
        'shots': {'total': len(shots), 'changed': shots_changed, 'blank': len(shots_blank), 'fail': shots_fail},
        'for_chris': {
            # a new or changed sound is judged by ear; a changed window by eye; instruments and MIDI effects by playing
            'ear': sorted(p for p in changed if info[p]['category'] not in ('Instruments', 'MIDI') and p not in failed),
            'hand': sorted(p for p in changed if info[p]['category'] in ('Instruments', 'MIDI') and p not in failed),
            'eye': shots_changed,
        },
    }
    json.dump(status, open(os.path.join(rep, 'status.json'), 'w', encoding='utf-8'), indent=1)

    L = [f"# Weekly REAPER round {status['date']}: {verdict}", '',
         f"main {status['sha']}, REAPER {status['reaper']}, {status['minutes']} min. "
         f"Part A: {len(measured)} of {status['planned']} plugins measured"
         + (f", {len(status['not_reached'])} left for next week (time limit)" if status['not_reached'] else '') + '.',
         f"The user's REAPER folder (%APPDATA%\\REAPER): {'untouched' if status['appdata_ok'] else 'CHANGED or not checked'}.", '']
    if status['error']: L += [f"**Run problem:** {status['error']}", '']
    L += ['## Verdicts', '',
          f"- Failed: {', '.join(failed) or 'none'}",
          f"- New since last week: {', '.join(status['new_failures']) or 'none'}; fixed since last week: {', '.join(status['fixed_since_last']) or 'none'}",
          f"- Reported (state meant to carry, read only): {', '.join(reported) or 'none'}",
          f"- Planned but not measured (run problem): {', '.join(missing) or 'none'}",
          f"- Cloud (REAPER JSFX vs ysfx, defaults): {status['cloud']['pass']} of {len(cloud)} within 1e-6; reported: "
          + (', '.join(f"{r['plugin']} {r['maxdiff']}{' ' + r['why'] if r['why'] else ''}" for r in cloud_rep) or 'none'),
          f"- Screenshots: {len(shots)}; changed {len(shots_changed)} ({', '.join(shots_changed) or '-'}), blank {len(shots_blank)}, "
          f"no capture {len(shots_fail)} ({', '.join(shots_fail) or '-'})", '',
          '## For Chris', '',
          f"- Listen (changed this week): {', '.join(status['for_chris']['ear']) or 'nothing'}",
          f"- Play with a controller (changed instruments and MIDI effects): {', '.join(status['for_chris']['hand']) or 'nothing'}",
          f"- Look (changed windows, changed.png): {', '.join(shots_changed) or 'nothing'}", '']
    pb = os.path.join(res, 'partb-summary.txt')
    if os.path.exists(pb): L += ['## Part B', '', '```', open(pb, encoding='utf-8', errors='replace').read().strip(), '```', '']
    if sweep:
        t = subprocess.run([sys.executable, '-I', os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'summarize.py'), res],
                           capture_output=True, text=True)
        L += ['## Part A tables', '', t.stdout.strip() or t.stderr.strip()[:2000], '']
    open(os.path.join(rep, 'SUMMARY.md'), 'w', encoding='utf-8').write('\n'.join(L) + '\n')
    print(verdict)

main()

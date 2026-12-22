# Part A analysis of one plugin's sweep renders (results/sweep/<plugin>/s1..s4/<set>-<form>.wav), appended to results/sweep.csv.
# python -I analyse.py <results dir> <plugin> [--keep]   (passing renders are deleted unless --keep)
import numpy as np, sys, os, glob, shutil, csv
SR = 48000
RES, JS = sys.argv[1], sys.argv[2]; KEEP = '--keep' in sys.argv
D = os.path.join(RES, 'sweep', JS)
TOL = {'maximizer': 3.1e-5}                     # native tolerance exceptions (tests/compare_args.txt with --tol)
ASSISTED = lambda p: p.startswith('assisted_')
# state that is meant to carry through Play and render (Bible II.1): Learn, files, @serialize, meters and analysers
CARRY = {'convolution', 'noise_reduction', 'room_tone', 'spectral_edit', 'drum_machine', 'sampler', 'riff', 'maximizer',
         'loudness_meter', 'multichannel_loudness', 'vu_meter', 'key_detect', 'feedback_finder', 'reference', 'null_test',
         'granular', 'sample_keys', 'synth'}
# the 21 effects that clear at a transport start but keep tails through a seek while playing (B42/B44)
B42 = {'assisted_comp', 'assisted_deesser', 'assisted_delay', 'assisted_eq', 'assisted_gate', 'assisted_limiter', 'assisted_reverb',
       'assisted_saturation', 'assisted_width', 'convolution', 'glitch_fx', 'harmonizer', 'maximizer', 'noise_reduction', 'null_test',
       'pitch_correction', 'reference', 'resonator', 'spectral_edit', 'step_fx', 'volume_shaper'}

def load(p):
    b = open(p, 'rb').read(); i = 12; ch = bits = 0; d = b''
    while i + 8 <= len(b):
        k = b[i:i + 4]; n = int.from_bytes(b[i + 4:i + 8], 'little')
        if k == b'fmt ': ch = int.from_bytes(b[i + 10:i + 12], 'little'); bits = int.from_bytes(b[i + 22:i + 24], 'little')
        if k == b'data': d = b[i + 8:i + 8 + n]
        i += 8 + n + (n & 1)
    assert bits == 32, (p, bits)
    return np.frombuffer(d, '<f4').reshape(-1, ch).astype(float)

def longest_zero_run(x, a, b, J=None):
    # longest run of exact zeros in all channels between a and b; with J, only where the JSFX clean render is not
    # near silence (its 64-sample peak above 1e-4), so that a native exact zero in a silent part is not a gap
    z = np.all(x[a:b] == 0, axis=1)
    if J is not None:
        e = np.abs(J[a:b]).max(axis=1); k = 64
        e = np.array([e[max(0, i - k):i + k].max() for i in range(0, len(e), 32)]).repeat(32)[:len(e)]
        z &= e > 1e-4
    z = z.astype(np.int8)
    if not z.any(): return 0
    e = np.diff(np.concatenate(([0], z, [0])))
    s, t = np.where(e == 1)[0], np.where(e == -1)[0]
    return int((t - s).max())

def events(x):
    i = np.where(x[:, 1] == 1)[0]; v = np.round(x[i, 0] * 16777216).astype(np.int64)
    return i, v

def midi_cmp(x, J):
    # the probe's events of a form against the JSFX's: same messages in the same order, and their timing
    a, va = events(J); b, vb = events(x)
    if len(va) != len(vb): return f'{len(vb)} events vs JSFX {len(va)}'
    if (va != vb).any(): return f'{int((va != vb).sum())} of {len(va)} events differ in data'
    d = b - a; k = int(np.count_nonzero(d))
    return f'same {len(va)} events; {k} at another sample (max {int(np.abs(d).max())} samples, mean {d.mean():+.2f})' if k else f'same {len(va)} events, same samples'

meta = dict(l.rstrip('\n').split('=', 1) for l in open(os.path.join(D, 'meta.txt')) if '=' in l)
kind = meta['kind']; presets = meta.get('presets', '').split('|')
pdc = dict(x.split('=') for x in meta.get('pdc', '').split() if '=' in x)
tol = TOL.get(JS, 1e-5)
carry = ASSISTED(JS) or JS in CARRY
rows = []; fails = 0
sets = sorted({os.path.basename(p).split('-')[0] for p in glob.glob(os.path.join(D, 's1', '*.wav'))})
for st in sets:
    pre = '' if st == 'def' else presets[int(st[1:]) - 1] if len(presets) >= int(st[1:]) else '?'
    ref = os.path.join(D, 's1', st + '-jsfx.wav')
    J = load(ref) if os.path.exists(ref) else None
    act = np.where(np.any(np.abs(J) > 1e-6, axis=1))[0] if J is not None else []
    a, b = (int(act[0]), int(act[-1]) + 1) if len(act) else (0, 0)
    zj = longest_zero_run(J, a, b) if J is not None and b > a else 0
    for form in ('jsfx', 'gfx', 'clap', 'vst3'):
        own = None
        for step in ('s1', 's2', 's3', 's4'):
            p = os.path.join(D, step, f'{st}-{form}.wav')
            if not os.path.exists(p):
                rows.append([JS, kind, st, pre, form, step, '', '', '', '', '', '', '', '', '', pdc.get(f'{st}-{form}', ''), 'FAIL', 'no render']); fails += 1; continue
            x = load(p)
            if step == 's1': own = x
            bad = int(np.count_nonzero(~np.isfinite(x))); xf = np.nan_to_num(x)
            why = []
            n = min(x.shape[1], J.shape[1]) if J is not None else x.shape[1]
            if J is not None and x.shape[1] != J.shape[1]: why.append(f'channels {x.shape[1]} vs JSFX {J.shape[1]}')
            dj = float(np.abs(xf[:, :n] - J[:len(xf), :n]).max()) if J is not None else float('nan')
            do = float(np.abs(xf - own).max()) if own is not None else float('nan')
            pk = float(np.abs(xf).max()); over = int(np.count_nonzero(np.abs(xf) > 1.0)); dc = float(np.abs(xf.mean(axis=0)).max())
            zr = longest_zero_run(xf, a, b, J if form != 'jsfx' else None) if b > a else 0
            v = 'PASS'
            if bad: v = 'FAIL'; why.append(f'{bad} NaN/inf')
            if step == 's1':
                if form == 'gfx' and dj != 0: v = 'FAIL'; why.append('GFX differs from the JSFX')
                if form in ('clap', 'vst3') and not dj <= tol: v = 'FAIL'; why.append(f'{form.upper()} differs from the JSFX by more than {tol:g}')
                if form in ('clap', 'vst3') and zr >= 256 and zr > zj + 64: v = 'FAIL'; why.append(f'zero run {zr} samples (JSFX {zj})')
            else:
                lim = 0 if form in ('jsfx', 'gfx') else tol
                if not do <= lim:
                    if kind in ('inst', 'midi'): v = 'REPORT' if v == 'PASS' else v; why.append(f'{step} differs from its clean render (B43: measured, not judged)')
                    elif carry: v = 'REPORT' if v == 'PASS' else v; why.append(f'{step} differs from its clean render (state meant to carry)')
                    elif step == 's4' and JS in B42: v = 'REPORT' if v == 'PASS' else v; why.append('s4 differs: tails kept through a seek while playing (B44, known)')
                    else: v = 'FAIL'; why.append(f'{step} differs from its clean render')
            if over: why.append(f'{over} samples over 0 dBFS')
            if J is not None and float(np.abs(J).max()) < 1e-6 and step == 's1' and form == 'jsfx': why.append('silent (JSFX clean render all below -120 dBFS)')
            if kind == 'midi' and J is not None and dj > 0: why.append(midi_cmp(xf, J))
            if v == 'FAIL': fails += 1
            rows.append([JS, kind, st, pre, form, step, x.shape[1], f'{dj:.3g}', f'{do:.3g}', f'{20 * np.log10(max(pk, 1e-12)):.2f}', bad, over, f'{dc:.2g}', zr, zj,
                         pdc.get(f'{st}-{form}', ''), v, '; '.join(why)])
out = os.path.join(RES, 'sweep.csv'); new = not os.path.exists(out)
with open(out, 'a', newline='', encoding='utf-8') as f:
    w = csv.writer(f)
    if new: w.writerow(['plugin', 'kind', 'setting', 'preset', 'form', 'step', 'channels', 'maxdiff_vs_jsfx_s1', 'maxdiff_vs_own_s1', 'peak_dbfs', 'nan_inf',
                        'samples_over_0dbfs', 'dc', 'longest_zero_run', 'jsfx_zero_run', 'pdc', 'verdict', 'why'])
    w.writerows(rows)
rep = sum(1 for r in rows if r[16] == 'REPORT')
print(f'{JS}: {len(rows)} rows, {fails} FAIL, {rep} REPORT')
for r in rows:
    if r[16] != 'PASS': print('  ', r[2], r[4], r[5], r[16], 'dJ', r[7], 'dOwn', r[8], r[17])
if fails == 0 and not KEEP:
    for s in ('s1', 's2', 's3', 's4'): shutil.rmtree(os.path.join(D, s), ignore_errors=True)
    shutil.rmtree(os.path.join(D, 'Media'), ignore_errors=True)

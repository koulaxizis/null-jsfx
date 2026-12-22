# Part B analysis: python -I partb_analyse.py <results dir> <case>   (c48, c49, c38, c43)
import numpy as np, sys, os, glob
SR = 48000
RES, W = sys.argv[1], sys.argv[2]; D = os.path.join(RES, 'partb', W)

def load(p):
    b = open(p, 'rb').read(); i = 12
    while i + 8 <= len(b):
        k = b[i:i + 4]; n = int.from_bytes(b[i + 4:i + 8], 'little')
        if k == b'fmt ': ch = int.from_bytes(b[i + 10:i + 12], 'little')
        if k == b'data': d = b[i + 8:i + 8 + n]
        i += 8 + n + (n & 1)
    return np.frombuffer(d, '<f4').reshape(-1, ch).astype(float)
def db(x): return 20 * np.log10(max(x, 1e-12))

def pitch(x, t0, t1, fmin=60, fmax=2000, N=1024, hop=240):
    # YIN; returns (times, MIDI pitch or nan)
    m = x[:, :2].mean(1); T = []; P = []
    L = int(SR / fmin)
    for c in range(int(t0 * SR), int(t1 * SR) - N - L, hop):
        f = m[c:c + N + L]
        if np.sqrt(np.mean(f[:N] ** 2)) < 3e-4: T.append((c + N / 2) / SR); P.append(np.nan); continue
        d = np.array([np.sum((f[:N] - f[k:k + N]) ** 2) for k in range(1, L)])
        cm = d * np.arange(1, L) / (np.cumsum(d) + 1e-30)
        lo = int(SR / fmax); i = lo
        while i < L - 2 and not (cm[i] < 0.15 and cm[i] <= cm[i + 1]): i += 1
        if i >= L - 2: i = lo + int(np.argmin(cm[lo:]))
        dd = 0
        if 1 <= i < len(cm) - 1:
            a, b, c2 = cm[i - 1], cm[i], cm[i + 1]; dd = (a - c2) / (2 * (a - 2 * b + c2) + 1e-30)
        T.append((c + N / 2) / SR); P.append(69 + 12 * np.log2(SR / (i + 1 + dd) / 440))
    return np.array(T), np.array(P)
def med(x, a, b):
    T, P = pitch(x, a, b); s = P[np.isfinite(P)]
    return float(np.median(s)) if len(s) else float('nan')
def f(v): return 'nan' if v != v else f'{v:.2f}'

if W == 'c48':
    print('C48: note A4 (69) 0.3-1.9 s, +8191 at 0.9 s, 0 at 1.5 s; A4 2.1-3.7 s, -8192 at 2.7 s, 0 at 3.3 s. Pitch = YIN median.')
    print('%-16s %-5s %8s %8s %8s %8s %8s  %s' % ('instrument', 'form', 'base', 'up', 'shift+', 'base2', 'down', 'shift-'))
    names = sorted({os.path.basename(p).rsplit('-', 1)[0] for p in glob.glob(os.path.join(D, '*-jsfx.wav'))})
    for n in names:
        res = {}
        for form in ('jsfx', 'clap', 'vst3'):
            x = load(os.path.join(D, f'{n}-{form}.wav'))
            b1, u, b2, dn = med(x, 0.5, 0.88), med(x, 1.0, 1.45), med(x, 2.3, 2.68), med(x, 2.8, 3.25)
            res[form] = (u - b1, dn - b2)
            print('%-16s %-5s %8s %8s %8s %8s %8s %8s  peak %.1f' % (n, form, f(b1), f(u), f(u - b1), f(b2), f(dn), f(dn - b2), db(np.abs(x).max())))
        j, v = res['jsfx'], res['vst3']
        ok = all((abs(a - b) < 0.15) or (a != a and b != b) for a, b in zip(j, v))
        print('   -> VST3 vs JSFX:', 'SAME' if ok else 'DIFFERENT', '| CLAP vs JSFX:', 'SAME' if all((abs(a - b) < 0.15) or (a != a and b != b) for a, b in zip(j, res['clap'])) else 'DIFFERENT')

if W == 'c49':
    for form in ('jsfx', 'clap', 'vst3'):
        k = load(os.path.join(D, f'perc-keys-{form}.wav')); z = load(os.path.join(D, f'perc-none-{form}.wav'))
        d = np.abs(k - z).max(axis=1); env = np.abs(k).max(axis=1)
        idx = np.where(d > 1e-4)[0]
        # strokes: 1 ms blocks above -40 dBFS rising 6 dB over the 10 ms before
        blk = env[:len(env) // 48 * 48].reshape(-1, 48).max(1); on = []
        for i in range(10, len(blk)):
            if blk[i] > 0.01 and blk[i] > 2 * blk[i - 10:i].max() and (not on or i - on[-1] > 40): on.append(i)
        last = on[-1] / 1000 if on else float('nan')
        loud = np.where(env > 10 ** (-60 / 20))[0]
        print(f'Percussion {form}: keys vs no keys first differs at {idx[0] / SR:.3f} s (expect >= 6.000, bar 4)' if len(idx) else f'Percussion {form}: no difference',
              f'| last stroke {last:.3f} s (expect 14.000) | above -60 dBFS until {loud[-1] / SR:.3f} s | strokes 12-14.1 s: {[round(o / 1000, 3) for o in on if 11.9 < o / 1000 < 14.2]}')
        dz = np.abs(load(os.path.join(D, f'perc-none-jsfx.wav')) - z).max()
        print(f'   no-keys {form} vs no-keys JSFX max diff {dz:.3g}')
    for pre in ('laiko', 'default'):
        for form in ('jsfx', 'clap', 'vst3'):
            x = load(os.path.join(D, f'pluck-{pre}-{form}.wav'))
            print(f'Pluck {pre:7s} {form}: peak {db(np.abs(x).max()):.2f} dBFS, chord (2.5-4.5 s) peak {db(np.abs(x[int(2.5 * SR):int(4.5 * SR)]).max()):.2f}, samples over 0 dBFS {int(np.count_nonzero(np.abs(x) > 1))}')
    for form in ('jsfx', 'clap', 'vst3'):
        x = load(os.path.join(D, f'wind-rel-{form}.wav')); o = []
        for k in range(7):
            off = 1.1 + k; T, P = pitch(x, off - 0.1, off + 0.3, N=512, hop=96)
            seg = [(round(t - off, 3), round(p, 1)) for t, p in zip(T, P) if np.isfinite(p) and t > off + 0.02]
            hi = [p for t, p in seg if p > 74 + 6]
            lvl = db(np.abs(x[int((off + 0.11) * SR):int((off + 0.15) * SR)]).max())
            o.append(f'note {k}: release pitch {seg[0][1] if seg else "-"}..{seg[-1][1] if seg else "-"}, frames above D5+6 st {len(hi)}, level 0.11-0.15 s {lvl:.1f} dBFS')
        print(f'Wind release {form}:'); [print('   ', s) for s in o]
        y = load(os.path.join(D, f'wind-b12-{form}.wav'))
        print(f'Wind Bend Range 12 {form}: base {f(med(y, 0.6, 0.95))}, +full {f(med(y, 1.2, 1.95))}, back {f(med(y, 2.2, 2.95))}, -full after +full and back {f(med(y, 3.2, 3.95))} (expect 62), '
              f'direct: base {f(med(y, 5.1, 5.45))}, -full {f(med(y, 5.7, 6.45))} (expect 62)')

if W == 'c38':
    J = load(os.path.join(D, 'a-closed', 'tilt-jsfx.wav'))
    for case in ('a-closed', 'b-open-stopped', 'b2-again', 'c-reopened'):
        p = os.path.join(D, case)
        if not os.path.isdir(p): continue
        j = load(os.path.join(p, 'tilt-jsfx.wav'))
        for form in ('gfx', 'clap', 'vst3'):
            x = load(os.path.join(p, f'tilt-{form}.wav')); d = np.abs(x - j).max(axis=1); i = np.where(d > 1e-5)[0]
            print(f'{case:15s} {form}: vs JSFX max {d.max():.3g}' + (f', differs {i[0] / SR * 1000:.2f}-{i[-1] / SR * 1000:.2f} ms ({len(i)} samples)' if len(i) else ', same'))
    if os.path.isdir(os.path.join(D, 'b-open-stopped')):
        a, b = load(os.path.join(D, 'a-closed', 'tilt-jsfx.wav')), load(os.path.join(D, 'b-open-stopped', 'tilt-jsfx.wav'))
        print(f'JSFX a vs b (0.25 vs 0.75 must differ): {np.abs(a - b).max():.3g}')

if W == 'c43':
    truth = [l.split() for l in open(os.path.join(RES, 'src', 'vocal-notes.txt'))]
    dry = load(os.path.join(RES, 'src', 'vocal.wav'))
    for mode in ('jsfx', 'clap'):
        p = os.path.join(D, mode)
        cps = [q for q in glob.glob(os.path.join(p, '*.wav')) if 'Pitch Correction' in q]
        if not cps: print(mode, 'no tuned render'); continue
        x = load(cps[0])
        print(f'C43 {mode}: tuned copy {os.path.basename(cps[0])}, peak {db(np.abs(x).max()):.1f} dBFS')
        for a, b, n, c in truth:
            a, b = float(a), float(b); m0 = med(dry, a + 0.1, b - 0.1); m1 = med(x, a + 0.15, b - 0.1)
            print(f'   note {n} sung {int(c):+d} c: dry {f(m0)} -> tuned {f(m1)} ({(m1 - int(n)) * 100:+.0f} cents from the note)')

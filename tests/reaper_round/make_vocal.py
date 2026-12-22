# A sung-like test item for C43: results/src/vocal.wav, 6 s stereo 48 kHz float. Eight notes of 0.6 s with 0.1 s gaps
# from 0.3 s, each sung off its note by a known amount (cents), vibrato 5.5 Hz +-30 cents, harmonics 1-6 with a formant-ish
# tilt, a 40 ms attack and 60 ms release, a little breath noise. The notes are written to results/src/vocal-notes.txt.
import numpy as np, sys, os
SR = 48000; out = sys.argv[1]
NOTES = [(57, 35), (60, -25), (62, 15), (64, -40), (65, 30), (64, -20), (62, 45), (60, -35)]   # MIDI note, cents off
rng = np.random.default_rng(7); N = 6 * SR; y = np.zeros(N); lines = []
for k, (n, c) in enumerate(NOTES):
    t0 = 0.3 + k * 0.7; L = int(0.6 * SR); t = np.arange(L) / SR
    f = 440 * 2 ** ((n - 69 + c / 100) / 12) * 2 ** (0.30 * np.sin(2 * np.pi * 5.5 * t) / 12)
    ph = 2 * np.pi * np.cumsum(f) / SR
    v = sum(np.sin(h * ph) / h ** 1.3 for h in range(1, 7))
    env = np.minimum(1, t / 0.04) * np.minimum(1, (0.6 - t) / 0.06)
    i = int(t0 * SR); y[i:i + L] += 0.25 * v * env + 0.003 * rng.standard_normal(L) * env
    lines.append(f'{t0:.3f} {t0 + 0.6:.3f} {n} {c}')
x = np.stack([y, y], 1).astype('<f4'); d = x.tobytes()
h = b'RIFF' + (36 + len(d)).to_bytes(4, 'little') + b'WAVEfmt ' + (16).to_bytes(4, 'little') + (3).to_bytes(2, 'little') + (2).to_bytes(2, 'little')
h += SR.to_bytes(4, 'little') + (SR * 8).to_bytes(4, 'little') + (8).to_bytes(2, 'little') + (32).to_bytes(2, 'little') + b'data' + len(d).to_bytes(4, 'little')
open(os.path.join(out, 'vocal.wav'), 'wb').write(h + d)
open(os.path.join(out, 'vocal-notes.txt'), 'w').write('\n'.join(lines) + '\n')
print('peak', np.abs(y).max())

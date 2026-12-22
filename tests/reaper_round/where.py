# where two renders differ: python -I where.py a.wav b.wav [thr]
import numpy as np, sys
def load(p):
    b = open(p, 'rb').read(); i = 12
    while i + 8 <= len(b):
        k = b[i:i + 4]; n = int.from_bytes(b[i + 4:i + 8], 'little')
        if k == b'fmt ': ch = int.from_bytes(b[i + 10:i + 12], 'little')
        if k == b'data': d = b[i + 8:i + 8 + n]
        i += 8 + n + (n & 1)
    return np.frombuffer(d, '<f4').reshape(-1, ch).astype(float)
a, b = load(sys.argv[1]), load(sys.argv[2]); thr = float(sys.argv[3]) if len(sys.argv) > 3 else 1e-5
n = min(a.shape[1], b.shape[1]); d = np.abs(a[:, :n] - b[:, :n]).max(axis=1); i = np.where(d > thr)[0]
print('channels', a.shape[1], b.shape[1], 'max', d.max(), 'samples over', thr, len(i))
if len(i):
    print('first %.5f s last %.5f s' % (i[0] / 48000, i[-1] / 48000))
    for s in range(0, len(d), 48000 // 2):
        m = d[s:s + 24000].max()
        if m > thr: print('  %.1f-%.1f s  max %.3g' % (s / 48000, (s + 24000) / 48000, m))
    for lag in range(-2048, 2049):
        x = a[max(0, lag):len(a) + min(0, lag), :n]; y = b[max(0, -lag):len(b) - max(0, lag), :n]
        if np.abs(x - y).max() < thr: print('equal at lag', lag); break

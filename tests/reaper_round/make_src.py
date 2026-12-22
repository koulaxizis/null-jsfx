# The stable round's input: results/src/src.wav (8 s stereo) and side.wav (sidechain / second input), 48 kHz 32-bit float.
# src: 0-2 s clicks every 0.25 s (L and R 1 ms apart), 2-4.5 s log sine sweep 20 Hz-20 kHz at -12 dBFS (R 90 degrees
# shifted), 4.5-6.5 s pink noise bursts 200 ms on / 200 ms off at about -12 dBFS (R another noise), 6.5-8 s silence.
# side: decaying 60 Hz tone bursts every 0.5 s at -6 dBFS with a little noise, 0-8 s.
# python -I make_src.py <out dir>
import numpy as np, sys, os
SR = 48000; out = sys.argv[1]; os.makedirs(out, exist_ok=True)
def wav(p, x):
    x = np.asarray(x, '<f4'); ch = x.shape[1]; d = x.tobytes()
    h = b'RIFF' + (36 + len(d)).to_bytes(4, 'little') + b'WAVEfmt ' + (16).to_bytes(4, 'little') + (3).to_bytes(2, 'little') + ch.to_bytes(2, 'little')
    h += SR.to_bytes(4, 'little') + (SR * 4 * ch).to_bytes(4, 'little') + (4 * ch).to_bytes(2, 'little') + (32).to_bytes(2, 'little') + b'data' + len(d).to_bytes(4, 'little')
    open(p, 'wb').write(h + d)
rng = np.random.default_rng(1234)
N = 8 * SR; x = np.zeros((N, 2))
for k in range(8):
    i = int(k * 0.25 * SR); x[i, 0] = 0.9 if k % 2 == 0 else -0.9; x[i + 48, 1] = 0.9 if k % 2 == 0 else -0.9
a, b = int(2 * SR), int(4.5 * SR); t = np.arange(b - a) / SR; T = 2.5
ph = 2 * np.pi * 20 * T / np.log(1000) * (np.exp(t / T * np.log(1000)) - 1)
fade = np.minimum(1, np.minimum(t, T - t) / 0.01)
x[a:b, 0] = 0.25 * np.sin(ph) * fade; x[a:b, 1] = 0.25 * np.cos(ph) * fade
def pink(n):
    f = np.fft.rfftfreq(n, 1 / SR); s = np.fft.rfft(rng.standard_normal(n)); s[1:] /= np.sqrt(f[1:]); s[0] = 0
    y = np.fft.irfft(s, n); return y / np.sqrt(np.mean(y ** 2)) * 0.25 * 0.5
for k in range(5):
    i = int((4.5 + k * 0.4) * SR); n = int(0.2 * SR); w = np.minimum(1, np.minimum(np.arange(n), n - 1 - np.arange(n)) / 96)
    x[i:i + n, 0] = pink(n) * w; x[i:i + n, 1] = pink(n) * w
wav(os.path.join(out, 'src.wav'), x)
y = np.zeros((N, 2)); n = int(0.3 * SR); tt = np.arange(n) / SR
burst = 0.5 * np.sin(2 * np.pi * 60 * tt) * np.exp(-tt / 0.08) + 0.02 * rng.standard_normal(n) * np.exp(-tt / 0.03)
for k in range(16):
    i = int(k * 0.5 * SR); y[i:i + n, 0] += burst; y[i:i + n, 1] += burst
wav(os.path.join(out, 'side.wav'), y)
print('peak src', np.abs(x).max(), 'side', np.abs(y).max())

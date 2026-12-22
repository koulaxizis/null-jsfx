# Exit 1 when a plugin's sweep has a render that is silent while the same setting and form is not silent in another
# step: REAPER rendered nothing that time (seen while other portable REAPERs ran on the PC), so the case runs again.
# silent_check.py <results dir> <plugin>
import sys, glob, os
import numpy as np
res, js = sys.argv[1], sys.argv[2]
def peak(p):
    raw = open(p, 'rb').read()
    # float32 WAV from REAPER: find the data chunk
    i = 12
    while i < len(raw):
        cid, n = raw[i:i+4], int.from_bytes(raw[i+4:i+8], 'little')
        if cid == b'data': return float(np.abs(np.frombuffer(raw[i+8:i+8+n], '<f4')).max(initial=0))
        i += 8 + n + (n & 1)
    return 0.0
pk = {}
for p in glob.glob(os.path.join(res, 'sweep', js, 's[1-4]', '*.wav')):
    step = os.path.basename(os.path.dirname(p)); pk.setdefault(os.path.basename(p), {})[step] = peak(p)
bad = [f"{k} {s}" for k, d in pk.items() for s, v in d.items() if v < 1e-9 and max(d.values()) > 1e-6]
if bad: print("SILENT RENDER:", ", ".join(sorted(bad))); sys.exit(1)
print("renders ok")

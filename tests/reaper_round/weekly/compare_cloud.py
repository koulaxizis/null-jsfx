# The weekly round's cloud comparison: REAPER's clean render of the JSFX at its defaults (results/sweep/<plugin>/s1/
# def-jsfx.wav) against the ysfx render of the same input made in Actions (cloud/<plugin>.wav, cloud_render.py).
# REAPER renders with the plugin's latency compensated and ysfx gives the raw output, so the cloud file is also tried
# shifted by the JSFX's pdc (meta.txt). Appends one row to results/cloud.csv. Run before analyse.py, which deletes
# passing renders. Verdict: PASS within 1e-6 (the web runtime's tolerance), otherwise REPORT: REAPER runs
# blocks of 512 and ysfx of 256, so a plugin whose sound depends on the block size differs for a known reason; a
# REPORT is read, not failed, until a few weeks show which plugins differ by design (Bible VIII).
# python -I compare_cloud.py <results dir> <cloud dir> <plugin>
import csv, os, sys
import numpy as np

TOL = 1e-6

def load(p):
    b = open(p, 'rb').read(); i = 12; ch = 0; d = b''
    while i + 8 <= len(b):
        k = b[i:i + 4]; n = int.from_bytes(b[i + 4:i + 8], 'little')
        if k == b'fmt ': ch = int.from_bytes(b[i + 10:i + 12], 'little')
        if k == b'data': d = b[i + 8:i + 8 + n]
        i += 8 + n + (n & 1)
    return np.frombuffer(d, '<f4').reshape(-1, ch).astype(float)

def pdc(meta):
    try:
        for line in open(meta):
            if line.startswith('pdc='):
                for kv in line[4:].split():
                    k, _, v = kv.partition('=')
                    if k == 'def-jsfx': return int(float(v))
    except (OSError, ValueError):
        pass
    return 0

def diff(a, b, shift):
    if shift: b = np.vstack([b[shift:], np.zeros((shift, b.shape[1]))])
    n = min(len(a), len(b)); ch = min(a.shape[1], b.shape[1])
    if n == 0: return float('inf'), 0
    d = np.abs(a[:n, :ch] - b[:n, :ch]).max(axis=1)
    m = float(d.max()); first = int(np.argmax(d > TOL)) if m > TOL else -1
    return m, first

def main():
    res, cloud, js = sys.argv[1:4]
    out = os.path.join(res, 'cloud.csv'); new = not os.path.exists(out)
    row = {'plugin': js, 'verdict': '', 'maxdiff': '', 'shift': '', 'first_sample': '', 'why': ''}
    c = os.path.join(cloud, js + '.wav'); r = os.path.join(res, 'sweep', js, 's1', 'def-jsfx.wav')
    if not os.path.exists(c):
        print('no cloud render'); return
    if not os.path.exists(r):
        row.update(verdict='REPORT', why='no REAPER render s1/def-jsfx.wav')
    else:
        a, b = load(r), load(c)
        if not np.isfinite(a).all() or not np.isfinite(b).all():
            row.update(verdict='REPORT', why='NaN or inf')
        else:
            best = min(((diff(a, b, s), s) for s in sorted({0, pdc(os.path.join(res, 'sweep', js, 'meta.txt'))})), key=lambda x: x[0][0])
            (m, first), s = best
            row.update(verdict='PASS' if m <= TOL else 'REPORT', maxdiff=f'{m:.3g}', shift=s, first_sample=first if first >= 0 else '')
    with open(out, 'a', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=list(row)); new and w.writeheader(); w.writerow(row)
    print(f"cloud {row['verdict']} {row['maxdiff']} {row['why']}".strip())

main()

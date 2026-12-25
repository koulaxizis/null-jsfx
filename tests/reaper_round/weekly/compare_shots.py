# Weekly round: this week's UI screenshots (results/shots/<plugin>-<form>.png, shots.ps1) against last week's.
# A shot is "same" when the size is equal and at most 0.5 % of the pixels differ by more than 24 of 255 in a channel
# (meters and animated displays move a little between two openings); otherwise "changed". Writes shots/compare.csv and
# shots/changed.png (up to 24 changed shots, last week left, this week right) for the summary.
# python -I compare_shots.py <this week's shots dir> [<last week's shots dir>]
import csv, os, sys
import numpy as np
from PIL import Image

PIX, FRAC, W = 24, 0.005, 360

def main():
    cur = sys.argv[1]; old = sys.argv[2] if len(sys.argv) > 2 and os.path.isdir(sys.argv[2]) else None
    status = {}
    if os.path.exists(os.path.join(cur, 'shots.csv')):
        for r in csv.DictReader(open(os.path.join(cur, 'shots.csv'), encoding='utf-8-sig')):
            status[r['name']] = r['status']
    rows, pairs = [], []
    for name in sorted(status):
        st = status[name]; row = {'name': name, 'status': st, 'changed_fraction': ''}
        p = os.path.join(cur, name + '.png')
        if st == 'ok' and os.path.exists(p):
            q = os.path.join(old, name + '.png') if old else ''
            if not q or not os.path.exists(q): row['status'] = 'new'
            else:
                a = np.asarray(Image.open(p).convert('RGB'), dtype=int); b = np.asarray(Image.open(q).convert('RGB'), dtype=int)
                if a.shape != b.shape: row.update(status='changed', changed_fraction='size')
                else:
                    f = float((np.abs(a - b).max(axis=2) > PIX).mean()); row['changed_fraction'] = f'{f:.4f}'
                    row['status'] = 'changed' if f > FRAC else 'same'
                if row['status'] == 'changed': pairs.append((q, p))
        rows.append(row)
    with open(os.path.join(cur, 'compare.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=['name', 'status', 'changed_fraction']); w.writeheader(); w.writerows(rows)
    if pairs:
        ims = []
        for q, p in pairs[:24]:
            a, b = Image.open(q).convert('RGB'), Image.open(p).convert('RGB')
            s = W / max(a.width, b.width); a = a.resize((int(a.width * s), max(1, int(a.height * s))))
            b = b.resize((int(b.width * s), max(1, int(b.height * s))))
            ims.append((a, b))
        H = sum(max(a.height, b.height) + 8 for a, b in ims)
        sheet = Image.new('RGB', (2 * W + 8, H), (12, 12, 14)); y = 0
        for a, b in ims:
            sheet.paste(a, (0, y)); sheet.paste(b, (W + 8, y)); y += max(a.height, b.height) + 8
        sheet.save(os.path.join(cur, 'changed.png'))
    n = {}
    for r in rows: n[r['status']] = n.get(r['status'], 0) + 1
    print('shots', ', '.join(f'{k} {v}' for k, v in sorted(n.items())) or 'none')

main()

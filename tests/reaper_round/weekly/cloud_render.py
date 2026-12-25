#!/usr/bin/env python3
# The weekly REAPER round's cloud renders (Actions, Linux): every stereo effect (2 inputs, 2 outputs, no MIDI, not an
# instrument or MIDI effect) at its defaults through the real JSFX in ysfx (tools/demo_render), on the round's input
# (make_src.py's src.wav) plus 3 s of silence, so the file lines up with the round's clean render s1 (0-11 s).
# Written as cloud/<plugin>.wav (48 kHz 32-bit float) and cloud/index.txt (the plugins rendered).
# The PC's compare_cloud.py sets them against REAPER's JSFX render of the same input (README.md, "Weekly round").
# python3 -I cloud_render.py <demo_render exe> <src.wav> <plugins dir> <out dir>
import os, re, subprocess, sys

SR, TAIL = 48000, 3

def read_wav(p):
    b = open(p, 'rb').read(); i = 12; ch = 0; d = b''
    while i + 8 <= len(b):
        k = b[i:i + 4]; n = int.from_bytes(b[i + 4:i + 8], 'little')
        if k == b'fmt ': ch = int.from_bytes(b[i + 10:i + 12], 'little')
        if k == b'data': d = b[i + 8:i + 8 + n]
        i += 8 + n + (n & 1)
    assert ch == 2, (p, ch)
    return d

def write_wav(p, d):
    h = b'RIFF' + (36 + len(d)).to_bytes(4, 'little') + b'WAVEfmt ' + (16).to_bytes(4, 'little') + (3).to_bytes(2, 'little')
    h += (2).to_bytes(2, 'little') + SR.to_bytes(4, 'little') + (SR * 8).to_bytes(4, 'little') + (8).to_bytes(2, 'little')
    h += (32).to_bytes(2, 'little') + b'data' + len(d).to_bytes(4, 'little')
    open(p, 'wb').write(h + d)

def eligible(path):
    # the same reading of the file as sweep.lua (pins, MIDI, category)
    pins_in = pins_out = 0; midi = False; cat = ''
    for line in open(path, encoding='utf-8', errors='replace'):
        if line.startswith('//category:'): cat = line.split(':', 1)[1].strip()
        if line.startswith('in_pin:') and not line.startswith('in_pin:none'): pins_in += 1
        if line.startswith('out_pin:') and not line.startswith('out_pin:none'): pins_out += 1
        if 'midirecv' in line: midi = True
    # no pin lines = REAPER's default stereo in and out
    if pins_in == 0 and pins_out == 0: pins_in = pins_out = 2
    return cat not in ('Instruments', 'MIDI') and not midi and pins_in == 2 and pins_out == 2

def main():
    exe, src, plugins, out = sys.argv[1:5]
    os.makedirs(out, exist_ok=True)
    data = read_wav(src) + bytes(TAIL * SR * 8)
    done, bad = [], []
    for f in sorted(os.listdir(plugins)):
        if not f.endswith('.jsfx') or not re.fullmatch(r'[a-z0-9_]+\.jsfx', f): continue
        js = f[:-5]
        if not eligible(os.path.join(plugins, f)): continue
        r = subprocess.run([exe, os.path.join(plugins, f), str(SR)], input=data, capture_output=True, timeout=300)
        if r.returncode != 0 or len(r.stdout) != len(data):
            bad.append(f'{js}: exit {r.returncode}, {len(r.stdout)} of {len(data)} bytes, {r.stderr.decode(errors="replace")[:200]}')
            continue
        write_wav(os.path.join(out, js + '.wav'), r.stdout); done.append(js)
    open(os.path.join(out, 'index.txt'), 'w').write('\n'.join(done) + '\n')
    print(f'cloud renders: {len(done)} effects')
    for b in bad: print('FAILED', b)
    sys.exit(1 if bad else 0)

main()

#!/usr/bin/env python3
"""Writes the fixed Kit File of the Drum Kit tests (4.8) into <dir>/null_jsfx_kits/kitfiles/,
its audio into <dir>/null_jsfx_kits/user/.

A Kit File is a text file that names the user's own audio files, one hit per line:
"<key> [<lo>-<hi>] <file>" (Bible II.1). This one tries every rule of the format, so the JSFX,
the GFX JSFX, the native plugins and the web runtime are compared on all of them:

  kitfiles/test-kit.txt  the kit file (CRLF on two lines, comments, lines that do not read)
  test kit/kick.wav      mono, 44.1 kHz, 16-bit           key 36
  test kit/snare soft.wav  stereo, 48 kHz, 32-bit float   key 38, velocities 1-80
  test kit/snare hard.wav  stereo, 44.1 kHz, 24-bit       key 38, velocities 81-127
  test kit/hats/closed a.wav  mono, 22.05 kHz, 16-bit     key 42 (round robin with b)
  test kit/hats/closed b.wav  mono, 22.05 kHz, 16-bit     key 42
  test kit/hats/open.wav   three channels, 44.1 kHz       key 46 (chokes 42)
  test kit/crash.wav     stereo, 96 kHz, 16-bit, 3 s      key 49 (spaces around the name)
  test kit/Κρουστό.wav   mono, 44.1 kHz (a UTF-8 name)    key 50
  test kit/missing.wav   not written                      key 51: not read
  test kit/kick.mp3      a WAV named .mp3                 key 45: not read (WAV and FLAC only)
  <dir>/abs/side stick.wav  outside the folder, named by its absolute path, key 37

Every file is made, not checked in: the same samples on every machine (a Park-Miller generator,
as the JSFX's rand() replacement). Usage: make_kit_file.py <dir>
"""
import math
import struct
import sys
from pathlib import Path


class ParkMiller:
    def __init__(self, seed):
        self.s = seed

    def next(self):
        self.s = (self.s * 16807) % 2147483647
        return self.s / 2147483647.0


def hit(n, sr, f0, decay, seed, noise=0.3):
    """A decaying tone with some noise: n frames at sr."""
    pm = ParkMiller(seed)
    out = []
    for i in range(n):
        t = i / sr
        e = math.exp(-t / decay)
        out.append(e * (0.7 * math.sin(2 * math.pi * f0 * t) + noise * (2 * pm.next() - 1)))
    return out


def write_wav(path, sr, chans, fmt):
    """chans: list of channels (lists of floats -1..1); fmt: 's16', 's24' or 'f32'."""
    path.parent.mkdir(parents=True, exist_ok=True)
    n = len(chans[0])
    nch = len(chans)
    if fmt == "f32":
        tag, bits = 3, 32
        data = b"".join(struct.pack("<f", chans[c][i]) for i in range(n) for c in range(nch))
    elif fmt == "s24":
        tag, bits = 1, 24
        data = b"".join(int(round(max(-1, min(1, chans[c][i])) * 8388607)).to_bytes(3, "little", signed=True)
                        for i in range(n) for c in range(nch))
    else:
        tag, bits = 1, 16
        data = b"".join(struct.pack("<h", int(round(max(-1, min(1, chans[c][i])) * 32767)))
                        for i in range(n) for c in range(nch))
    ba = nch * bits // 8
    hdr = b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVE"
    hdr += b"fmt " + struct.pack("<IHHIIHH", 16, tag, nch, sr, sr * ba, ba, bits)
    hdr += b"data" + struct.pack("<I", len(data))
    path.write_bytes(hdr + data)


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: make_kit_file.py <dir>")
    root = Path(sys.argv[1]).resolve()
    user = root / "null_jsfx_kits" / "user"
    kit = user / "test kit"
    write_wav(kit / "kick.wav", 44100, [hit(13230, 44100, 60, 0.08, 11, 0.05)], "s16")
    write_wav(kit / "snare soft.wav", 48000,
              [hit(9600, 48000, 190, 0.05, 12), hit(9600, 48000, 190, 0.05, 13)], "f32")
    write_wav(kit / "snare hard.wav", 44100,
              [hit(11025, 44100, 200, 0.06, 14, 0.6), hit(11025, 44100, 205, 0.06, 15, 0.6)], "s24")
    write_wav(kit / "hats" / "closed a.wav", 22050, [hit(2205, 22050, 3000, 0.02, 16, 0.8)], "s16")
    write_wav(kit / "hats" / "closed b.wav", 22050, [hit(2205, 22050, 3300, 0.02, 17, 0.8)], "s16")
    write_wav(kit / "hats" / "open.wav", 44100,
              [hit(44100, 44100, 3100, 0.3, 18, 0.8), hit(44100, 44100, 3150, 0.3, 19, 0.8),
               hit(44100, 44100, 500, 0.3, 20, 0.8)], "s16")
    write_wav(kit / "crash.wav", 96000,
              [hit(288000, 96000, 450, 0.8, 21, 0.7), hit(288000, 96000, 460, 0.8, 22, 0.7)], "s16")
    write_wav(kit / "Κρουστό.wav", 44100, [hit(8820, 44100, 800, 0.05, 23, 0.2)], "s16")
    (kit / "kick.mp3").write_bytes((kit / "kick.wav").read_bytes())
    absf = root / "abs" / "side stick.wav"
    write_wav(absf, 44100, [hit(6615, 44100, 900, 0.03, 24, 0.2)], "s16")
    lines = [
        "# NULL Drum Kit, kit file of the tests (tests/make_kit_file.py)",
        "; a comment",
        "",
        "36 test kit/kick.wav",
        "38 1-80 test kit/snare soft.wav\r",
        "  38   81-127   test kit/snare hard.wav",
        "42 test kit/hats/closed a.wav",
        "42\ttest kit/hats/closed b.wav",
        "46 test kit/hats/open.wav",
        "49    test kit/crash.wav   \r",
        "50 test kit/Κρουστό.wav",
        "51 test kit/missing.wav",
        "45 test kit/kick.mp3",
        "200 test kit/kick.wav",
        "abc test kit/kick.wav",
        "39",
        f"37 {absf}",
    ]
    kitfiles = root / "null_jsfx_kits" / "kitfiles"
    kitfiles.mkdir(parents=True, exist_ok=True)
    (kitfiles / "test-kit.txt").write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    print(f"make_kit_file: wrote {kitfiles} and {user}")


if __name__ == "__main__":
    main()

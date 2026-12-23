#!/usr/bin/env python3
"""Writes the fixed word files of the Voice Keys file tests into <dir>/null_jsfx_samples/.

They are made, not checked in: the same bytes on every machine (no random numbers, integer or
IEEE single-precision samples).

  a_word_44k_stereo16.wav  1.5 s, 44.1 kHz, stereo, 16-bit: a sung vowel at 180 Hz with a 5 Hz
                           vibrato (11 harmonics, a 50 ms fade in and a 100 ms fade out), the
                           right channel at 70 %
  b_word_48k_mono_f32.wav  1 s, 48 kHz, mono, 32-bit float: the same at 110 Hz, brighter

Usage: make_voice_wavs.py <dir>
"""
import math
import struct
import sys
from pathlib import Path


def wav(path, rate, channels, frames, fmt):
    """frames: list of per-frame tuples of floats in -1..1; fmt 's16' or 'f32'."""
    if fmt == "s16":
        data = b"".join(struct.pack("<" + "h" * channels, *(max(-32768, min(32767, int(round(v * 32767)))) for v in f))
                        for f in frames)
        tag, bits = 1, 16
    else:
        data = b"".join(struct.pack("<" + "f" * channels, *f) for f in frames)
        tag, bits = 3, 32
    block = channels * bits // 8
    hdr = b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVE"
    hdr += b"fmt " + struct.pack("<IHHIIHH", 16, tag, channels, rate, rate * block, block, bits)
    hdr += b"data" + struct.pack("<I", len(data))
    path.write_bytes(hdr + data)


def word(rate, seconds, f0, harmonics, tilt, right):
    n = int(rate * seconds)
    ph = 0.0
    out = []
    for i in range(n):
        t = i / rate
        ph += 2 * math.pi * f0 * (1 + 0.01 * math.sin(2 * math.pi * 5 * t)) / rate
        x = sum(math.sin(k * ph) / k ** tilt for k in range(1, harmonics + 1)) * 0.3
        x *= min(1.0, t * 20) * min(1.0, (seconds - t) * 10)
        out.append((x,) if right is None else (x, x * right))
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    d = Path(sys.argv[1]) / "null_jsfx_samples"
    d.mkdir(parents=True, exist_ok=True)
    wav(d / "a_word_44k_stereo16.wav", 44100, 2, word(44100, 1.5, 180, 11, 1.0, 0.7), "s16")
    wav(d / "b_word_48k_mono_f32.wav", 48000, 1, word(48000, 1.0, 110, 16, 0.7, None), "f32")


if __name__ == "__main__":
    main()

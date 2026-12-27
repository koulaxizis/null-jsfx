#!/usr/bin/env python3
"""Renders the short audio demos of the plugins' pages, through the real JSFX in ysfx (tools/demo_render).

Each plugin plays a factory preset (tools/presets/, the first one after Default unless DEMO below
picks another) for 10 seconds. What it plays depends on what it is:
  effects      the music excerpt (--source, from 20 s), or one of the NULL JSFX loops where the
               music has nothing for the plugin to work on (SOURCE below: a gate wants the gaps
               of a drum loop); the dry file is the same excerpt without the plugin
  instruments  a short MIDI phrase (PHRASE below: chords, a line, a drum groove); no dry file
  MIDI effects the phrase through the MIDI effect into an instrument (VIA below); the dry file is
               the same phrase on that instrument without the MIDI effect, or none where the
               MIDI effect makes the notes itself (Beat Gen, Euclid)
Written to assets/audio/demos/:
  dry*.mp3      the dry files (dry.mp3 the music; dry-<loop>.mp3, dry-<instrument>-<phrase>.mp3)
  <plugin>.mp3  the plugin's demo. Effects keep their own level (what the plugin does to the
                level is part of the demo); an instrument is set to the music's level, and a MIDI
                effect gets the same gain as its dry file
  demos.json    {plugin: {"preset", "kind" (music, loop, instrument, midi), "dry" (file or null),
                "via" (the instrument, MIDI effects only)}}; tools/build_site.py and
                tools/build_catalog.py read it
Analyzers, meters, multichannel tools and plugins that make no difference worth hearing on any of
these sources (they wait for breaths, sibilance, plosives or a voice) get none (SKIP).

Needs ffmpeg, the ysfx build from tests/run.sh and, for Drum Kit and Sample Keys, a checkout of
github.com/koulaxizis/null-jsfx-sounds at the commit in sounds.lock (--sounds). Run it again after
adding a plugin or changing the source music.
Usage: render_demos.py --source <music> [--sounds <null-jsfx-sounds>] [plugin ...]
"""
import argparse
import json
import math
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True  # no __pycache__ in tools/
sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_presets import file_sliders, load  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PLUGINS = ROOT / "DATA/Effects/null_jsfx"
OUT = ROOT / "assets/audio/demos"
LOOPS = ROOT / "assets/audio/loops"  # the live player's loops, played by NULL JSFX instruments (MIT)
BUILD = ROOT / "tests/.build"
RATE = 48000
START, LENGTH, PREROLL = 20.0, 10.0, 2.0  # seconds; the pre-roll fills delays and reverbs
BEAT = 0.5  # 120 BPM, as demo_render's transport
# analyzers, meters, generators of test signals, multichannel (ambisonic, surround) tools, and tools
# that wait for what none of the sources has: breaths, sibilance, plosives, a voice to follow,
# feedback to suppress
SKIP = {
    "loudness_meter", "spectrum_analyzer", "stereo_scope", "noise_generator", "band_splitter",
    "oscilloscope", "tuner", "vu_meter", "visualizer", "multichannel_loudness", "downmix_check",
    "feedback_finder", "key_detect", "midi_monitor", "null_test", "test_signal", "reference",
    "ambi_binaural", "ambi_decoder", "ambi_encoder", "ambi_mic", "ambi_rotator", "bass_management",
    "ambi_hoa_binaural", "ambi_hoa_decoder", "ambi_hoa_encoder", "ambi_hoa_rotator",
    "surround_panner", "loop_mix", "looper", "room_tone",
    "breath_control", "auto_leveler", "deesser", "de_plosive", "assisted_deesser",
    "assisted_feedback_suppressor",
    # and tools that need a hand first: a measurement (Monitor Correction), a learnt source (Assisted
    # Gate: it hears no gaps in a mix), a drawn edit (Spectral Edit's Default is no edit)
    "assisted_monitor_correction", "assisted_gate", "spectral_edit",
}
# where the first preset is too subtle to hear on a full mix, or not meant for one
DEMO = {
    "auto_pan": "Quarter Note Pan",
    "chorus_one": "Lush Eighties",
    "delay": "Quarter Note Echo",
    "panner": "Hard Left Balance",
    "reverb": "Large Hall",
    "spring_reverb": "Surf Guitar Drench",
    "brighter": "Muffled Rescue",
    "doubler": "Wide Mono Guitar",
    "driver": "Drum Bus Glue",
    "exciter": "Cymbal Forward",
    "grit": "Lo-Fi Drums",
    "multiband_compressor": "Broadcast Dense",
    "pressure": "Room Mic Squash",
    "pumper": "Heavy EDM Pump",
    "saturation": "Drum Crunch",
    "snappy": "Snare Crack",
    "spread": "Wide Pad",
    "volume_shaper": "Hard Dance Pump",
    "wetter": "Big Long Tail",
    "wah": "Slow Sweep",
    "gate": "Tight Kick",
    "drum_kit": "Big Rusty Rock",  # CC0 samples (the Salamander set is CC-BY: not in a demo)
    "sample_keys": "Concert Grand",
    # presets for a mix (or for what plays in it) where the first presets are for a voice
    "assisted_comp": "Mix Glue",
    "assisted_eq": "Mix Warm",
    "assisted_reverb": "Piano Hall",
    "assisted_delay": "Long Dark Repeats",
    "dynamic_eq": "Drum Bus Punch Lift",
    "studio_eq": "Mix Bus Polish",
    "scale": "A Hijaz",  # the phrase is in A minor already: A Minor would change no note
}
# slider moves during the demo (seconds into the excerpt, slider index from 0, value)
MOVES = {
    "tape_stop": [(3.0, 0, 1), (6.5, 0, 0)],  # stop, then start again
    "spectral_freeze": [(3.0, 0, 1), (7.0, 0, 0)],  # freeze, then let go
    # the hand on the record, four strokes back and forth (Position 100 % to 85 %), let go, then a backspin
    "scratch": [(3.0, 0, 1)] + [(3.0 + k * 0.05, 1, 100 - 15 * abs((k % 12) - 6) / 6) for k in range(48)]
               + [(5.5, 0, 0), (7.5, 4, 1)],
}
# effects that get a NULL JSFX loop instead of the music: drums for the tools that work on hits
# and the gaps between them, the band loop (wider) for the stereo tools
SOURCE = {
    "gate": "drums", "transient_split": "drums", "de_clip": "drums",
    "stereo_width": "band", "mono_maker": "band", "mid_side_matrix": "band",
}
# what each instrument plays (chords is the default)
PHRASE = {
    "bass": "bass", "violin": "line", "wind": "line", "kick": "kick", "drum_kit": "drums",
    "drum_machine": "drums", "brushes": "brushes", "percussion": "percussion", "foley": "held",
}
# MIDI effects: the instrument they play into and the phrase they get
VIA = {
    "arpeggiator": ("keys", "chords"), "chords": ("keys", "roots"), "strum": ("keys", "chords"),
    "scale": ("keys", "line"), "humanize": ("keys", "line"), "note_echo": ("keys", "sparse"),
    "midi_utility": ("keys", "line"), "midi_lfo": ("synth", "chords"), "riff": ("keys", "chords"),
    "beat_gen": ("drum_machine", None), "euclid": ("drum_machine", None),
    "drum_trigger": ("drum_machine", None), "pitch_to_midi": ("synth", "violin"),
    "changes": ("keys", "changes"),
    "pattern_morph": ("drum_machine", None),  # its built-in drum patterns  # its keys pick chords and lead notes: no dry to compare with
}


def phrase(kind):
    """The MIDI phrase as demo_render reads it: (seconds, status, data1, data2), from PREROLL on;
    five bars of 4/4 at 120 BPM in A minor (Am F C G Am)."""
    ev = []

    def note(beat, n, length, vel=96):
        t = PREROLL + beat * BEAT
        ev.append((t, 144, n, vel))
        ev.append((t + length * BEAT - 0.01, 128, n, 0))

    roots = [57, 53, 48, 55, 57]  # A3 F3 C3 G3 A3
    triads = [[57, 60, 64], [53, 57, 60], [55, 60, 64], [55, 59, 62], [57, 60, 64]]
    melody = [(0, 76, 1.5), (1.5, 74, 0.5), (2, 72, 2), (4, 72, 1), (5, 69, 1), (6, 72, 2), (8, 76, 1.5),
              (9.5, 79, 0.5), (10, 76, 2), (12, 74, 1), (13, 71, 1), (14, 74, 2), (16, 76, 4)]
    if kind == "chords":
        for bar, chord in enumerate(triads):
            for n in chord:
                note(bar * 4, n, 3.9 if bar < 4 else 3.6)
        for beat, n, length in melody:
            note(beat, n, length * 0.95, 84)
    elif kind == "roots":  # one note per beat pair: the Chords effect builds the chords on them
        for bar, r in enumerate(roots):
            note(bar * 4, r, 1.9)
            note(bar * 4 + 2, r + (7 if bar < 4 else 0), 1.9)
    elif kind in ("line", "sparse", "violin"):
        for beat, n, length in melody:
            if kind == "sparse" and beat % 4:
                continue
            note(beat, n, length * 0.95)
    elif kind == "bass":
        for bar, r in enumerate(roots):
            for b, d in ((0, 0), (1.5, 0), (2, 12), (3, 0), (3.5, 7)) if bar < 4 else ((0, 0),):
                note(bar * 4 + b, r - 24 + d, 0.45 if bar < 4 else 3.5, 100)
    elif kind == "held":  # a long note and a few short ones (sound effects that play while a key is held)
        note(0, 60, 9, 100)
        for b in (2, 6, 10, 14):
            note(b, 72, 0.5, 90)
    elif kind in ("drums", "kick", "brushes", "percussion"):
        for bar in range(5):
            for s in range(8 if bar < 4 else 1):  # eighths
                beat = bar * 4 + s / 2
                if kind == "kick":
                    if s in (0, 4, 5) or (bar == 3 and s == 7):
                        note(beat, 36, 0.4, 110)
                elif kind == "brushes":
                    if s in (2, 6):
                        note(beat, 40, 0.3, 100)  # taps on 2 and 4
                    if s == 0:
                        note(beat, 60, 1.9, 80)  # a sweep through each half bar
                        note(beat + 2, 60, 1.9, 80)
                elif kind == "percussion":
                    note(beat, 82, 0.2, 70 + 30 * (s % 2 == 0))  # shaker
                    if s in (0, 3, 6):
                        note(beat, 75, 0.2, 90)  # claves
                    if s in (4, 7):
                        note(beat, 63, 0.3, 100)  # conga
                    if s in (2, 5):
                        note(beat, 64, 0.3, 90)
                else:
                    note(beat, 42, 0.3, 70 + 30 * (s % 2 == 0))
                    if s in (0, 5):
                        note(beat, 36, 0.4, 110)
                    if s in (2, 6):
                        note(beat, 38, 0.4, 105)
            if bar == 0 and kind == "drums":
                note(0, 49, 2, 90)
        if kind == "drums":
            note(16, 49, 4, 100)
            note(16, 36, 1, 110)
    elif kind == "changes":  # Changes' keys: a progression step per bar (C2 D2 E2 F2 C2), a lead in eighths
        for bar, key in enumerate((36, 38, 40, 41, 36)):
            note(bar * 4, key, 3.9 if bar < 4 else 3.6, 90)
            for e in range(8 if bar < 4 else 2):
                note(bar * 4 + e / 2, (60, 62, 64, 65, 67, 69, 72, 74)[(bar + e) % 8] + (12 if bar == 3 else 0), 0.45, 84)
    else:
        sys.exit(f"render_demos: no phrase {kind}")
    return sorted(ev)


def renderer():
    """tools/demo_render built against the ysfx of tests/run.sh (also used by tools/video/make_trailer.py)."""
    exe = BUILD / "demo_render"
    src = ROOT / "tools/demo_render/demo_render.cpp"
    lib = BUILD / "ysfx/build/libysfx.a"
    if not lib.exists():
        sys.exit("render_demos: build ysfx first with tests/run.sh")
    if not exe.exists() or src.stat().st_mtime > exe.stat().st_mtime:
        subprocess.run(["g++", "-O2", "-std=c++17", "-I", str(BUILD / "ysfx/include"), str(src), str(lib),
                        "-lpthread", "-ldl", "-o", str(exe)], check=True)
    return exe


class Renderer:
    def __init__(self, sounds):
        self.exe = renderer()
        self.tmp = Path(tempfile.mkdtemp(prefix="render_demos_"))
        # a REAPER-like resource folder (Effects/ beside Data/), so the samplers find their sound sets
        self.plugins = PLUGINS
        if sounds:
            effects = self.tmp / "Effects/null_jsfx"
            shutil.copytree(PLUGINS, effects, symlinks=True)
            (self.tmp / "Data").mkdir()
            for kind in ("kits", "keys"):
                (self.tmp / "Data" / f"null_jsfx_{kind}").symlink_to(Path(sounds).resolve() / "sets" / kind)
            self.plugins = effects

    def sliders(self, stem, name):
        values = dict(load(stem))[name]
        files = file_sliders(stem)
        args = [f"{i}={v}" for i, v in enumerate(values) if i not in files]
        return args + [f"{PREROLL + t}@{i}={v}" for t, i, v in MOVES.get(stem, [])]

    def run(self, audio, chain, midi=None):
        """chain: [(stem, preset)]; the first plugin gets the MIDI phrase, the others what it sends on."""
        args = [str(self.exe), str(self.plugins / f"{chain[0][0]}.jsfx"), str(RATE), *self.sliders(*chain[0])]
        if midi:
            f = self.tmp / "phrase.txt"
            f.write_text("".join(f"{t:.6f} {a} {b} {c}\n" for t, a, b, c in midi))
            args += ["--midi", str(f)]
        for stem, name in chain[1:]:
            args += ["--then", str(self.plugins / f"{stem}.jsfx"), *self.sliders(stem, name)]
        out = subprocess.run(args, input=audio, check=True, capture_output=True).stdout
        if len(out) != len(audio):
            sys.exit(f"render_demos: {chain[0][0]}: rendered {len(out)} bytes of {len(audio)}")
        return out


def excerpt(source, start, loop=False):
    """The excerpt with its pre-roll, as raw stereo float."""
    pre = ["-stream_loop", "-1"] if loop else []
    return subprocess.run(["ffmpeg", "-v", "error", *pre, "-ss", str(start), "-t", str(LENGTH + PREROLL),
                           "-i", str(source), "-ac", "2", "-ar", str(RATE), "-f", "f32le", "-"],
                          check=True, capture_output=True).stdout


def silence():
    return bytes(int((LENGTH + PREROLL) * RATE) * 8)


def tail(raw):
    return raw[int(PREROLL * RATE) * 8:]


def rms(raw):
    n = len(raw) // 4
    vals = struct.unpack(f"<{n}f", raw[: n * 4])
    return math.sqrt(sum(v * v for v in vals) / max(n, 1))


def difference(a, b):
    n = len(a) // 4
    x, y = struct.unpack(f"<{n}f", a[: n * 4]), struct.unpack(f"<{n}f", b[: n * 4])
    return struct.pack(f"<{n}f", *(p - q for p, q in zip(x, y)))


def gain(raw, g):
    n = len(raw) // 4
    return struct.pack(f"<{n}f", *(v * g for v in struct.unpack(f"<{n}f", raw[: n * 4])))


def db(ratio):
    return 20 * math.log10(max(ratio, 1e-9))


def decoded(path):
    return subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-f", "f32le", "-"],
                          check=True, capture_output=True).stdout


def encode(raw, dest):
    """Drops the pre-roll, fades in and out, keeps peaks under 0 dBFS, writes an mp3. A file that
    decodes to the same audio stays as it is (another ffmpeg writes another version tag).
    -ss is an input option here: the fades then count from the end of the pre-roll (as an output
    option it left the timestamps of the input, and the fade out ended 2 s before the file did)."""
    fade = f"afade=t=in:d=0.05,afade=t=out:st={LENGTH - 0.6}:d=0.6,alimiter=limit=0.95:level=disabled"
    new = dest.with_name(dest.stem + ".new.mp3")
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(RATE), "-ac", "2",
                    "-ss", str(PREROLL), "-i", "-", "-af", fade, "-c:a", "libmp3lame", "-b:a", "96k", "-map_metadata", "-1",
                    str(new)], input=raw, check=True)
    if dest.exists() and decoded(dest) == decoded(new):
        new.unlink()
    else:
        new.replace(dest)


def category(stem):
    return (PLUGINS / f"{stem}.jsfx").read_text(encoding="utf-8").split("\n")[3].split(": ", 1)[1]


def preset(stem):
    presets = load(stem)
    return DEMO.get(stem) or (presets[1][0] if len(presets) > 1 else "Default")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", required=True)
    ap.add_argument("--sounds", help="a checkout of null-jsfx-sounds (Drum Kit, Sample Keys)")
    ap.add_argument("plugins", nargs="*")
    args = ap.parse_args()
    r = Renderer(args.sounds)
    OUT.mkdir(parents=True, exist_ok=True)
    music = excerpt(args.source, START - PREROLL)
    encode(music, OUT / "dry.mp3")
    reference = rms(tail(music))  # the level an instrument's demo is set to
    sources = {"music": music}
    index_file = OUT / "demos.json"
    index = json.loads(index_file.read_text()) if index_file.exists() else {}
    stems = args.plugins or sorted(p.stem for p in PLUGINS.glob("*.jsfx"))
    made = set()

    def dry_file(name, raw):
        if name not in made:
            encode(raw, OUT / name)
            made.add(name)
        return name

    def instrument(stem, kind):
        """The instrument's phrase, set to the music's level: (raw, gain)."""
        raw = r.run(silence(), [(stem, preset(stem))], phrase(kind))
        level = rms(tail(raw))
        if level < 1e-6:
            return raw, None
        g = reference / level
        return gain(raw, g), g

    for stem in stems:
        cat = category(stem)
        if stem in SKIP or (stem in ("drum_kit", "sample_keys") and not args.sounds):
            if stem in SKIP:
                index.pop(stem, None)
                (OUT / f"{stem}.mp3").unlink(missing_ok=True)
            else:
                print(f"{stem:22s} kept as it is (no --sounds)")
            continue
        name = preset(stem)
        if cat == "Instruments":
            kind = PHRASE.get(stem, "chords")
            wet, g = instrument(stem, kind)
            if g is None:
                sys.exit(f"render_demos: {stem} is silent on the phrase {kind}")
            encode(wet, OUT / f"{stem}.mp3")
            index[stem] = {"preset": name, "kind": "instrument", "dry": None}
            print(f"{stem:22s} {name:24s} phrase {kind:10s} gain {db(g):+5.1f} dB")
            continue
        if cat == "MIDI":
            if stem not in VIA:
                sys.exit(f"render_demos: {stem} is a MIDI effect: give it an instrument in VIA (or put it in SKIP)")
            via, kind = VIA[stem]
            via_preset = preset(via)
            if stem == "drum_trigger":  # audio in, MIDI out: the drum loop played again by the drum machine
                src = sources.setdefault("drums", excerpt(LOOPS / "drums.mp3", 0, loop=True))
                wet = r.run(src, [(stem, name), (via, via_preset)])
                g = reference / max(rms(tail(wet)), 1e-9)
                dry = dry_file("dry-drums.mp3", src)
            elif stem == "pitch_to_midi":  # audio in: the violin's line, played again by the synth
                line, _ = instrument("violin", "violin")
                wet = r.run(line, [(stem, name), (via, via_preset)])
                g = reference / max(rms(tail(wet)), 1e-9)
                dry = dry_file("dry-violin-line.mp3", line)
            elif kind is None or stem == "changes":  # the effect makes the notes itself
                wet = r.run(silence(), [(stem, name), (via, via_preset)], phrase(kind) if kind else None)
                g = reference / max(rms(tail(wet)), 1e-9)
                dry = None
            else:
                plain, g = instrument(via, kind)
                dry = dry_file(f"dry-{via}-{kind}.mp3", plain)
                wet = r.run(silence(), [(stem, name), (via, via_preset)], phrase(kind))
            if rms(tail(wet)) < 1e-6:
                sys.exit(f"render_demos: {stem} into {via} is silent")
            wet = gain(wet, g)
            encode(wet, OUT / f"{stem}.mp3")
            index[stem] = {"preset": name, "kind": "midi", "dry": dry, "via": via}
            print(f"{stem:22s} {name:24s} into {via:14s} dry {dry}")
            continue
        loop = SOURCE.get(stem)
        if loop:
            src = sources.setdefault(loop, excerpt(LOOPS / f"{loop}.mp3", 0, loop=True))
            dry = dry_file(f"dry-{loop}.mp3", src)
        else:
            src, dry = music, "dry.mp3"
        wet = r.run(src, [(stem, name)])
        encode(wet, OUT / f"{stem}.mp3")
        index[stem] = {"preset": name, "kind": "loop" if loop else "music", "dry": dry}
        # how loud it ends up, and how much it changed (the difference against the dry excerpt)
        level = db(rms(tail(wet)) / rms(tail(src)))
        change = db(rms(difference(tail(wet), tail(src))) / rms(tail(src)))
        print(f"{stem:22s} {name:24s} level {level:+5.1f} dB  change {change:+5.1f} dB  {loop or ''}")
    # older entries ({plugin: preset}) were all effects on the music
    index = {k: v if isinstance(v, dict) else {"preset": v, "kind": "music", "dry": "dry.mp3"} for k, v in index.items()}
    index_file.write_text(json.dumps(dict(sorted(index.items())), indent=1) + "\n")
    shutil.rmtree(r.tmp, ignore_errors=True)


if __name__ == "__main__":
    main()

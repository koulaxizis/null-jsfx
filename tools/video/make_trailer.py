#!/usr/bin/env python3
"""The suite trailer, assets/video/trailer.mp4 (about 40 s) and its poster trailer.jpg, cut from the
presentation videos that tools/video already makes, so it never shows anything that is not real:

  title card -> eight plugins, each at its "after" moment -> the Rack -> the Hub -> the remotes
  (a slow zoom on a screen the app tests took, assets/img/remotes/) -> end card

One piece of music runs under the whole trailer: assets/audio/music/null-jsfx-trailer-music.flac
(38.4 s, 7/8 at 175 BPM, already at -16 LUFS; CC BY-NC-SA 4.0, see LICENCE.txt beside it). Its
cue sheet sets the lengths: every plugin gets two bars (2.4 s = 72 frames), so each cut lands on
a bar line; the parts carry no sound of their own. In a plugin's two bars the music plays through
that plugin (its plain JSFX in ysfx, tools/demo_render, at the factory preset its video shows
there), level-matched to the dry bars and joined with 20 ms crossfades; an instrument's bars
(Drum Machine) stay dry. The whole is then brought back to -16 LUFS, true peak under -1.5 dBTP. 1280x720, 30 fps, H.264 + AAC, faststart.
media.yml puts it on the "media" release with the other videos.
Usage: make_trailer.py [--hq <dir>]   (--hq also writes a 1920x1080 copy there, not checked in)
Run tools/build_site.py afterwards. Needs ffmpeg with drawtext, zoompan and loudnorm.
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent.parent
VIDEO = ROOT / "assets/video"
MUSIC = ROOT / "assets/audio/music/null-jsfx-trailer-music.flac"  # 38.400 s, the cue sheet below
FONT = ROOT / "native/common/fonts/NotoSans-Bold.ttf"
FONT_R = ROOT / "native/common/fonts/NotoSans-Regular.ttf"
BG = "0x1b1a18"
SILVER = "0xc4c4c4"
MUTED = "0x999999"
FPS = 30

# (video stem, start s, length s): each plugin video shows its first factory preset "after" from about 13 to 17.5 s
PLUGINS = [("delay", 14.5, 2.4), ("saturation", 14.5, 2.4), ("shimmer_reverb", 14.5, 2.4), ("parametric_eq", 14.5, 2.4),
           ("drum_machine", 14.5, 2.4), ("ott", 14.5, 2.4), ("spectral_freeze", 14.5, 2.4), ("vocoder", 14.5, 2.4)]
RACK = ("rack", 19.5, 4.8)  # Mastering Chain, after; the music's high point
HUB = ("hub", 5.0, 4.8)  # every plugin, one place; the calm part
TITLE_S, REMOTE_S, END_S = 2.4, 2.4, 4.8  # the cue sheet: 2.4 + 8 x 2.4 + 4.8 + 4.8 + 2.4 + 4.8 = 38.4 s
CREDIT = "Music made in orOS Studio with NULL JSFX  ·  CC BY-NC-SA 4.0"
REMOTE = ROOT / "assets/img/remotes/mixers-desk.webp"
SR = 48000
XFADE_S = 0.02  # the crossfade at each bar line where the music enters or leaves a plugin
MATCH_DB = 6.0  # a plugin's bars are level-matched to the dry bars, by at most this much


def site_plugins():
    """{stem: name} of the plugins on the site (tools/build_site.py): the end card counts them."""
    import sys
    sys.path.insert(0, str(ROOT / "tools"))
    import build_site
    return {p["stem"]: p["name"] for p in build_site.load()}


def preset_values(stem):
    """The slider values (index -> value) of the factory preset a plugin's video shows at its "after"
    moment (make_videos.py: the first of videos.json "presets", else the first after Default)."""
    sys.path.insert(0, str(ROOT / "tools"))
    import build_presets
    presets = build_presets.load(stem)
    cfg = json.loads((ROOT / "tools/video/videos.json").read_text(encoding="utf-8")).get(stem, {})
    name = (cfg.get("presets") or [p[0] for p in presets[1:2]] or [presets[0][0]])[0]
    files = build_presets.file_sliders(stem)
    return name, {i: v for i, v in enumerate(dict(presets)[name]) if i not in files}, cfg


def is_instrument(stem):
    head = (ROOT / f"DATA/Effects/null_jsfx/{stem}.jsfx").read_text(encoding="utf-8").split("\n")[:5]
    return any(l.startswith("//category:") and l.split(":", 1)[1].strip() in ("Instruments", "MIDI") for l in head)


def through_plugins(music, tmp):
    """The trailer music with each plugin's two bars played through that plugin."""
    sys.path.insert(0, str(ROOT / "tools"))
    import render_demos
    exe = render_demos.renderer()
    out = music.copy()  # dry + sum of (wet - dry) x window: the windows of neighbours sum to one
    x = int(XFADE_S * SR)
    for k, (stem, _, sec) in enumerate(PLUGINS):
        a, b = int((TITLE_S + k * sec) * SR), int((TITLE_S + (k + 1) * sec) * SR)
        if is_instrument(stem):
            print(f"trailer: {stem}: an instrument, its bars stay dry")
            continue
        name, values, cfg = preset_values(stem)
        args = [f"{i}={v}" for i, v in values.items()]
        if "pulse" in cfg:  # a switch the video holds on for a while (Spectral Freeze's Freeze)
            names = [m.group(1) for m in re.finditer(r"^slider\d+:[^>]*>-?(.*)$",
                     (ROOT / f"DATA/Effects/null_jsfx/{stem}.jsfx").read_text(encoding="utf-8"), re.M)]
            i = next(j for j, n in enumerate(names) if n.split(" (")[0] == cfg["pulse"][0])
            args += [f"{a / SR + 0.3}@{i}=1", f"{b / SR - 0.4}@{i}=0"]
        wet = subprocess.run([str(exe), str(ROOT / f"DATA/Effects/null_jsfx/{stem}.jsfx"), str(SR), *args],
                             input=music.astype(np.float32).tobytes(), check=True, capture_output=True).stdout
        wet = np.frombuffer(wet, np.float32).reshape(-1, 2).astype(np.float64)
        rd, rw = np.sqrt(np.mean(music[a:b] ** 2)), np.sqrt(np.mean(wet[a:b] ** 2))
        g = np.clip(20 * np.log10(max(rd, 1e-9) / max(rw, 1e-9)), -MATCH_DB, MATCH_DB)
        wet *= 10 ** (g / 20)
        # a window over the two bars whose crossfades are centred on the bar lines, so that two plugins
        # side by side (or a plugin and the dry music) always sum to one
        w = np.zeros(len(music))
        w[a:b] = 1
        ramp = 0.5 - 0.5 * np.cos(np.pi * (np.arange(x) + 0.5) / x)
        w[a - x // 2:a - x // 2 + x] = ramp
        w[b - x // 2:b - x // 2 + x] = ramp[::-1]
        out += (wet - music) * w[:, None]
        print(f"trailer: {stem}: {name}, matched {g:+.1f} dB")
    return out


def master(mix, path):
    """-16 LUFS, true peak under -1.5 dBTP, written as FLAC."""
    raw = mix.astype(np.float32).tobytes()
    r = subprocess.run(["ffmpeg", "-hide_banner", "-f", "f32le", "-ar", str(SR), "-ac", "2", "-i", "-",
                        "-af", "ebur128", "-f", "null", "-"], input=raw, capture_output=True).stderr.decode()
    lufs = float(re.findall(r"I:\s+(-?[\d.]+) LUFS", r)[-1])
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "2", "-i", "-",
                    "-af", f"volume={-16 - lufs:.2f}dB,aresample=192000,alimiter=limit=0.83:level=disabled:attack=1:release=50,"
                           f"aresample={SR}", "-c:a", "flac", str(path)], input=raw, check=True)


def run(*args):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *map(str, args)], check=True)


def esc(text):
    return text.replace("\\", "\\\\").replace(":", "\\:").replace("'", "’")


def card(out, seconds, lines):
    """A dark card with centred lines [(text, size, colour, font, y offset)], fading in and out, silent."""
    draws = ",".join(f"drawtext=fontfile={f}:text='{esc(t)}':fontsize={s}:fontcolor={c}:x=(w-text_w)/2:y=(h-text_h)/2+{y}"
                     for t, s, c, f, y in lines)
    fade = f"fade=in:st=0:d=0.4,fade=out:st={seconds - 0.4}:d=0.4"
    run("-f", "lavfi", "-i", f"color=c={BG}:s=1280x720:r={FPS}:d={seconds}",
        "-vf", f"{draws},{fade},format=yuv420p", "-frames:v", round(seconds * FPS), "-an",
        "-c:v", "libx264", "-preset", "slow", "-crf", "20", out)


def cut(out, stem, start, seconds):
    """seconds of a presentation video from start (it names itself on screen), with short fades. start counts
    from the video's own first frame: a video with the 3D orbit intro (tools/video/orbit_intro.py) starts later."""
    from orbit_intro import FADE_S, ORBIT_S, has_intro
    if has_intro(VIDEO / f"{stem}.mp4"):
        start += ORBIT_S - FADE_S
    run("-ss", start, "-i", VIDEO / f"{stem}.mp4",
        "-vf", f"scale=1280:720,fps={FPS},fade=in:st=0:d=0.15,fade=out:st={seconds - 0.15}:d=0.15,format=yuv420p",
        "-frames:v", round(seconds * FPS), "-an", "-c:v", "libx264", "-preset", "slow", "-crf", "20", out)


def still(out, picture, seconds, label):
    """A slow zoom on a picture, silent."""
    frames = int(seconds * FPS)
    caption = (f"drawbox=x=0:y=ih-56:w=iw:h=56:color=black@0.55:t=fill,"
               f"drawtext=fontfile={FONT}:text='{esc(label)}':fontsize=22:fontcolor={SILVER}:x=32:y=h-40")
    run("-loop", "1", "-i", picture,
        "-vf", f"scale=2400:1350:force_original_aspect_ratio=decrease,pad=2560:1440:(ow-iw)/2:(oh-ih)/2:color={BG},"
               f"zoompan=z='1+0.08*on/{frames}':x='iw/2-iw/zoom/2':y='ih/2-ih/zoom/2':d={frames}:s=1280x720:fps={FPS},"
               f"{caption},fade=in:st=0:d=0.15,fade=out:st={seconds - 0.2}:d=0.2,format=yuv420p",
        "-frames:v", frames, "-an", "-c:v", "libx264", "-preset", "slow", "-crf", "20", out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--hq")
    a = ap.parse_args()
    shown = site_plugins()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        parts = []

        def part():
            p = tmp / f"{len(parts):02d}.mp4"
            parts.append(p)
            return p
        card(part(), TITLE_S, [("NULL JSFX", 96, SILVER, FONT, -30), ("AUDIO WITHOUT NOISE", 22, MUTED, FONT_R, 50)])
        for stem, start, sec in PLUGINS:
            cut(part(), stem, start, sec)
        cut(part(), *RACK)
        cut(part(), *HUB)
        still(part(), REMOTE, REMOTE_S, "Remotes for your DAW and your mixer")
        card(part(), END_S, [(f"{len(shown)} free plugins", 64, SILVER, FONT, -60),
                             ("JSFX · GFX · VST3 · CLAP · LV2 · Rack · Hub · Remotes", 26, MUTED, FONT_R, 20),
                             ("nulljsfx.tech", 34, SILVER, FONT, 80), (CREDIT, 16, MUTED, FONT_R, 300)])
        lst = tmp / "list.txt"
        lst.write_text("".join(f"file '{p}'\n" for p in parts))
        joined = tmp / "joined.mp4"
        run("-f", "concat", "-safe", "0", "-i", lst, "-c", "copy", joined)
        out = VIDEO / "trailer.mp4"
        raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", str(MUSIC), "-f", "f32le", "-ac", "2", "-ar", str(SR), "-"],
                             check=True, capture_output=True).stdout
        music = tmp / "music.flac"
        master(through_plugins(np.frombuffer(raw, np.float32).reshape(-1, 2).astype(np.float64), tmp), music)
        run("-i", joined, "-i", music, "-map", "0:v", "-map", "1:a", "-c:v", "libx264", "-preset", "slow", "-crf", "24",
            "-movflags", "+faststart", "-c:a", "aac", "-b:a", "160k", "-ar", "48000", "-shortest", out)
        run("-ss", "1.5", "-i", out, "-frames:v", "1", "-q:v", "3", VIDEO / "trailer.jpg")
        if a.hq:
            Path(a.hq).mkdir(parents=True, exist_ok=True)
            run("-i", joined, "-i", music, "-map", "0:v", "-map", "1:a", "-vf", "scale=1920:1080:flags=lanczos",
                "-c:v", "libx264", "-preset", "slow", "-crf", "18", "-movflags", "+faststart", "-c:a", "aac", "-b:a", "192k", "-shortest",
                Path(a.hq) / "trailer.mp4")
    print(f"assets/video/trailer.mp4 ({len(parts)} parts)")


if __name__ == "__main__":
    main()

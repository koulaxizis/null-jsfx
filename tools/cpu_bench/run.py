#!/usr/bin/env python3
"""CPU benchmark of every plugin in three forms, for the plugin pages (Bible II.8, roadmap P5).

Each plugin runs at its Default settings on 10 s of the site's band loop (assets/audio/loops/band.mp3,
looped) and then 3 s of silence, at 48 kHz in blocks of 512, with a note every 0.128 s for the
instruments and MIDI effects; median of 3 runs, one plugin at a time:
  - the JSFX in ysfx, REAPER's EEL2 engine outside REAPER (perf_jsfx.cpp; tests/run.sh builds ysfx),
  - the native CLAP from native/build/bin (perf_clap.cpp, a minimal host without FTZ/DAZ),
  - the web runtime in node (perf_web.js, the code orOS Studio runs).
The result is % of one CPU core over the signal (and the silence after it), and the latency in samples.

Usage: tools/cpu_bench/run.py [--plugins a,b] [--out tools/cpu_bench.json]
Needs: tests/run.sh --build-only (ysfx), native/scripts/build.sh (the CLAPs), ffmpeg, node.
Writes tools/cpu_bench.json, which tools/build_site.py reads; with --plugins only those entries change.
The monthly preset listening and performance routine runs it and compares with the month before.
"""
import json
import platform
import re
import subprocess
import sys
import tempfile
from datetime import date
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
YSFX = ROOT / "tests/.build/ysfx"
CLAPS = ROOT / "native/build/bin"
DPF_CLAP = ROOT / "native/build/_deps/dpf-src/distrho/src"  # the CLAP headers DPF carries
JSFX = ROOT / "DATA/Effects/null_jsfx"
OUT = ROOT / "tools/cpu_bench.json"


def cpu_model():
    try:
        for line in Path("/proc/cpuinfo").read_text().splitlines():
            if line.startswith("model name"):
                return re.sub(r"\s+", " ", re.sub(r"\((R|TM)\)", "", line.split(":", 1)[1])).strip()
    except OSError:
        pass
    return platform.processor() or platform.machine()


def build(work):
    """The two C++ timers, built into work/."""
    for name, args in (("perf_jsfx", ["-I", str(YSFX / "include"), str(HERE / "perf_jsfx.cpp"), str(YSFX / "build/libysfx.a")]),
                       ("perf_clap", ["-I", str(DPF_CLAP), str(HERE / "perf_clap.cpp")])):
        subprocess.run(["g++", "-O2", "-std=c++17", *args, "-lpthread", "-ldl", "-o", str(work / name)], check=True)


def source(work):
    """10 s of the band loop as raw stereo float at 48 kHz."""
    f32 = work / "loop.f32"
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-stream_loop", "-1", "-i", str(ROOT / "assets/audio/loops/band.mp3"),
                    "-t", "10", "-ac", "2", "-ar", "48000", "-f", "f32le", str(f32)], check=True)
    return f32


def timed(cmd):
    """(signal %, silence %, latency) from one timer, None when it fails."""
    try:
        out = subprocess.run(cmd, capture_output=True, text=True, timeout=600).stdout.split()
        return float(out[0]), float(out[1]), int(float(out[2]))
    except (subprocess.SubprocessError, ValueError, IndexError):
        return None


def main(argv):
    only = None
    out = OUT
    i = 0
    while i < len(argv):
        if argv[i] == "--plugins":
            i += 1
            only = set(argv[i].split(","))
        elif argv[i] == "--out":
            i += 1
            out = Path(argv[i])
        else:
            sys.exit(__doc__)
        i += 1
    ids = [p.stem for p in sorted(JSFX.glob("*.jsfx")) if only is None or p.stem in only]
    data = json.loads(out.read_text(encoding="utf-8")) if out.exists() else {}
    plugins = data.get("plugins", {}) if only else {}
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        build(work)
        loop = source(work)
        for n, stem in enumerate(ids, 1):
            row = {}
            j = timed([str(work / "perf_jsfx"), str(JSFX / f"{stem}.jsfx"), str(loop)])
            clap = CLAPS / f"null_jsfx_{stem}.clap"
            c = timed([str(work / "perf_clap"), str(clap), str(loop)]) if clap.exists() else None
            w = timed(["node", str(HERE / "perf_web.js"), stem, str(loop)]) if (ROOT / f"web/fx/{stem}.js").exists() else None
            for key, r in (("jsfx", j), ("native", c), ("web", w)):
                if r:
                    row[key] = round(r[0], 4)
                    row[key + "_silence"] = round(r[1], 4)
                    row[key + "_latency"] = r[2]
            plugins[stem] = row
            print(f"[{n}/{len(ids)}] {stem}: {row}", flush=True)
    rev = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
    data = {
        "about": "CPU % of one core, median of 3 runs, Default settings, 10 s of music then 3 s of silence "
                 "at 48 kHz in blocks of 512; written by tools/cpu_bench/run.py, read by tools/build_site.py",
        "measured": date.today().isoformat(),
        "commit": rev,
        "cpu": cpu_model(),
        "os": f"{platform.system()} {platform.machine()}",
        "rate": 48000,
        "block": 512,
        "plugins": dict(sorted(plugins.items())),
    }
    out.write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8")
    print(f"cpu_bench: {len(plugins)} plugins written to {out.relative_to(ROOT) if out.is_relative_to(ROOT) else out}")


if __name__ == "__main__":
    sys.dont_write_bytecode = True
    main(sys.argv[1:])

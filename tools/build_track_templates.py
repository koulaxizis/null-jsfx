#!/usr/bin/env python3
"""REAPER track templates of the Style Kits: DATA/TrackTemplates/<folder>/<Kit> Style Kit.RTrackTemplate.

One template per kit of tools/style_kits.json and per JSFX form (folder "NULL JSFX" with the plain
JSFX, "NULL JSFX GFX" with our interfaces, as the FX chains). Inserting it (Track > Insert track
from template) adds the whole kit at once: a folder track named after the kit that carries the mix
bus chain, and inside it one track per kit track with its FX chain, named after its role. The chains
are read from DATA/FXChains (tools/build_chains.py writes them), so a template always holds exactly
the chain files' plugins and values; a track that is played (an instrument or MIDI tool) takes MIDI
from every input and channel with monitoring on, a vocal track takes audio input 1. Nothing is
armed. A template cannot set the project's tempo or meter: the kit page gives them.

Usage: build_track_templates.py [--check]
"""
import argparse
import json
import re
import sys
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KITS = ROOT / "tools/style_kits.json"
CHAINS = ROOT / "DATA/FXChains"
OUT = ROOT / "DATA/TrackTemplates"
FOLDERS = ("NULL JSFX", "NULL JSFX GFX")
NS = uuid.UUID("6e1c5f0a-3b8e-4c4e-9a63-5f2d0d6a7b10")  # fixed: the same kit gives the same GUIDs
MIDI_ALL = 4096 + (63 << 5)  # REC input: MIDI, all devices, all channels
# the plugins that make sound only from notes or the transport, or that turn notes into notes
PLAYED = re.compile(r"^<JS null_jsfx/(?:gfx/)?(\w+?)(?:_gfx)?\.jsfx", re.M)


def instrument_or_midi(stems):
    """True when a chain holds a plugin of the Instruments or MIDI category (line 4 of the .jsfx)."""
    for s in stems:
        head = (ROOT / "DATA/Effects/null_jsfx" / f"{s}.jsfx").read_text(encoding="utf-8").splitlines()[:5]
        if any(line.strip() in ("//category: Instruments", "//category: MIDI") for line in head):
            return True
    return False


def guid(*parts):
    return "{" + str(uuid.uuid5(NS, "/".join(parts))).upper() + "}"


def track(kit, folder, name, chain, isbus, played):
    body = (CHAINS / folder / f"{chain}.RfxChain").read_text(encoding="utf-8")
    nch = 2
    m = re.match(r"REQUIRED_CHANNELS (\d+)\n", body)
    if m:
        nch, body = max(2, int(m.group(1))), body[m.end():]
    rec = f"REC 0 {MIDI_ALL} 1 0 0 0 0 0" if played else "REC 0 0 0 0 0 0 0 0"
    lines = [
        "<TRACK " + guid(kit, folder, name),
        f'  NAME "{name}"',
        "  VOLPAN 1 0 -1 -1 1",
        "  MUTESOLO 0 0 0",
        f"  ISBUS {isbus}",
        "  " + rec,
        f"  NCHAN {nch}",
        "  FX 1",
        "  TRACKID " + guid(kit, folder, name),
        "  MAINSEND 1 0",
        "  <FXCHAIN",
        "    SHOW 0",
        "    LASTSEL 0",
        "    DOCKED 0",
    ]
    # the chain's lines as they are, not indented: REAPER does not need it, and the installers and
    # tools/build_catalog.py find a chain's plugins by its "<JS " lines at the start of a line
    lines += body.rstrip("\n").split("\n")
    lines += ["  >", ">"]
    return lines


def template(kit, folder):
    tracks = kit["tracks"]
    lines = track(kit["id"], folder, f"{kit['name']} Style Kit", kit["bus"], "1 1", False)
    for i, t in enumerate(tracks):
        stems = PLAYED.findall((CHAINS / folder / f"{t['chain']}.RfxChain").read_text(encoding="utf-8"))
        lines += track(kit["id"], folder, t["role"], t["chain"], "2 -1" if i == len(tracks) - 1 else "0 0",
                       instrument_or_midi(stems))
    return "\n".join(lines) + "\n"


def files():
    """{path: text} of every template."""
    kits = json.loads(KITS.read_text(encoding="utf-8"))["kits"]
    out = {}
    for k in kits:
        for folder in FOLDERS:
            for chain in [t["chain"] for t in k["tracks"]] + [k["bus"]]:
                if not (CHAINS / folder / f"{chain}.RfxChain").exists():
                    sys.exit(f"build_track_templates: {k['id']}: no chain file {folder}/{chain}.RfxChain "
                             "(run tools/build_chains.py)")
            out[OUT / folder / f"{k['name']} Style Kit.RTrackTemplate"] = template(k, folder)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true", help="fail if a template is missing, stale or extra")
    args = ap.parse_args()
    want = files()
    have = set(OUT.glob("*/*.RTrackTemplate"))
    if args.check:
        bad = [p for p, t in want.items() if not p.exists() or p.read_text(encoding="utf-8") != t]
        extra = sorted(have - set(want))
        if bad or extra:
            sys.exit("build_track_templates: out of date: " + ", ".join(str(p.relative_to(ROOT)) for p in bad + extra)
                     + "; run python3 tools/build_track_templates.py")
        print(f"build_track_templates: up to date for {len(want)} templates")
        return
    for p in have - set(want):
        p.unlink()
    for p, t in want.items():
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(t, encoding="utf-8", newline="\n")
    print(f"build_track_templates: wrote {len(want)} templates")


if __name__ == "__main__":
    main()

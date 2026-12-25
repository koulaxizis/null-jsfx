#!/usr/bin/env python3
"""Writes web/kits/pocket_kits.json, the Pocket Kits for orOS Studio's Pocket, from
tools/pocket_kits.json (tempo, time signature, the Pocket FX knobs of each kit) and the REAPER
chains "Pocket <Name> Beat" and "Pocket <Name> Keys" of tools/build_chains.py.

Every track is a chain as the web runtime takes it (web/runtime/null-node.js): [{id, sliders}],
sliders by JSFX slider number with every value given (the chain's settings over the plugin's
defaults), so orOS loads a kit without reading a .jsfx header. "presets" names the factory
presets of Drum Machine and Chords the chains start from, "chains" the .RfxChain files.

Usage: build_kits.py           write it
       build_kits.py --check   exit 1 if it is out of date (used by CI)
"""
import json
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_chains  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/pocket_kits.json"
OUT = ROOT / "web/kits/pocket_kits.json"
TRACKS = ("Beat", "Keys")
FX = ("filter", "drive", "delay", "reverb")


def chain(name):
    for c in build_chains.CHAINS:
        if c[0] == name:
            return c[1]
    sys.exit(f"build_kits: there is no chain {name!r} in tools/build_chains.py")


def track(name):
    out = []
    for fx in chain(name):
        stem, values = fx[0], fx[1]
        sliders = {i + 1: d for i, (_, d, _, _, _) in enumerate(build_chains.parse_sliders(build_chains.PLUGINS / f"{stem}.jsfx"))}
        for i, v, _ in build_chains.resolve(f"{name}", stem, values):
            sliders[i + 1] = v
        out.append({"id": stem, "sliders": {str(k): (int(v) if float(v) == int(v) else v) for k, v in sliders.items()}})
    return out


def preset_of(name, stem):
    """The factory preset of stem whose values the chain's plugin has, or None."""
    want = dict(next(fx for fx in chain(name) if fx[0] == stem)[1])
    for pname, values in json.loads((ROOT / "tools/presets" / f"{stem}.json").read_text(encoding="utf-8")):
        if dict(values) == want:
            return pname
    return None


def render():
    src = json.loads(SOURCE.read_text(encoding="utf-8"))
    kits = []
    for k in src["kits"]:
        fx = k["pocket_fx"]
        if sorted(fx) != sorted(FX) or not all(0 <= fx[f] <= 100 for f in FX):
            sys.exit(f"build_kits: {k['id']}: pocket_fx needs {', '.join(FX)} in 0..100")
        names = {t: f"Pocket {'Lo-Fi' if k['id'] == 'lofi' else k['name']} {t}" for t in TRACKS}
        beat, keys = names["Beat"], names["Keys"]
        presets = {"drum_machine": preset_of(beat, "drum_machine"), "chords": preset_of(keys, "chords")}
        if None in presets.values():
            sys.exit(f"build_kits: {k['id']}: its chains must start from the Drum Machine and Chords presets")
        kits.append({
            "id": k["id"], "name": k["name"], "tempo": k["tempo"], "signature": k["signature"],
            "pocket_fx": {f: fx[f] for f in FX},
            "presets": presets,
            "chains": {t: f"FXChains/NULL JSFX/{names[t]}.RfxChain" for t in TRACKS},
            "tracks": [{"name": t, "chain": track(names[t])} for t in TRACKS],
        })
    doc = {"format": 1, "about": src["about"], "pocket_fx": src["pocket_fx"], "kits": kits}
    return json.dumps(doc, indent=1, ensure_ascii=False) + "\n"


def main():
    text = render()
    if "--check" in sys.argv:
        if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
            sys.exit("build_kits: web/kits/pocket_kits.json is out of date (run tools/build_kits.py)")
        print("build_kits: up to date")
        return
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(text, encoding="utf-8", newline="\n")
    print(f"build_kits: wrote {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()

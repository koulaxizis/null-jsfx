#!/usr/bin/env python3
"""NULL JSFX - native/param_symbols.json: what every native plugin stores for its parameters.

The file is generated, never edited by hand (Bible R14). Its source is the built plugins
themselves: the ctest params_<name> (native/test/params_dump.cpp) loads each CLAP, saves its
default state and writes the DPF symbols in their saved order, the parameter names, ranges,
defaults, integer flags and option labels, and the keys of its DPF states to
<build>/params/<name>.json.

  param_symbols.py --write <build>/params   merge the dumps into native/param_symbols.json
  param_symbols.py --check <build>/params   fail if a dump differs from native/param_symbols.json
                                            (the ctest param_symbols, after the params_* tests)

A build of some plugins only (build.sh --plugins) checks or writes those; entries of plugins
whose folder is gone from native/plugins/ are dropped on --write and reported on --check.

After a slider change: native/scripts/build.sh --test, then this script with --write, then
node web/tools/build.js (web/fx/params.json) and python3 tests/param_stability.py.
"""
import argparse
import json
import sys
from pathlib import Path

NATIVE = Path(__file__).resolve().parent.parent
OUT = NATIVE / "param_symbols.json"
FORMAT = 1


def load_dumps(folder):
    dumps = {}
    for f in sorted(Path(folder).glob("*.json")):
        dumps[f.stem] = json.loads(f.read_text(encoding="utf-8"))
    if not dumps:
        sys.exit(f"param_symbols: no dumps in {folder} (run the params_* ctests first)")
    return dumps


def render(plugins):
    """One parameter per line, so a diff shows exactly which symbol moved."""
    lines = ["{", f' "format": {FORMAT},', ' "plugins": {']
    ids = sorted(plugins)
    for n, pid in enumerate(ids):
        p = plugins[pid]
        lines.append(f'  {json.dumps(pid)}: {{')
        lines.append(f'   "clap": {json.dumps(p["clap"])}, "name": {json.dumps(p["name"], ensure_ascii=False)},')
        lines.append(f'   "states": {json.dumps(p["states"])},')
        params = p["params"]
        if not params:
            lines.append('   "params": []')
        else:
            lines.append('   "params": [')
            for k, q in enumerate(params):
                lines.append("    " + json.dumps(q, ensure_ascii=False) + ("," if k + 1 < len(params) else ""))
            lines.append("   ]")
        lines.append("  }" + ("," if n + 1 < len(ids) else ""))
    lines += [" }", "}"]
    return "\n".join(lines) + "\n"


def current():
    if not OUT.exists():
        return {}
    data = json.loads(OUT.read_text(encoding="utf-8"))
    if data.get("format") != FORMAT:
        sys.exit(f"param_symbols: {OUT} has format {data.get('format')}, this script writes {FORMAT}")
    return data["plugins"]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", metavar="DIR")
    mode.add_argument("--check", metavar="DIR")
    a = ap.parse_args()
    folders = {d.name for d in (NATIVE / "plugins").iterdir() if d.is_dir()}
    have = current()
    dumps = load_dumps(a.write or a.check)
    unknown = sorted(set(dumps) - folders)
    if unknown:
        sys.exit(f"param_symbols: dumps of plugins that have no folder in native/plugins: {', '.join(unknown)}")
    if a.write:
        merged = {k: v for k, v in have.items() if k in folders}
        merged.update(dumps)
        OUT.write_text(render(merged), encoding="utf-8")
        print(f"param_symbols: wrote {OUT.relative_to(NATIVE.parent)} ({len(merged)} plugins, {len(dumps)} from this build)")
        return
    errors = []
    for pid, d in sorted(dumps.items()):
        e = have.get(pid)
        if e is None:
            errors.append(f"{pid}: missing")
            continue
        for key in ("clap", "name", "states"):
            if e.get(key) != d[key]:
                errors.append(f"{pid}: {key} is {d[key]!r} in the build, {e.get(key)!r} in the file")
        ep, dp = e.get("params", []), d["params"]
        for k in range(max(len(ep), len(dp))):
            if k >= len(ep):
                errors.append(f"{pid}: parameter {k} {dp[k]['symbol']!r} is new")
            elif k >= len(dp):
                errors.append(f"{pid}: parameter {k} {ep[k]['symbol']!r} is gone from the build")
            elif ep[k] != dp[k]:
                errors.append(f"{pid}: parameter {k}: build {json.dumps(dp[k])}, file {json.dumps(ep[k])}")
    gone = sorted(set(have) - folders)
    errors += [f"{pid}: in the file, but native/plugins/{pid} is gone" for pid in gone]
    if errors:
        print("native/param_symbols.json is out of date:\n  " + "\n  ".join(errors))
        print("Run: python3 native/scripts/param_symbols.py --write <build>/params")
        sys.exit(1)
    print(f"param_symbols: {len(dumps)} plugins match native/param_symbols.json")


if __name__ == "__main__":
    main()

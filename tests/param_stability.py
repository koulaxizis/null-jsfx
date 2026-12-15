#!/usr/bin/env python3
"""NULL JSFX - released parameters keep their meaning (Bible R27).

A project saved in REAPER (or any host) keeps every NULL JSFX plugin's parameters by their DPF
symbol (CLAP/VST3 state) and by their position (automation envelopes, VST3/CLAP parameter ids,
the JSFX slider line). orOS Studio imports those projects through web/fx/params.json. So a
parameter that was released never changes its symbol, its position, its range or its options,
unless tools/param_migrations.json says what an old saved value becomes. Parameters appended
after the released ones are always fine (R11, R17).

The baseline is native/param_symbols.json as released: in the newest release tag that has the
file; before the first such release, the file on origin/main (so a pull request cannot change
what main already holds). --baseline <file> uses that file instead.

  python3 tests/param_stability.py               the check (CI, job lint of test.yml)
  python3 tests/param_stability.py --self-test   the checker's own cases
Exit code 0 when every released parameter is unchanged or covered by a migration.
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CURRENT = ROOT / "native/param_symbols.json"
MIGRATIONS = ROOT / "tools/param_migrations.json"
REL = "native/param_symbols.json"
CHANGES = {"rename", "remove", "range", "options", "order"}
MEANING = ("min", "max", "int", "enums")


def git(*args):
    r = subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True)
    return r.stdout if r.returncode == 0 else None


def baseline():
    tags = [t for t in (git("tag", "--list") or "").split() if re.fullmatch(r"\d+(\.\d+)*", t)]
    tags.sort(key=lambda t: [int(x) for x in t.split(".")], reverse=True)
    for t in tags:
        text = git("show", f"{t}:{REL}")
        if text is not None:
            return json.loads(text), f"release {t}"
    text = git("show", f"origin/main:{REL}")
    if text is not None:
        return json.loads(text), "origin/main (no release has the file yet)"
    return None, None


def check_migrations(migs):
    errors = []
    for n, m in enumerate(migs):
        where = f"tools/param_migrations.json entry {n + 1}"
        for key in ("plugin", "version", "symbol", "change", "note"):
            if not m.get(key):
                errors.append(f"{where}: no {key}")
        if m.get("change") not in CHANGES:
            errors.append(f"{where}: change must be one of {sorted(CHANGES)}")
        if m.get("change") == "rename" and not m.get("to"):
            errors.append(f"{where}: a rename needs to")
    return errors


def compare(base, cur, migs):
    """Every difference between a released parameter and the current one that no migration
    covers."""
    covered = {(m["plugin"], m["symbol"], m["change"]) for m in migs if m.get("plugin") and m.get("symbol")}
    renamed = {(m["plugin"], m["symbol"]): m.get("to") for m in migs if m.get("change") == "rename"}
    errors = []
    for pid, b in sorted(base["plugins"].items()):
        c = cur["plugins"].get(pid)
        if c is None:
            if (pid, "*", "remove") not in covered:
                errors.append(f"{pid}: the plugin is gone (R1; a migration with symbol \"*\", change remove)")
            continue
        if c["clap"] != b["clap"]:
            errors.append(f"{pid}: CLAP id {b['clap']!r} became {c['clap']!r} (R3: never)")
        for k, bp in enumerate(b["params"]):
            sym = bp["symbol"]
            if k >= len(c["params"]):
                # gone from the end: removed, or moved to an earlier place
                if (pid, sym, "remove") not in covered and (pid, sym, "order") not in covered:
                    errors.append(f"{pid}: parameter {k} {sym!r} was removed")
                continue
            cp = c["params"][k]
            if cp["symbol"] != sym:
                if renamed.get((pid, sym)) == cp["symbol"]:
                    pass
                elif (pid, sym, "order") in covered or (pid, sym, "remove") in covered:
                    continue
                else:
                    errors.append(f"{pid}: parameter {k} was {sym!r}, is {cp['symbol']!r} (renamed or moved)")
                    continue
            for key in MEANING:
                if bp.get(key) != cp.get(key):
                    kind = "options" if key == "enums" else "range"
                    if (pid, sym, kind) not in covered:
                        errors.append(f"{pid}: {sym} {key} was {bp.get(key)!r}, is {cp.get(key)!r}")
    return errors


def self_test():
    p = lambda s, **kw: dict({"symbol": s, "name": s, "min": 0, "max": 1, "def": 0}, **kw)
    plug = lambda *ps: {"plugins": {"x": {"clap": "tech.nulljsfx.x", "name": "X", "states": [], "params": list(ps)}}}
    base = plug(p("a"), p("b", int=True, max=2, enums=["1", "2", "3"]))
    cases = [
        ("unchanged", plug(p("a"), p("b", int=True, max=2, enums=["1", "2", "3"])), [], 0),
        ("appended", plug(p("a"), p("b", int=True, max=2, enums=["1", "2", "3"]), p("c")), [], 0),
        ("renamed", plug(p("z"), p("b", int=True, max=2, enums=["1", "2", "3"])), [], 1),
        ("renamed with migration", plug(p("z"), p("b", int=True, max=2, enums=["1", "2", "3"])),
         [{"plugin": "x", "symbol": "a", "change": "rename", "to": "z"}], 0),
        ("moved", plug(p("b", int=True, max=2, enums=["1", "2", "3"]), p("a")), [], 2),
        ("removed", plug(p("a")), [], 1),
        ("removed and moved up with migrations", plug(p("b", int=True, max=2, enums=["1", "2", "3"])),
         [{"plugin": "x", "symbol": "a", "change": "remove"}, {"plugin": "x", "symbol": "b", "change": "order"}], 0),
        ("range", plug(p("a", max=2), p("b", int=True, max=2, enums=["1", "2", "3"])), [], 1),
        ("option added", plug(p("a"), p("b", int=True, max=3, enums=["1", "2", "3", "4"])), [], 2),
        ("option added with migration", plug(p("a"), p("b", int=True, max=3, enums=["1", "2", "3", "4"])),
         [{"plugin": "x", "symbol": "b", "change": "range"}, {"plugin": "x", "symbol": "b", "change": "options"}], 0),
        ("default changed", plug(p("a", **{"def": 1}), p("b", int=True, max=2, enums=["1", "2", "3"])), [], 0),
        ("plugin gone", {"plugins": {}}, [], 1),
    ]
    bad = 0
    for name, cur, migs, want in cases:
        got = len(compare(base, cur, migs))
        if got != want:
            bad += 1
            print(f"FAIL {name}: {got} errors, expected {want}")
    print(f"param_stability self-test: {len(cases) - bad} of {len(cases)} cases pass")
    return bad == 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--baseline", metavar="FILE")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        sys.exit(0 if self_test() else 1)
    migs = json.loads(MIGRATIONS.read_text(encoding="utf-8"))["migrations"]
    errors = check_migrations(migs)
    if a.baseline:
        base, what = json.loads(Path(a.baseline).read_text(encoding="utf-8")), a.baseline
    else:
        base, what = baseline()
    if base is None:
        print("param_stability: no baseline yet (no release or origin/main has native/param_symbols.json)")
    else:
        cur = json.loads(CURRENT.read_text(encoding="utf-8"))
        errors += compare(base, cur, migs)
    if errors:
        print(f"Released parameters changed without a migration (baseline: {what}):\n  " + "\n  ".join(errors))
        print("A released symbol never changes (Bible R27). Append a new parameter instead, or add an entry to "
              "tools/param_migrations.json saying what an old saved value becomes.")
        sys.exit(1)
    if base is not None:
        n = sum(len(p["params"]) for p in base["plugins"].values())
        print(f"param_stability: {n} released parameters of {len(base['plugins'])} plugins unchanged (baseline: {what})")


if __name__ == "__main__":
    main()

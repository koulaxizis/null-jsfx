#!/usr/bin/env python3
"""NULL JSFX - the VST3/CLAP plugins tell the host the JSFX's units (Bible B55a, R30).

A host's generic parameter list, and a screen reader in it, read a native parameter's unit.
It must be the unit the JSFX slider names in its label ("Pitch (semitones)" -> semitones), so
every form reads the same. The plugin window may draw a short unit ("st"): a slider row of
native/plugins/<name>/*Sliders.hpp then gives the JSFX unit as its hostUnit (the tenth field
of DISTRHO::SliderInfo, native/common/NullSliders.hpp). Letter case is not compared.

The option names are checked by web/tools/params.js against native/param_symbols.json (which
the built plugins write); units are not in that file, so this script reads the slider tables.
Rows it cannot read (macros) are skipped and counted.

  python3 tests/host_units.py               the check (CI, job checks of test.yml)
  python3 tests/host_units.py --self-test   the row parser's own cases
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PARAMS = ROOT / "web/fx/params.json"
ROW = re.compile(r'^\s*\{\s*"([^"]*)",\s*"([a-z0-9_]+)",(.*)\}\s*,?\s*(//.*)?$')


def fields(rest):
    """The fields after the symbol, split at commas outside quotes."""
    out, cur, quoted = [], "", False
    for ch in rest:
        if ch == '"':
            quoted = not quoted
        if ch == "," and not quoted:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def host_unit(line):
    """(symbol, the unit the host gets) of one SliderInfo row, or None."""
    m = ROW.match(line)
    if not m:
        return None
    f = fields(m.group(3))  # min, max, def, unit, step, options, hostOptions, hostUnit
    if len(f) < 4 or not f[3].startswith('"'):
        return None
    unit = f[3].strip('"')
    if len(f) >= 8 and f[7] != "nullptr":
        if not f[7].startswith('"'):
            return None
        unit = f[7].strip('"')
    return m.group(2), unit


def self_test():
    cases = [
        ('    { "Pitch", "pitch", -24.0f, 24.0f, 0.0f, "st", 0.1f },', ("pitch", "st")),
        ('    { "Pitch", "pitch", -24.0f, 24.0f, 0.0f, "st", 0.1f, nullptr, nullptr, "semitones" },', ("pitch", "semitones")),
        ('    { "Mode", "mode", 0.0f, 1.0f, 0.0f, "", 1.0f, kModeOptions, kModeHostOptions },', ("mode", "")),
        ('    { "Mix", "mix", 0.0f, 100.0f, 100.0f, "%", 1.0f }, // appended', ("mix", "%")),
        ('    { "Octave", "octave", -2.0f, 2.0f, 0.0f, "oct", 1.0f, nullptr, nullptr, "" },', ("octave", "")),
        ('    { "A, B", "a_b", 0.0f, 1.0f, 0.0f, "dB" },', ("a_b", "dB")),
        ('    { "Band " n " Type", "band" n "_type", 0.0f, 7.0f, type, "", 1.0f, kTypeOptions },', None),
    ]
    bad = [(line, want, host_unit(line)) for line, want in cases if host_unit(line) != want]
    for line, want, got in bad:
        print(f"host_units self-test: {line!r} gave {got}, want {want}")
    print(f"host_units self-test: {len(cases) - len(bad)} of {len(cases)} cases pass")
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    plugins = json.loads(PARAMS.read_text(encoding="utf-8"))["plugins"]
    errors, checked, skipped = [], 0, 0
    for pid, p in sorted(plugins.items()):
        folder = ROOT / "native/plugins" / pid
        if not folder.is_dir():
            continue
        native = {}
        for f in sorted(folder.glob("*Sliders.hpp")):
            for line in f.read_text(encoding="utf-8").splitlines():
                if not line.lstrip().startswith("{ \""):
                    continue
                r = host_unit(line)
                if r is None:
                    skipped += 1
                else:
                    native.setdefault(r[0], (r[1], f.name))
        for s in p["sliders"]:
            if "param" not in s or s["symbol"] not in native:
                continue
            checked += 1
            unit, fname = native[s["symbol"]]
            if unit.lower() != s.get("unit", "").lower():
                errors.append(f"{pid}: {s['symbol']} tells the host {unit!r}, the JSFX says {s.get('unit', '')!r} "
                              f"({fname}: give the row the JSFX unit as its hostUnit)")
    for e in errors:
        print("host_units: " + e)
    print(f"host_units: {len(errors)} of {checked} native parameters tell the host another unit than the JSFX "
          f"({skipped} macro rows not read)")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())

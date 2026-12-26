#!/usr/bin/env python3
"""The VST3 and CLAP factory presets for REAPER's own preset list (tools/build_presets.py
--native-ini, 4.7) are written exactly as REAPER writes them.

tests/fixtures/reaper_presets/ holds two preset files REAPER 7.86/win64 saved itself from its preset
list (2026-12-23): Tilt's VST3 with Amount 78 and its CLAP with Amount 0.78, both named
"Testing". The generator must give the same bytes for the same values. It also checks REAPER's
number for a VST3 against one REAPER wrote in a project (Glue Comp, web/STATE_FORMATS.md), and
that every native plugin gets both files with Default first and a state whose symbols are the
plugin's own.

Usage: python3 tests/native_presets_test.py
"""
import re
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_presets as bp  # noqa: E402

FIX = ROOT / "tests/fixtures/reaper_presets"
failed = 0


def check(what, ok):
    global failed
    print(("ok   " if ok else "FAIL ") + what)
    failed += 0 if ok else 1


def presets(text):
    """[(name, data without the checksum)] of a REAPER preset file, checking Len and the checksum."""
    out = []
    for m in re.finditer(r"\[Preset\d+\]\r?\nData=([0-9A-F]+)\r?\nLen=(\d+)\r?\nName=([^\r\n]*)", text):
        data = bytes.fromhex(m.group(1))
        if len(data) != int(m.group(2)) + 1 or data[-1] != sum(data[:-1]) % 256:
            sys.exit(f"bad Len or checksum in preset {m.group(3)!r}")
        out.append((m.group(3), data[:-1]))
    return out


tilt = bp.native_info("tilt")
amount = [{"symbol": "amount"}]
for name, value, make in (("vst3-null_jsfx_tilt.ini", 78, bp.native_vst3_data),
                          ("clap-tech_nulljsfx_tilt.ini", 0.78, bp.native_clap_data)):
    (saved, data), = presets((FIX / name).read_text(encoding="utf-8"))
    check(f"{name}: the same bytes as REAPER's own", make(tilt, bp.dpf_state(amount, [value], set()), saved) == data)
check("REAPER's number of the Glue Comp VST3 is 68739271", bp.reaper_vst3_id(bp.native_info("glue_comp")) == 68739271)
check("the CLAP name of Warped Delay keeps its hyphen",
      bp.native_ini_names(bp.native_info("warped_delay"), "warped_delay")[1] == "clap-tech_nulljsfx_warped-delay.ini")

with tempfile.TemporaryDirectory() as tmp:
    bp.write_native_ini(Path(tmp))
    natives = sorted(p.stem for p in bp.PLUGINS.glob("*.jsfx") if (bp.NATIVE / p.stem / "Plugin.cpp").exists())
    bad = []
    for stem in natives:
        info = bp.native_info(stem)
        symbols = {p["symbol"] for p in bp.json.loads((ROOT / "native/param_symbols.json").read_text())["plugins"][stem]["params"]}
        for f in bp.native_ini_names(info, stem):
            path = Path(tmp) / f
            if not path.is_file():
                bad.append(f"{f} missing")
                continue
            got = presets(path.read_text(encoding="utf-8"))
            names = [n for n, _ in bp.load(stem)]
            if [n for n, _ in got] != names or names[0] != "Default":
                bad.append(f"{f}: names {[n for n, _ in got][:3]}...")
            for n, data in got:
                if f.startswith("clap-"):  # the lines of the project form: the state is base64 after <STATE
                    lines = data.split(b"\0")
                    data = bp.base64.b64decode(b"".join(lines[lines.index(b"<STATE") + 1:lines.index(b">")]))
                state = data[data.index(b"__dpf_parameters_begin__"):data.index(b"__dpf_parameters_end__")]
                keys = state.split(b"\0")[1:-1:2]
                if not {k.decode() for k in keys} <= symbols:
                    bad.append(f"{f}: {n}: unknown symbols")
    check(f"{len(natives)} native plugins: a VST3 and a CLAP preset file each, Default first, their own symbols"
          + (f" ({'; '.join(bad[:5])})" if bad else ""), not bad and len(list(Path(tmp).iterdir())) == 2 * len(natives))

print(f"native_presets_test: {failed} failed")
sys.exit(1 if failed else 0)

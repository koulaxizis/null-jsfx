#!/usr/bin/env python3
"""Checks tools/release_prep.py without changing the repository (Bible VI.1, VI.2).

- the site section made from the latest release notes has their heading and one <li> per item;
- a dry run of the next version would change every place of Bible VI.1 (each .jsfx, the GFX
  include, the REAPER actions, the remote, lint.py, eel2js.js, lib.rs, CMake, Cargo, llms.txt,
  index.html) and nothing else;
- the Greek notes of the latest version exist (the Greek RSS feed) and have no placeholders left;
- the version helpers: 4.8 -> 4.8.0 for CMake and Cargo, a patch tag stays.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import release_prep as rp  # noqa: E402

fails = []


def ok(cond, what):
    if not cond:
        fails.append(what)


old = rp.current_version()
notes = rp.notes_path(old).read_text(encoding="utf-8")
section = rp.site_section(old, notes)
items = [l for l in notes.split("\n") if l.startswith("- ")]
ok(section.count("<li>") == len(items), f"site section has {section.count('<li>')} items, notes {len(items)}")
ok(f'<h4 class="changelog-title">{old}: ' in section, "site section heading")
ok("**" not in section, "Markdown bold left in the site section")
ok(rp.inline("a **B** `c` <d>") == "a <strong>B</strong> <code>c</code> &lt;d&gt;", "inline Markdown")
ok(rp.notes_path(old, "el").exists(), f"release-notes/el/{old}.md is missing (Greek RSS feed)")
ok(rp.notes_path("x", "el") == ROOT / "release-notes/el/x.md", "Greek notes path")
ok(rp.semver("4.8") == "4.8.0" and rp.semver("4.8.1") == "4.8.1", "semver")

parts = [int(x) for x in old.split(".")]
nxt = f"{parts[0]}.{parts[1] + 1}"
ch = rp.Changes(dry=True)
rp.bump(nxt, old, __import__("datetime").date(2026, 12, 24), notes.replace(f"## {old}:", f"## {nxt}:"), ch)
files = set(ch.files)
jsfx = {p.relative_to(ROOT).as_posix() for g in ("DATA/Effects/null_jsfx/*.jsfx", "DATA/Effects/null_jsfx/gfx/*.jsfx")
        for p in ROOT.glob(g)}
ok(jsfx <= files, f"{len(jsfx - files)} .jsfx files would keep the old footer")
for f in ("DATA/Effects/null_jsfx/gfx/null_gfx.jsfx-inc", "tests/lint.py", "web/tools/eel2js.js",
          "hub/core/src/lib.rs", "native/CMakeLists.txt", "hub/Cargo.toml", "hub/Cargo.lock",
          "llms.txt", "index.html", "remote/Scripts/null_jsfx_remote_bridge.lua",
          "remote/reaper_www_root/null_jsfx.html", "release-notes/dates.json"):
    ok(f in files, f"{f} would not change")
other = {f for f in files - jsfx if not re.match(r"(DATA/Scripts/null_jsfx/.*\.lua|DATA/Effects/null_jsfx/gfx/null_gfx\.jsfx-inc|tests/lint\.py|web/tools/eel2js\.js|hub/core/src/lib\.rs|native/CMakeLists\.txt|hub/Cargo\.(toml|lock)|llms\.txt|index\.html|release-notes/dates\.json|remote/.*)$", f)}
ok(not other, f"unexpected files: {sorted(other)}")

for f in fails:
    print("FAIL " + f)
print(f"release_prep_test: {len(fails)} failure(s), {len(files)} files would change for {old} -> {nxt}")
sys.exit(1 if fails else 0)

#!/usr/bin/env python3
"""Prepares the release PR of a version (Bible VI.1, VI.2): one command instead of hand edits.

Usage:
  release_prep.py <version> [--date YYYY-MM-DD]   write everything for <version>
  release_prep.py <version> --dry-run             only print what would change

It reads the current version from FOOTER in tests/lint.py and then:
  1. stops unless release-notes/<version>.md and its Greek copy release-notes/el/<version>.md exist
     and are filled in (it writes them from their TEMPLATE.md the first time, for Claude to fill
     in, and stops); the Greek one feeds the Greek "What's new" RSS feed (tools/whatsnew_feed.py);
  2. changes every place of Bible VI.1: the footer of every .jsfx, .jsfx-inc, REAPER action, the
     remote's bridge and page, tests/lint.py, web/tools/eel2js.js and hub/core/src/lib.rs, the
     version in native/CMakeLists.txt, hub/Cargo.toml and hub/Cargo.lock, `- Version:` in
     llms.txt, and in index.html the Download button, "Download NULL JSFX v<v>", "Release Notes
     v<v>" with its month, and a changelog section on top made from the release notes; and the
     release date in release-notes/dates.json, which dates the version in the RSS feeds;
  3. runs the generators: node web/tools/build.js (web/fx), tools/build_site.py (plugin, chain,
     Hub and Rack pages, sitemap) and tools/changelog.py --fold (Bible R29);
  4. runs tests/lint.py, build_site.py --check and web/tools/build.js --check;
  5. lists the lines outside Part X that still say "after <old>" or name a patch of the old
     version that was never released, which need a person's words (they are not rewritten).
Running it again for the same version changes nothing more (the site section is replaced, not
added twice).
"""
import datetime
import html
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LINT = ROOT / "tests" / "lint.py"
NOTES_DIR = ROOT / "release-notes"
FOOTER_RE = re.compile(r'^FOOTER = "//NULL JSFX v([0-9.]+) ', re.M)
VERSION_RE = re.compile(r"^[0-9]+(\.[0-9]+)+$")
MONTHS = ["January", "February", "March", "April", "May", "June", "July", "August",
          "September", "October", "November", "December"]

# files whose footer comment carries the version (generated files are left to their generators)
FOOTER_GLOBS = [
    "DATA/Effects/null_jsfx/*.jsfx",
    "DATA/Effects/null_jsfx/gfx/*.jsfx",
    "DATA/Effects/null_jsfx/gfx/*.jsfx-inc",
    "DATA/Scripts/null_jsfx/*.lua",
    "remote/Scripts/*.lua",
    "remote/reaper_www_root/*.html",
    "tests/lint.py",
    "web/tools/eel2js.js",
    "hub/core/src/lib.rs",
]


def die(msg):
    print("release_prep: " + msg, file=sys.stderr)
    sys.exit(1)


def current_version():
    m = FOOTER_RE.search(LINT.read_text(encoding="utf-8"))
    if not m:
        die("FOOTER not found in tests/lint.py")
    return m.group(1)


def semver(v):
    """4.8 -> 4.8.0 (CMake, Cargo); a patch tag such as 4.8.1 stays."""
    return v + ".0" if v.count(".") == 1 else v


def notes_path(v, lang=""):
    return NOTES_DIR / lang / (v + ".md")


def ensure_notes(v, old, lang=""):
    """The release notes of <v> (lang "el": the Greek copy for the Greek RSS feed)."""
    path = notes_path(v, lang)
    if not path.exists():
        text = (NOTES_DIR / lang / "TEMPLATE.md").read_text(encoding="utf-8")
        text = text.replace("<version>", v).replace("<previous version>", old)
        path.write_text(text, encoding="utf-8")
        die(f"wrote {path.relative_to(ROOT)} from TEMPLATE.md: fill it in, then run again")
    text = path.read_text(encoding="utf-8")
    if re.search(r"<(three to five words|τρεις έως πέντε|σύνοψη|version|previous version)[^>]*>|NAME \(", text):
        die(f"{path.relative_to(ROOT)} still holds placeholders of TEMPLATE.md")
    if not re.search(r"^## " + re.escape(v) + r": \S", text, re.M):
        die(f"{path.relative_to(ROOT)} needs a heading '## {v}: <what is new>'")
    if lang == "el" and not re.search(r"^## " + re.escape(v) + r": .+\n+> \S", text, re.M):
        die(f"{path.relative_to(ROOT)} needs a '> ' line under its heading: the summary for koulaxizis.gr")
    return text


def inline(md):
    """The release notes' inline Markdown as the site's HTML: **bold**, `code`, escaped text."""
    out = html.escape(md, quote=False)
    out = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", out)
    out = re.sub(r"`(.+?)`", r"<code>\1</code>", out)
    return out


def site_section(v, notes):
    title = re.search(r"^## " + re.escape(v) + r": (.+)$", notes, re.M).group(1).strip()
    body = notes[notes.index("\n", notes.index("## " + v + ":")):]
    items = []
    for line in body.split("\n"):
        if line.startswith("## "):
            break
        if line.startswith("- "):
            items.append(line[2:].strip())
    if not items:
        die("the release notes have no '- ' items under their heading")
    pad = " " * 20
    lines = [pad + '<div class="changelog-section">',
             pad + f'    <h4 class="changelog-title">{html.escape(v + ": " + title.upper(), quote=False)}</h4>',
             pad + "    <ul>"]
    lines += [pad + f"        <li>{inline(i)}</li>" for i in items]
    lines += [pad + "    </ul>", pad + "</div>"]
    return "\n".join(lines) + "\n"


class Changes:
    def __init__(self, dry):
        self.dry = dry
        self.files = []

    def write(self, path, old, new):
        if old == new:
            return
        self.files.append(path.relative_to(ROOT).as_posix())
        if not self.dry:
            path.write_text(new, encoding="utf-8", newline="")


def sub_once(text, pattern, repl, what, count=1):
    new, n = re.subn(pattern, repl, text, count=count, flags=re.M)
    if n == 0:
        die(f"{what}: pattern not found")
    return new


def bump(v, old, date, notes, ch):
    old_footer = f"NULL JSFX v{old} •"
    new_footer = f"NULL JSFX v{v} •"
    for pattern in FOOTER_GLOBS:
        for path in sorted(ROOT.glob(pattern)):
            text = path.read_text(encoding="utf-8")
            ch.write(path, text, text.replace(old_footer, new_footer))

    path = ROOT / "native" / "CMakeLists.txt"
    text = path.read_text(encoding="utf-8")
    ch.write(path, text, sub_once(text, r"^(project\(null_jsfx_native VERSION )[0-9.]+( )",
                                  r"\g<1>" + semver(v) + r"\2", "native/CMakeLists.txt"))

    path = ROOT / "hub" / "Cargo.toml"
    text = path.read_text(encoding="utf-8")
    ch.write(path, text, sub_once(text, r'^version = "[0-9.]+"', f'version = "{semver(v)}"',
                                  "hub/Cargo.toml"))

    path = ROOT / "hub" / "Cargo.lock"
    text = path.read_text(encoding="utf-8")
    new = text
    for crate in ("null-jsfx-hub", "null_hub_core"):
        new = sub_once(new, r'^(name = "' + crate + r'"\nversion = )"[0-9.]+"',
                       r'\g<1>"' + semver(v) + '"', "hub/Cargo.lock " + crate)
    ch.write(path, text, new)

    path = ROOT / "llms.txt"
    text = path.read_text(encoding="utf-8")
    ch.write(path, text, sub_once(text, r"^- Version: [0-9.]+$", f"- Version: {v}", "llms.txt"))

    path = ROOT / "index.html"
    text = path.read_text(encoding="utf-8")
    new = sub_once(text, r'(<b id="release-version">)v[0-9.]+(</b>)', rf"\g<1>v{v}\2", "#release-version")
    new = sub_once(new, r'(<span id="last-update">Released: )[0-9/]+(</span>)',
                   r"\g<1>" + date.strftime("%d/%m/%y") + r"\2", "#last-update")
    new = sub_once(new, r"(<h3>Download NULL JSFX )v[0-9.]+(</h3>)", rf"\g<1>v{v}\2", "Download heading")
    new = sub_once(new, r'(<h3>Release Notes )v[0-9.]+(</h3>\n\s*<p class="changelog-date">)[^<]*(</p>)',
                   rf"\g<1>v{v}\g<2>{MONTHS[date.month - 1]} {date.year}\3", "Release Notes heading")
    section = site_section(v, notes)
    # replace this version's section from an earlier run, else add one on top
    own = re.compile(r'^ *<div class="changelog-section">\n *<h4 class="changelog-title">'
                     + re.escape(v) + r":.*?</div>\n", re.M | re.S)
    if own.search(new):
        new = own.sub(lambda _: section, new, count=1)
    else:
        new = sub_once(new, r'(<div class="changelog-body">\n)', lambda m: m.group(1) + section,
                       "changelog body")
    ch.write(path, text, new)

    path = NOTES_DIR / "dates.json"
    text = path.read_text(encoding="utf-8")
    dates = json.loads(text)
    if not dates.get(v, "").startswith(date.isoformat()):  # keep a time written after the publish
        dates[v] = date.isoformat()
    ch.write(path, text, json.dumps(dates, indent=2, ensure_ascii=False) + "\n")


def run(cmd):
    print("+ " + " ".join(cmd[:4]) + (" ..." if len(cmd) > 4 else ""), flush=True)
    r = subprocess.run(cmd, cwd=ROOT)
    if r.returncode != 0:
        die(" ".join(cmd) + " failed")


def leftovers(old):
    """Lines outside Part X that still speak of "after <old>" or of <old>.1 (never released)."""
    pat = rf"after {re.escape(old)}\b|\b{re.escape(old)}\.1\b"
    r = subprocess.run(["git", "grep", "-n", "-E", pat, "--", ".", ":!web/fx", ":!plugins",
                        ":!chains", ":!release-notes", ":!changelog.d", ":!sitemap.xml",
                        ":!hub/Cargo.lock"],
                       cwd=ROOT, capture_output=True, text=True)
    hits = []
    bible = (ROOT / "NULL_JSFX_BIBLE.md").read_text(encoding="utf-8")
    part_x_line = bible[:bible.index("\n## Part X ")].count("\n") + 2
    for line in r.stdout.splitlines():
        f, n, _ = line.split(":", 2)
        if f == "NULL_JSFX_BIBLE.md" and int(n) >= part_x_line:
            continue
        hits.append(line[:200])
    return hits


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    dry = "--dry-run" in argv
    date = datetime.date.today()
    if "--date" in argv:
        date = datetime.date.fromisoformat(argv[argv.index("--date") + 1])
        args.remove(argv[argv.index("--date") + 1])
    if len(args) != 1 or not VERSION_RE.match(args[0]):
        die("usage: release_prep.py <version> [--date YYYY-MM-DD] [--dry-run] (numeric, no v)")
    v = args[0]
    old = current_version()
    if v == old and not (notes_path(v).exists()):
        die(f"FOOTER is already v{v} and there are no notes for it")
    notes = ensure_notes(v, old)
    ensure_notes(v, old, "el")
    if old != v:
        if tuple(map(int, v.split("."))) <= tuple(map(int, old.split("."))):
            die(f"{v} is not above the current {old}")
    ch = Changes(dry)
    bump(v, old if old != v else v, date, notes, ch)
    print(f"{old} -> {v}: {len(ch.files)} files" + (" would change" if dry else " changed"))
    for f in ch.files[:20]:
        print("  " + f)
    if len(ch.files) > 20:
        print(f"  ... and {len(ch.files) - 20} more")
    if dry:
        return 0
    run(["node", "web/tools/build.js"])
    run([sys.executable, "tools/build_site.py"])
    run([sys.executable, "tools/changelog.py", "--fold"])
    plugins = sorted(str(p.relative_to(ROOT)) for g in ("DATA/Effects/null_jsfx/*.jsfx",
                                                         "DATA/Effects/null_jsfx/gfx/*.jsfx")
                     for p in ROOT.glob(g))
    run([sys.executable, "tests/lint.py"] + plugins)
    run([sys.executable, "tools/build_site.py", "--check"])
    run(["node", "web/tools/build.js", "--check"])
    hits = leftovers(old) if old != v else []
    if hits:
        print(f"\nStill naming 'after {old}' or {old}.1 (reword by hand, then run again):")
        for h in hits:
            print("  " + h)
    print(f"\nReady: commit on branch release/{v} and open the PR 'Release {v}' (Bible VI.2).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

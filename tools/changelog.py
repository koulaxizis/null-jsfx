#!/usr/bin/env python3
"""Changelog fragments: each pull request writes its Part X entry as its own file (R29).

Every PR used to append its changelog entry at the end of NULL_JSFX_BIBLE.md (Part X) and its
decision at the top of Part VII, so any two open PRs conflicted there and had to merge one by
one. Now a PR adds one file, `changelog.d/<YYYY-MM-DD>-<slug>.md`, and never edits Part X or
the top of Part VII itself; the release (or any PR whose only job is folding) moves the
fragments into the Bible with `--fold`.

A fragment holds exactly one Part X entry, in the usual format:

    ### YYYY-MM-DD — <area> <version or PR> — <title>
    - **Why:** ...
    - **Changes:** ...

and, optionally, after a line that reads exactly `<!-- Part VII -->`, one or more Part VII
decision bullets (`- **YYYY-MM-DD · topic** — ...`). Fold appends the entries to the end of
Part X, oldest first (ties by file name), and puts the decisions at the top of Part VII,
newest first. An entry dated before the last entry already in Part X (a PR that stayed open
across a fold) takes that last date, and its heading keeps its own date as "(written ...)",
so Part X stays in order (R26).

Usage:
  changelog.py --check            check every fragment (CI, test.yml)
  changelog.py --check-pr BASE    also fail if this branch adds Part X entries or Part VII
                                  decisions by hand instead of through a fragment (CI on PRs)
  changelog.py --fold             move every fragment into the Bible and delete it
Exit status 1 on any problem.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIBLE = ROOT / "NULL_JSFX_BIBLE.md"
FRAGMENTS = ROOT / "changelog.d"
NAME = re.compile(r"^\d{4}-\d{2}-\d{2}-[a-z0-9][a-z0-9-]*\.md$")
HEAD = re.compile(r"^### (\d{4}-\d{2}-\d{2}) — \S")
DECISION = re.compile(r"^- \*\*(\d{4}-\d{2}-\d{2}) · ")
PART_VII_MARK = "<!-- Part VII -->"
PART_X = "\n## Part X "
PART_VII = "\n## Part VII "
VII_INTRO_END = "were not re-checked one by one.\n\n"


def fragment_files():
    if not FRAGMENTS.is_dir():
        return []
    return sorted(p for p in FRAGMENTS.iterdir() if p.suffix == ".md" and p.name != "README.md")


def parse(path):
    """Returns (date, entry text, [decision bullets], [errors])."""
    errors = []
    if not NAME.match(path.name):
        errors.append("name must be YYYY-MM-DD-<slug>.md (lowercase, digits, hyphens)")
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n").strip("\n")
    entry, _, vii = text.partition("\n" + PART_VII_MARK + "\n")
    if text.endswith("\n" + PART_VII_MARK):
        errors.append(f"{PART_VII_MARK} with no decision after it")
    lines = entry.split("\n")
    m = HEAD.match(lines[0])
    if not m:
        errors.append("first line must be '### YYYY-MM-DD — <area> <version or PR> — <title>'")
    elif not path.name.startswith(m.group(1)):
        errors.append(f"file name date must match the heading date {m.group(1)}")
    if any(l.startswith("### ") or l.startswith("## ") for l in lines[1:]):
        errors.append("one entry per fragment: no other '##' or '###' heading")
    if len(lines) < 2 or not any(l.startswith("- ") for l in lines[1:]):
        errors.append("the entry needs its bullets (Why, Changes, Files, Tests, ...)")
    decisions = []
    if vii.strip():
        for block in re.split(r"\n(?=- )", vii.strip()):
            if not DECISION.match(block):
                errors.append(f"Part VII lines must be '- **YYYY-MM-DD · topic** — ...': {block[:60]!r}")
            decisions.append(block.rstrip())
    return (m.group(1) if m else ""), entry.rstrip(), decisions, errors


def check():
    errs = []
    for p in fragment_files():
        errs += [f"changelog.d/{p.name}: {e}" for e in parse(p)[3]]
    return errs


def part_x_dates(text):
    start = text.find(PART_X)
    return [m.group(1) for m in re.finditer(r"^### (\d{4}-\d{2}-\d{2})\b", text[start:], re.M)]


def part_vii_decisions(text):
    a, b = text.find(PART_VII), text.find("\n## Part VIII ")
    return {l for l in text[a:b].split("\n") if DECISION.match(l)}


def check_pr(base):
    """Part X entries and Part VII decisions come only from fragments: a branch that adds
    them to the Bible by hand must also delete fragments (that is, be a fold)."""
    try:
        old = subprocess.run(["git", "show", f"{base}:NULL_JSFX_BIBLE.md"], cwd=ROOT,
                             check=True, capture_output=True, text=True).stdout
        removed = subprocess.run(["git", "diff", "--name-only", "--diff-filter=D", base, "--",
                                  "changelog.d/"], cwd=ROOT, check=True, capture_output=True,
                                 text=True).stdout.split()
    except subprocess.CalledProcessError as e:
        return [f"cannot read {base}: {e.stderr.strip()}"]
    new = BIBLE.read_text(encoding="utf-8")
    if removed:
        return []
    errs = []
    added = len(part_x_dates(new)) - len(part_x_dates(old))
    if added > 0:
        errs.append(f"{added} new Part X entr{'y' if added == 1 else 'ies'} in the Bible: "
                    "write it as changelog.d/<YYYY-MM-DD>-<slug>.md instead (R29)")
    extra = part_vii_decisions(new) - part_vii_decisions(old)
    if extra:
        errs.append(f"{len(extra)} new Part VII decision(s) in the Bible: put them in the "
                    f"fragment after a '{PART_VII_MARK}' line instead (R29)")
    return errs


def fold():
    errs = check()
    if errs:
        return errs
    files = fragment_files()
    if not files:
        print("changelog: no fragments to fold")
        return []
    text = BIBLE.read_text(encoding="utf-8")
    parsed = sorted(((parse(p), p) for p in files), key=lambda t: (t[0][0], t[1].name))
    last = (part_x_dates(text) or [""])[-1]
    entries, decisions = [], []
    for (date, entry, dec, _), _p in parsed:
        if date < last:
            head, _, rest = entry.partition("\n")
            entry = f"### {last}{head[len('### ') + 10:]} (written {date})\n{rest}"
        entries.append(entry)
        decisions += dec
    text = text.rstrip("\n") + "\n\n" + "\n\n".join(entries) + "\n"
    a = text.find(VII_INTRO_END, text.find(PART_VII))
    if decisions and a < 0:
        return ["Part VII intro not found"]
    for d in sorted(decisions, key=lambda d: DECISION.match(d).group(1)):
        # newest first: before the first decision of the same date or older
        date, i = DECISION.match(d).group(1), a + len(VII_INTRO_END)
        for m in re.finditer(r"^- \*\*(\d{4}-\d{2}-\d{2}) · ", text[i:text.find("\n## Part VIII ")], re.M):
            if m.group(1) <= date:
                i += m.start()
                break
        else:
            return [f"no place in Part VII for {d[:60]!r}"]
        text = text[:i] + d + "\n" + text[i:]
    BIBLE.write_text(text, encoding="utf-8")
    for p in files:
        p.unlink()
    print(f"changelog: folded {len(entries)} entr{'y' if len(entries) == 1 else 'ies'} "
          f"and {len(decisions)} decision(s) into the Bible")
    return []


def main(argv):
    if argv[:1] == ["--fold"]:
        errs = fold()
    elif argv[:1] == ["--check-pr"] and len(argv) == 2:
        errs = check() + check_pr(argv[1])
    elif argv in ([], ["--check"]):
        errs = check()
    else:
        print(__doc__)
        return 2
    for e in errs:
        print(f"CHANGELOG {e}")
    if argv[:1] != ["--fold"]:
        print(f"changelog: {len(fragment_files())} fragment(s), {len(errs)} problem(s)")
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

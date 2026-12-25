#!/usr/bin/env python3
"""Model-free check of the upstream pins Dependabot cannot see (.github/workflows/dependabot-gate.yml).

Christos 2026-12-24 (plan Σ19): Dependabot replaces the weekly dependency routine. Dependabot
reads lockfiles and action pins; it cannot read the commit and tag pins below, so this script
compares each with its upstream, with `git ls-remote` only (no API, no model):
  DPF              DPF_GIT_SHA in native/CMakeLists.txt     vs the head of DPF's main branch
  ysfx             ysfx_rev in tests/run.sh                  vs the head of ysfx's default branch
  pluginval        PLUGINVAL_TAG in native.yml               vs pluginval's newest version tag
  clap-validator   CLAP_VALIDATOR_REV in native.yml          vs the head of its default branch
  VST3 SDK         VST3_SDK_REV in native.yml                vs the commit of the SDK's newest v3 tag
  REAPER           the version on reaper.fm/download.php     vs the one this script saw last time
Writes a Markdown report with a hidden JSON line of what it saw (--report). The workflow keeps one
issue labelled `upstream-versions` open while anything differs and closes it when nothing does;
it comments when the list changes, and the Monday digest hands a new item to Claude. Moving a pin
is never done here: DPF carries patches (third_party/dpf) and a new DPF needs the R17 tests.

  upstream_check.py [--report FILE] [--previous FILE]   (previous: last report, for REAPER)
  upstream_check.py --self-test
Exit status 0 when every pin matches, 1 when something differs, 2 when a lookup failed.
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NATIVE_YML = ROOT / ".github/workflows/native.yml"
MARK = "<!-- upstream-check: "
UA = "NULL-JSFX-upstream-check (+https://github.com/koulaxizis/null-jsfx)"


def pin(path, pattern):
    m = re.search(pattern, path.read_text(encoding="utf-8"), re.M)
    if not m:
        raise ValueError(f"pin {pattern!r} not found in {path.relative_to(ROOT)}")
    return m.group(1)


def ls_remote(url, *refs):
    r = subprocess.run(["git", "ls-remote", url, *refs], capture_output=True, text=True, timeout=60)
    if r.returncode != 0:
        raise RuntimeError(f"git ls-remote {url}: {r.stderr.strip()}")
    return [line.split("\t") for line in r.stdout.splitlines() if "\t" in line]


def vkey(tag):
    """Sort key for tags such as v2.0.0-beta3, 0.4.1 or v3.8.1_build_84."""
    nums = [int(x) for x in re.findall(r"\d+", tag)]
    pre = 0 if re.search(r"(alpha|beta|rc)", tag, re.I) else 1
    core = nums[:3] + [0] * (3 - len(nums[:3]))
    return core + [pre] + nums[3:]


def newest_tag(refs, keep=lambda t: True):
    """(tag, commit) of the newest tag; annotated tags resolve to their commit (^{})."""
    commits = {}
    for sha, ref in refs:
        if not ref.startswith("refs/tags/"):
            continue
        name = ref[len("refs/tags/"):]
        if name.endswith("^{}"):
            commits[name[:-3]] = sha
        else:
            commits.setdefault(name, sha)
    tags = [t for t in commits if keep(t)]
    if not tags:
        return None, None
    best = max(tags, key=vkey)
    return best, commits[best]


def reaper_latest():
    req = urllib.request.Request("https://www.reaper.fm/download.php", headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=30) as r:
        page = r.read().decode("utf-8", "replace")
    # the page also names old versions (e.g. for old macOS): take the highest one
    found = re.findall(r"REAPER\s*v?(\d+\.\d+[a-z0-9.]*)", page)
    if not found:
        raise ValueError("no version found on reaper.fm/download.php")
    return newest_version(found)


def newest_version(versions):
    return max(versions, key=lambda v: [int(x) for x in re.findall(r"\d+", v)])


def check(previous):
    rows, problems = [], []

    def row(name, used, latest, note=""):
        same = used == latest
        rows.append((name, used, latest, "same" if same else "differs", note))

    try:
        dpf = pin(ROOT / "native/CMakeLists.txt", r"^set\(DPF_GIT_SHA (\w+)\)")
        head = ls_remote("https://github.com/DISTRHO/DPF.git", "refs/heads/main")[0][0]
        row("DPF (main)", dpf[:12], head[:12], "patches in native/third_party/dpf")
    except Exception as e:  # noqa: BLE001 - report every failed lookup and go on
        problems.append(f"DPF: {e}")
    try:
        ysfx = pin(ROOT / "tests/run.sh", r"^ysfx_rev=(\w+)")
        head = ls_remote("https://github.com/jpcima/ysfx.git", "HEAD")[0][0]
        row("ysfx (HEAD)", ysfx[:12], head[:12], "tests only")
    except Exception as e:  # noqa: BLE001
        problems.append(f"ysfx: {e}")
    try:
        used = pin(NATIVE_YML, r"PLUGINVAL_TAG: (\S+)")
        tag, _ = newest_tag(ls_remote("--tags", "https://github.com/Tracktion/pluginval.git"),
                            keep=lambda t: re.match(r"v?\d", t) is not None)
        row("pluginval (tag)", used, tag, "CI validator")
    except Exception as e:  # noqa: BLE001
        problems.append(f"pluginval: {e}")
    try:
        used = pin(NATIVE_YML, r"CLAP_VALIDATOR_REV: (\w+)")
        url = "https://github.com/free-audio/clap-validator.git"
        head = ls_remote(url, "HEAD")[0][0]
        tag, _ = newest_tag(ls_remote("--tags", url), keep=lambda t: re.match(r"v?\d", t) is not None)
        row("clap-validator (HEAD)", used[:12], head[:12], f"CI validator; newest tag {tag}")
    except Exception as e:  # noqa: BLE001
        problems.append(f"clap-validator: {e}")
    try:
        used = pin(NATIVE_YML, r"VST3_SDK_REV: (\w+)")
        tag, sha = newest_tag(ls_remote("--tags", "https://github.com/steinbergmedia/vst3sdk.git"),
                              keep=lambda t: t.startswith("v3."))
        row("VST3 SDK (tag commit)", used[:12], sha[:12], f"newest tag {tag}; validator only")
    except Exception as e:  # noqa: BLE001
        problems.append(f"VST3 SDK: {e}")
    try:
        latest = reaper_latest()
        seen = previous.get("REAPER", latest)
        row("REAPER", seen, latest, "last seen by this check -> newest on reaper.fm")
    except Exception as e:  # noqa: BLE001
        problems.append(f"REAPER: {e}")
    return rows, problems


def report(rows, problems):
    seen = {name.split(" (")[0]: latest for name, _, latest, _, _ in rows}
    out = ["## Upstream versions", "",
           "| Upstream | in use | newest | | note |", "|---|---|---|---|---|"]
    out += [f"| {n} | `{u}` | `{l}` | {s} | {note} |" for n, u, l, s, note in rows]
    if problems:
        out += ["", "Lookups that failed:"] + [f"1. {p}" for p in problems]
    out += ["", f"{MARK}{json.dumps(seen, sort_keys=True)} -->"]
    return "\n".join(out) + "\n"


def read_previous(path):
    if not path or not Path(path).is_file():
        return {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if line.startswith(MARK):
            return json.loads(line[len(MARK):].rsplit(" -->", 1)[0])
    return {}


def self_test():
    assert newest_version(["4.75", "7.86", "7.9", "5.983"]) == "7.86"
    assert vkey("v2.0.0-beta3") < vkey("v2.0.0")
    assert vkey("0.3.2") < vkey("0.4.1")
    assert vkey("v3.8.1_build_84") > vkey("v3.7.14_build_55")
    refs = [("a1", "refs/tags/0.3.2"), ("a2", "refs/tags/0.3.2^{}"), ("b1", "refs/tags/0.4.1"),
            ("c1", "refs/tags/vstsdk370_31_07_2020_build_116")]
    assert newest_tag(refs, keep=lambda t: t[0].isdigit()) == ("0.4.1", "b1")
    assert newest_tag(refs, keep=lambda t: t.startswith("0.3")) == ("0.3.2", "a2")
    assert newest_tag([("u", "refs/tags/untagged-57a4"), ("v", "refs/tags/v2.0.0-beta3")],
                      keep=lambda t: re.match(r"v?\d", t) is not None) == ("v2.0.0-beta3", "v")
    text = report([("REAPER", "7.86", "7.87", "differs", "")], [])
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d) / "previous.md"
        tmp.write_text(text, encoding="utf-8")
        assert read_previous(tmp) == {"REAPER": "7.87"}
    print("upstream_check self-test: OK")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--report", default=None)
    ap.add_argument("--previous", default=None)
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        self_test()
        return 0
    rows, problems = check(read_previous(a.previous))
    text = report(rows, problems)
    print(text)
    if a.report:
        Path(a.report).write_text(text, encoding="utf-8")
    if problems:
        return 2
    return 1 if any(s == "differs" for _, _, _, s, _ in rows) else 0


if __name__ == "__main__":
    sys.exit(main())

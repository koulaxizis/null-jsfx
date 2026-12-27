#!/usr/bin/env python3
"""Notify orOS Automations of two GitHub events (Bible II.15, workflow oros-notify.yml).

Christos approved exactly two notices (2026-12-24, Koulaxizis project):
  release-ready  the Release workflow built every package of version <v> on the branch of an
                 open release PR "Release <v>": the run waits for his Approve, which publishes
                 the release and merges the PR (Bible VI.2); the link is the run's page
  beta-merged    a merged PR added or changed a plugin that the site labels beta
                 (tools/site_content.json "beta": true): a listening check is due

orOS's contract: POST of a JSON object of at most 4 KB whose field "text" starts with
"[NULL JSFX] ", then a Greek line on what happened and a link. orOS's Automations rules match the
start of the text, so it is fixed per event: "[NULL JSFX] Έτοιμη η έκδοση <v>" and
"[NULL JSFX] Beta plugin(s) <names>:" (orOS, 2026-12-25). The address comes only from the
environment variable OROS_WEBHOOK_URL (the repository secret of the same name). Without it the
send step prints one line and succeeds, so nothing fails before Christos sets the secret. The
address is never printed: errors name only the HTTP status or the kind of failure.

  oros_notify.py release-ready --version 4.8 --pr-url URL [--run-url URL] [--send]
  oros_notify.py beta-merged --files FILE --number N --title T --pr-url URL [--send]
  oros_notify.py test --run-url URL [--send]

test sends one notice marked ΔΟΚΙΜΗ (workflow_dispatch of oros-notify.yml with webhook_test):
it starts like a beta-merged notice so that orOS's rule for "[NULL JSFX] Beta" fires once, and
nothing is built, labelled or released.

Without --send the text is printed, so the workflow and the tests can see it. beta-merged reads
FILE (one changed path per line, as `gh api .../pulls/N/files` lists them) and prints nothing
when the PR touches no beta plugin.
"""

import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PLUGINS = "DATA/Effects/null_jsfx"
PREFIX = "[NULL JSFX] "
MAX_BYTES = 4096
ENV = "OROS_WEBHOOK_URL"

# Paths that change how a plugin sounds or behaves, so that a listening check is due. The site's
# generated pages, the web copy, images and videos do not count.
PATTERNS = [
    re.compile(rf"^{PLUGINS}/(?P<name>[a-z0-9_]+)\.jsfx$"),
    re.compile(rf"^{PLUGINS}/gfx/(?P<name>[a-z0-9_]+)_gfx\.jsfx$"),
    re.compile(r"^native/plugins/(?P<name>[a-z0-9_]+)/"),
    re.compile(r"^tools/presets/(?P<name>[a-z0-9_]+)\.json$"),
]


def changed_plugins(paths):
    """Plugin file names (without .jsfx) that the changed paths touch, in order, once each."""
    names = []
    for p in paths:
        p = p.strip()
        for pat in PATTERNS:
            m = pat.match(p)
            if m and m.group("name") not in names:
                names.append(m.group("name"))
                break
    return names


def beta_plugins(names, root=ROOT):
    """The names that are labelled beta in tools/site_content.json at this commit."""
    content = json.loads((root / "tools/site_content.json").read_text(encoding="utf-8"))
    return [n for n in names if isinstance(content.get(n), dict) and content[n].get("beta")]


def display_name(name, root=ROOT):
    """'Brushes' from line 1 of brushes.jsfx ("desc:NULL Brushes"); the file name otherwise."""
    f = root / PLUGINS / f"{name}.jsfx"
    try:
        first = f.read_text(encoding="utf-8").split("\n", 1)[0]
    except OSError:
        return name
    return first[len("desc:NULL "):].strip() if first.startswith("desc:NULL ") else name


def fit(text):
    """Cut the text so that the JSON body stays within MAX_BYTES; the link at the end stays."""
    if len(json.dumps({"text": text}).encode()) <= MAX_BYTES:
        return text
    head, link = text.rsplit("\n", 1)
    while head and len(json.dumps({"text": head + "…\n" + link}).encode()) > MAX_BYTES:
        head = head[:-50] if len(head) > 50 else ""
    return head + "…\n" + link


def release_text(version, pr_url, run_url=None):
    if run_url:
        # Bible VI.2 since 2026-12-25: the run waits for the Approve, which Christos gives in the
        # GitHub mobile app (its notice "Review deployments") or in a browser
        return fit(
            f"{PREFIX}Έτοιμη η έκδοση {version} για δημοσίευση: το Release workflow έχτισε "
            f"όλα τα πακέτα του release PR «Release {version}» ({pr_url}). Άνοιξε το run "
            f"(εφαρμογή GitHub ή browser), Review deployments, release, Approve: δημοσιεύει την "
            f"έκδοση και κάνει merge το PR.\n{run_url}"
        )
    return fit(
        f"{PREFIX}Έτοιμη η έκδοση {version} για δημοσίευση: το Release workflow έχτισε όλα "
        f"τα πακέτα στο release PR «Release {version}». Το merge του PR τη δημοσιεύει.\n{pr_url}"
    )


def beta_text(number, title, plugins, pr_url):
    one = len(plugins) == 1
    names = ", ".join(plugins)
    return fit(
        f"{PREFIX}Beta "
        + (f"plugin {names}: " if one else f"plugins {names}: ")
        + f"έγινε merge το PR #{number} «{title}», που "
        + ("το αλλάζει" if one else "τα αλλάζει")
        + ". Θέλει έλεγχο με τα αυτιά (listening check) πριν φύγει η ετικέτα beta.\n"
        + pr_url
    )


def test_text(run_url):
    return fit(
        f"{PREFIX}Beta ΔΟΚΙΜΗ: δοκιμαστικό μήνυμα του webhook από το null-jsfx. Δεν άλλαξε "
        f"κανένα plugin, δεν έγινε build, beta ή release. Σβήσε αυτή την εργασία.\n{run_url}"
    )


def send(text, url=None, timeout=20):
    """POST {"text": text} to the webhook. 0 on success or when no address is set, 1 on failure."""
    url = os.environ.get(ENV, "") if url is None else url
    if not url:
        print(f"{ENV} is not set: no notice sent.")
        return 0
    if not url.startswith("https://") and not url.startswith("http://127.0.0.1"):
        print(f"::error::{ENV} is not an https address: no notice sent.")
        return 1
    body = json.dumps({"text": text}).encode()
    if len(body) > MAX_BYTES:
        print(f"::error::notice is {len(body)} bytes, over {MAX_BYTES}: not sent.")
        return 1
    req = urllib.request.Request(
        url, data=body, method="POST",
        headers={"Content-Type": "application/json", "User-Agent": "null-jsfx-oros-notify"},
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            status = r.status
    except urllib.error.HTTPError as e:
        print(f"::error::orOS answered HTTP {e.code}: notice not delivered.")
        return 1
    except Exception as e:  # the message of a URLError can name the host: print only its kind
        print(f"::error::notice not delivered ({type(e).__name__}).")
        return 1
    print(f"Notice sent to orOS (HTTP {status}, {len(body)} bytes).")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    sub = ap.add_subparsers(dest="event", required=True)
    r = sub.add_parser("release-ready")
    r.add_argument("--version", required=True)
    r.add_argument("--pr-url", required=True)
    r.add_argument("--run-url")
    b = sub.add_parser("beta-merged")
    b.add_argument("--files", required=True)
    b.add_argument("--number", required=True)
    b.add_argument("--title", required=True)
    b.add_argument("--pr-url", required=True)
    t = sub.add_parser("test")
    t.add_argument("--run-url", required=True)
    for p in (r, b, t):
        p.add_argument("--send", action="store_true")
    a = ap.parse_args(argv)

    if a.event == "release-ready":
        if not re.fullmatch(r"[0-9]+(\.[0-9]+)+", a.version):
            print(f"::error::{a.version!r} is not a version")
            return 1
        text = release_text(a.version, a.pr_url, a.run_url)
    elif a.event == "test":
        text = test_text(a.run_url)
    else:
        paths = Path(a.files).read_text(encoding="utf-8").splitlines()
        beta = beta_plugins(changed_plugins(paths))
        if not beta:
            print("No beta plugin changed: no notice.")
            return 0
        text = beta_text(a.number, a.title, [display_name(n) for n in beta], a.pr_url)

    print(text)
    return send(text) if a.send else 0


if __name__ == "__main__":
    sys.exit(main())

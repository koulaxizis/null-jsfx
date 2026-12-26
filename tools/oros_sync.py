#!/usr/bin/env python3
"""Start orOS Studio's copy of the web runtime as soon as a release is published (Bible II.19,
workflow oros-sync.yml; roadmap P17, Christos 2026-12-22).

orOS keeps its own copy of `web/` in `studio/nullfx/` and its workflow `sync-nullfx.yml`
(koulaxizis/oros) opens or updates ONE pull request (branch auto/nullfx-sync) with the effects
of a null-jsfx release. It looks for a new release once a day; this tool starts that workflow
at once, for the tag just published, so Studio's PR is there minutes after the release and not
up to a day later. Nothing reaches orOS's main without that PR being merged there.

  oros_sync.py decide --release FILE [--since ISO] [--version V]
  oros_sync.py dispatch --tag T [--send]

decide reads the JSON of `gh api repos/<repo>/releases/latest` and prints the tag when it is a
published, numeric release (no draft, no pre-release) published at or after --since (the start
of the Release run that published it) and, with --version, equal to it; otherwise it prints nothing.

dispatch POSTs workflow_dispatch of sync-nullfx.yml on orOS's main with input ref=<tag>. The
token comes only from the environment variable OROS_SYNC_TOKEN (the repository secret of the
same name: a fine-grained token of koulaxizis/oros with Actions read and write, nothing else).
Without it the step prints one line and succeeds. The token is never printed, and errors name
only the HTTP status or the kind of failure. Without --send the request is only described.
"""

import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

ENV = "OROS_SYNC_TOKEN"
API = "https://api.github.com"
# tests point this at a local server; any other address is refused
API_ENV = "OROS_SYNC_API"
TARGET = "repos/koulaxizis/oros/actions/workflows/sync-nullfx.yml/dispatches"
TAG_RE = re.compile(r"[0-9]+(\.[0-9]+)+")


def when(text):
    return datetime.fromisoformat(text.replace("Z", "+00:00")).astimezone(timezone.utc)


def decide(release, since=None, version=None):
    """The tag to sync, or "" when this release is not one to hand to orOS now."""
    tag = str(release.get("tag_name") or "")
    if release.get("draft") or release.get("prerelease") or not TAG_RE.fullmatch(tag):
        return ""
    if version and tag != version:
        return ""
    if since:
        published = release.get("published_at")
        if not published or when(published) < when(since):
            return ""
    return tag


def dispatch(tag, send=False, timeout=20):
    """0 on success, when there is no token or when only describing; 1 on failure."""
    if not TAG_RE.fullmatch(tag):
        print(f"::error::{tag!r} is not a release tag")
        return 1
    body = json.dumps({"ref": "main", "inputs": {"ref": tag}}).encode()
    print(f"orOS sync-nullfx.yml on main, input ref={tag}")
    if not send:
        return 0
    token = os.environ.get(ENV, "")
    if not token:
        print(f"{ENV} is not set: orOS's daily check will open the PR instead.")
        return 0
    api = os.environ.get(API_ENV, API).rstrip("/")
    if api != API and not api.startswith("http://127.0.0.1:"):
        print(f"::error::{API_ENV} is not the GitHub API: nothing sent.")
        return 1
    req = urllib.request.Request(
        f"{api}/{TARGET}", data=body, method="POST",
        headers={
            "Accept": "application/vnd.github+json",
            "Authorization": f"Bearer {token}",
            "Content-Type": "application/json",
            "User-Agent": "null-jsfx-oros-sync",
            "X-GitHub-Api-Version": "2022-11-28",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            status = r.status
    except urllib.error.HTTPError as e:
        hint = " (the token lacks Actions write on koulaxizis/oros, or expired)" if e.code in (401, 403, 404) else ""
        print(f"::error::GitHub answered HTTP {e.code}{hint}: orOS sync not started.")
        return 1
    except Exception as e:  # print only the kind of failure, never the request
        print(f"::error::orOS sync not started ({type(e).__name__}).")
        return 1
    print(f"orOS sync started for {tag} (HTTP {status}).")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    d = sub.add_parser("decide")
    d.add_argument("--release", required=True)
    d.add_argument("--since")
    d.add_argument("--version")
    s = sub.add_parser("dispatch")
    s.add_argument("--tag", required=True)
    s.add_argument("--send", action="store_true")
    a = ap.parse_args(argv)
    if a.cmd == "decide":
        try:
            release = json.loads(Path(a.release).read_text(encoding="utf-8"))
        except (OSError, ValueError) as e:
            print(f"::error::cannot read the release: {type(e).__name__}", file=sys.stderr)
            return 1
        tag = decide(release if isinstance(release, dict) else {}, a.since, a.version)
        if tag:
            print(tag)
        return 0
    return dispatch(a.tag, a.send)


if __name__ == "__main__":
    sys.exit(main())

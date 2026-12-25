#!/usr/bin/env python3
"""Model-free gate for Dependabot pull requests (run by .github/workflows/dependabot-gate.yml).

Christos 2026-12-24 (plan Σ19): Dependabot replaces the weekly dependency routine, and Claude is
woken only when a Dependabot PR fails its tests or needs a decision. For every open PR by
dependabot[bot] this script:
  waits   while any workflow run on the PR's head commit is still queued or running, or none has
  labels  `needs-claude` (with one comment saying why) when a check failed, when the update is a
          major one (a decision for Christos), when the update type cannot be read, or when the
          PR cannot be merged (conflict)
  merges  (squash) a minor or patch update whose checks are all green, then starts on main the
          workflows its files touch, because a merge made with the workflow token starts no push
          workflows by itself
Nothing is merged while a release PR (head branch release/<v>) is open (Bible VI.2: hold
merges while a release runs). The update type comes from the `update-type:` lines Dependabot
writes into its commit messages. Uses the `gh` CLI (GH_TOKEN, GH_REPO).

  dependabot_gate.py [--dry-run] [--report FILE]
  dependabot_gate.py --self-test
Exit status 0; the report lists what was done.
"""
import argparse
import json
import os
import re
import subprocess
import sys

LABEL = "needs-claude"
BOT = "dependabot[bot]"
GATE = "Dependabot gate"  # this workflow's own runs, never counted
OK = {"success", "neutral", "skipped"}
# workflows to start on main after a merge, by the files the PR changed (workflow_dispatch)
DISPATCH = [
    (re.compile(r"^hub/"), "hub.yml"),
    (re.compile(r"^android/"), "android.yml"),
    (re.compile(r"^tests/(daws|mixers|remote)/"), "android.yml"),
    (re.compile(r"^\.github/workflows/(test|native|hub|android|web|security|site-check|stress)\.yml$"), None),
]
UPDATE_TYPE = re.compile(r"^\s*update-type:\s*version-update:semver-(major|minor|patch)\s*$", re.M)


def gh(*args, data=None):
    cmd = ["gh", "api", *args]
    r = subprocess.run(cmd, input=json.dumps(data) if data is not None else None,
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"gh api {' '.join(args)}: {r.stderr.strip()}")
    return json.loads(r.stdout) if r.stdout.strip() else None


def pages(path):
    out, page = [], 1
    sep = "&" if "?" in path else "?"
    while True:
        got = gh(f"{path}{sep}per_page=100&page={page}")
        items = got.get("workflow_runs", got) if isinstance(got, dict) else got
        out += items
        if len(items) < 100:
            return out
        page += 1


def latest_runs(runs):
    """The newest attempt of each workflow (a re-run replaces the failed one)."""
    best = {}
    for r in runs:
        key = r.get("workflow_id", r.get("name"))
        if key not in best or (r.get("run_attempt", 1), r.get("id", 0)) > (best[key].get("run_attempt", 1), best[key].get("id", 0)):
            best[key] = r
    return list(best.values())


def update_types(messages):
    """The semver levels named in Dependabot's commit-message metadata."""
    found = set()
    for m in messages:
        found.update(UPDATE_TYPE.findall(m))
    return found


def checks_state(runs, statuses):
    """'pending', 'red' or 'green' for the workflow runs and commit statuses of one commit.
    Whole workflow runs, not check runs: a job that waits on another has no check run yet."""
    runs = [r for r in runs if r.get("name") != GATE]
    if not runs and not statuses:
        return "pending"
    if any(r.get("status") != "completed" for r in runs):
        return "pending"
    if any(s.get("state") == "pending" for s in statuses):
        return "pending"
    if any(r.get("conclusion") not in OK for r in runs):
        return "red"
    if any(s.get("state") in ("failure", "error") for s in statuses):
        return "red"
    return "green"


def decide(state, types, mergeable):
    """(action, reason) for one PR: wait, label or merge."""
    if state == "pending":
        return "wait", "checks still running"
    if state == "red":
        return "label", "a check failed"
    if not types:
        return "label", "the update type cannot be read from the commit messages"
    if "major" in types:
        return "label", "major update: a decision for Christos"
    if mergeable is False:
        return "label", "the PR cannot be merged (conflict with main)"
    if mergeable is None:
        return "wait", "GitHub is still computing mergeability"
    return "merge", "minor/patch, every check green"


def workflows_for(files):
    wanted = {"test.yml"}
    for f in files:
        for pat, wf in DISPATCH:
            m = pat.match(f)
            if m:
                wanted.add(wf or f.rsplit("/", 1)[1])
    return sorted(wanted)


def self_test():
    msgs = ["Bump x\n\n---\nupdated-dependencies:\n- dependency-name: x\n  dependency-type: direct:production\n"
            "  update-type: version-update:semver-minor\n- dependency-name: y\n"
            "  update-type: version-update:semver-patch\n...\n"]
    assert update_types(msgs) == {"minor", "patch"}
    assert update_types(["  update-type: version-update:semver-major"]) == {"major"}
    assert update_types(["no metadata"]) == set()
    done = {"status": "completed", "conclusion": "success", "name": "test"}
    assert checks_state([], []) == "pending"
    assert checks_state([{"status": "completed", "conclusion": "success", "name": GATE}], []) == "pending"
    old = {"workflow_id": 1, "id": 5, "run_attempt": 1, "conclusion": "failure"}
    new = {"workflow_id": 1, "id": 5, "run_attempt": 2, "conclusion": "success"}
    assert latest_runs([old, new]) == [new]
    assert checks_state([done, {"status": "in_progress", "name": "b"}], []) == "pending"
    assert checks_state([done, {"status": "completed", "conclusion": "failure", "name": "b"}], []) == "red"
    assert checks_state([done, {"status": "completed", "conclusion": "skipped", "name": "b"}], []) == "green"
    assert checks_state([done], [{"state": "error"}]) == "red"
    assert decide("green", {"minor", "patch"}, True)[0] == "merge"
    assert decide("green", {"minor", "major"}, True)[0] == "label"
    assert decide("green", set(), True)[0] == "label"
    assert decide("green", {"patch"}, False)[0] == "label"
    assert decide("green", {"patch"}, None)[0] == "wait"
    assert decide("red", {"patch"}, True)[0] == "label"
    assert decide("pending", {"major"}, True)[0] == "wait"
    assert workflows_for(["hub/package-lock.json"]) == ["hub.yml", "test.yml"]
    assert workflows_for(["tests/daws/package-lock.json"]) == ["android.yml", "test.yml"]
    assert workflows_for([".github/workflows/native.yml", ".github/workflows/publish.yml"]) == ["native.yml", "test.yml"]
    print("dependabot_gate self-test: OK")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true", help="report only: no label, comment or merge")
    ap.add_argument("--report", default=None)
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        self_test()
        return 0
    repo = os.environ["GH_REPO"]
    lines = ["## Dependabot gate", ""]
    prs = pages(f"repos/{repo}/pulls?state=open")
    release_open = [p["number"] for p in prs if p["head"]["ref"].startswith("release/")]
    if release_open:
        lines.append(f"- release PR #{release_open[0]} is open: no merges this run (Bible VI.2)")
    mine = [p for p in prs if p["user"]["login"] == BOT]
    if not mine:
        lines.append("- no open Dependabot PRs")
    for p in mine:
        n, sha = p["number"], p["head"]["sha"]
        full = gh(f"repos/{repo}/pulls/{n}")
        runs = latest_runs(pages(f"repos/{repo}/actions/runs?head_sha={sha}"))
        statuses = gh(f"repos/{repo}/commits/{sha}/status").get("statuses", [])
        msgs = [c["commit"]["message"] for c in pages(f"repos/{repo}/pulls/{n}/commits")]
        types = update_types(msgs)
        action, reason = decide(checks_state(runs, statuses), types, full.get("mergeable"))
        labels = {l["name"] for l in p.get("labels", [])}
        if action == "merge" and release_open:
            action, reason = "wait", "a release PR is open"
        if action == "label" and LABEL in labels:
            action = "already"
        lines.append(f"- #{n} {p['title']}: {action} ({reason}; types {sorted(types) or '?'})")
        if a.dry_run or action in ("wait", "already"):
            continue
        if action == "label":
            try:
                gh(f"repos/{repo}/labels", "-f", f"name={LABEL}", "-f", "color=c4c4c4",
                   "-f", "description=Dependabot PR that needs Claude or Christos")
            except RuntimeError:
                pass  # the label exists
            gh(f"repos/{repo}/issues/{n}/labels", "-f", f"labels[]={LABEL}")
            gh(f"repos/{repo}/issues/{n}/comments", "-f",
               f"body=Dependabot gate: {reason}. Labelled `{LABEL}`: the Monday digest hands it "
               "to Claude (Bible Part 0.5).\n\n---\n_Dependabot gate workflow (no model)_")
        elif action == "merge":
            files = [f["filename"] for f in pages(f"repos/{repo}/pulls/{n}/files")]
            gh(f"repos/{repo}/pulls/{n}/merge", "-X", "PUT", "-f", "merge_method=squash", "-f", f"sha={sha}")
            for wf in workflows_for(files):
                try:
                    gh(f"repos/{repo}/actions/workflows/{wf}/dispatches", "-f", "ref=main")
                    lines.append(f"  - started {wf} on main")
                except RuntimeError as e:
                    lines.append(f"  - could not start {wf}: {e}")
    text = "\n".join(lines) + "\n"
    print(text)
    if a.report:
        with open(a.report, "w", encoding="utf-8") as f:
            f.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())

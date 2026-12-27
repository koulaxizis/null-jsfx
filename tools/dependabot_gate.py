#!/usr/bin/env python3
"""Model-free gate for Dependabot pull requests (run by .github/workflows/dependabot-gate.yml).

Christos 2026-12-24 (plan Σ19): Dependabot replaces the weekly dependency routine, and Claude is
woken only when a Dependabot PR fails its tests or needs a decision. For every open PR by
dependabot[bot] this script:
  waits   while any workflow run on the PR's head commit is still queued or running, or none has,
          or the latest attempt of a run was cancelled less than STALE_HOURS ago (a concurrency
          cancel is followed by a newer run, a no-runner cancel by ci-rerun.yml's re-run)
  re-runs a run whose latest attempt is still cancelled after STALE_HOURS (rerun-failed-jobs,
          while it has fewer than MAX_ATTEMPT attempts), then waits
  labels  `needs-claude` (with one comment saying why) when a check failed, when the update is a
          major one (a decision for Christos), when the update type cannot be read, when a run
          stays cancelled after MAX_ATTEMPT attempts, or when the PR cannot be merged (conflict)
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
import datetime
import json
import os
import re
import subprocess
import sys

LABEL = "needs-claude"
BOT = "dependabot[bot]"
GATE = "Dependabot gate"  # this workflow's own runs, never counted
OK = {"success", "neutral", "skipped"}
STALE_HOURS = 12  # a cancelled attempt younger than this is not judged yet (the gate runs twice a day)
MAX_ATTEMPT = 3  # as tools/ci_rerun_no_runner.py: the first run plus at most two re-runs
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


def _when(r):
    """When this attempt of a run started (ISO 8601 sorts as text), then its id and attempt."""
    return (r.get("run_started_at") or r.get("created_at") or "", r.get("id", 0), r.get("run_attempt", 1))


def latest_runs(runs):
    """The newest attempt of each workflow per event: a re-run replaces the failed attempt, and a
    newer run (after a concurrency cancel) replaces the older one. The newest is the one that
    started last, so a late re-run of an older run still counts as newer."""
    best = {}
    for r in runs:
        key = (r.get("workflow_id", r.get("name")), r.get("event"))
        if key not in best or _when(r) > _when(best[key]):
            best[key] = r
    return list(best.values())


def _age_hours(r, now):
    t = r.get("updated_at") or r.get("run_started_at") or r.get("created_at")
    if not t:
        return 0.0
    then = datetime.datetime.fromisoformat(t.replace("Z", "+00:00"))
    return (now - then).total_seconds() / 3600


def cancelled_runs(runs, now):
    """(fresh, stale) cancelled latest attempts: fresh ones may still be replaced, stale ones not."""
    runs = [r for r in runs if r.get("name") != GATE and r.get("status") == "completed"
            and r.get("conclusion") == "cancelled"]
    fresh = [r for r in runs if _age_hours(r, now) < STALE_HOURS]
    return fresh, [r for r in runs if r not in fresh]


def update_types(messages):
    """The semver levels named in Dependabot's commit-message metadata."""
    found = set()
    for m in messages:
        found.update(UPDATE_TYPE.findall(m))
    return found


def checks_state(runs, statuses, now=None):
    """'pending', 'rerun', 'red' or 'green' for the latest workflow runs (latest_runs) and the
    commit statuses of one commit. Whole workflow runs, not check runs: a job that waits on
    another has no check run yet. A cancelled run is not a failure: it is not finished while it
    is fresh, 'rerun' once it is stale with attempts left, and 'red' only after MAX_ATTEMPT."""
    now = now or datetime.datetime.now(datetime.timezone.utc)
    runs = [r for r in runs if r.get("name") != GATE]
    if not runs and not statuses:
        return "pending"
    if any(r.get("status") != "completed" for r in runs):
        return "pending"
    if any(s.get("state") == "pending" for s in statuses):
        return "pending"
    if any(r.get("conclusion") not in OK | {"cancelled"} for r in runs):
        return "red"  # a real failure is final, whatever else was cancelled
    fresh, stale = cancelled_runs(runs, now)
    if fresh:
        return "pending"
    if any(r.get("run_attempt", 1) < MAX_ATTEMPT for r in stale):
        return "rerun"
    if any(r.get("conclusion") not in OK for r in runs):
        return "red"
    if any(s.get("state") in ("failure", "error") for s in statuses):
        return "red"
    return "green"


def decide(state, types, mergeable):
    """(action, reason) for one PR: wait, label or merge."""
    if state == "pending":
        return "wait", "checks still running"
    if state == "rerun":
        return "rerun", "a run stayed cancelled: re-run once"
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
    # PR #403/#404: attempt 1 cancelled, the re-run (attempt 2) green -> only attempt 2 counts
    now = datetime.datetime(2026, 12, 26, 12, 0, tzinfo=datetime.timezone.utc)
    c = {"workflow_id": 2, "id": 7, "run_attempt": 1, "event": "pull_request", "name": "Hub",
         "status": "completed", "conclusion": "cancelled", "run_started_at": "2026-12-25T23:10:00Z",
         "updated_at": "2026-12-25T23:25:00Z"}
    c2 = dict(c, run_attempt=2, conclusion="success", run_started_at="2026-12-25T23:30:00Z",
              updated_at="2026-12-25T23:50:00Z")
    assert latest_runs([c, c2]) == [c2]
    assert checks_state(latest_runs([c, c2]), [], now) == "green"
    # concurrency cancel: an older run cancelled, a newer run of the same workflow green
    newer = dict(c, id=9, conclusion="success", run_started_at="2026-12-25T23:20:00Z")
    late_rerun = dict(c, run_attempt=2, run_started_at="2026-12-25T23:40:00Z")
    assert latest_runs([c, newer]) == [newer]
    assert latest_runs([newer, late_rerun]) == [late_rerun]  # judged by start time, not attempt
    # the same workflow on another event is its own check
    push = dict(c2, id=11, event="push")
    assert len(latest_runs([c2, push])) == 2
    # a cancelled attempt is not a failure: wait while fresh, re-run when stale, red after 3 tries
    assert checks_state([c, done], [], datetime.datetime(2026, 12, 26, 1, 0, tzinfo=datetime.timezone.utc)) == "pending"
    assert checks_state([c, done], [], now) == "rerun"
    assert checks_state([dict(c, run_attempt=2), done], [], now) == "rerun"
    assert checks_state([dict(c, run_attempt=3), done], [], now) == "red"
    assert checks_state([dict(c, conclusion="failure"), done], [], now) == "red"
    assert decide("rerun", {"patch"}, True)[0] == "rerun"
    assert checks_state([c, dict(done, conclusion="failure")], [], now - datetime.timedelta(hours=11)) == "red"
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
        if action == "rerun":
            _, stale = cancelled_runs(runs, datetime.datetime.now(datetime.timezone.utc))
            stale = [r for r in stale if r.get("run_attempt", 1) < MAX_ATTEMPT]
            reason += " (" + ", ".join(f"{r.get('name')} attempt {r.get('run_attempt', 1)}" for r in stale) + ")"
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
        elif action == "rerun":
            for r in stale:
                try:
                    gh(f"repos/{repo}/actions/runs/{r['id']}/rerun-failed-jobs", "-X", "POST")
                    lines.append(f"  - re-ran {r.get('name')} (run {r['id']})")
                except RuntimeError as e:
                    lines.append(f"  - could not re-run {r.get('name')} (run {r['id']}): {e}")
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

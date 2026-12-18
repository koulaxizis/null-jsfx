#!/usr/bin/env python3
"""Re-runs the jobs of a workflow run that GitHub never gave a runner (Bible V, R28).

Since 2026-12-14 GitHub's hosted macOS arm64 pool (macos-15) has often had no free machine.
A job that waits too long is then cancelled by GitHub itself, about 15 minutes after it was
queued: it has no steps, no runner_name, and its check run carries the annotation
"The job was not acquired by Runner of type hosted even after multiple attempts" (beside the
notice "Due to capacity constraints, jobs targeting macOS arm64 runners may experience longer
queue times"). Nothing in the code failed, but the run is red, its `attach` is skipped and the
release check (VI.2) sees a missing macOS leg.

.github/workflows/ci-rerun.yml calls this script when "VST3 and CLAP", "NULL JSFX Hub" or
"Release" completes. The script re-runs the failed jobs of that run (GitHub re-runs their
dependent jobs too) only when every failed, cancelled or timed-out job of its latest attempt is
such a never-started job. A run that also has a real failure is left alone: re-running would
hide a flaky test, and the failure needs a look anyway. A run is retried at most until its
attempt MAX_ATTEMPT; a job cancelled by a newer push (concurrency) has another annotation and is
never re-run.

Usage: ci_rerun_no_runner.py <owner/repo> <run_id> [--dry-run]
Needs `gh` with a token that may write actions (POST .../rerun-failed-jobs). Standard library only.
Exit status 0 also when nothing is re-run; 1 only on a usage or API error.
"""
import json
import subprocess
import sys

NO_RUNNER = "was not acquired by Runner"
BAD = {"failure", "cancelled", "timed_out"}
MAX_ATTEMPT = 3  # the first run plus at most two re-runs


def gh(path, method="GET"):
    """One `gh api` call; returns the parsed JSON (None for an empty body)."""
    cmd = ["gh", "api", "-X", method, path]
    out = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    return json.loads(out) if out.strip() else None


def jobs_of(repo, run_id, attempt):
    """Every job of one attempt of a run, page by page (no --paginate, which can stop early)."""
    jobs, page = [], 1
    while True:
        data = gh(f"repos/{repo}/actions/runs/{run_id}/attempts/{attempt}/jobs?per_page=100&page={page}")
        jobs += data["jobs"]
        if len(data["jobs"]) < 100:
            return jobs
        page += 1


def never_started(repo, job):
    """True when GitHub cancelled the job for want of a runner before it ran anything."""
    if job.get("steps") or job.get("runner_name"):
        return False
    notes = gh(f"repos/{repo}/check-runs/{job['id']}/annotations?per_page=100") or []
    return any(NO_RUNNER in (n.get("message") or "") for n in notes)


def main(argv):
    args = [a for a in argv if a != "--dry-run"]
    dry = len(args) != len(argv)
    if len(args) != 2 or not args[1].isdigit():
        print("usage: ci_rerun_no_runner.py <owner/repo> <run_id> [--dry-run]", file=sys.stderr)
        return 1
    repo, run_id = args
    run = gh(f"repos/{repo}/actions/runs/{run_id}")
    attempt = run["run_attempt"]
    head = f"run {run_id} ({run['name']}, {run['event']}, {run['head_branch']}, attempt {attempt})"
    if run["status"] != "completed" or run["conclusion"] not in BAD:
        print(f"{head}: {run['status']} {run['conclusion']}, nothing to do")
        return 0
    bad = [j for j in jobs_of(repo, run_id, attempt) if j["conclusion"] in BAD]
    lost = [j for j in bad if never_started(repo, j)]
    other = [j for j in bad if j not in lost]
    for j in lost:
        print(f"no runner: {j['name']} (queued {j['created_at']}, cancelled {j['completed_at']})")
    for j in other:
        print(f"other {j['conclusion']}: {j['name']}")
    if not lost:
        print(f"{head}: no job went without a runner, nothing to re-run")
        return 0
    if other:
        print(f"::warning::{head}: {len(lost)} job(s) got no runner, but {len(other)} other job(s) failed or were cancelled;"
              " not re-run: fix the failure, or re-run the run by hand")
        return 0
    if attempt >= MAX_ATTEMPT:
        print(f"::warning::{head}: {len(lost)} job(s) got no runner again after {attempt} attempts;"
              " re-run it by hand later (Actions, Re-run failed jobs)")
        return 0
    if dry:
        print(f"{head}: would re-run {len(lost)} job(s) and their dependents (dry run)")
        return 0
    gh(f"repos/{repo}/actions/runs/{run_id}/rerun-failed-jobs", method="POST")
    print(f"::notice::{head}: re-ran {len(lost)} job(s) that got no runner, and their dependents")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except subprocess.CalledProcessError as e:
        print(f"::error::gh api failed: {e.stderr.strip()}", file=sys.stderr)
        sys.exit(1)

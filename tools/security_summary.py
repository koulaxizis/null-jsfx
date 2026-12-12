#!/usr/bin/env python3
"""Publishes one scanner's findings summary of .github/workflows/security.yml (Bible V.2, V.4).

Each job of security.yml writes its Markdown summary to a file; this script sends that text
to three places:
  1. the job summary ($GITHUB_STEP_SUMMARY), for people reading the run page;
  2. the job log, between "BEGIN/END SECURITY SUMMARY <scanner>" markers, whole and uncut;
  3. one "notice" annotation on the job's check run, titled "Security scan: <scanner>".

GitHub's REST API does not serve job summaries, and the Actions artifact host is blocked in
the audit's container, so the bimonthly audit (V.3 item 14) reads the findings from the
annotations: GET /repos/{owner}/{repo}/check-runs/{job_id}/annotations, or from the log:
GET /repos/{owner}/{repo}/actions/jobs/{job_id}/logs. An annotation needs no extra token
permission, so it works on pull requests from forks too. Its message is capped at
MAX_NOTICE bytes; the log and the artifact keep the full text.

Usage: security_summary.py <scanner> <summary.md>
Standard library only. It never fails the job: a missing file becomes a one-line notice.
"""
import os
import secrets
import sys

MAX_NOTICE = 60000  # GitHub caps an annotation message at 64 KB


def escape(text):
    """Workflow-command escaping of a message: %, CR and LF."""
    return text.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")


def escape_prop(text):
    """Workflow-command escaping of a property such as title: also ':' and ','."""
    return escape(text).replace(":", "%3A").replace(",", "%2C")


def cap(text, limit):
    data = text.encode("utf-8")
    if len(data) <= limit:
        return text
    note = "\n... (cut; the job log and the artifact have the whole summary)"
    return data[: limit - len(note.encode("utf-8"))].decode("utf-8", "ignore") + note


def main(argv):
    if len(argv) != 3:
        print("usage: security_summary.py <scanner> <summary.md>", file=sys.stderr)
        return 2
    scanner, path = argv[1], argv[2]
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            text = f.read().strip()
    except OSError:
        text = ""
    if not text:
        text = f"### {scanner}\nno summary was written (the scanner step failed early)"

    step_summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if step_summary:
        with open(step_summary, "a", encoding="utf-8") as f:
            f.write(text + "\n")

    # stop-commands keeps a scanner line that starts with "::" from acting as a workflow command
    token = secrets.token_hex(16)
    print(f"::stop-commands::{token}")
    print(f"===== BEGIN SECURITY SUMMARY {scanner} =====")
    print(text)
    print(f"===== END SECURITY SUMMARY {scanner} =====")
    print(f"::{token}::")

    title = escape_prop(f"Security scan: {scanner}")
    print(f"::notice title={title}::{escape(cap(text, MAX_NOTICE))}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

#!/usr/bin/env python3
"""Tests of tools/oros_notify.py (Bible II.15): which paths count, the beta lookup, the texts,
the 4 KB limit, a quiet skip without OROS_WEBHOOK_URL, and a real POST to a local server whose
address never shows in the output."""

import contextlib
import io
import json
import os
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import oros_notify as n  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print(f"FAIL: {what}")


def run(argv, env=None):
    old = dict(os.environ)
    os.environ.pop(n.ENV, None)
    os.environ.update(env or {})
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            code = n.main(argv)
    finally:
        os.environ.clear()
        os.environ.update(old)
    return code, out.getvalue()


content = json.loads((ROOT / "tools/site_content.json").read_text(encoding="utf-8"))
beta = sorted(k for k, v in content.items() if isinstance(v, dict) and v.get("beta"))
stable = sorted(k for k, v in content.items() if isinstance(v, dict) and not v.get("beta"))
check(beta and stable, "site_content.json has beta and non-beta plugins")
b, s = beta[0], stable[0]

# which paths count
paths = [
    f"DATA/Effects/null_jsfx/{b}.jsfx",
    f"DATA/Effects/null_jsfx/gfx/{b}_gfx.jsfx",
    f"native/plugins/{s}/Plugin.cpp",
    f"tools/presets/{s}.json",
    f"plugins/{beta[1]}/index.html",
    f"web/fx/{beta[1]}.js",
    f"DATA/Effects/null_jsfx/{beta[1]}.jsfx.rpl",
    "NULL_JSFX_BIBLE.md",
]
check(n.changed_plugins(paths) == [b, s], f"changed_plugins: {n.changed_plugins(paths)}")
check(n.beta_plugins([b, s]) == [b], "beta_plugins keeps only beta")
check(n.display_name("air") == "Air", "display name from desc line")
check(n.display_name("no_such_plugin") == "no_such_plugin", "display name fallback")

# texts
t = n.release_text("4.8", "https://github.com/koulaxizis/null-jsfx/pull/1")
check(t.startswith("[NULL JSFX] Έτοιμη η έκδοση 4.8 ") and "«Release 4.8»" in t and t.endswith("/pull/1"), "release text")
t = n.release_text("4.8", "https://x/pull/1", "https://x/actions/runs/9")
check(t.startswith("[NULL JSFX] Έτοιμη η έκδοση 4.8 ") and "Approve" in t and "/pull/1" in t and t.endswith("/actions/runs/9"), "release text with the run to approve")
t1 = n.beta_text(7, "Fix X", ["Brushes"], "https://x/pull/7")
t2 = n.beta_text(7, "Fix X", ["Brushes", "Foley"], "https://x/pull/7")
check(t1.startswith("[NULL JSFX] Beta plugin Brushes: "), "beta text, one")
check(t2.startswith("[NULL JSFX] Beta plugins Brushes, Foley: ") and t2.endswith("https://x/pull/7"), "beta text, two")
check(t != t1, "different wording per event")
long = n.beta_text(9, "Τ" * 5000, ["A"] * 400, "https://x/pull/9")
check(len(json.dumps({"text": long}).encode()) <= n.MAX_BYTES, "long text fits 4 KB")
check(long.startswith("[NULL JSFX] Beta plugins ") and long.endswith("https://x/pull/9"), "long text keeps prefix and link")

# command line, without the secret: prints, sends nothing, succeeds
with tempfile.TemporaryDirectory() as d:
    f = Path(d) / "files.txt"
    f.write_text("\n".join(paths) + "\n", encoding="utf-8")
    code, out = run(["beta-merged", "--files", str(f), "--number", "5", "--title", "T", "--pr-url", "https://x/pull/5", "--send"])
    check(code == 0 and "not set: no notice sent" in out and "[NULL JSFX] " in out, f"skip without secret: {out!r}")
    f.write_text(f"tools/presets/{s}.json\nREADME.md\n", encoding="utf-8")
    code, out = run(["beta-merged", "--files", str(f), "--number", "5", "--title", "T", "--pr-url", "u", "--send"])
    check(code == 0 and "No beta plugin changed" in out and "[NULL JSFX]" not in out, "no beta: no notice")
code, out = run(["release-ready", "--version", "4.8;x", "--pr-url", "u"])
check(code == 1, "bad version refused")

# a real POST to a local server
got = []


class H(BaseHTTPRequestHandler):
    def do_POST(self):
        got.append((self.headers.get("Content-Type"), self.rfile.read(int(self.headers["Content-Length"]))))
        self.send_response(int(self.path.strip("/") or 200))
        self.end_headers()

    def log_message(self, *a):
        pass


srv = HTTPServer(("127.0.0.1", 0), H)
threading.Thread(target=srv.serve_forever, daemon=True).start()
base = f"http://127.0.0.1:{srv.server_port}/"
code, out = run(["release-ready", "--version", "4.8", "--pr-url", "https://x/pull/2", "--send"], {n.ENV: base + "200"})
check(code == 0 and "Notice sent" in out, f"POST ok: {out!r}")
check(got and got[0][0] == "application/json" and json.loads(got[0][1])["text"].startswith("[NULL JSFX] Έτοιμη η έκδοση 4.8"), "POST body")
code, out = run(["release-ready", "--version", "4.8", "--pr-url", "u", "--send"], {n.ENV: base + "500"})
check(code == 1 and "HTTP 500" in out, "HTTP error fails")
check(str(srv.server_port) not in out and "127.0.0.1" not in out, "address not printed (HTTP error)")
srv.shutdown()
srv.server_close()
code, out = run(["release-ready", "--version", "4.8", "--pr-url", "u", "--send"], {n.ENV: base + "200"})
check(code == 1 and "not delivered (" in out and "127.0.0.1" not in out, f"connection error hides address: {out!r}")
code, out = run(["release-ready", "--version", "4.8", "--pr-url", "u", "--send"], {n.ENV: "ftp://example.org/hook"})
check(code == 1 and "example.org" not in out, "non-https refused, not printed")

# the hand-run test notice: marked ΔΟΚΙΜΗ, matches orOS's "[NULL JSFX] Beta" rule, ends with the link
code, out = run(["test", "--run-url", "https://example.org/run/1"])
check(code == 0 and out.startswith("[NULL JSFX] Beta ΔΟΚΙΜΗ:") and out.rstrip().endswith("https://example.org/run/1"),
      f"test notice text: {out!r}")
code, out = run(["test", "--run-url", "r", "--send"])
check(code == 0 and "is not set" in out, "test notice skips quietly without the secret")

print("oros_notify_test: " + ("OK" if not fails else f"{fails} failed"))
sys.exit(1 if fails else 0)

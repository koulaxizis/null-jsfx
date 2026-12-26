#!/usr/bin/env python3
"""Tests of tools/oros_sync.py (Bible II.19): which release is handed to orOS, the request it
sends to a local server, a quiet skip without OROS_SYNC_TOKEN, and a token that never shows in
the output."""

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
import oros_sync as s  # noqa: E402

fails = 0
TOKEN = "test-token-abc123"


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print(f"FAIL: {what}")


def run(argv, env=None):
    old = {k: os.environ.get(k) for k in (s.ENV, s.API_ENV)}
    for k in old:
        os.environ.pop(k, None)
    os.environ.update(env or {})
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = s.main(argv)
    finally:
        for k, v in old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
    return code, buf.getvalue()


# decide
rel = {"tag_name": "4.8", "draft": False, "prerelease": False, "published_at": "2026-12-25T12:30:00Z"}
check(s.decide(rel) == "4.8", "published release")
check(s.decide(rel, "2026-12-25T12:00:00Z") == "4.8", "published during the run")
check(s.decide(rel, "2026-12-25T12:30:00Z") == "4.8", "published at the run's start")
check(s.decide(rel, "2026-12-25T13:00:00Z") == "", "published before the run: an older release")
check(s.decide(rel, None, "4.8") == "4.8" and s.decide(rel, None, "4.9") == "", "--version must match")
check(s.decide(dict(rel, draft=True)) == "", "draft")
check(s.decide(dict(rel, prerelease=True)) == "", "pre-release")
check(s.decide(dict(rel, tag_name="v4.8")) == "", "tag with v")
check(s.decide(dict(rel, tag_name="4.8; rm -rf /")) == "", "odd tag")
check(s.decide(dict(rel, published_at=None), "2026-12-25T12:00:00Z") == "", "no publish date")
check(s.decide({}) == "", "empty answer")
with tempfile.TemporaryDirectory() as d:
    f = Path(d) / "r.json"
    f.write_text(json.dumps(rel))
    code, out = run(["decide", "--release", str(f), "--since", "2026-12-25T12:00:00Z"])
    check(code == 0 and out.strip() == "4.8", f"decide CLI: {out!r}")
    code, out = run(["decide", "--release", str(f), "--since", "2026-12-26T00:00:00Z"])
    check(code == 0 and out.strip() == "", "decide CLI prints nothing for an old release")
    f.write_text("not json")
    code, out = run(["decide", "--release", str(f)])
    check(code == 1, "bad JSON fails")

# dispatch without sending, without a token, with a bad tag
code, out = run(["dispatch", "--tag", "4.8"])
check(code == 0 and "ref=4.8" in out, "describe only")
code, out = run(["dispatch", "--tag", "4.8", "--send"])
check(code == 0 and "not set" in out, f"quiet skip without token: {out!r}")
code, out = run(["dispatch", "--tag", "main", "--send"], {s.ENV: TOKEN})
check(code == 1 and TOKEN not in out, "bad tag refused")
code, out = run(["dispatch", "--tag", "4.8", "--send"], {s.ENV: TOKEN, s.API_ENV: "https://evil.example"})
check(code == 1 and TOKEN not in out and "evil" not in out, "foreign API refused")

got = []


class H(BaseHTTPRequestHandler):
    def do_POST(self):
        got.append((self.path, self.headers.get("Authorization"), self.rfile.read(int(self.headers["Content-Length"]))))
        self.send_response(int(self.server.answer))
        self.end_headers()

    def log_message(self, *a):
        pass


srv = HTTPServer(("127.0.0.1", 0), H)
threading.Thread(target=srv.serve_forever, daemon=True).start()
api = f"http://127.0.0.1:{srv.server_port}"
srv.answer = 204
code, out = run(["dispatch", "--tag", "4.8", "--send"], {s.ENV: TOKEN, s.API_ENV: api})
check(code == 0 and "started for 4.8" in out, f"dispatch ok: {out!r}")
check(got and got[0][0] == "/" + s.TARGET, "dispatch path")
check(got and got[0][1] == "Bearer " + TOKEN, "token sent in the header")
check(got and json.loads(got[0][2]) == {"ref": "main", "inputs": {"ref": "4.8"}}, "dispatch body")
check(TOKEN not in out, "token not printed (ok)")
srv.answer = 403
code, out = run(["dispatch", "--tag", "4.8", "--send"], {s.ENV: TOKEN, s.API_ENV: api})
check(code == 1 and "HTTP 403" in out and TOKEN not in out, "HTTP error fails, token hidden")
srv.shutdown()
srv.server_close()
code, out = run(["dispatch", "--tag", "4.8", "--send"], {s.ENV: TOKEN, s.API_ENV: api})
check(code == 1 and "not started (" in out and TOKEN not in out, f"connection error: {out!r}")

print("oros_sync_test: " + ("OK" if not fails else f"{fails} failed"))
sys.exit(1 if fails else 0)

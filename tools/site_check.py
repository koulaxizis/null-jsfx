#!/usr/bin/env python3
"""Model-free health check of the live site nulljsfx.tech (run by .github/workflows/site-check.yml).

Checks, with the standard library only:
  https   the key pages answer 200 over HTTPS (home, support, privacy, sitemap.xml, llms.txt, 404 page)
  tls     the certificate of nulljsfx.tech is valid for at least --tls-days more days
  version llms.txt shows the same version as FOOTER in tests/lint.py (what main says is released)
  links   every internal link and asset on the pages listed in sitemap.xml answers 2xx/3xx

Writes a Markdown report (--report) and exits 1 when a check fails, so the workflow can open or
comment on an issue. External links are not checked here: the monthly release check and the
keys+site routine cover them (Bible V.2). Read only: it never changes the site.
"""
import argparse
import datetime
import html.parser
import re
import socket
import ssl
import sys
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

HOST = "nulljsfx.tech"
BASE = f"https://{HOST}"
PAGES = ["/", "/support/", "/privacy/", "/sitemap.xml", "/llms.txt"]
UA = "NULL-JSFX-site-check (+https://github.com/koulaxizis/null-jsfx)"
ROOT = Path(__file__).resolve().parent.parent


def fetch(url, method="GET", timeout=20):
    req = urllib.request.Request(url, method=method, headers={"User-Agent": UA})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.status, (r.read() if method == "GET" else b"")
    except urllib.error.HTTPError as e:
        return e.code, b""
    except (urllib.error.URLError, socket.timeout, ConnectionError) as e:
        return f"error: {getattr(e, 'reason', e)}", b""


class Links(html.parser.HTMLParser):
    def __init__(self):
        super().__init__()
        self.found = set()

    def handle_starttag(self, tag, attrs):
        for k, v in attrs:
            if k in ("href", "src") and v:
                self.found.add(v)


def check_tls(days):
    ctx = ssl.create_default_context()
    with socket.create_connection((HOST, 443), timeout=20) as s:
        with ctx.wrap_socket(s, server_hostname=HOST) as t:
            cert = t.getpeercert()
    end = datetime.datetime.fromtimestamp(ssl.cert_time_to_seconds(cert["notAfter"]), datetime.timezone.utc)
    left = (end - datetime.datetime.now(datetime.timezone.utc)).days
    return left >= days, f"certificate valid until {end:%Y-%m-%d} ({left} days left, minimum {days})"


def footer_version():
    text = (ROOT / "tests/lint.py").read_text(encoding="utf-8")
    m = re.search(r'FOOTER = "//NULL JSFX v([0-9.]+) ', text)
    return m.group(1) if m else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--report", default="site-check.md")
    ap.add_argument("--tls-days", type=int, default=21)
    args = ap.parse_args()
    fails, lines = [], []

    # https
    bodies = {}
    for p in PAGES:
        code, body = fetch(BASE + p)
        bodies[p] = body
        ok = code == 200
        lines.append(f"- https {p}: {code}")
        if not ok:
            fails.append(f"https {p} answered {code}")
    code, _ = fetch(BASE + "/no-such-page-site-check/")
    lines.append(f"- 404 page: {code}")
    if code != 404:
        fails.append(f"unknown URL answered {code}, not 404 (GitHub Pages without 404.html answers 503)")

    # tls
    try:
        ok, msg = check_tls(args.tls_days)
    except (OSError, ssl.SSLError) as e:
        ok, msg = False, f"TLS handshake failed: {e}"
    lines.append(f"- tls: {msg}")
    if not ok:
        fails.append(f"tls: {msg}")

    # version
    want = footer_version()
    m = re.search(rb"^- Version: ([0-9.]+)", bodies.get("/llms.txt", b""), re.M)
    got = m.group(1).decode() if m else None
    lines.append(f"- version: llms.txt {got}, FOOTER {want}")
    if not got or got != want:
        fails.append(f"llms.txt shows version {got}, main's FOOTER is {want} (deploy not live yet?)")

    # internal links of every sitemap page
    pages = re.findall(rb"<loc>([^<]+)</loc>", bodies.get("/sitemap.xml", b""))
    pages = [u.decode().strip() for u in pages]
    seen, broken, checked = set(), [], 0
    for page in pages:
        if urllib.parse.urlparse(page).hostname != HOST:
            continue
        code, body = fetch(page)
        if code != 200:
            broken.append(f"{page} ({code})")
            continue
        parser = Links()
        parser.feed(body.decode("utf-8", "replace"))
        for link in parser.found:
            url = urllib.parse.urljoin(page, link).split("#")[0]
            u = urllib.parse.urlparse(url)
            if u.scheme not in ("http", "https") or u.hostname != HOST or url in seen:
                continue
            seen.add(url)
            code, _ = fetch(url, method="HEAD")
            if code == 405:
                code, _ = fetch(url)
            checked += 1
            if not (isinstance(code, int) and 200 <= code < 400):
                broken.append(f"{url} ({code}) on {page}")
    lines.append(f"- links: {len(pages)} sitemap pages, {checked} internal links, {len(broken)} broken")
    for b in broken[:50]:
        lines.append(f"  - {b}")
    if broken:
        fails.append(f"{len(broken)} broken internal links")

    status = "FAIL" if fails else "OK"
    report = [f"## Site check {datetime.date.today()}: {status}", ""] + lines
    if fails:
        report += ["", "### Failures"] + [f"{i}. {f}" for i, f in enumerate(fails, 1)]
    Path(args.report).write_text("\n".join(report) + "\n", encoding="utf-8")
    print("\n".join(report))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())

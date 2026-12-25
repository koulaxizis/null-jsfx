"""The "What's new" RSS feeds of the site, whatsnew/en.xml and whatsnew/el.xml (Bible II, R21).

Made by tools/build_site.py from what the site already publishes: the release notes of each
version, release-notes/<version>.md in English and release-notes/el/<version>.md in Greek, with the
publish dates in release-notes/dates.json (written by tools/release_prep.py). A version without
a date, or without a Greek note for the Greek feed, is left out of that feed. Nothing is invented
here: the title is the notes' "## <version>: ..." heading and the text is their items.

The output only changes when the notes or the dates change (no build time in the feed), so
build_site.py --check stays stable.
"""
import datetime
import html
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NOTES = ROOT / "release-notes"
DATES = NOTES / "dates.json"
OUT = ROOT / "whatsnew"
SITE = "https://nulljsfx.tech/"
RELEASE = "https://github.com/koulaxizis/null-jsfx/releases/tag/"
MAX_ITEMS = 20

CHANNELS = {
    "en": {
        "dir": NOTES,
        "title": "NULL JSFX: What's new",
        "description": "New versions of NULL JSFX, the free audio plugin suite for REAPER, VST3, CLAP and LV2: "
                       "new plugins, new features and fixes, from the release notes.",
        "link": SITE,
    },
    "el": {
        "dir": NOTES / "el",
        "title": "NULL JSFX: Τι νέο υπάρχει",
        "description": "Οι νέες εκδόσεις του NULL JSFX, της δωρεάν σουίτας plugins ήχου για REAPER, VST3, CLAP "
                       "και LV2: νέα plugins, νέες δυνατότητες και διορθώσεις, από τις σημειώσεις έκδοσης.",
        "link": SITE,
    },
}


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def dates():
    return json.loads(DATES.read_text(encoding="utf-8")) if DATES.exists() else {}


def when(value):
    """'2026-12-23' or '2026-12-23T20:31Z' as an RFC 822 date (RSS 2.0); a bare date is 12:00 UTC."""
    if "T" in value:
        d = datetime.datetime.strptime(value, "%Y-%m-%dT%H:%MZ")
    else:
        d = datetime.datetime.combine(datetime.date.fromisoformat(value), datetime.time(12, 0))
    days = ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"]
    months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
    return f"{days[d.weekday()]}, {d.day:02d} {months[d.month - 1]} {d.year} {d:%H:%M}:00 +0000"


def inline(md):
    """The notes' inline Markdown as HTML: **bold**, `code`, bare https links, escaped text."""
    out = html.escape(md, quote=False)
    out = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", out)
    out = re.sub(r"`(.+?)`", r"<code>\1</code>", out)
    out = re.sub(r"(?<![\"'>])(https://[^\s<,]+[^\s<,.)])", r'<a href="\1">\1</a>', out)
    return out


def note(v, text):
    """(title, html) of one version's notes."""
    m = re.search(r"^## " + re.escape(v) + r": (.+)$", text, re.M)
    if not m:
        raise SystemExit(f"whatsnew_feed: the notes of {v} need a heading '## {v}: ...'")
    title = m.group(1).strip()
    parts, items = [], []
    for line in text.split("\n"):
        line = line.rstrip()
        if line.startswith("- "):
            items.append(f"<li>{inline(line[2:].strip())}</li>")
            continue
        if items:
            parts.append("<ul>" + "".join(items) + "</ul>")
            items = []
        img = re.match(r"!\[([^\]]*)\]\((https://[^)]+)\)$", line)
        if img:
            parts.append(f'<p><img src="{html.escape(img.group(2))}" alt="{html.escape(img.group(1))}"></p>')
        elif line and not line.startswith("#"):
            parts.append(f"<p>{inline(line)}</p>")
    if items:
        parts.append("<ul>" + "".join(items) + "</ul>")
    return title, "".join(parts)


def feed(lang):
    c = CHANNELS[lang]
    known = dates()
    versions = sorted((p.stem for p in c["dir"].glob("*.md")
                       if re.fullmatch(r"[0-9]+(\.[0-9]+)+", p.stem) and p.stem in known), key=vkey, reverse=True)
    versions = versions[:MAX_ITEMS]
    self_url = f"{SITE}whatsnew/{lang}.xml"
    e = lambda s: html.escape(s, quote=False)  # noqa: E731
    items = []
    for v in versions:
        title, body = note(v, (c["dir"] / f"{v}.md").read_text(encoding="utf-8"))
        items.append(f"""    <item>
      <title>{e(f"NULL JSFX {v}: {title}")}</title>
      <link>{RELEASE}{v}</link>
      <guid isPermaLink="true">{RELEASE}{v}</guid>
      <pubDate>{when(known[v])}</pubDate>
      <description>{e(body)}</description>
    </item>
""")
    built = f"    <lastBuildDate>{when(known[versions[0]])}</lastBuildDate>\n" if versions else ""
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom">
  <channel>
    <title>{e(c["title"])}</title>
    <link>{c["link"]}</link>
    <description>{e(c["description"])}</description>
    <language>{lang}</language>
{built}    <atom:link href="{self_url}" rel="self" type="application/rss+xml"/>
    <image>
      <url>{SITE}assets/img/social-preview.jpg</url>
      <title>{e(c["title"])}</title>
      <link>{c["link"]}</link>
    </image>
{"".join(items)}  </channel>
</rss>
"""


def files():
    """[(path, xml)] of both feeds, for build_site.py."""
    return [(OUT / f"{lang}.xml", feed(lang)) for lang in CHANNELS]

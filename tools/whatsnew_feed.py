"""The "What's new" RSS feeds of the site, whatsnew/en.xml and whatsnew/el.xml (Bible II, R21).

Made by tools/build_site.py from what the site already publishes: the release notes of each
version, release-notes/<version>.md in English and release-notes/el/<version>.md in Greek, with the
publish dates in release-notes/dates.json (written by tools/release_prep.py). A version without
a date, or without a Greek note for the Greek feed, is left out of that feed. Nothing is invented
here: the title is the notes' "## <version>: ..." heading and the text is their items.

The Greek notes open with a "> " line under their heading: the short text that koulaxizis.gr's
feed collector posts to its «Ενημερώσεις» (koulaxizis/koulaxizis tools/FEEDS.md). The Greek feed
carries it as <kx:summary> with the site's link appended: at most 280 characters with exactly one
link, so a longer line or one with its own link stops the build.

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
KX_NS = "https://koulaxizis.gr/ns/updates"
KX_LINK = "https://nulljsfx.tech"
KX_MAX = 280  # characters (code points) with the link, as tools/check-updates.js counts them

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


def summary(v, text):
    """The "> " line under the heading (the Greek notes' text for koulaxizis.gr), or None."""
    m = re.search(r"^## " + re.escape(v) + r": .+\n+> (.+)$", text, re.M)
    if not m:
        return None
    out = m.group(1).strip() + " " + KX_LINK
    if re.search(r"https?://", m.group(1)):
        raise SystemExit(f"whatsnew_feed: the summary of {v} must have no link of its own ({KX_LINK} is added)")
    if len(out) > KX_MAX:
        raise SystemExit(f"whatsnew_feed: the summary of {v} has {len(out)} characters with the link (at most {KX_MAX})")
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
        if line.startswith("> "):
            parts.append(f"<p>{inline(line[2:].strip())}</p>")
            continue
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
        text = (c["dir"] / f"{v}.md").read_text(encoding="utf-8")
        title, body = note(v, text)
        kx = summary(v, text) if lang == "el" else None
        if lang == "el" and not kx:
            raise SystemExit(f"whatsnew_feed: release-notes/el/{v}.md needs a '> ' summary line under its heading")
        items.append(f"""    <item>
      <title>{e(f"NULL JSFX {v}: {title}")}</title>
      <link>{RELEASE}{v}</link>
      <guid isPermaLink="true">{RELEASE}{v}</guid>
      <pubDate>{when(known[v])}</pubDate>
      <description>{e(body)}</description>
{f"      <kx:summary>{e(kx)}</kx:summary>" + chr(10) if kx else ""}    </item>
""")
    built = f"    <lastBuildDate>{when(known[versions[0]])}</lastBuildDate>\n" if versions else ""
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom"{f' xmlns:kx="{KX_NS}"' if lang == "el" else ""}>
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

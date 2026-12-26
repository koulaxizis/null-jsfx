"""The tutorials of the site: tutorials/index.html and one page per plugin category,
tutorials/<slug>/index.html (roadmap P19, 2026-12-25). Used by tools/build_site.py.

The texts come from tools/tutorials.json (hand-written, the source). Every step names a plugin, and
may name a factory preset and slider settings; load() checks each of them against the plugins on the
site (tools/build_site.py load()) and tools/presets/<stem>.json, and stops the build on any mismatch,
so a renamed slider, option or preset can never leave a wrong instruction on the site.

A page: the goal and what you need, the chain at a glance, then one row per step (what to do, the
preset and settings as a small table, what to listen for, the plugin's GFX interface), what to try
next, the same chain in orOS Studio and the other tutorials. Labelled beta until the tutorials have
been walked through in a real REAPER session (rule 32 of the project instructions).
"""
import html
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/tutorials.json"
PAGES = ROOT / "tutorials"
PRESETS = ROOT / "tools/presets"
WEB_INDEX = ROOT / "web/fx/index.json"
SITE = "https://nulljsfx.tech/"
ARROW = '<span class="tut-arrow" aria-hidden="true">&#8594;</span>'
BETA_NOTE = ("Beta: written from the plugins' own settings and checked against them on every build of the site, "
             "not yet walked through on video. If a step does not match what you see, "
             '<a href="https://github.com/koulaxizis/null-jsfx/issues" target="_blank" rel="noopener">tell us on GitHub</a>.')


def number(v):
    s = ("%d" % v) if float(v) == int(v) else ("%g" % v)
    return s.replace("-", "−")


def check_value(stem, name, rng, value):
    """'' when value fits the slider's range or options (as build_site.parse_sliders shows them), else the error."""
    if " / " in rng or not re.match(r"^[−+\-]?[\d.]+ to ", rng):
        options = rng.split(" / ")
        return "" if str(value) in options else f"{stem}: {name} = {value!r} is not one of {options}"
    lo, hi = (float(x.replace("−", "-").replace("+", "")) for x in re.findall(r"[−+\-]?[\d.]+", rng)[:2])
    if isinstance(value, str) or not lo <= float(value) <= hi:
        return f"{stem}: {name} = {value!r} is outside {rng}"
    return ""


def unit(rng):
    """The unit of a numeric slider ('dB', '%', 'ms', ...) from its range text, '' for options and plain numbers."""
    m = re.match(r"^[−+\-]?[\d.]+ to [−+\-]?[\d.]+\s?(.*)$", rng)
    return m.group(1) if m else ""


def shown(value, rng):
    if isinstance(value, str):
        return value
    u = unit(rng)
    return number(value) + ("" if not u else u if u == "%" else " " + u)


def png_size(path):
    with open(path, "rb") as f:
        return struct.unpack(">II", f.read(24)[16:24])


def studio_ids():
    index = json.loads(WEB_INDEX.read_text(encoding="utf-8"))
    return {fx["id"] for kind in ("effects", "instruments", "midi") for fx in index.get(kind, [])}


def load(plugins):
    """The tutorials of tutorials.json, each step with its plugin; exits on anything that does not match."""
    data = json.loads(SOURCE.read_text(encoding="utf-8"))["tutorials"]
    on_site = {p["stem"]: p for p in plugins}
    categories = {p["category"] for p in plugins}
    errors = []
    for t in data:
        if t["category"] not in categories:
            errors.append(f"{t['slug']}: no plugin on the site in category {t['category']!r}")
        for s in t["steps"]:
            p = on_site.get(s["plugin"])
            if not p:
                errors.append(f"{t['slug']}: step plugin {s['plugin']!r} is not on the site")
                continue
            s["p"] = p
            if s.get("preset") and s["preset"] not in p["presets"]:
                errors.append(f"{t['slug']}: {s['plugin']} has no preset {s['preset']!r}")
            sliders = {n: r for n, r, _ in p["sliders"]}
            for name, value in (s.get("settings") or {}).items():
                if name not in sliders:
                    errors.append(f"{t['slug']}: {s['plugin']} has no slider {name!r}")
                elif err := check_value(s["plugin"], name, sliders[name], value):
                    errors.append(f"{t['slug']}: {err}")
        for stem in t.get("related", []):
            if stem not in on_site:
                errors.append(f"{t['slug']}: related plugin {stem!r} is not on the site")
    if len({t["slug"] for t in data}) != len(data):
        errors.append("two tutorials share a slug")
    if errors:
        sys.exit("tutorial_pages: tools/tutorials.json does not match the plugins:\n  " + "\n  ".join(errors))
    return data


def link(p, cls="tut-plugin"):
    beta = ' <span class="beta-badge">BETA</span>' if p["beta"] else ""
    return f'<a class="{cls}" href="/{p["page"]}">{html.escape(p["name"])}</a>{beta}'


def settings_table(s):
    p = s["p"]
    sliders = {n: r for n, r, _ in p["sliders"]}
    rows = []
    if s.get("preset"):
        rows.append(f"<tr><th>Preset</th><td>{html.escape(s['preset'])}</td></tr>")
    for name, value in (s.get("settings") or {}).items():
        rows.append(f"<tr><th>{html.escape(name)}</th><td>{html.escape(shown(value, sliders[name]))}</td></tr>")
    if not rows:
        return ""
    caption = "Load the preset, then set" if s.get("preset") and s.get("settings") else "Set"
    return f'<table class="tut-settings"><caption>{caption}</caption>{"".join(rows)}</table>'


def step_row(i, s):
    p = s["p"]
    shot = ""
    if p["shot"]:
        w, h = png_size(ROOT / p["shot"])
        shot = (f'<a class="tut-shot" href="/{p["page"]}" tabindex="-1" aria-hidden="true">'
                f'<img src="/{p["shot"]}" width="{w}" height="{h}" loading="lazy" decoding="async" '
                f'alt="{html.escape(p["name"])} interface"></a>')
    listen = f'<p class="tut-listen"><span class="tut-listen-label">Listen</span> {s["listen"]}</p>' if s.get("listen") else ""
    return f"""
            <section class="tut-step" id="step-{i}">
                <div class="tut-text">
                    <span class="tut-num">Step {i:02d}</span>
                    <h2>{html.escape(s["title"])}</h2>
                    <p class="tut-what">Add {link(p)} <small>(NULL {html.escape(p["name"])} in REAPER's FX browser)</small></p>
                    <p>{s["text"]}</p>
                    {settings_table(s)}{listen}
                </div>
                <div class="tut-media">{shot}</div>
            </section>"""


def chain_line(t):
    return '<p class="tut-chain">' + ARROW.join(f'<a href="#step-{i}">{html.escape(s["p"]["name"])}</a>'
                                               for i, s in enumerate(t["steps"], 1)) + "</p>"


def head(title, desc, url, image, ld):
    e = html.escape
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>{e(title)}</title>
    <meta name="description" content="{e(desc)}">
    <link rel="canonical" href="{url}">
    <meta property="og:type" content="article">
    <meta property="og:title" content="{e(title)}">
    <meta property="og:description" content="{e(desc)}">
    <meta property="og:url" content="{url}">
    <meta property="og:image" content="{image}">
    <meta name="twitter:card" content="summary_large_image">
    <meta name="twitter:title" content="{e(title)}">
    <meta name="twitter:description" content="{e(desc)}">
    <meta name="twitter:image" content="{image}">
    <link rel="icon" type="image/svg+xml" href="/assets/img/favicon.svg">
    <link rel="stylesheet" href="/assets/css/style.css">
{"".join(f'    <script type="application/ld+json">{json.dumps(x)}</script>{chr(10)}' for x in ld)}</head>"""


def crumbs_ld(items):
    return {"@context": "https://schema.org", "@type": "BreadcrumbList", "itemListElement": [
        {"@type": "ListItem", "position": i, "name": n, "item": u} for i, (n, u) in enumerate(items, 1)]}


def body(crumbs, article):
    from chain_pages import FOOTER  # the footer of every page
    trail = " <span>/</span> ".join(f'<a href="{u}">{html.escape(n)}</a>' for n, u in crumbs[:-1])
    return f"""
<body class="plugin-page product-page tutorial-page">
    <main>
        <nav class="page-crumbs" aria-label="Breadcrumb">
            <a href="/" class="page-home"><img src="/assets/img/favicon.svg" alt="NULL JSFX" width="28" height="28"></a>
            {trail} <span>/</span> <span>{html.escape(crumbs[-1][0])}</span>
        </nav>
        <article class="page-product">{article}
        </article>
    </main>
{FOOTER}
    <script src="/assets/js/theme.js"></script>
</body>
</html>
"""


def image_of(t):
    """The social picture: the first step's 3D render when there is one, else the site's preview."""
    for s in t["steps"]:
        if s["p"]["hw"]["og"]:
            return SITE + s["p"]["hw"]["og"]
    return SITE + "assets/img/social-preview.jpg"


def tutorial_page(t, tutorials, studio):
    e = html.escape
    url = f"{SITE}tutorials/{t['slug']}/"
    title = f"{t['title']}: {t['category']} tutorial | NULL JSFX"
    desc = t["lead"]
    needs = "".join(f"<li>{n}</li>" for n in t["needs"])
    steps = "".join(step_row(i, s) for i, s in enumerate(t["steps"], 1))
    in_studio = all(s["plugin"] in studio for s in t["steps"])
    studio_block = f"""
            <section class="pp-block tut-studio">
                <h2 class="pp-h">The same chain in orOS Studio</h2>
                <p>Every plugin of this tutorial also runs in <a href="https://useoros.online/studio/" target="_blank" rel="noopener">orOS Studio</a>, in your browser, with the same sound: add them to a track in the same order. Nothing to install.</p>
            </section>""" if in_studio else ""
    more = (f'\n                <p class="tut-more">Also worth a try: ' + ", ".join(link(p) for p in t["_related"]) + ".</p>"
            if t["_related"] else "")
    others = "".join(f'<li><a href="/tutorials/{x["slug"]}/"><span>{e(x["category"])}</span>{e(x["title"])}</a></li>'
                     for x in tutorials if x is not t)
    article = f"""
            <header class="pp-hero tut-hero">
                <span class="pp-kicker">Tutorial &middot; {e(t["category"])} &middot; {e(t["time"])} &middot; beta</span>
                <h1>{e(t["title"])}</h1>
                <p class="pp-lead">{e(t["lead"])}</p>
            </header>
            <section class="pp-block tut-intro">
                <h2 class="pp-h">You need</h2>
                <ul class="pp-points">{needs}</ul>
                <p>{t["intro"]}</p>
                <h2 class="pp-h">The chain</h2>
                {chain_line(t)}
            </section>{steps}
            <section class="pp-block tut-after">
                <h2 class="pp-h">Next</h2>
                <p>{t["after"]}</p>{more}
            </section>{studio_block}
            <p class="tut-beta">{BETA_NOTE}</p>
            <section class="pp-block">
                <h2 class="pp-h">More tutorials</h2>
                <ul class="tut-list">{others}</ul>
            </section>"""
    ld = [{"@context": "https://schema.org", "@type": "HowTo", "name": t["title"], "description": desc, "url": url,
           "totalTime": "PT" + re.search(r"\d+", t["time"]).group(0) + "M",
           "tool": [{"@type": "HowToTool", "name": f"NULL {s['p']['name']}"} for s in t["steps"]],
           "step": [{"@type": "HowToStep", "position": i, "name": s["title"], "url": f"{url}#step-{i}",
                     "text": re.sub(r"<[^>]+>", "", s["text"])} for i, s in enumerate(t["steps"], 1)]},
          crumbs_ld([("NULL JSFX", SITE), ("Tutorials", SITE + "tutorials/"), (t["category"], url)])]
    return head(title, desc, url, image_of(t), ld) + body(
        [("NULL JSFX", "/"), ("Tutorials", "/tutorials/"), (t["category"], url)], article)


def index_page(tutorials):
    e = html.escape
    url = SITE + "tutorials/"
    desc = ("Step-by-step tutorials for every NULL JSFX category: a vocal with One Slider plugins, a full vocal mix, "
            "a master, Assisted plugins, a groove from the instruments and MIDI tools. Free, for REAPER and orOS Studio.")
    cards = "".join(f"""
                    <li class="tut-card">
                        <a href="/tutorials/{t['slug']}/">
                            <span class="pp-kicker">{e(t['category'])} &middot; {e(t['time'])}</span>
                            <b>{e(t['title'])}</b>
                            <span class="tut-card-lead">{e(t['lead'])}</span>
                            <span class="tut-card-chain">{" &middot; ".join(e(s["p"]["name"]) for s in t["steps"])}</span>
                        </a>
                    </li>""" for t in tutorials)
    article = f"""
            <header class="pp-hero tut-hero">
                <span class="pp-kicker">{len(tutorials)} tutorials &middot; one per category &middot; beta</span>
                <h1>TUTORIALS</h1>
                <p class="pp-lead">From zero to a finished sound, one category at a time. Every step names the plugin, the preset and the settings, and what to listen for.</p>
            </header>
            <section class="pp-block">
                <ul class="tut-cards">{cards}
                </ul>
            </section>
            <p class="tut-beta">{BETA_NOTE}</p>"""
    ld = [{"@context": "https://schema.org", "@type": "ItemList", "name": "NULL JSFX tutorials", "itemListElement": [
        {"@type": "ListItem", "position": i, "url": f"{SITE}tutorials/{t['slug']}/", "name": t["title"]}
        for i, t in enumerate(tutorials, 1)]},
          crumbs_ld([("NULL JSFX", SITE), ("Tutorials", url)])]
    return head("Tutorials: NULL JSFX step by step, for every category", desc, url,
                SITE + "assets/img/social-preview.jpg", ld) + body([("NULL JSFX", "/"), ("Tutorials", url)], article)


def files(plugins):
    """[(path, html)] of the tutorial pages."""
    tutorials = load(plugins)
    on_site = {p["stem"]: p for p in plugins}
    for t in tutorials:
        t["_related"] = [on_site[s] for s in t.get("related", [])]
    studio = studio_ids()
    out = [(PAGES / "index.html", index_page(tutorials))]
    out += [(PAGES / t["slug"] / "index.html", tutorial_page(t, tutorials, studio)) for t in tutorials]
    return out


def slugs():
    """category -> tutorial slug, for the links from the home page's category headers and the sitemap."""
    return {t["category"]: t["slug"] for t in json.loads(SOURCE.read_text(encoding="utf-8"))["tutorials"]}

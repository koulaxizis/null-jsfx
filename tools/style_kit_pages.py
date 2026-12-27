"""The Style Kit pages of the site (kits/index.html and kits/<id>/index.html) and the Style Kits strip
of the FX Chains tab. Used by tools/build_site.py; the kits come from tools/style_kits.json.

A Style Kit (roadmap P10, beta) is a genre as a set of tracks made only of what the suite already
has: one REAPER FX chain per track (tools/build_chains.py), a mix bus chain that is also a Rack
preset, and variations that name a factory preset (tools/presets/<stem>.json) or a few slider
settings. load() checks every one of those names, so a kit can never point at a chain, a preset,
a slider or an option that does not exist.
"""
import html
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KITS = ROOT / "tools/style_kits.json"
PAGES = ROOT / "kits"

sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools"))
import chain_pages  # noqa: E402
from build_chains import resolve  # noqa: E402


def load(chains):
    """The kits of style_kits.json, checked, each with its tracks' and bus's chain dicts (of
    chain_pages.load(), the chains on the site) under "chain"."""
    by_name = {c["name"]: c for c in chains}
    kits = json.loads(KITS.read_text(encoding="utf-8"))["kits"]
    for k in kits:
        where = f"style_kits.json {k['id']}"
        for t in k["tracks"] + [{"role": "Bus", "chain": k["bus"]}]:
            if t["chain"] not in by_name:
                sys.exit(f"style_kit_pages: {where}: {t['role']}: no chain {t['chain']!r} on the site")
            t["c"] = by_name[t["chain"]]
        k["bus_c"] = by_name[k["bus"]]
        if by_name[k["bus"]]["reaper_only"]:
            sys.exit(f"style_kit_pages: {where}: the bus chain {k['bus']!r} has no Rack preset")
        for v in k["variations"]:
            if ("preset" in v) == ("set" in v):
                sys.exit(f"style_kit_pages: {where}: a variation names a preset or a set, not both")
            if "preset" in v:
                presets = [p[0] for p in json.loads((ROOT / "tools/presets" / f"{v['stem']}.json").read_text(encoding="utf-8"))]
                if v["preset"] not in presets:
                    sys.exit(f"style_kit_pages: {where}: {v['stem']} has no preset {v['preset']!r}")
            else:
                resolve(where, v["stem"], v["set"])
    return kits


def plugin_link(stem, on_site):
    e = html.escape
    name = on_site[stem]["name"] if stem in on_site else chain_pages.jsfx_name(stem)
    return f'<a href="/{on_site[stem]["page"]}">{e(name)}</a>' if stem in on_site else e(name)


def strip(kits):
    """The Style Kits row above the chain cards of the FX Chains tab."""
    e = html.escape
    cards = "".join(f'<a class="related-card" href="kits/{k["id"]}/"><b>{e(k["name"])} <span class="beta-badge">BETA</span></b>'
                    f'<small>{e(k["rhythm"])} · {e(k["signature"])} · {len(k["tracks"])} tracks and a mix bus</small></a>'
                    for k in kits)
    return f"""                <div class="kit-strip">
                    <h3 class="kit-strip-title"><a href="kits/">Style Kits</a></h3>
                    <p class="category-desc">A genre as a set of tracks: one chain per track and a mix bus, from plugins of the suite. Open a kit for what to load and what to play.</p>
                    <div class="related-grid">{cards}</div>
                </div>
"""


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
    <meta property="og:type" content="website">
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
""" + "".join(f'    <script type="application/ld+json">{json.dumps(x)}</script>\n' for x in ld) + "</head>\n"


def tail():
    return f"""{chain_pages.FOOTER}
    <script src="/assets/js/theme.js"></script>
</body>
</html>
"""


def crumbs(site, items):
    return {"@context": "https://schema.org", "@type": "BreadcrumbList", "itemListElement": [
        {"@type": "ListItem", "position": i + 1, "name": n, "item": u} for i, (n, u) in enumerate(items)]}


def native(k, tag):
    """The kit's Greek name beside its English one, for the Greek genres only."""
    return f' <{tag} lang="el">{html.escape(k["native"])}</{tag}>' if k.get("native") else ""


def page(k, kits, on_site, ctx):
    """kits/<id>/index.html."""
    e = html.escape
    site = ctx["SITE"]
    url = f"{site}kits/{k['id']}/"
    title = f"{k['name']} Style Kit for REAPER | NULL JSFX"
    desc = k["text"] if len(k["text"]) <= 160 else k["text"][:159].rsplit(" ", 1)[0].rstrip(",;:") + "…"
    image = f"{site}assets/img/chains/{k['tracks'][0]['c']['slug']}/1.webp"
    ld = [{"@context": "https://schema.org", "@type": "CreativeWork", "name": f"{k['name']} Style Kit (NULL JSFX)",
           "description": k["text"], "url": url, "image": image, "license": "https://opensource.org/licenses/MIT",
           "author": {"@type": "Person", "name": "Christos Koulaxizis"},
           "isPartOf": {"@type": "SoftwareApplication", "name": "NULL JSFX", "url": site}},
          crumbs(site, [("NULL JSFX", site), ("Style Kits", site + "kits/"), (k["name"], url)])]
    rows = []
    for n, t in enumerate(k["tracks"], 1):
        c = t["c"]
        plugins = " &#8594; ".join(plugin_link(s["stem"], on_site) for s in c["steps"])
        rows.append(f"""
                        <article class="chain-setting kit-track">
                            <h3><span class="cs-n">{n}</span>{e(t['role'])} <small><a href="/chains/{c['slug']}/">{e(c['name'])}</a></small></h3>
                            <p class="kit-plugins">{plugins}</p>
                            <p class="chain-note">{e(t['play'])}</p>
                        </article>""")
    bus = k["bus_c"]
    bus_plugins = " &#8594; ".join(plugin_link(s["stem"], on_site) for s in bus["steps"])
    var = []
    for v in k["variations"]:
        what = (f'preset <b>{e(v["preset"])}</b>' if "preset" in v else
                ", ".join(f"<b>{e(n)}</b> {e(str(x))}" for n, x in v["set"].items()))
        var.append(f'<li>{plugin_link(v["stem"], on_site)}: {what}. {e(v["text"])}</li>')
    n_tracks = len(k["tracks"])
    others = "".join(f'<a class="related-card" href="/kits/{o["id"]}/"><b>{e(o["name"])}</b><small>{e(o["rhythm"])} · {e(o["signature"])}</small></a>'
                     for o in kits if o is not k)
    rel = f"""
        <section class="page-related">
            <h2 class="section-title">More Style Kits</h2>
            <div class="related-grid">{others}</div>
            <p class="page-more"><a href="/kits/">All Style Kits</a> · <a href="/#fx-chains">All FX chains</a></p>
        </section>""" if others else ""
    return head(title, desc, url, image, ld) + f"""<body class="plugin-page chain-page kit-page">
    <main>
        <nav class="page-crumbs" aria-label="Breadcrumb">
            <a href="/" class="page-home"><img src="/assets/img/favicon.svg" alt="NULL JSFX" width="28" height="28"></a>
            <a href="/">NULL JSFX</a> <span>/</span> <a href="/kits/">Style Kits</a> <span>/</span> <span>{e(k['name'])}</span>
        </nav>
        <article class="page-chain">
            <header class="chain-hero">
                <span class="guide-category">Style Kit &middot; {n_tracks} tracks and a mix bus &middot; <span class="beta-badge">BETA</span></span>
                <h1>{e(k['name'].upper())}{native(k, 'small')}</h1>
                <p>{e(k['text'])}</p>
                <ul class="kit-facts">
                    <li><span>Tempo</span><b>{k['tempo']} BPM</b></li>
                    <li><span>Meter</span><b>{e(k['signature'])}</b></li>
                    <li><span>Rhythm</span><b>{e(k['rhythm'])}</b></li>
                    <li><span>Key</span><b>{e(k['tonality'])}</b></li>
                </ul>
                <div class="plugin-formats"><span>JSFX</span><span>GFX</span><span>RACK PRESET (BUS)</span></div>
            </header>
            <section class="chain-section">
                <h2>Set it up in REAPER</h2>
                <ol class="chain-steps-how">
                    <li>Install NULL JSFX with the <a href="/#hub">Hub</a> or the JSFX download, with its FX chains: the kit's chains come in REAPER's <code>FXChains</code> folder and, from 4.9, the whole kit as a track template in <code>TrackTemplates</code>.</li>
                    <li>Set the project to <b>{k['tempo']} BPM</b> in <b>{e(k['signature'])}</b>.</li>
                    <li>In one move (4.9 on, beta): <b>Track &#8594; Insert track from template</b>, then <b>NULL JSFX</b> (REAPER's sliders) or <b>NULL JSFX GFX</b> (our interfaces) and <b>{e(k['name'])} Style Kit</b>. It adds a folder track with the mix bus and the {n_tracks} tracks below inside it, each with its chain, ready for MIDI.</li>
                    <li>Or by hand: insert {n_tracks} tracks. On each, open the FX window, pick <b>FX &#8594; Add FX chain</b>, then <b>NULL JSFX</b> or <b>NULL JSFX GFX</b> and the chain of the track below. Put <b>{e(bus['name'])}</b> on the master track, or on a folder track that holds the others.</li>
                    <li>Arm the tracks that need notes, press Play and play what each track asks for; every control stays free to change.</li>
                </ol>
            </section>
            <section class="chain-section">
                <h2>The tracks</h2>
                <div class="chain-settings">{"".join(rows)}
                </div>
            </section>
            <section class="chain-section">
                <h2>The mix bus</h2>
                <p><a href="/chains/{bus['slug']}/"><b>{e(bus['name'])}</b></a>: {bus_plugins}.</p>
                <p class="chain-note">In any other DAW the same bus is the <a href="/rack/">NULL JSFX Rack</a> (VST3 or CLAP) preset <b>{e(bus['name'])}</b>; the tracks' instruments and MIDI tools are VST3 and CLAP plugins of their own, so a track there is the same plugins one after another.</p>
            </section>
            <section class="chain-section">
                <h2>Variations</h2>
                <ul class="kit-variations">{"".join(var)}</ul>
                <p class="chain-note">A preset is in the plugin's own preset list; a setting is a slider of the plugin. Each rhythm's meter and tempo are in the <a href="https://github.com/koulaxizis/null-jsfx/blob/main/tools/RHYTHMS.md">rhythm reference</a>.</p>
            </section>
            <section class="chain-section">
                <h2>Beta</h2>
                <p class="chain-note">The kit is new and has not yet been played through in a real REAPER session: the automated tests render every chain of it at 44.1 and 96 kHz without errors, but its balance and feel are still to be confirmed by ear. Tell us what you would change.</p>
            </section>
            <div class="page-actions">
                <a class="featured-btn" href="/#download"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg><span>Download free</span></a>
                <small>Part of NULL JSFX {ctx['VERSION']}: {ctx['n_plugins']} plugins, free and open source (MIT).</small>
            </div>
        </article>{rel}
    </main>
""" + tail()


def index_page(kits, ctx):
    """kits/index.html: every Style Kit."""
    e = html.escape
    site = ctx["SITE"]
    url = f"{site}kits/"
    title = "Style Kits for REAPER: genres as ready tracks | NULL JSFX"
    desc = ("Free Style Kits of NULL JSFX: " + ", ".join(k["name"] for k in kits) +
            ". A genre as a set of REAPER tracks, one FX chain per track and a mix bus, from free plugins.")
    image = f"{site}assets/img/chains/{kits[0]['tracks'][0]['c']['slug']}/1.webp"
    ld = [crumbs(site, [("NULL JSFX", site), ("Style Kits", url)])]
    cards = "".join(f'<a class="related-card" href="/kits/{k["id"]}/"><b>{e(k["name"])}{native(k, "span")}</b>'
                    f'<small>{e(k["text"])}</small></a>' for k in kits)
    return head(title, desc, url, image, ld) + f"""<body class="plugin-page chain-page kit-page">
    <main>
        <nav class="page-crumbs" aria-label="Breadcrumb">
            <a href="/" class="page-home"><img src="/assets/img/favicon.svg" alt="NULL JSFX" width="28" height="28"></a>
            <a href="/">NULL JSFX</a> <span>/</span> <span>Style Kits</span>
        </nav>
        <article class="page-chain">
            <header class="chain-hero">
                <span class="guide-category">Style Kits &middot; {len(kits)} kits &middot; <span class="beta-badge">BETA</span></span>
                <h1>STYLE KITS</h1>
                <p>A genre as a set of tracks: one REAPER FX chain per track (a groove, a bass, a lead, a rhythm part) and a mix bus that is also a Rack preset, all from plugins of the suite and their settings. Load the chains, set the tempo and play.</p>
            </header>
            <section class="chain-section">
                <div class="related-grid">{cards}</div>
            </section>
        </article>
    </main>
""" + tail()


def files(chains, on_site, ctx):
    """[(path, html)] of the Style Kit pages; chains: the chain dicts on the site."""
    kits = load(chains)
    return [(PAGES / "index.html", index_page(kits, ctx))] + \
        [(PAGES / k["id"] / "index.html", page(k, kits, on_site, ctx)) for k in kits]


def kit_of(chains):
    """{chain name: (kit id, kit name)} of every chain a kit uses, for the chain pages."""
    out = {}
    for k in load(chains):
        for t in k["tracks"] + [{"chain": k["bus"]}]:
            out.setdefault(t["chain"], (k["id"], k["name"]))
    return out

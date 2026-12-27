#!/usr/bin/env python3
"""Generates the plugin cards and the FX chain cards (Effects, Instruments, MIDI and FX Chains tabs) in index.html, the info-modal guides in assets/js/modals.js
and the plugin lists in README.md and llms.txt.

Names, categories and slider ranges come straight from the .jsfx headers, so the site can
never drift from the plugins. Everything a header can't tell (tagline, slider explanations,
uses, properties, icon) lives in tools/site_content.json, keyed by file name without .jsfx.
The FX chains come from tools/build_chains.py, with one line of text each in
tools/site_chains.json.

Every plugin also gets its own page, plugins/<key>/index.html, and its Greek page
el/plugins/<key>/index.html (Greek texts in tools/site_content_el.json, words and the Greek home
page el/index.html in tools/site_el.py, Bible B28); sitemap.xml lists them.
The tutorials per category, tutorials/, come from tools/tutorials.json through tools/tutorial_pages.py.
The site's "page not found", 404.html, comes from tools/not_found_page.py, and the "What's new"
RSS feeds (whatsnew/en.xml, whatsnew/el.xml) from tools/whatsnew_feed.py.

Usage: build_site.py           rewrite the generated blocks
       build_site.py --check   exit 1 if the site is out of date (used by CI)
"""
import html
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PLUGINS = ROOT / "DATA/Effects/null_jsfx"
GFX = PLUGINS / "gfx"
NATIVE = ROOT / "native/plugins"
SHOTS = ROOT / "assets/img/gfx"  # GFX interface screenshots, made by tools/render_gfx_shots.sh
VIDEOS = ROOT / "assets/video"  # presentation videos and their posters, made by tools/video/make_videos.py
# the 3D renders of each plugin as a hardware unit, rendered on Christos's PC (Bible II.8): <stem>.webp
# hero 1600x900, <stem>_og.jpg 1200x630, <stem>.mp4 4 s orbit, <stem>_thumb.webp 480x270 (the Hub)
HARDWARE = ROOT / "assets/hardware"
HW_CAPTION = "3D render · software plugin"
CONTENT = ROOT / "tools/site_content.json"
CONTENT_EL = ROOT / "tools/site_content_el.json"  # the Greek texts of the plugins (tools/site_el.py)
EL = ROOT / "el"  # the Greek pages: el/index.html and el/plugins/<key>/index.html
INDEX = ROOT / "index.html"
MODALS = ROOT / "assets/js/modals.js"
README = ROOT / "README.md"
LLMS = ROOT / "llms.txt"
STUDIO_FX = ROOT / "web/fx/index.json"  # the effects orOS Studio runs (web version)
CHAIN_TEXT = ROOT / "tools/site_chains.json"
PAGES = ROOT / "plugins"  # one page per plugin: plugins/<key>/index.html
DEMOS = ROOT / "assets/audio/demos"  # before/after audio, made by tools/render_demos.py
LOOPS = ROOT / "assets/audio/loops"  # the live player's loops, made by tools/render_loops.js
WEB_FX = ROOT / "web/fx"
# the live player (assets/js/live.js) leaves out what makes no sound worth hearing on a loop or
# needs a file, a sidechain or more outputs: analyzers, generators, the band splitter
LIVE_SKIP = {
    "loudness_meter", "multichannel_loudness", "spectrum_analyzer", "stereo_scope", "oscilloscope", "vu_meter",
    "tuner", "downmix_check", "test_signal", "noise_generator", "band_splitter", "reference", "phase_align",
    "bass_management", "surround_panner", "room_tone", "noise_reduction", "ambi_encoder", "ambi_binaural",
    "ambi_rotator", "ambi_decoder", "ambi_mic", "ambi_hoa_encoder", "ambi_hoa_binaural", "ambi_hoa_rotator", "ambi_hoa_decoder", "feedback_finder", "visualizer",
}
LOOP_NAMES = (("band", "Band"), ("drums", "Drums"), ("keys", "Keys and bass"))
PRESETS = ROOT / "tools/presets"
CPU_BENCH = ROOT / "tools/cpu_bench.json"  # CPU per plugin and form, measured by tools/cpu_bench/run.py
SITEMAP = ROOT / "sitemap.xml"
SITE = "https://nulljsfx.tech/"
# the videos stream from the "media" release (.github/workflows/media.yml); the site's copy is the fallback
MEDIA_VIDEOS = "https://github.com/koulaxizis/null-jsfx/releases/download/media/"
VERSION = re.search(r'id="release-version">v([\d.]+)<', INDEX.read_text(encoding="utf-8")).group(1)

sys.dont_write_bytecode = True  # no __pycache__ in tools/
sys.path.insert(0, str(ROOT / "tools"))
from build_chains import CHAINS, RACK_PRESETS, rack_only  # noqa: E402
import chain_pages
import style_kit_pages
import product_pages  # noqa: E402  (the product pages, rack/ and hub/)
import not_found_page  # noqa: E402  (404.html)
import tested_page  # noqa: E402  (tested/, the tested hosts)
import site_el  # noqa: E402  (the Greek pages, Bible B28)
import tutorial_pages  # noqa: E402  (tutorials/, the tutorials per category)
import whatsnew_feed  # noqa: E402  (the What's new RSS feeds, whatsnew/en.xml and el.xml)

CATEGORIES = [
    ("One Slider", "one-slider", "One control, instant result. Turn it up until it sounds right."),
    ("Essentials", "essentials", "The everyday mixing and mastering toolbox."),
    ("Advanced", "advanced", "Deeper sound design, creative effects and special processing."),
    ("Assisted", "assisted", "Effects that set themselves: press Learn, play the track, pick a target."),
    ("Instruments", "instruments", "Synths, keys, bass and drums. Play them from MIDI, no samples needed."),
    ("MIDI", "midi", "Tools that change the notes before they reach an instrument."),
]


# the use filter above the plugin tabs: (label, words in a plugin's keywords, uses or tagline)
TAGS = [
    ("Vocals", r"vocal|voice|sibilan|breath|dialog|podcast|singer"),
    ("Drums", r"drum|kick|snare|percussion|hi-?hat|cymbal|transient|groove"),
    ("Bass", r"\bbass|\bsub\b|808|low end"),
    ("Guitar", r"guitar|\bamp\b|amplifier|cabinet|pedal"),
    ("Synths & Keys", r"synth|\bpads?\b|\bkeys\b|piano|\bleads?\b|organ"),
    ("Mastering", r"master|loudness|lufs|limit|dither"),
    ("Stereo", r"stereo|width|mid/side|mid-side|\bpan|mono"),
    ("Space", r"reverb|delay|echo|\broom\b|ambien|hall"),
    ("Modulation", r"chorus|flang|phaser|tremolo|vibrato|\blfo|modulat|rotary"),
    ("Character", r"lo-?fi|tape|vinyl|saturat|distort|crunch|grit|warm|tube|analog"),
    ("Repair", r"repair|denois|noise reduction|\bhum\b|clicks|plosive|resonance suppress|harshness|cleanup|clean up"),
    ("Creative", r"glitch|stutter|granular|freeze|riser|transition|sound design|texture"),
]


def tags(p):
    # the keywords, the tagline and the first two uses: later uses list every source a plugin can take
    text = " ".join([p["keywords"], p["card_desc"], *p["uses"][:2]]).lower()
    return [label for label, rx in TAGS if re.search(rx, text)]


def demos():
    """{plugin: {"preset", "kind", "dry", "via"}} of the audio demos made by tools/render_demos.py."""
    index = DEMOS / "demos.json"
    return json.loads(index.read_text(encoding="utf-8")) if index.exists() else {}


def demo_note(p, L=None):
    """What the plugin's demo plays, as HTML for its page and its guide, in the language of L (site_el.STRINGS)."""
    L = L or site_el.STRINGS["en"]
    d, e = p["demo"], html.escape
    preset = e(d["preset"])
    if d["kind"] == "music":
        return L["demo_note"].format(preset=preset)
    notes = L["demo_notes"]
    if d["kind"] == "loop":
        loop = d["dry"][4:-4]
        return notes["loop"].format(loop=e(L["demo_loops"].get(loop, loop)), preset=preset)
    if d["kind"] == "instrument":
        return notes["instrument"].format(preset=preset)
    via = "NULL " + e(VIA_NAMES.get(d["via"], d["via"].replace("_", " ").title()))
    if not d["dry"]:
        return notes["midi_own"].format(via=via, preset=preset)
    if not d["dry"].startswith(f"dry-{d['via']}-"):  # audio in, notes out
        return notes["midi_source"].format(via=via, preset=preset)
    return notes["midi"].format(via=via, preset=preset)


VIA_NAMES = {"keys": "Keys", "drum_machine": "Drum Machine", "synth": "Synth"}


def number(v):
    v = float(v)
    s = str(int(v)) if v == int(v) else "%g" % v
    return s.replace("-", "−")


def parse_sliders(text):
    sliders = []
    for line in text.split("\n"):
        m = re.match(r"slider\d+:(.*)", line)
        if not m:
            continue
        body = m.group(1)
        if body.startswith("/"):  # file slider: /folder:default:Label
            sliders.append((body.split(":")[-1], "WAV file in REAPER/Data/" + body[1:].split(":")[0]))
            continue
        rng, label = re.match(r"[^<]*<([^>]*)>(.*)", body).groups()
        label = label.lstrip("-")
        unit = re.search(r"\(([^)]*)\)\s*$", label)
        name = re.sub(r"\s*\([^)]*\)\s*$", "", label).strip()
        if "{" in rng:
            rng = " / ".join(o.strip() for o in re.search(r"\{(.*)\}", rng).group(1).split(","))
        else:
            lo, hi = (float(x) for x in rng.split(",")[:2])
            lo_s, hi_s = number(lo), number(hi)
            if lo < 0 < hi:
                hi_s = "+" + hi_s
            rng = f"{lo_s} to {hi_s}"
            if unit:
                rng += unit.group(1) if unit.group(1) == "%" else " " + unit.group(1)
        sliders.append((name, rng))
    return sliders


def formats(stem):
    """The versions a plugin ships in: always JSFX, plus GFX and VST3/CLAP/LV2 when they exist (LV2 is built for Linux only)."""
    out = ["JSFX"]
    if (GFX / f"{stem}_gfx.jsfx").exists():
        out.append("GFX")
    if (NATIVE / stem / "Plugin.cpp").exists():
        out += ["VST3", "CLAP", "LV2"]
    return out


def live_presets(stem, category, in_studio):
    """What the live player of the plugin's page plays: {"d": defaults, "p": [[name, values]]},
    values {slider number: value} for the sliders a preset changes; None when it gets no player."""
    fx = WEB_FX / f"{stem}.js"
    if category in ("Instruments", "MIDI") or stem in LIVE_SKIP or not in_studio or not fx.exists() \
            or '"usesFile":true' in fx.read_text(encoding="utf-8")[:20000] or not all((LOOPS / f"{n}.mp3").exists() for n, _ in LOOP_NAMES):
        return None
    from build_presets import load as preset_values, file_sliders  # noqa: E402 (tools/ on sys.path)
    presets = preset_values(stem)
    skip = file_sliders(stem)
    defaults = presets[0][1]
    used = sorted({i for _, vals in presets for i, v in enumerate(vals) if v != defaults[i] and i not in skip})
    num = lambda v: int(v) if float(v).is_integer() else round(v, 6)  # noqa: E731
    return {"d": {str(i + 1): num(defaults[i]) for i in used},
            "p": [[name, {str(i + 1): num(vals[i]) for i in used if vals[i] != defaults[i]}] for name, vals in presets]}


def hardware(stem):
    """The plugin's 3D renders in assets/hardware/ (paths from the site root), None where a file is missing."""
    names = {"hero": f"{stem}.webp", "og": f"{stem}_og.jpg", "orbit": f"{stem}.mp4", "thumb": f"{stem}_thumb.webp"}
    return {k: f"assets/hardware/{n}" if (HARDWARE / n).is_file() else None for k, n in names.items()}


def load():
    content = json.loads(CONTENT.read_text(encoding="utf-8"))
    plugins, errors = [], []
    demo_index = demos()
    bench = json.loads(CPU_BENCH.read_text(encoding="utf-8")) if CPU_BENCH.exists() else {"plugins": {}}
    studio = {fx["id"] for fx in json.loads(STUDIO_FX.read_text(encoding="utf-8"))["effects"]}
    files = sorted(PLUGINS.glob("*.jsfx"))
    unlisted = [p.name for p in files if p.stem not in content]
    if unlisted:
        print(f"build_site: not on the site (no entry in {CONTENT.name}): {' '.join(unlisted)}", file=sys.stderr)
    for path in files:
        stem = path.stem
        if stem not in content:
            continue
        lines = path.read_text(encoding="utf-8").split("\n")
        category = lines[3].split(": ", 1)[1]
        c = content[stem]
        sliders = parse_sliders("\n".join(lines))
        if len(c["slider_desc"]) != len(sliders):
            errors.append(f"{stem}: {len(sliders)} sliders but {len(c['slider_desc'])} slider_desc entries")
            continue
        plugins.append({
            "stem": stem,
            "key": stem.replace("_", "-"),
            "name": c.get("name") or lines[0][len("desc:NULL "):],
            "category": category,
            "sliders": [(n, r, d) for (n, r), d in zip(sliders, c["slider_desc"])],
            "formats": formats(stem),
            "shot": f"assets/img/gfx/{stem}.png" if (SHOTS / f"{stem}.png").exists() else None,
            "video": f"assets/video/{stem}.mp4" if (VIDEOS / f"{stem}.mp4").exists() else None,
            "hw": hardware(stem),
            "studio": stem in studio,
            "demo": demo_index.get(stem),
            "live": live_presets(stem, category, stem in studio),
            "presets": [n for n, _ in json.loads((PRESETS / f"{stem}.json").read_text(encoding="utf-8"))]
            if (PRESETS / f"{stem}.json").exists() else [],
            "page": f"plugins/{stem.replace('_', '-')}/",
            "beta": bool(c.get("beta")),
            "cpu": bench["plugins"].get(stem) and {**bench["plugins"][stem], "_meta": bench},
            **{k: c[k] for k in ("card_desc", "keywords", "uses", "properties", "icon")},
        })
    for stem in sorted(set(content) - {p.stem for p in files}):
        errors.append(f"{stem}: in {CONTENT.name} but there is no {stem}.jsfx")
    if errors:
        sys.exit("build_site: " + "\n  ".join(["content does not match the plugins:"] + errors))
    greek, missing = site_el.merge(content, json.loads(CONTENT_EL.read_text(encoding="utf-8")) if CONTENT_EL.exists() else {})
    if missing:
        print(f"build_site: {len(missing)} plugins have English texts on their Greek page ({CONTENT_EL.name}): "
              + " ".join(f"{s}({','.join(f)})" for s, f in missing[:8]) + (" ..." if len(missing) > 8 else ""), file=sys.stderr)
    for p in plugins:
        p["tags"] = tags(p)
        p["el"] = greek[p["stem"]]
    return sorted(plugins, key=lambda p: p["name"].lower())


# a plugin marked "beta" in site_content.json: a BETA badge on its card, guide and page, a note
# in its guide and page, "(beta)" in README.md, llms.txt and the Hub catalog
BETA_BADGE = '<span class="beta-badge">BETA</span>'
BETA_NOTE = ("Beta: its rules have been tested on test signals so far and may still be tuned from your feedback, "
             "so a project saved now can sound a little different after an update.")


DEMO_BUTTONS = ("""<button type="button" class="demo-play" aria-label="Listen: with and without the plugin" title="Listen">"""
                """<svg class="i-play" width="12" height="12" viewBox="0 0 24 24" aria-hidden="true"><polygon points="6 4 20 12 6 20" fill="currentColor"/></svg>"""
                """<svg class="i-stop" width="12" height="12" viewBox="0 0 24 24" aria-hidden="true"><rect x="6" y="6" width="12" height="12" fill="currentColor"/></svg></button>"""
                """<button type="button" class="demo-ab" title="Switch between the plugin and the dry sound">"""
                """<span class="on">ON</span><span class="off">BYPASS</span></button>""")
# a demo with nothing to compare (an instrument, a MIDI effect that makes its own notes): play only
DEMO_PLAY = ("""<button type="button" class="demo-play" aria-label="Listen" title="Listen">"""
             """<svg class="i-play" width="12" height="12" viewBox="0 0 24 24" aria-hidden="true"><polygon points="6 4 20 12 6 20" fill="currentColor"/></svg>"""
             """<svg class="i-stop" width="12" height="12" viewBox="0 0 24 24" aria-hidden="true"><rect x="6" y="6" width="12" height="12" fill="currentColor"/></svg></button>""")


def demo_attrs(p):
    """The demo element's data: the plugin, and its dry file where it is not the music's dry.mp3."""
    dry = p["demo"]["dry"]
    return f'data-demo="{p["stem"]}"' + ("" if dry == "dry.mp3" else f' data-dry="{dry or ""}"')


def demo_buttons(p, L=None):
    """The demo's buttons in the language of L: Play and ON/BYPASS, or Play only where there is no dry file."""
    if L is None or L is site_el.STRINGS["en"]:
        return DEMO_BUTTONS if p["demo"]["dry"] else DEMO_PLAY
    if p["demo"]["dry"]:
        return demo_buttons_for(L)
    return DEMO_PLAY.replace('"Listen"', f'"{L["demo_listen"]}"')


LIVE_BUTTONS = ("""<button type="button" class="live-play" aria-label="Play live: the loop through the plugin" title="Play live">"""
                """<svg class="i-play" width="14" height="14" viewBox="0 0 24 24" aria-hidden="true"><polygon points="6 4 20 12 6 20" fill="currentColor"/></svg>"""
                """<svg class="i-stop" width="14" height="14" viewBox="0 0 24 24" aria-hidden="true"><rect x="6" y="6" width="12" height="12" fill="currentColor"/></svg></button>"""
                """<button type="button" class="live-ab" aria-pressed="false" title="Switch between the plugin and the dry loop">"""
                """<span class="on">ON</span><span class="off">BYPASS</span></button>""")


def card(p):
    e = html.escape
    icon = re.sub(r"\s*\n\s*", "\n                            ", p["icon"].strip())
    icon = icon.replace("\n                            </svg>", "\n                        </svg>")
    keywords = p["keywords"]
    badges = ""
    if len(p["formats"]) > 1:
        keywords += " " + " ".join(f.lower() for f in p["formats"][1:])
        spans = "".join(f"<span>{f}</span>" for f in p["formats"])
        badges = f"""
                        <div class="plugin-formats">{spans}</div>"""
    demo = f"""
                    <div class="demo demo-card" {demo_attrs(p)}>{demo_buttons(p)}</div>""" if p["demo"] else ""
    return f"""                <article class="plugin-card" data-name="{e(keywords)}" data-tags="{e('|'.join(p['tags']))}" onclick="openGuide('{p['key']}')">{demo}
                    <div class="plugin-icon">
                        {icon}
                    </div>
                    <div class="plugin-info">
                        <h3><a href="{p['page']}" class="card-link">{e(p['name'].upper())}</a>{' ' + BETA_BADGE if p['beta'] else ''}</h3>
                        <p class="plugin-desc">{e(p['card_desc'])}</p>{badges}
                        <span class="info-badge">?</span>
                    </div>
                </article>
"""


def tutorial_link(category):
    """The link from a category's header on the home page to its tutorial (tools/tutorials.json), or ""."""
    slug = tutorial_pages.slugs().get(category)
    return f' <a class="category-tutorial" href="tutorials/{slug}/">Tutorial: {category} step by step</a>' if slug else ""


def cards_block(plugins, cats):
    out = []
    for title, slug, desc in (c for c in CATEGORIES if c[0] in cats):
        group = [p for p in plugins if p["category"] == title]
        if not group:
            continue  # a category whose plugins all wait for launch (R18) stays off the site too
        out.append(f"""            <div class="plugin-category" id="{slug}">
                <h3 class="category-title">{title} <span class="category-count">{len(group)}</span></h3>
                <p class="category-desc">{desc}{tutorial_link(title)}</p>
                <div class="plugin-grid">
""")
        out += [card(p) for p in group]
        out.append("""                </div>
            </div>
""")
    return "".join(out)


def chain_cards(plugins):
    """The FX chain cards; a step links to its plugin's guide when the plugin is on the site."""
    e = html.escape
    text = json.loads(CHAIN_TEXT.read_text(encoding="utf-8"))
    # (name, [(plugin, tag)], what REAPER routing it uses) for the plain chains and the routing ones
    chains = [(c, [(fx[0], "") for fx in fxs], []) for c, fxs in CHAINS]
    for c, _, slots, routes, globs in RACK_PRESETS:
        if rack_only(c, slots, routes, globs):
            continue  # no REAPER chain
        uses = []
        if any(sl["band"] != "Full" or sl["channel"] != "Stereo" for sl in slots):
            uses.append("Pin routing")
        if routes:
            uses.append("Modulation")
        steps = [(sl["id"], sl["band"] if sl["band"] != "Full" else sl["channel"] if sl["channel"] != "Stereo" else "")
                 for sl in slots]
        chains.append((c, steps, uses))
    names = [c for c, _, _ in chains]
    if sorted(text) != sorted(names):
        sys.exit(f"build_site: {CHAIN_TEXT.name} must have one entry per chain in build_chains.py: "
                 f"missing {sorted(set(names) - set(text))}, extra {sorted(set(text) - set(names))}")
    on_site = {p["stem"]: p for p in plugins}
    nxt = ROOT / "tools/site_content_next.json"
    waiting = set(json.loads(nxt.read_text(encoding="utf-8"))) if nxt.exists() else set()
    pages = {c["name"]: c for c in chain_pages.load()}
    names_on_site = {s: p["name"] for s, p in on_site.items()}
    out = []
    for chain, steps_in, uses in sorted(chains, key=lambda c: c[0].lower()):
        if any(stem in waiting for stem, _ in steps_in):
            continue  # a plugin of the chain still waits off the site (site_content_next.json): so does the chain
        cp = pages[chain]
        steps = []
        for stem, tag in steps_in:
            label = on_site[stem]["name"] if stem in on_site else \
                (PLUGINS / f"{stem}.jsfx").read_text(encoding="utf-8").split("\n", 1)[0][len("desc:NULL "):]
            label = e(label) + (f' <small>{e(tag)}</small>' if tag else "")
            if stem in on_site:
                steps.append(f"""<button type="button" class="chain-step" onclick="openGuide('{on_site[stem]['key']}')">{label}</button>""")
            else:
                steps.append(f"""<span class="chain-step">{label}</span>""")
        arrow = '<span class="chain-arrow" aria-hidden="true">&#8594;</span>'
        tags = "".join(f"<span>{t}</span>" for t in ["JSFX", "GFX"] + [u.upper() for u in uses])
        out.append(f"""                <article class="chain-card">
                    <a class="chain-thumb" href="chains/{cp['slug']}/" tabindex="-1" aria-hidden="true">{chain_pages.diagram(cp, names_on_site, mini=True)}</a>
                    <h3><a href="chains/{cp['slug']}/" class="card-link">{e(chain.upper())}</a></h3>
                    <p class="plugin-desc">{e(text[chain])}</p>
                    <div class="chain-steps">{arrow.join(steps)}</div>
                    <div class="plugin-formats">{tags}</div>
                </article>
""")
    return "".join(out)


TABS = [  # (tab id, label, categories in it); the FX Chains tab comes last
    ("effects", "Effects", ["One Slider", "Essentials", "Advanced", "Assisted"]),
    ("instruments", "Instruments", ["Instruments"]),
    ("midi", "MIDI", ["MIDI"]),
]


def tabs_block(plugins):
    """Effects, Instruments, MIDI and FX Chains tabs: the plugin categories and the chain cards."""
    chains = chain_cards(plugins)
    buttons, panels = [], []
    for i, (tab, label, cats) in enumerate(TABS):
        n = sum(p["category"] in cats for p in plugins)
        on = i == 0
        buttons.append(f"""                <button type="button" class="plugin-tab{' active' if on else ''}" role="tab" aria-selected="{'true' if on else 'false'}" aria-controls="tab-{tab}" id="tab-btn-{tab}" data-tab="{tab}">{label} <span class="category-count">{n}</span></button>
""")
        panels.append(f"""            <div class="tab-panel tab-plugins" id="tab-{tab}" role="tabpanel" aria-labelledby="tab-btn-{tab}"{'' if on else ' hidden'}>
{cards_block(plugins, cats)}            </div>
""")
    chips = "".join(f"""<button type="button" class="tag-chip" data-tag="{html.escape(label)}" aria-pressed="false">{html.escape(label)}</button>"""
                    for label, _ in TAGS)
    return f"""            <div class="tag-filter" role="group" aria-label="Filter by use">
                <button type="button" class="tag-chip active" data-tag="" aria-pressed="true">All</button>{chips}
            </div>
            <div class="plugin-tabs" role="tablist">
{"".join(buttons)}                <button type="button" class="plugin-tab" role="tab" aria-selected="false" aria-controls="tab-chains" id="tab-btn-chains" data-tab="chains">FX Chains <span class="category-count">{chains.count("<article")}</span></button>
            </div>
{"".join(panels)}            <div class="tab-panel" id="tab-chains" role="tabpanel" aria-labelledby="tab-btn-chains" hidden>
                <p class="category-desc chains-desc">Ready-made REAPER FX chains of NULL JSFX plugins, in the JSFX download (<code>FXChains</code> folder, see <code>INSTALL.txt</code>). Load one with FX &#8594; Add FX chain; every plugin stays fully editable. Chains marked pin routing split the sound into bands or into mid and side; modulation ones move a control with an LFO, the input level or another control. Open a chain for its signal flow, how it opens in REAPER, its settings and, for many, a live listen; click a plugin for its guide.</p>
{style_kit_pages.strip(style_kit_pages.load(site_chains(plugins)))}                <div class="chain-grid">
{chains}                </div>
            </div>
"""


def js(s):
    return "'" + s.replace("\\", "\\\\").replace("'", "\\'") + "'"


def guides_block(plugins):
    out = ["const guides = {\n"]
    for title, _, _ in CATEGORIES:
        if not any(p["category"] == title for p in plugins):
            continue  # nothing launched in it yet (R18)
        out.append(f"\n  // ─── {title.upper()} ───\n")
        for p in (p for p in plugins if p["category"] == title):
            sliders = ",\n".join(
                f"      {{ name: {js(n)}, range: {js(r)}, desc: {js(d)} }}" for n, r, d in p["sliders"])
            uses = ", ".join(js(u) for u in p["uses"])
            out.append(f"""  {js(p['key'])}: {{
    title: {js(p['name'].upper())},
    subtitle: {js(p['card_desc'])},
    category: {js(title)},
    sliders: [
{sliders}
    ],
    uses: [{uses}],
    properties: {js(p['properties'])},
    formats: [{", ".join(js(f) for f in p['formats'])}]""" + (f""",
    shot: {js(p['shot'])}""" if p["shot"] else "") + (f""",
    video: {js(p['video'])}""" if p["video"] else "") + (""",
    studio: true""" if p["studio"] else "") + (f""",
    demo: {js(p['stem'])},
    demoDry: {js(p['demo']['dry'] or '')},
    demoNote: {js(demo_note(p))}""" if p["demo"] else "") + (f""",
    beta: {js(BETA_NOTE)}""" if p["beta"] else "") + f""",
    page: {js(p['page'])}
  }},
""")
    out[-1] = out[-1].rstrip(",\n") + "\n"
    out.append("};\n")
    return "".join(out)


CATEGORY_TAB = {"One Slider": "Effects", "Essentials": "Effects", "Advanced": "Effects", "Assisted": "Effects",
                "Instruments": "Instruments", "MIDI": "MIDI"}
FORMAT_NAMES = {"JSFX": "JSFX for REAPER, with REAPER's own sliders", "GFX": "JSFX GFX for REAPER, with its own interface",
                "VST3": "VST3 for any DAW", "CLAP": "CLAP for any DAW",
                "LV2": "LV2 for Linux DAWs such as Ardour, Carla and Qtractor"}
KIND = {"Instruments": "instrument", "MIDI": "MIDI tool"}


def chains_with(stem):
    """Names of the FX chains and Rack presets a plugin is part of."""
    nxt = ROOT / "tools/site_content_next.json"
    waiting = set(json.loads(nxt.read_text(encoding="utf-8"))) if nxt.exists() else set()
    # a chain with a plugin that still waits off the site (R18) is not named either
    out = [c for c, fxs in CHAINS if any(fx[0] == stem for fx in fxs) and not any(fx[0] in waiting for fx in fxs)]
    out += [c for c, _, slots, routes, globs in RACK_PRESETS if any(sl["id"] == stem for sl in slots)]
    return sorted(set(out), key=str.lower)


TITLE_MAX = 60
DESC_MAX = 160


def fit(limit, *texts):
    """The first text that is at most limit characters long, else the last one."""
    return next((t for t in texts if len(t) <= limit), texts[-1])


def cpu_text(v):
    """A CPU share as people read it: two significant figures, at least 0.01 %."""
    if v < 0.01:
        return "under 0.01 %"
    return f"{v:.2g} %" if v < 10 else f"{v:.0f} %"


def performance(p):
    """The plugin page's Performance section: CPU per form and the latency, from tools/cpu_bench.json."""
    b = p["cpu"]
    if not b or "jsfx" not in b:
        return ""
    e = html.escape
    meta = b["_meta"]
    rows = [(label, b[key], b.get(key + "_latency", 0)) for key, label in
            (("jsfx", "JSFX"), ("native", "VST3 / CLAP"), ("web", "Web (orOS Studio)")) if key in b]
    lat = {n for _, _, n in rows}
    items = "".join(f'<li><span class="format-tag">{cpu_text(v)}</span>{e(label)}</li>' for label, v, _ in rows)
    if lat == {0}:
        latency = "No latency."
    else:
        n = max(lat)
        latency = f"Latency: {n} samples ({1000 * n / meta['rate']:.1f} ms at {meta['rate'] // 1000} kHz), reported to the host, which compensates it."
    return f"""
                <section class="guide-section">
                    <h2>Performance</h2>
                    <ul class="guide-formats guide-cpu">{items}</ul>
                    <p class="page-props">{e(latency)} CPU is the share of one core at Default settings, {meta['rate'] // 1000} kHz, blocks of {meta['block']}, on music, measured on {e(meta['cpu'])} ({e(meta['measured'])}). The JSFX runs in ysfx, the EEL2 engine of REAPER's JSFX, outside REAPER, and the web version in Node.js. Your computer gives other numbers; compare plugins with each other. <a href="https://github.com/koulaxizis/null-jsfx/tree/main/tools/cpu_bench">How it is measured</a>.</p>
                </section>"""


def page(p, plugins, lang="en"):
    """The plugin's own page: everything in its guide, its demo, presets, chains and neighbours.
    lang "el" makes its Greek page el/plugins/<key>/ (Bible B28), with the Greek texts of p["el"]."""
    e = html.escape
    L = site_el.STRINGS[lang]
    t = p["el"] if lang == "el" else p  # card_desc, uses, properties and the slider texts in this language
    tag = t["card_desc"]
    kind = L["kind"].get(p["category"], L["kind_default"])
    page_path = L["pages"] + p["key"] + "/"
    url = SITE + page_path
    urls = {"en": SITE + p["page"], "el": SITE + "el/" + p["page"]}
    home = L["home"]
    # the longest that fits what search results show (about 60 characters of title, 160 of
    # description): the formats go first when the name or the description is long
    kind_short = kind.replace("audio ", "") if lang == "en" else "plugin" if kind == L["kind_default"] else kind
    title = fit(TITLE_MAX, *(x.format(name=p["name"], kind=kind, kind_short=kind_short) for x in L["titles"]))
    desc = fit(DESC_MAX, *(x.format(name=p["name"], tag=tag, kind=kind) for x in L["descs"]))
    poster = p["video"].rsplit("/", 1)[-1].replace(".mp4", ".jpg") if p["video"] else None
    hw = p["hw"]
    image = SITE + (hw["og"] or (f"assets/video/{poster}" if poster else "assets/img/social-preview.jpg"))
    ld = {
        "@context": "https://schema.org", "@type": "SoftwareApplication", "name": f"NULL {p['name']}",
        "description": tag, "url": url, "image": image,
        "applicationCategory": "MultimediaApplication",
        "applicationSubCategory": f"Audio {KIND.get(p['category'], 'audio plugin')}",
        "operatingSystem": "Windows, macOS, Linux", "softwareVersion": VERSION, "license": "https://opensource.org/licenses/MIT",
        "offers": {"@type": "Offer", "price": "0", "priceCurrency": "EUR"},
        "author": {"@type": "Person", "name": "Christos Koulaxizis"},
        "isPartOf": {"@type": "SoftwareApplication", "name": "NULL JSFX", "url": SITE},
    }
    if lang != "en":
        ld["inLanguage"] = lang
    tab_name = L["tab"][CATEGORY_TAB[p["category"]]]
    if lang == "en":
        tab_hash = {"Effects": "", "Instruments": "#instruments", "MIDI": "#midi"}[CATEGORY_TAB[p["category"]]]
        cat_item = SITE + "#" + CATEGORY_TAB[p["category"]].lower()
    else:
        tab_hash = "#" + next(slug for title_, slug, _ in CATEGORIES if title_ == p["category"])
        cat_item = SITE + "el/" + tab_hash
    crumbs = {"@context": "https://schema.org", "@type": "BreadcrumbList", "itemListElement": [
        {"@type": "ListItem", "position": 1, "name": "NULL JSFX", "item": SITE + home[1:]},
        {"@type": "ListItem", "position": 2, "name": p["category"], "item": cat_item},
        {"@type": "ListItem", "position": 3, "name": p["name"], "item": url}]}
    media = (f'<video class="guide-shot guide-video" poster="/{p["video"][:-4]}.jpg" controls playsinline preload="none" width="1280" height="720" aria-label="{e(L["video_label"].format(name=p["name"]))}">'
             f'<source src="{MEDIA_VIDEOS}{p["stem"]}.mp4" type="video/mp4"><source src="/{p["video"]}" type="video/mp4"></video>'
             if p["video"] else f'<img class="guide-shot" src="/{p["shot"]}" alt="{e(L["shot_alt"].format(name=p["name"]))}" width="720" height="480">')
    # the 3D unit at the top with its caption: the 4 s orbit (muted, played once by assets/js/orbit.js when it
    # comes on screen, then it settles on the still; hover or tap plays it again (Christos, 2026-11-21); streamed only from the "media" release; _config.yml keeps the orbits off
    # Pages, B24) with the still as its poster; the still alone only where there is no orbit. The still is
    # also the og/twitter image (Christos, 2026-11-19 and 2026-11-21: never the image and the video together)
    hero = ""
    if hw["hero"] and hw["orbit"]:
        hero = (f'\n            <figure class="hw-hero"><div class="hw-stage" style="background-image:url(/{hw["hero"]})">'
                f'<video class="hw-orbit" muted playsinline preload="none" poster="/{hw["hero"]}" '
                f'width="1280" height="720" aria-label="{e(L["orbit_label"].format(name=p["name"]))}">'
                f'<source src="{MEDIA_VIDEOS}{p["stem"]}_orbit.mp4" type="video/mp4"></video></div><figcaption>{e(L["hw_caption"])}</figcaption></figure>')
    elif hw["hero"]:
        hero = (f'\n            <figure class="hw-hero"><img src="/{hw["hero"]}" alt="{e(L["hero_alt"].format(name=p["name"]))}" '
                f'width="1600" height="900" fetchpriority="high"><figcaption>{e(L["hw_caption"])}</figcaption></figure>')
    rng = (lambda r: r) if lang == "en" else \
        (lambda r: r.replace(site_el.STRINGS["en"]["wav"], L["wav"]) if r.startswith(site_el.STRINGS["en"]["wav"])
         else re.sub(r"^(\S+) to (\S+)", rf"\1{L['to']}\2", r))
    sliders = "".join(f'<li><span class="slider-name">{e(n)}</span><span class="slider-desc">{e(rng(r))} — {e(d)}</span></li>'
                      for (n, r, _), d in zip(p["sliders"], t["slider_desc"] if lang != "en" else [d for _, _, d in p["sliders"]]))
    uses = "".join(f"<li>{e(u)}</li>" for u in t["uses"])
    formats = "".join(f'<li><span class="format-tag">{f}</span>{e(L["format_names"][f])}</li>' for f in p["formats"])
    live_buttons = LIVE_BUTTONS if lang == "en" else live_buttons_for(L)
    before_after = f"""
                    <div class="demo demo-big" {demo_attrs(p)}>{demo_buttons(p, L)}<span class="demo-note">{demo_note(p, L)}</span></div>""" if p["demo"] else ""
    live = ""
    if p["live"]:
        options = "".join(f'<option value="{k}">{e(name)}</option>' for k, (name, _) in enumerate(p["live"]["p"]))
        loops = "".join(f'<option value="{k}">{e(L["loops"][k])}</option>' for k, v in LOOP_NAMES)
        live = f"""
                    <div class="live demo-big" data-live="{p['stem']}" data-presets="{e(json.dumps(p['live'], separators=(',', ':')))}">{live_buttons}
                        <label class="live-field">{L['loop']} <select class="live-loop">{loops}</select></label>
                        <label class="live-field">{L['preset']} <select class="live-preset">{options}</select></label>
                        <span class="demo-note">{L['live_note']}</span>
                        <span class="live-status demo-note" role="status"></span>
                    </div>"""
    demo = f"""
                <section class="guide-section">
                    <h2>{L['listen']}</h2>{before_after}{live}
                </section>""" if before_after or live else ""
    presets = f"""
                <section class="guide-section">
                    <h2>{L['presets']}</h2>
                    <p class="page-list">{" · ".join(e(x) for x in p["presets"] if x != "Default")}</p>
                </section>""" if [x for x in p["presets"] if x != "Default"] else ""
    beta = f"""
                <p class="beta-note">{e(L['beta_note'])}</p>""" if p["beta"] else ""
    chains = chains_with(p["stem"])
    chains_html = f"""
                <section class="guide-section">
                    <h2>{L['chains']}</h2>
                    <p class="page-list">{" · ".join(e(c) for c in chains)}</p>
                    <p class="page-more"><a href="/#fx-chains">{L['all_chains']}</a></p>
                </section>""" if chains else ""
    studio = f"""
                <section class="guide-section">
                    <h2>{L['try']}</h2>
                    <a class="try-studio guide-studio" href="https://useoros.online/studio/" target="_blank" rel="noopener"><svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><circle cx="12" cy="12" r="10"/><polygon points="10 8 16 12 10 16 10 8" fill="currentColor"/></svg><span class="try-studio-text"><b>{L['try_b']}</b><small>{L['try_small']}</small></span></a>
                </section>""" if p["studio"] else ""
    shared = set(p["tags"])
    near = sorted((q for q in plugins if q is not p),
                  key=lambda q: (-(q["category"] == p["category"]) - len(shared & set(q["tags"])), q["name"].lower()))[:6]
    related = "".join(f'<a class="related-card" href="/{L["pages"]}{q["key"]}/"><b>{e(q["name"])}</b>'
                      f'<small>{e(q["el"]["card_desc"] if lang == "el" else q["card_desc"])}</small></a>' for q in near)
    live_js = """
    <script src="/assets/js/live.js"></script>""" if p["live"] else ""
    if hw["hero"] and hw["orbit"]:
        live_js += """
    <script src="/assets/js/orbit.js"></script>"""
    other = "el" if lang == "en" else "en"
    alternates = "".join(f'\n    <link rel="alternate" hreflang="{k}" href="{v}">' for k, v in
                         (("en", urls["en"]), ("el", urls["el"]), ("x-default", urls["en"])))
    locale = """
    <meta property="og:locale" content="el_GR">""" if lang == "el" else ""
    return f"""<!DOCTYPE html>
<html lang="{lang}">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>{e(title)}</title>
    <meta name="description" content="{e(desc)}">
    <link rel="canonical" href="{url}">{alternates}
    <meta property="og:type" content="website">{locale}
    <meta property="og:title" content="{e(p['name'])}: {e(tag)}">
    <meta property="og:description" content="{e(desc)}">
    <meta property="og:url" content="{url}">
    <meta property="og:image" content="{image}">
    <meta name="twitter:card" content="summary_large_image">
    <meta name="twitter:title" content="{e(p['name'])}: {e(tag)}">
    <meta name="twitter:description" content="{e(desc)}">
    <meta name="twitter:image" content="{image}">
    <link rel="icon" type="image/svg+xml" href="/assets/img/favicon.svg">
    <link rel="stylesheet" href="/assets/css/style.css">
    <script type="application/ld+json">{json.dumps(ld)}</script>
    <script type="application/ld+json">{json.dumps(crumbs)}</script>
</head>
<body class="plugin-page">
    <main>
        <nav class="page-crumbs" aria-label="{L['crumbs']}">
            <a href="{home}" class="page-home"><img src="/assets/img/favicon.svg" alt="NULL JSFX" width="28" height="28"></a>
            <a href="{home}">NULL JSFX</a> <span>/</span> <a href="{home}{tab_hash}">{tab_name}</a> <span>/</span> <span>{e(p['name'])}</span>
            <a class="page-lang" href="{urls[other][len(SITE) - 1:]}" hreflang="{other}" lang="{other}" title="{L['other_lang_label']}">{L['other_lang']}</a>
        </nav>
        <article class="page-plugin">{hero}
            <header class="guide-header page-header">
                <span class="guide-category">{e(p['category'])}</span>
                <h1>{e(p['name'].upper())}{' ' + BETA_BADGE if p['beta'] else ''}</h1>
                <p>{e(tag)}</p>{beta}
            </header>
            {media}
            <div class="page-actions">
                <a class="featured-btn" href="/#download"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg><span>{L['download']}</span></a>
                <small>{L['part_of'].format(version=VERSION, n=len(plugins))}</small>
            </div>
            <div class="guide-body">{demo}
                <section class="guide-section">
                    <h2>{L['controls']}</h2>
                    <ul class="guide-sliders">{sliders}</ul>
                </section>
                <section class="guide-section">
                    <h2>{L['uses']}</h2>
                    <ul class="use-cases">{uses}</ul>
                </section>
                <section class="guide-section">
                    <h2>{L['properties']}</h2>
                    <p class="page-props">{e(t['properties'])}</p>
                </section>
                <section class="guide-section">
                    <h2>{L['formats']}</h2>
                    <ul class="guide-formats">{formats}</ul>
                </section>{performance(p) if lang == "en" else ""}{presets}{chains_html}{studio}
            </div>
        </article>
        <section class="page-related">
            <h2 class="section-title">{L['related']}</h2>
            <div class="related-grid">{related}</div>
            <p class="page-more"><a href="{home}{tab_hash}">{L['all_plugins'].format(n=len(plugins))}</a></p>
        </section>
    </main>
    <footer class="site-footer">
        <div class="footer-content">
{L['footer']}
        </div>
    </footer>
    <button id="theme-toggle" class="theme-toggle-floating" aria-label="{L['theme'][0]}" title="{L['theme'][1]}">
        <svg class="sun-icon" width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="5"/><path d="M12 1v2 M12 21v2 M4.22 4.22l1.42 1.42 M18.36 18.36l1.42 1.42 M1 12h2 M21 12h2 M4.22 19.78l1.42-1.42 M18.36 5.64l1.42-1.42"/></svg>
        <svg class="moon-icon" width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" style="display:none;"><path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"/></svg>
    </button>
    <script src="/assets/js/theme.js"></script>
    <script src="/assets/js/demo.js"></script>{live_js}
</body>
</html>
"""


def demo_buttons_for(L):
    """DEMO_BUTTONS with the labels of language L."""
    aria, title, ab = L["demo_play"]
    en = site_el.STRINGS["en"]["demo_play"]
    return DEMO_BUTTONS.replace(en[0], aria).replace(f'title="{en[1]}"', f'title="{title}"').replace(en[2], ab)


def live_buttons_for(L):
    """LIVE_BUTTONS with the labels of language L."""
    aria, title, ab = L["live_play"]
    en = site_el.STRINGS["en"]["live_play"]
    return LIVE_BUTTONS.replace(en[0], aria).replace(f'title="{en[1]}"', f'title="{title}"').replace(en[2], ab)


def site_chains(plugins):
    """The chains that get a page: every chain of chain_pages.load() whose plugins are all on the site."""
    if _SITE_CHAINS:
        return _SITE_CHAINS[0]
    nxt = ROOT / "tools/site_content_next.json"
    waiting = set(json.loads(nxt.read_text(encoding="utf-8"))) if nxt.exists() else set()
    _SITE_CHAINS.append([c for c in chain_pages.load() if not any(s["stem"] in waiting for s in c["steps"])])
    return _SITE_CHAINS[0]


_SITE_CHAINS = []  # site_chains() once per run: chain_pages.load() reads every chain file


def chain_page_files(plugins):
    """[(path, html)] of the FX chain pages."""
    chains = site_chains(plugins)
    ctx = {"SITE": SITE, "VERSION": VERSION, "LIVE_BUTTONS": LIVE_BUTTONS, "LOOP_NAMES": LOOP_NAMES,
           "n_plugins": len(plugins), "live_stems": {p["stem"] for p in plugins if p["live"]},
           "kits": style_kit_pages.kit_of(chains)}
    on_site = {p["stem"]: p for p in plugins}
    return [(chain_pages.PAGES / c["slug"] / "index.html", chain_pages.page(c, chains, on_site, ctx)) for c in chains]


def kit_page_files(plugins):
    """[(path, html)] of the Style Kit pages (tools/style_kit_pages.py)."""
    ctx = {"SITE": SITE, "VERSION": VERSION, "n_plugins": len(plugins)}
    return style_kit_pages.files(site_chains(plugins), {p["stem"]: p for p in plugins}, ctx)


def sitemap(plugins):
    d, m, y = re.search(r'id="last-update">Released: (\d+)/(\d+)/(\d+)<', INDEX.read_text(encoding="utf-8")).groups()
    today = f"20{y}-{m}-{d}"  # the release date: changes with each release, not each run
    urls = [(SITE, "1.0", "weekly")] + [(SITE + p["page"], "0.8", "monthly") for p in plugins] + \
        [(f"{SITE}chains/{c['slug']}/", "0.6", "monthly") for c in site_chains(plugins)] + \
        [(SITE + "el/", "0.9", "weekly")] + [(SITE + "el/" + p["page"], "0.7", "monthly") for p in plugins] + \
        [(f"{SITE}kits/", "0.6", "monthly")] + \
        [(f"{SITE}kits/{k['id']}/", "0.6", "monthly") for k in style_kit_pages.load(site_chains(plugins))] + \
        [(SITE + "rack/", "0.9", "monthly"), (SITE + "hub/", "0.9", "monthly"), (SITE + "remotes/", "0.8", "monthly")] + \
        [(SITE + "tutorials/", "0.7", "monthly")] + [(f"{SITE}tutorials/{s}/", "0.7", "monthly") for s in tutorial_pages.slugs().values()] + \
        [(SITE + "tested/", "0.6", "monthly"), (SITE + "support/", "0.5", "monthly"), (SITE + "privacy/", "0.3", "yearly"), (SITE + "accessibility/", "0.5", "yearly"), (SITE + "media-kit/", "0.4", "yearly")]
    body = "".join(f"""    <url>
        <loc>{u}</loc>
        <lastmod>{today}</lastmod>
        <changefreq>{f}</changefreq>
        <priority>{pr}</priority>
    </url>
""" for u, pr, f in urls)
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
{body}</urlset>
"""


def list_block(plugins, with_desc):
    out = []
    for title, _, desc in CATEGORIES:
        group = [p for p in plugins if p["category"] == title]
        if not group:
            continue  # nothing launched in it yet (R18)
        if with_desc:
            out.append(f"\n### {title} ({len(group)})\n{desc}\n\n")
            out += [f"- [{p['name']}]({SITE}{p['page']}){' (beta)' if p['beta'] else ''}: {p['card_desc']}"
                    + (f" (also as {', '.join(p['formats'][1:])})" if len(p['formats']) > 1 else "") + "\n"
                    for p in group]
        else:
            out.append(f"| **{title}** ({len(group)}) | {', '.join(p['name'] + (' (beta)' if p['beta'] else '') for p in group)} |\n")
    return ("| Category | Plugins |\n|----------|---------|\n" if not with_desc else "") + "".join(out)


def replace_between(text, begin, end, new):
    i, j = text.index(begin) + len(begin), text.index(end)
    return text[:i] + "\n" + new + text[j:]


def main(check):
    plugins = load()
    counts = {t: sum(p["category"] == t for p in plugins) for t, _, _ in CATEGORIES}
    n_chains = chain_cards(plugins).count("<article")
    marker = "generated by tools/build_site.py"
    targets = [
        (INDEX, "<!-- BEGIN PLUGINS: " + marker + " -->", "            <!-- END PLUGINS -->", tabs_block(plugins)),
        (INDEX, "<!-- BEGIN FORMS: " + marker + " -->", "        <!-- END FORMS -->", product_pages.forms_block(plugins)),
        (MODALS, "// BEGIN GUIDES: " + marker, "// END GUIDES", guides_block(plugins)),
        (README, "<!-- BEGIN PLUGIN LIST: " + marker + " -->", "<!-- END PLUGIN LIST -->", list_block(plugins, False)),
        (LLMS, "<!-- BEGIN PLUGIN LIST: " + marker + " -->", "<!-- END PLUGIN LIST -->", list_block(plugins, True)),
    ]
    files, texts = [], {}  # texts: a file's text so far, when it has more than one generated block
    for path, begin, end, block in targets:
        old = path.read_text(encoding="utf-8")
        current = texts.get(path, old)
        if begin not in current:
            # a file without the markers is left alone, e.g. the live index.html before a launch
            print(f"build_site: {path.name} has no generated block, left as is", file=sys.stderr)
            continue
        new = replace_between(current, begin, end, block)
        # the counts in the hand-written text around the generated blocks
        new = re.sub(r"\b\d+ (professional audio plugins|free audio plugins|free plugins for|audio plugins for)",
                     f"{len(plugins)} \\1", new)
        new = re.sub(r"\b(All |suite of )\d+( (?:audio )?plugins)", f"\\g<1>{len(plugins)}\\2", new)
        new = re.sub(r"\b\d+( ready-made FX chains| REAPER FX chains)", f"{n_chains}\\1", new)
        new = re.sub(r"\b\d+ Rack presets", f"{len(product_pages.rack_presets())} Rack presets", new)
        new = re.sub(r"\bof \d+ NULL modules", f"of {len(product_pages.rack_modules())} NULL modules", new)
        texts[path] = new
    files += [(path, path.read_text(encoding="utf-8"), new) for path, new in texts.items()]
    # whole files: the plugin, chain, product (/rack/, /hub/, /remotes/) and tutorial pages, /tested/, 404.html,
    # the sitemap and the What's new feeds
    for path, new in [(PAGES / p["page"].split("/")[1] / "index.html", page(p, plugins)) for p in plugins] + \
            chain_page_files(plugins) + kit_page_files(plugins) + product_pages.files(plugins, site_chains(plugins), VERSION) + tutorial_pages.files(plugins) + tested_page.files(plugins, VERSION, CATEGORIES, BETA_BADGE) + \
            [(EL / p["page"] / "index.html", page(p, plugins, "el")) for p in plugins] + \
            [(EL / "index.html", site_el.home(plugins, CATEGORIES, VERSION, n_chains))] + \
            [(ROOT / "404.html", not_found_page.page(plugins, site_chains(plugins))), (SITEMAP, sitemap(plugins))] + whatsnew_feed.files():
        files.append((path, path.read_text(encoding="utf-8") if path.exists() else None, new))
    gone = [d for d in PAGES.glob("*") if d.is_dir() and d.name not in {p["page"].split("/")[1] for p in plugins}]
    gone += [d for d in (EL / "plugins").glob("*") if d.is_dir() and d.name not in {p["key"] for p in plugins}]
    gone += [d for d in chain_pages.PAGES.glob("*") if d.is_dir() and d.name not in {c["slug"] for c in site_chains(plugins)}]
    gone += [d for d in tutorial_pages.PAGES.glob("*") if d.is_dir() and d.name not in set(tutorial_pages.slugs().values())]
    gone += [d for d in style_kit_pages.PAGES.glob("*")
             if d.is_dir() and d.name not in {k["id"] for k in style_kit_pages.load(site_chains(plugins))}]
    # the <title> and the meta descriptions must name the live count (a title once said 195 while the site said 196)
    head = texts.get(INDEX, INDEX.read_text(encoding="utf-8")).split("</head>")[0]
    wrong = sorted({n for n in re.findall(r"\b(\d+) (?:free |audio |professional )*plugins\b", head) if int(n) != len(plugins)})
    if wrong:
        sys.exit(f"build_site: index.html <head> names {', '.join(wrong)} plugins, not {len(plugins)}; extend the count patterns in main()")
    stale = [str(f.relative_to(ROOT)) for f, old, new in files if old != new] + [str(d.relative_to(ROOT)) for d in gone]
    if check:
        if stale:
            sys.exit(f"build_site: {', '.join(stale)} out of date; run tools/build_site.py")
        print(f"build_site: up to date for all {len(plugins)} plugins {counts}")
        return
    for path, old, new in files:
        if old != new:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(new, encoding="utf-8")
    for d in gone:
        __import__("shutil").rmtree(d)
    shown = stale if len(stale) < 12 else stale[:10] + [f"and {len(stale) - 10} more"]
    print(f"build_site: {len(plugins)} plugins {counts}; updated {', '.join(shown) or 'nothing'}")


if __name__ == "__main__":
    main("--check" in sys.argv[1:])

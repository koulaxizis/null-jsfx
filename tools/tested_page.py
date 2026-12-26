"""The page /tested/ ("Tested hosts"): in which host, on which OS and in which forms each plugin was tried for
real, from tools/tested_hosts.json (the REAPER rounds of tests/reaper_round/). Used by tools/build_site.py, so the
plugin list and its beta marks come from tools/site_content.json and cannot drift (R14: never edit the page)."""
import html
import json
from pathlib import Path

import product_pages

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "tools/tested_hosts.json"
OUT = ROOT / "tested/index.html"
URL = "https://nulljsfx.tech/tested/"
MONTHS = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
          "November", "December"]


def day(iso):
    y, m, d = iso.split("-")
    return f"{int(d)} {MONTHS[int(m) - 1]} {y}"


def load():
    data = json.loads(DATA.read_text(encoding="utf-8"))
    for h in data["hosts"]:
        for r in h["rounds"]:
            if isinstance(r["plugins"], str):  # the name of a shared list, e.g. "round3"
                r["plugins"] = data[r["plugins"]]
    return data


def last_round(stem, host):
    """The newest round of the host that covered the plugin, or None."""
    return max((r for r in host["rounds"] if stem in r["plugins"]), key=lambda r: (r["date"], r["n"]), default=None)


def page(plugins, version, categories, beta_badge):
    e = html.escape
    data = load()
    host = data["hosts"][0]  # one host so far; a second one gets its own column when it comes
    rounds = sorted(host["rounds"], key=lambda r: r["n"])
    tested = [p for p in plugins if last_round(p["stem"], host)]
    waiting = [p for p in plugins if not last_round(p["stem"], host)]
    forms = " &middot; ".join(host["forms"])
    where = f'{e(host["host"])} {e(host["version"])} on {e(host["os"])}'
    desc = (f"Where NULL JSFX was tried for real: {len(tested)} of {len(plugins)} plugins in {host['host']} "
            f"{host['version']} on {host['os']}, in {', '.join(host['forms'])}, rendered and compared form against form.")
    hero = f"""
            <header class="pp-hero">
                <span class="pp-kicker">Tested hosts</span>
                <h1>TESTED HOSTS</h1>
                <p class="pp-lead">Every NULL plugin is checked by machine on each build. On top of that we run the whole suite in a real host and compare every form against the others. This page says where, when and with what result.</p>
            </header>
            {product_pages.stats([(len(tested), "plugins tested"), (len(host["forms"]), "forms each"), (len(rounds), "rounds"), (len(waiting), "not yet")])}"""
    checks = f"""
            <section class="pp-block">
                <h2 class="pp-h">{where}</h2>
                <p class="th-text">{e(host["setup"])} Each plugin goes in as <b>{forms}</b>, at its defaults and with its first two factory presets, and each is rendered four times: clean, again, after Play and after a seek while playing.</p>
                <ul class="th-rules">
                    <li>The GFX renders the same samples as the plain JSFX, exactly.</li>
                    <li>VST3 and CLAP stay within 1e-5 of the JSFX (rounds 2 and 3: within 1.94e-7).</li>
                    <li>The second, after-Play and after-seek renders equal the first.</li>
                    <li>No NaN, no inf, no crash.</li>
                </ul>
                <div class="th-wrap" tabindex="0" role="region" aria-label="Rounds in {where} (scrolls sideways)">
                <table class="th-table">
                    <thead><tr><th scope="col">Round</th><th scope="col">Date</th><th scope="col">Build</th><th scope="col">Plugins</th><th scope="col">Pass</th><th scope="col">Report</th><th scope="col">Fail</th><th scope="col">Note</th></tr></thead>
                    <tbody>{"".join(f'''
                        <tr><td>{r["n"]}</td><td>{day(r["date"])}</td><td><a href="https://github.com/koulaxizis/null-jsfx/commit/{e(r["commit"])}"><code>{e(r["commit"])}</code></a></td><td>{len(r["plugins"])}</td><td>{r["pass"]}</td><td>{r["report"]}</td><td>{r["fail"]}</td><td>{e(r["note"])}</td></tr>''' for r in rounds)}
                    </tbody>
                </table>
                </div>
            </section>"""
    groups = []
    for title, _, _ in categories:
        group = [p for p in plugins if p["category"] == title]
        if not group:
            continue
        rows = []
        for p in group:
            r = last_round(p["stem"], host)
            result = (f'<td class="th-pass">Pass</td><td>Round {r["n"]}, {day(r["date"])}</td>' if r else
                      '<td class="th-wait">Not yet</td><td>Waits for the next round</td>')
            rows.append(f'''
                        <tr id="{e(p["stem"])}"><th scope="row"><a href="/{e(p["page"])}">{e(p["name"])}</a>{" " + beta_badge if p["beta"] else ""}</th>{result}</tr>''')
        groups.append(f"""
                <h3 class="th-cat">{e(title)} ({len(group)})</h3>
                <div class="th-wrap" tabindex="0" role="region" aria-label="{e(title)}: results in {where} (scrolls sideways)">
                <table class="th-table th-plugins">
                    <thead><tr><th scope="col">Plugin</th><th scope="col">{forms}</th><th scope="col">Last round</th></tr></thead>
                    <tbody>{"".join(rows)}
                    </tbody>
                </table>
                </div>""")
    every = f"""
            <section class="pp-block">
                <h2 class="pp-h">Every plugin in {where}</h2>
                <p class="th-text">A plugin marked BETA is not yet confirmed beyond doubt: it is new, or it needs real hardware, a real room or a listening test that a scripted round cannot give.</p>{"".join(groups)}
            </section>"""
    machine = """
            <section class="pp-block">
                <h2 class="pp-h">Checked by machine on every build</h2>
                <ul class="th-rules">
                    <li>Every plain JSFX and its GFX rendered in ysfx at 44.1, 48 and 96 kHz; the native DSP and the web runtime compared with the JSFX.</li>
                    <li>pluginval 2 on the VST3 plugins (Windows, Linux; macOS report only).</li>
                    <li>clap-validator on the CLAP plugins (Windows, Linux, Windows ARM64, Linux ARM64).</li>
                    <li>Steinberg's VST3 validator (report only for now).</li>
                    <li>Apple auval on the Audio Units (macOS).</li>
                </ul>
            </section>"""
    untested = "".join(f"<li>{e(h)}</li>" for h in data["untested"])
    notyet = f"""
            <section class="pp-block">
                <h2 class="pp-h">Not tried by us yet</h2>
                <p class="th-text">The VST3, CLAP and LV2 plugins are built for every DAW, but we have not run a round in these hosts yet:</p>
                <ul class="th-rules th-cols">{untested}</ul>
                <p class="th-text">Using NULL JSFX in one of them? Tell us how it went in a <a href="https://github.com/koulaxizis/null-jsfx/issues" target="_blank" rel="noopener">GitHub issue</a>.</p>
            </section>"""
    get = f"""
            <section class="pp-get">
                <h2>Free, open source, MIT</h2>
                <p>Every plugin in every form, tested to sound the same.</p>
                <div class="pp-actions">
                    <a class="featured-btn" href="/#download">{product_pages.DOWNLOAD_ICON}<span>Download free</span></a>
                    <a class="pp-ghost" href="/hub/"><span>Get the Hub</span></a>
                </div>
                <small>NULL JSFX {version}: {len(plugins)} plugins.</small>
            </section>"""
    ld = {"@context": "https://schema.org", "@type": "WebPage", "name": "NULL JSFX: tested hosts", "description": desc,
          "url": URL, "isPartOf": {"@type": "WebSite", "name": "NULL JSFX", "url": "https://nulljsfx.tech/"}}
    return product_pages.shell("NULL JSFX: tested hosts", desc, URL, "https://nulljsfx.tech/assets/img/social-preview.png",
                               hero + checks + every + machine + notyet + get, "Tested hosts", ld)


def files(plugins, version, categories, beta_badge):
    return [(OUT, page(plugins, version, categories, beta_badge))]

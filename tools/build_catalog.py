#!/usr/bin/env python3
"""Writes NULL-JSFX-Catalog.json: what NULL JSFX Hub (hub/) shows and installs for a release.

Every release carries it next to the packages, so the Hub reads it from
https://github.com/koulaxizis/null-jsfx/releases/latest/download/NULL-JSFX-Catalog.json and
the catalog always matches the zips it installs from. It holds the plugins (names, groups, text,
sliders, formats, screenshot, factory preset names), the FX chains with the plugins each one uses,
the extras, the package names, the Sounds package (Drum Kit's kits and Sample Keys' instruments,
at the NULL JSFX Sounds commit in sounds.lock) and the release notes. Names and formats come from the .jsfx
headers through tools/build_site.py; the text from tools/site_content.json and
tools/site_chains.json.

Usage: build_catalog.py --version 2.2 [--notes FILE] [--date YYYY-MM-DD] --out FILE
       build_catalog.py --check      build it in memory and check it (used by CI)
"""
import argparse
import datetime
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools"))
from build_chains import RACK_PRESETS, REAPER_ONLY, CHAINS as CHAIN_LIST  # noqa: E402
from build_site import CATEGORIES, load  # noqa: E402

SITE = "https://nulljsfx.tech/"
REPO = "koulaxizis/null-jsfx"
CHAINS_DIR = ROOT / "DATA/FXChains"
CHAIN_TEXT = ROOT / "tools/site_chains.json"
PROFILES = ROOT / "tools/hub_profiles.json"
PRESETS = ROOT / "tools/presets"
CHAIN_JS = re.compile(r"^<JS null_jsfx/(?:gfx/)?(\w+?)(?:_gfx)?\.jsfx\b", re.M)
SCHEMA = 1
OSES = ("Windows", "Linux", "macOS")

# the Hub's own download per OS (made by .github/workflows/hub.yml). "Linux" stays the AppImage,
# the only key Hubs before 4.7 read; a Hub installed from the .deb takes "Linux-deb" (#316).
HUB_ASSETS = {
    "Windows": "NULL-JSFX-Hub-Windows-Setup.exe",
    "Linux": "NULL-JSFX-Hub-Linux.AppImage",
    "Linux-deb": "NULL-JSFX-Hub-Linux.deb",
    "macOS": "NULL-JSFX-Hub-macOS.dmg",
}

EXTRAS = [
    {"id": "chains", "name": "FX chains", "formats": ["jsfx", "gfx"],
     "desc": "Ready-made REAPER FX chains of NULL JSFX plugins and the Style Kits as REAPER track templates. Each is added when all its plugins are installed."},
    {"id": "presets", "name": "Factory presets", "formats": ["jsfx", "gfx"],
     "desc": "The factory presets in REAPER's preset menu of each JSFX, GFX, VST3 and CLAP version, added after your own presets. Turning this off takes out only the factory presets you did not change."},
    {"id": "remote", "name": "Tablet remote", "formats": ["jsfx", "gfx"],
     "desc": "Control REAPER's mixer and the NULL JSFX plugins from a tablet or the Remote for DAWs app. Its bridge starts with REAPER; a few steps in REAPER after."},
    {"id": "fonts", "name": "Noto Sans font", "formats": ["gfx"],
     "desc": "The font of the GFX versions, for their exact look."},
]

# Drum Kit's kits and Sample Keys' instruments: NULL-JSFX-Sounds.zip (native.yml) from 4.3 on. Not
# in EXTRAS, so Hubs that can't install it never offer it; the Hub adds it to the extras itself.
FIRST_SOUNDS = "4.3"
SOUNDS_LOCK = ROOT / "sounds.lock"
SOUNDS_TEXT = {
    "name": "Sounds for Drum Kit and Sample Keys",
    "desc": "The recorded kits of Drum Kit and the instruments of Sample Keys (free: CC0, CC-BY and MIT; about 300 MB), "
            "in REAPER's Data folder, where the JSFX and the VST3/CLAP find them. An update brings only the files that changed. "
            "Turning this off keeps your own User kits and instruments.",
}

# the first release whose packages the Hub can install from (rolling a plugin back)
FIRST_LV2 = "2.7"
# the ARM64 VST3/CLAP zips (Windows-ARM64, Linux-ARM64) are built for every release after 3.0
FIRST_ARM64 = "3.0.1"
# the Audio Units in the macOS VST3/CLAP zip: every release after 3.0
FIRST_AU = "3.0.1"
AU_SKIP = ROOT / "native/scripts/au_skip.txt"
FIRST_PACKAGED = "2.1"


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def previous(version):
    """The earlier releases a plugin can be rolled back to, newest first (from the repo's tags;
    none when they can't be read, which only hides the roll back)."""
    try:
        out = subprocess.run(["git", "ls-remote", "--tags", "--refs", f"https://github.com/{REPO}.git"],
                             capture_output=True, text=True, timeout=60, check=True).stdout
    except (OSError, subprocess.SubprocessError):
        return []
    tags = {line.rsplit("/", 1)[-1] for line in out.splitlines()}
    known = [t for t in tags if re.fullmatch(r"\d+(\.\d+)*", t) and vkey(t) >= vkey(FIRST_PACKAGED)]
    if re.fullmatch(r"\d+(\.\d+)*", version):
        known = [t for t in known if vkey(t) < vkey(version)]
    return sorted(known, key=vkey, reverse=True)


def native_packages(version):
    """The VST3/CLAP zip per key: one per OS, plus Windows-ARM64 and Linux-ARM64 from FIRST_ARM64
    on (the Hub takes the ARM64 one on an ARM64 computer when it is listed, paths::native_key)."""
    keys = list(OSES)
    if not re.fullmatch(r"\d+(\.\d+)*", version) or vkey(version) >= vkey(FIRST_ARM64):
        keys += ["Windows-ARM64", "Linux-ARM64"]
    return {k: f"NULL-JSFX-VST3-CLAP-{k}.zip" for k in keys}


def has_lv2(version):
    """LV2 is in the Linux package from FIRST_LV2 on; a catalog for an older release (the Hub's
    release smoke test builds one) must not offer it."""
    return not re.fullmatch(r"\d+(\.\d+)*", version) or vkey(version) >= vkey(FIRST_LV2)


def has_au(version):
    """The Audio Units are in the macOS package from FIRST_AU on (as has_lv2)."""
    return not re.fullmatch(r"\d+(\.\d+)*", version) or vkey(version) >= vkey(FIRST_AU)


def no_au():
    """The plugins left out of the Audio Units because auval rejects them (au_skip.txt)."""
    lines = (line.split("#")[0].strip() for line in AU_SKIP.read_text(encoding="utf-8").splitlines())
    return sorted(line for line in lines if line)


def sounds(version):
    """The Sounds package of a release from FIRST_SOUNDS on: its file and what is in it (the
    commit of github.com/koulaxizis/null-jsfx-sounds in sounds.lock), so the Hub updates the
    sounds only when they change."""
    if re.fullmatch(r"\d+(\.\d+)*", version) and vkey(version) < vkey(FIRST_SOUNDS):
        return None
    lines = [line.strip() for line in SOUNDS_LOCK.read_text(encoding="utf-8").splitlines()]
    commit = next((line for line in lines if line and not line.startswith("#")), "")
    if not re.fullmatch(r"[0-9a-f]{7,40}", commit):
        sys.exit(f"build_catalog: sounds.lock holds no commit: {commit!r}")
    return {"file": "NULL-JSFX-Sounds.zip", "id": commit, **SOUNDS_TEXT, "sets": sound_sets()}


# the plugins that read the sounds, with the folder of REAPER's Data folder each one reads
SOUND_PLUGINS = [("drum_kit", "Drum Kit", "null_jsfx_kits"), ("sample_keys", "Sample Keys", "null_jsfx_keys")]


def sound_sets():
    """Each kit and instrument of the Sounds package (4.8 on), so the Hub installs only the ones
    the user picks: its id (folder/name of its files in the package, as the plugin's filename:
    line names them), its name in the plugin's Kit or Instrument menu, and the plugin. Older Hubs
    ignore it and install every set. The User slots are the user's own, never in the package; a
    slot whose file the package lacks (Kit 16) is left out by the Hub, which lists only the sets
    the package holds."""
    out = []
    for stem, plugin, folder in SOUND_PLUGINS:
        text = (ROOT / "DATA/Effects/null_jsfx" / f"{stem}.jsfx").read_text(encoding="utf-8")
        menu = re.search(r"^slider1:[^{]*\{([^}]*)\}", text, re.M)
        if not menu:
            sys.exit(f"build_catalog: {stem}.jsfx has no menu on slider1")
        names = menu.group(1).split(",")
        for slot, name in re.findall(rf"^filename:(\d+),{folder}/([a-z0-9-]+)\.flac\s*$", text, re.M):
            if name.startswith("user-"):
                continue
            out.append({"id": f"{folder}/{name}", "name": names[int(slot)].strip(), "plugin": plugin})
    return out


DEMOS = ROOT / "assets/audio/demos"


def demos():
    """{plugin: preset} of the audio demos made by tools/render_demos.py that compare with the music's
    dry.mp3, the catalog's demo_dry: the Hub plays every demo against that one file, so the demos on a
    loop, on an instrument or through a MIDI effect stay on the site's pages only."""
    index = DEMOS / "demos.json"
    found = json.loads(index.read_text(encoding="utf-8")) if index.exists() else {}
    files = {stem for stem in found} | {d["dry"] for d in found.values() if d["dry"]}
    missing = sorted(f for f in files if not (DEMOS / (f if f.endswith(".mp3") else f"{f}.mp3")).is_file())
    if missing:
        sys.exit(f"build_catalog: audio demos missing: {' '.join(missing)} (tools/render_demos.py)")
    return {stem: d["preset"] for stem, d in found.items() if d["dry"] == "dry.mp3"}


def plugins():
    out = []
    demo = demos()
    for p in load():
        stem = p["stem"]
        presets = PRESETS / f"{stem}.json"
        fmts = ["jsfx"] + [f.lower() for f in p["formats"][1:]]
        out.append({
            "id": stem,
            "name": p["name"],
            "group": next(key for title, key, _ in CATEGORIES if title == p["category"]),
            "tagline": p["card_desc"] + (" (beta)" if p["beta"] else ""),
            "keywords": p["keywords"],
            "uses": p["uses"],
            "properties": p["properties"],
            "sliders": [{"name": n, "range": r, "desc": d} for n, r, d in p["sliders"]],
            "formats": fmts,
            "shot": SITE + p["shot"] if p["shot"] else None,
            "video": SITE + p["video"] if p["video"] else None,
            # the card's picture: the 3D render's thumbnail (Bible II.8), the shot where it is missing
            "thumb": SITE + p["hw"]["thumb"] if p["hw"]["thumb"] else None,
            "guide": f"{SITE}#{p['key']}",
            "presets": [name for name, _ in json.loads(presets.read_text(encoding="utf-8"))] if presets.exists() else [],
            "demo": {"url": f"{SITE}assets/audio/demos/{stem}.mp3", "preset": demo[stem]} if stem in demo else None,
        })
    return out


def rack():
    """The Rack: the suite's host for any DAW (VST3/CLAP only), listed with the plugins."""
    return {
        "id": "rack",
        "name": "Rack",
        "group": "extras",
        "tagline": "Up to 8 NULL JSFX Effects in One Plugin",
        "keywords": "rack host chain modules multiband mid side lfo envelope macros presets",
        "uses": ["Building whole chains in DAWs without JSFX", "Multiband and mid/side processing per module",
                 "Movement with two LFOs, an envelope follower and eight macros"],
        "properties": "Hosts up to 8 NULL JSFX modules in series, each on the full band or one of three bands, "
                      "in stereo, mid or side, with its own mix. VST3 and CLAP.",
        "sliders": [],
        "formats": ["vst3", "clap"],
        "shot": SITE + "assets/img/hub/rack.png",
        "video": SITE + "assets/video/rack.mp4" if (ROOT / "assets/video/rack.mp4").exists() else None,
        "guide": SITE,
        "presets": [c[0] for c in CHAIN_LIST if c[0] not in REAPER_ONLY] + [p[0] for p in RACK_PRESETS],
    }


def chains(stems, where=CHAINS_DIR, ext="RfxChain", text=None):
    """The FX chains (or, with the TrackTemplates folder, the Style Kits' track templates): name,
    file, text, the plugins it uses and its JSFX and GFX folders."""
    text = json.loads(CHAIN_TEXT.read_text(encoding="utf-8")) if text is None else text
    by_name = {}
    for path in sorted(where.glob(f"*/*.{ext}")):
        uses = sorted(set(CHAIN_JS.findall(path.read_text(encoding="utf-8", errors="replace"))))
        unknown = set(uses) - stems
        if uses and unknown and all((ROOT / "DATA/Effects/null_jsfx" / f"{u}.jsfx").exists() for u in unknown):
            continue  # a plugin of the chain still waits off the site (site_content_next.json): so does the chain
        if not uses or unknown:
            sys.exit(f"build_catalog: {path}: plugins not in the catalog: {' '.join(sorted(unknown)) or 'none found'}")
        c = by_name.setdefault(path.stem, {"name": path.stem, "file": path.name, "desc": text.get(path.stem, ""),
                                           "plugins": uses, "folders": {}})
        c["folders"]["gfx" if path.parent.name.endswith("GFX") else "jsfx"] = path.parent.name
        if c["plugins"] != uses:
            sys.exit(f"build_catalog: {path.stem}: the JSFX and GFX chains use different plugins")
    return sorted(by_name.values(), key=lambda c: c["name"].lower())


def profiles(ids):
    """The Hub's starter profiles (tools/hub_profiles.json): ready-made picks of plugins and extras.
    A plugin that still waits off the site (site_content_next.json) is left out until it is on it."""
    extras = {x["id"] for x in EXTRAS}
    out = []
    for prof in json.loads(PROFILES.read_text(encoding="utf-8")):
        wrong = [x for x in prof["plugins"] if x not in ids and not (ROOT / "DATA/Effects/null_jsfx" / f"{x}.jsfx").exists()]
        bad = [x for x in prof["extras"] if x not in extras]
        if wrong or bad or len(set(prof["plugins"])) != len(prof["plugins"]):
            sys.exit(f"build_catalog: profile {prof['id']}: unknown or repeated plugins or extras: {' '.join(wrong + bad) or 'repeated'}")
        out.append({**prof, "plugins": [x for x in prof["plugins"] if x in ids]})
    return out


def catalog(version, notes, date):
    plugs = plugins()
    if any(p["id"] == "rack" for p in plugs):
        sys.exit("build_catalog: a plugin is called rack, like the Rack")
    return {
        "schema": SCHEMA,
        "version": version,
        "date": date,
        "notes": notes,
        "repo": REPO,
        "site": SITE,
        "packages": {"jsfx": "NULL-JSFX-JSFX.zip",
                     "native": native_packages(version),
                     # the Linux zip also holds LV2 (2.7 on); the Hub adds it to every VST3 plugin
                     "lv2": ["Linux"] if has_lv2(version) else [],
                     # the macOS zip also holds an Audio Unit of every VST3 plugin but these (3.0.1 on)
                     "au": ["macOS"] if has_au(version) else [],
                     "no_au": no_au() if has_au(version) else []},
        "hub": {"version": version, "assets": HUB_ASSETS},
        # earlier releases with the same packages, newest first: a plugin can go back to one
        "previous": previous(version),
        # the music of the plugin demos without any plugin
        "demo_dry": f"{SITE}assets/audio/demos/dry.mp3" if demos() else None,
        # a group whose plugins all wait for launch (R18) is left out, as on the site
        "groups": [{"id": key, "name": title, "desc": desc} for title, key, desc in CATEGORIES
                   if any(p["group"] == key for p in plugs)],
        # the Rack is in "plugins" with group "extras"; the Hub lists it with these

        "plugins": plugs + [rack()],
        "chains": chains({p["id"] for p in plugs}),
        # the Style Kits as REAPER track templates, installed with the chains (4.9 on; older Hubs skip them)
        "track_templates": chains({p["id"] for p in plugs}, ROOT / "DATA/TrackTemplates", "RTrackTemplate",
                                  {f"{k['name']} Style Kit": f"The {k['name']} Style Kit as tracks: {k['text']}"
                                   for k in json.loads((ROOT / "tools/style_kits.json").read_text(encoding="utf-8"))["kits"]}),
        "extras": EXTRAS,
        # Drum Kit's kits and Sample Keys' instruments (4.3 on; null before)
        "sounds": sounds(version),
        # starter profiles: one click installs a set of plugins for a kind of work, with extras
        "profiles": profiles({p["id"] for p in plugs} | {"rack"}),
    }


def digests(text):
    """{asset name: sha256 hex} from `gh api .../releases/tags/T --jq '.assets[] | {name, digest}'`.
    The catalog and its signature are left out (they are made after them, Bible B20), and so is
    an asset without a digest."""
    out = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        a = json.loads(line)
        d = a.get("digest") or ""
        if a["name"] not in ("NULL-JSFX-Catalog.json", "NULL-JSFX-Catalog.json.sig") and re.fullmatch(r"sha256:[0-9a-f]{64}", d):
            out[a["name"]] = d[len("sha256:"):]
    return dict(sorted(out.items()))


def check(cat):
    errors = []
    ids = [p["id"] for p in cat["plugins"]]
    if len(ids) != len(set(ids)):
        errors.append("duplicate plugin ids")
    for p in cat["plugins"]:
        if not re.fullmatch(r"[a-z0-9_]+", p["id"]):
            errors.append(f"{p['id']}: id must be [a-z0-9_]")
        if not p["formats"] or (p["group"] != "extras" and p["formats"][0] != "jsfx"):
            errors.append(f"{p['id']}: formats must start with jsfx")
    for prof in cat["profiles"]:
        if not re.fullmatch(r"[a-z0-9-]+", prof["id"]) or len(prof["plugins"]) < 5:
            errors.append(f"profile {prof['id']}: id must be [a-z0-9-] and hold at least 5 plugins")
    if not cat["chains"]:
        errors.append("no FX chains")
    if errors:
        sys.exit("build_catalog: " + "; ".join(errors))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--version", default="dev")
    ap.add_argument("--notes", type=Path, help="release notes (markdown)")
    ap.add_argument("--date", default=datetime.date.today().isoformat())
    ap.add_argument("--out", type=Path)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--digests", type=Path,
                    help="the release's assets as JSON lines {name, digest} (GitHub's \"sha256:...\"); "
                         "the Hub checks every whole download against them")
    args = ap.parse_args()
    notes = args.notes.read_text(encoding="utf-8") if args.notes and args.notes.exists() else ""
    cat = catalog(args.version, notes, args.date)
    if args.digests:
        cat["sha256"] = digests(args.digests.read_text(encoding="utf-8"))
    check(cat)
    if args.check:
        print(f"build_catalog: ok, {len(cat['plugins'])} plugins, {len(cat['chains'])} FX chains, {len(cat['profiles'])} starter profiles")
        return
    if not args.out:
        sys.exit("build_catalog: --out or --check")
    args.out.write_text(json.dumps(cat, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"build_catalog: {args.out}: {len(cat['plugins'])} plugins, {len(cat['chains'])} FX chains")


if __name__ == "__main__":
    main()

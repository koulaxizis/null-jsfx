#!/usr/bin/env python3
"""Tests of the tutorials (tools/tutorials.json, tools/tutorial_pages.py, tutorials/):

- there is one tutorial for every plugin category of the site, and each one loads;
- every link and file the tutorial pages show (/plugins/..., /tutorials/..., /assets/...) is in the repo;
- a step with a slider, option, value or preset the plugin does not have stops the build.

Usage: python3 tests/tutorials_test.py   (run tools/build_site.py first; CI runs its --check before this)
"""
import copy
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools"))
import build_site  # noqa: E402
import tutorial_pages  # noqa: E402

failed = 0


def check(ok, what):
    global failed
    print(("ok   " if ok else "FAIL ") + what)
    failed += not ok


plugins = build_site.load()
tutorials = tutorial_pages.load(plugins)
categories = [t for t, _, _ in build_site.CATEGORIES]
check(sorted(t["category"] for t in tutorials) == sorted(categories),
      f"{len(tutorials)} tutorials, one for each category: {', '.join(t['category'] for t in tutorials)}")
check(all(len(t["steps"]) >= 3 for t in tutorials), "every tutorial has at least three steps")

pages = sorted(tutorial_pages.PAGES.glob("**/index.html"))
check(len(pages) == len(tutorials) + 1, f"{len(pages)} pages: the index and one per tutorial")
missing = []
for page in pages:
    text = page.read_text(encoding="utf-8")
    for ref in re.findall(r'(?:href|src)="(/[^"#]*)', text):
        target = ROOT / ref.lstrip("/")
        if not (target.is_file() or (target / "index.html").is_file()):
            missing.append(f"{page.relative_to(ROOT)}: {ref}")
check(not missing, "every internal link and file of the tutorial pages is in the repo " + " ".join(missing[:5]))
sitemap = (ROOT / "sitemap.xml").read_text(encoding="utf-8")
check(all(f"tutorials/{t['slug']}/" in sitemap for t in tutorials), "the sitemap lists every tutorial")


def broken(change):
    """True when load() refuses tutorials.json after change(data)."""
    source = tutorial_pages.SOURCE
    data = json.loads(source.read_text(encoding="utf-8"))
    bad = copy.deepcopy(data)
    change(bad["tutorials"][0]["steps"][0])

    class Fake:
        def read_text(self, encoding=None):
            return json.dumps(bad)
    tutorial_pages.SOURCE = Fake()
    try:
        tutorial_pages.load(copy.deepcopy(plugins))
        return False
    except SystemExit:
        return True
    finally:
        tutorial_pages.SOURCE = source


check(broken(lambda s: s.update(settings={"No Such Slider": 1})), "an unknown slider stops the build")
check(broken(lambda s: s.update(preset="No Such Preset")), "an unknown preset stops the build")
check(broken(lambda s: s.update(settings={"Amount": 1000})), "a value outside the slider's range stops the build")
check(broken(lambda s: s.update(plugin="no_such_plugin")), "a plugin that is not on the site stops the build")
step = next(s for t in tutorials for s in t["steps"] if any(" / " in r for _, r, _ in s["p"]["sliders"]))
option = next(n for n, r, _ in step["p"]["sliders"] if " / " in r)


def wrong_option(s):
    s.update(plugin=step["plugin"], preset=None, settings={option: "No Such Option"})


check(broken(wrong_option), f"an option {step['plugin']} does not offer for {option} stops the build")

sys.exit(1 if failed else 0)

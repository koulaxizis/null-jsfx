#!/usr/bin/env python3
"""Checks that every NULL JSFX plugin follows the suite's header and code conventions.

Header (first lines of every file, in this order):

    desc:NULL <Name>
    author: Christos Koulaxizis
    tags: <lowercase keywords>
    //category: One Slider | Essentials | Advanced | Instruments | MIDI | Assisted
    //NULL JSFX v4.7 • https://nulljsfx.tech • MIT License

followed by a blank line, the sliders, a blank line and the four pins
(in_pin:Left, in_pin:Right, out_pin:Left, out_pin:Right); sidechain plugins add
in_pin:Sidechain Left and in_pin:Sidechain Right after the two main inputs. Multiband routing
plugins (Band Splitter) use eight pins each way instead: in_pin:Left, in_pin:Right, then
in_pin:Band 2 Left ... in_pin:Band 4 Right, and out_pin:Band 1 Left ... out_pin:Band 4 Right.
Split plugins (Transient Split) add out_pin:Tonal Left and out_pin:Tonal Right after the four pins.
Instruments make their own sound and take no audio: in_pin:none, out_pin:Left, out_pin:Right.
Surround plugins use the 7.1.4 bed in the order L R C LFE Ls Rs Lrs Rrs Ltf Rtf Ltr Rtr (5.1
and 7.1 use the first 6 or 8): a panner takes in_pin:Left, in_pin:Right and puts out the twelve
bed pins; the other surround plugins take the twelve bed pins in and put them out.
First-order Ambisonics plugins carry AmbiX (ACN order) on in_pin/out_pin W, Y, Z, X: an
encoder takes in_pin:Left, in_pin:Right in, a binaural decoder puts out_pin:Left, out_pin:Right
out, a decoder to speakers puts out the twelve bed pins, a rotator keeps the four, and a
microphone converter takes the four capsules in_pin:FLU, FRD, BLD, BRU (A-format) in.
The Ambisonics plugins up to third order (Ambi HOA) carry 16 channels the same way, W, Y, Z, X
and then V, T, R, S, U, Q, O, M, K, L, N, P (ACN 4-15): an encoder takes stereo in, a binaural
decoder puts stereo out, a rotator keeps the 16, and a decoder to speakers puts out the twelve
bed pins and then Ltm, Rtm, Lw, Rw (9.1.6, the order of the VST3 9.1.6 arrangement).
MIDI effects (MIDI in, MIDI out) pass the audio through on the four standard pins.

It also checks that the release version shown in llms.txt and index.html matches FOOTER.

Usage: lint.py file.jsfx [...]   Exit status 1 if any file has an error.
"""
import re
import sys
from pathlib import Path

AUTHOR = "author: Christos Koulaxizis"
FOOTER = "//NULL JSFX v4.7 • https://nulljsfx.tech • MIT License"
CATEGORIES = ("One Slider", "Essentials", "Advanced", "Instruments", "MIDI", "Assisted")
PINS = ["in_pin:Left", "in_pin:Right", "out_pin:Left", "out_pin:Right"]
SIDECHAIN_PINS = ["in_pin:Left", "in_pin:Right", "in_pin:Sidechain Left", "in_pin:Sidechain Right",
                  "out_pin:Left", "out_pin:Right"]
INSTRUMENT_PINS = ["in_pin:none", "out_pin:Left", "out_pin:Right"]
# a drum machine with group outputs: the main pair, then the snare, hats and perc pairs
INSTRUMENT_GROUP_PINS = INSTRUMENT_PINS + [f"out_pin:{g} {s}" for g in ("Snare", "Hats", "Perc") for s in ("Left", "Right")]
# eight channels each way: a stereo input (or band 1) plus bands 2-4 in, four stereo bands out
BAND_PINS = (["in_pin:Left", "in_pin:Right"]
             + [f"in_pin:Band {b} {s}" for b in (2, 3, 4) for s in ("Left", "Right")]
             + [f"out_pin:Band {b} {s}" for b in (1, 2, 3, 4) for s in ("Left", "Right")])
# a split into two stereo parts (Transient Split): the input in, part one on 1/2, part two on 3/4
SPLIT_PINS = PINS + ["out_pin:Tonal Left", "out_pin:Tonal Right"]
# a surround bed (7.1.4; 5.1 and 7.1 use the first 6 or 8): stereo in for a panner, else the bed
BED = ["L", "R", "C", "LFE", "Ls", "Rs", "Lrs", "Rrs", "Ltf", "Rtf", "Ltr", "Rtr"]
PANNER_PINS = ["in_pin:Left", "in_pin:Right"] + [f"out_pin:{c}" for c in BED]
BED_PINS = [f"in_pin:{c}" for c in BED] + [f"out_pin:{c}" for c in BED]
# first-order Ambisonics, AmbiX (ACN order W Y Z X): an encoder takes stereo in, a binaural
# decoder gives stereo out, a decoder to speakers gives the surround bed, a rotator keeps the four,
# a microphone converter takes the four capsules of a tetrahedral microphone (A-format)
FOA = ["W", "Y", "Z", "X"]
AMBI_ENCODER_PINS = ["in_pin:Left", "in_pin:Right"] + [f"out_pin:{c}" for c in FOA]
AMBI_BINAURAL_PINS = [f"in_pin:{c}" for c in FOA] + ["out_pin:Left", "out_pin:Right"]
AMBI_DECODER_PINS = [f"in_pin:{c}" for c in FOA] + [f"out_pin:{c}" for c in BED]
AMBI_PINS = [f"in_pin:{c}" for c in FOA] + [f"out_pin:{c}" for c in FOA]
AMBI_MIC_PINS = [f"in_pin:{c}" for c in ["FLU", "FRD", "BLD", "BRU"]] + [f"out_pin:{c}" for c in FOA]
# Ambisonics up to third order (the HOA plugins): 16 channels, AmbiX (ACN order, SN3D), the
# first four as FOA, then the five of degree 2 and the seven of degree 3 by their FuMa letters
HOA = FOA + ["V", "T", "R", "S", "U", "Q", "O", "M", "K", "L", "N", "P"]
HOA_ENCODER_PINS = ["in_pin:Left", "in_pin:Right"] + [f"out_pin:{c}" for c in HOA]
HOA_BINAURAL_PINS = [f"in_pin:{c}" for c in HOA] + ["out_pin:Left", "out_pin:Right"]
HOA_PINS = [f"in_pin:{c}" for c in HOA] + [f"out_pin:{c}" for c in HOA]
# the 9.1.6 bed of the HOA decoder: the 7.1.4 bed, then the wides and the middle tops
BED_916 = BED + ["Ltm", "Rtm", "Lw", "Rw"]
HOA_DECODER_PINS = [f"in_pin:{c}" for c in HOA] + [f"out_pin:{c}" for c in BED_916]

# EEL2 built-ins and keywords that may be read without being assigned first.
BUILTINS = set("""
spl0 spl1 spl2 spl3 spl4 spl5 spl6 spl7 spl8 spl9 spl10 spl11 spl12 spl13 spl14 spl15 srate samplesblock tempo play_state play_position beat_position ts_num ts_denom num_ch trigger spl
sin cos tan asin acos atan atan2 sqrt pow exp log log10 abs min max sign floor ceil rand invsqrt sqr
memset memcpy freembuf loop while this local static instance global
fft ifft fft_permute fft_ipermute fft_real ifft_real convolve_c file_open file_close file_avail file_riff file_mem file_var file_string
pdc_delay pdc_bot_ch pdc_top_ch ext_noinit ext_tail_size ext_nodenorm slider_automate sliderchange slider
gfx_r gfx_g gfx_b gfx_a gfx_x gfx_y gfx_w gfx_h gfx_texth gfx_set gfx_rect gfx_line gfx_lineto gfx_circle gfx_arc
gfx_drawstr gfx_drawnumber gfx_measurestr gfx_setfont gfx_roundrect gfx_triangle gfx_getchar gfx_clienttoscreen
mouse_x mouse_y mouse_cap mouse_wheel gfx_ext_retina time_precise sprintf strcpy strlen strcpy_substr
midirecv midisend str_getchar str_setchar str_setlen strcat stricmp gfx_getdropfile
""".split())


def strip_comments(code):
    """Comments and <? ?> blocks (REAPER's preprocessor, run before compiling; checked by hand)."""
    code = re.sub(r"<\?.*?\?>", "", code, flags=re.S)
    code = re.sub(r"/\*.*?\*/", "", code, flags=re.S)
    return re.sub(r"//[^\n]*", "", code)


DISPLAY_MARK = "memory past what the audio uses"


def check_display_memory(text):
    """A GFX plugin whose @init says its display buffers lie "past what the audio uses" must keep
    them there: every constant buffer address set after that line must be at or above the end of
    the audio memory (the highest memset(0, 0, n) end before it). The @gfx section runs every
    frame, so a display buffer inside the audio memory overwrites audio state (Chords GFX, 4.3)."""
    if DISPLAY_MARK not in text:
        return []
    init = text.split("@init", 1)[1].split("\n@", 1)[0]
    audio, display = init.split(DISPLAY_MARK, 1)
    audio, display = strip_comments(audio), strip_comments(display)
    consts = {n: float(v) for n, v in re.findall(r"\b([A-Za-z_]\w*)\s*=\s*(\d+(?:\.\d+)?)\s*;", audio)}
    end = 0
    for expr in re.findall(r"\bmemset\s*\(\s*0\s*,\s*0\s*,\s*([^;]*?)\)\s*;", audio):
        if not re.fullmatch(r"[\w\s+*()]+", expr):
            return [f"display memory: cannot read memset(0, 0, {expr})"]
        try:
            end = max(end, eval(expr, {"__builtins__": {}}, consts))
        except Exception:
            return [f"display memory: cannot read memset(0, 0, {expr})"]
    if not end:
        return ["display memory: no memset(0, 0, n) clears the audio memory before the display buffers"]
    return [f"display buffer {n} = {v} lies inside the audio memory (0..{int(end) - 1})"
            for n, v in re.findall(r"^\s*([A-Z][A-Z0-9_]*)\s*=\s*(\d+)\s*;", display, flags=re.M)
            if int(v) < end]


def check_rate_change(text, path):
    """Under ext_noinit = 1 REAPER does not run @init again when the sample rate changes; it runs
    @slider, with the new srate (REAPER 7.86, measured 2026-12-20, Bible II.1). A plugin whose @init
    uses srate keeps its setup in function null_init(), which starts with null_sr = srate, and the
    first statement of @slider runs it again when srate moved. tests/srate_change_test checks the
    sound. A GFX JSFX follows its plain file (its display code may read srate on its own)."""
    def section(name):
        m = re.search(r"^" + name + r"\b[^\n]*\n(.*?)(?=^@|\Z)", text, flags=re.M | re.S)
        return strip_comments(m.group(1)) if m else ""
    init = section("@init")
    if path.name.endswith("_gfx.jsfx") and path.parent.name == "gfx":
        plain = path.parent.parent / (path.name[:-len("_gfx.jsfx")] + ".jsfx")
        if plain.exists() and "function null_init()" not in plain.read_text(encoding="utf-8"):
            return []
    if not re.search(r"\bext_noinit\s*=\s*1\b", init) or not re.search(r"\bsrate\b", init):
        return []
    errors = []
    if not re.search(r"\bfunction\s+null_init\s*\(\s*\)\s*\(\s*null_sr\s*=\s*srate\s*;", init):
        errors.append("ext_noinit = 1 and @init uses srate: the setup goes into function null_init(), "
                      "starting with 'null_sr = srate;' (Bible II.1)")
    if not re.match(r"\s*srate\s*!=\s*null_sr\s*\?\s*null_init\s*\(\s*\)\s*;", section("@slider")):
        errors.append("ext_noinit = 1 and @init uses srate: @slider must start with "
                      "'srate != null_sr ? null_init();' (REAPER runs @slider, not @init, at a new rate)")
    return errors


def check_accessibility(header):
    """What a screen reader says for every slider (Bible R30, 2026-12-25). OSARA
    (REAPER's screen reader extension) lists every slider of a JSFX, hidden ones too, by its label and
    its value text, and the GFX JSFX, the VST3/CLAP and the Rack take the same labels. So, for every
    slider: the label holds a word; a unit in brackets is not empty; an enum names every value of its
    range ({A,B,C} for 0..2) with no empty name; an on/off slider (0..1, step 1) names its two values
    ({Off,On}), so it is not read as 0 and 1; and no two sliders of a plugin share a label."""
    errors = []
    seen = {}
    for l in header:
        m = re.match(r"slider(\d+):(.*)$", l)
        if not m:
            continue
        num, rest = m.group(1), m.group(2)
        f = re.match(r"/[^:]*:[^:]*:(.*)$", rest)  # a file slider: /folder:default:Label
        if f:
            label, rng = f.group(1), None
        else:
            r = re.match(r"[^<]*<([^>]*)>(.*)$", rest)
            if not r:
                continue
            rng, label = r.group(1), r.group(2)
        label = label.strip().lstrip("-").strip()
        where = f"slider{num} {label!r}"
        if not re.search(r"[A-Za-z]", re.sub(r"\([^()]*\)\s*$", "", label)):
            errors.append(f"accessibility: {where} has no word for a screen reader to say")
        if re.search(r"\(\s*\)\s*$", label):
            errors.append(f"accessibility: {where} has an empty unit")
        key = label.lower()
        if key in seen:
            errors.append(f"accessibility: slider{num} has the same label as slider{seen[key]} ({label!r})")
        seen.setdefault(key, num)
        if rng is None:
            continue
        enum = re.search(r"\{(.*)\}", rng)
        nums = re.split(r"[,{]", rng.split("{")[0])
        try:
            lo, hi, step = (float(re.sub(r":.*", "", x)) for x in nums[0:3])
        except (ValueError, IndexError):
            continue
        if enum:
            opts = enum.group(1).split(",")
            count = int(round((hi - lo) / step)) + 1 if step > 0 else 0
            if count != len(opts):
                errors.append(f"accessibility: {where} names {len(opts)} values, its range has {count}")
            if any(not o.strip() for o in opts):
                errors.append(f"accessibility: {where} has an option with no name")
        elif (lo, hi, step) == (0, 1, 1):
            errors.append(f"accessibility: {where} is an on/off switch without names: give it {{Off,On}}")
    return errors


def check(path):
    errors = []
    text = path.read_text(encoding="utf-8")
    lines = text.split("\n")

    # --- header ---
    if not re.fullmatch(r"desc:NULL [A-Z0-9][A-Za-z0-9/ \-]*[A-Za-z0-9]", lines[0]):
        errors.append(f"line 1 must be 'desc:NULL <Name>', found {lines[0]!r}")
    if len(lines) < 5 or lines[1] != AUTHOR:
        errors.append(f"line 2 must be {AUTHOR!r}")
    if len(lines) < 5 or not re.fullmatch(r"tags: [a-z0-9][a-z0-9 \-/.]*", lines[2]):
        errors.append("line 3 must be 'tags: <lowercase keywords>'")
    m = re.fullmatch(r"//category: (.+)", lines[3]) if len(lines) > 3 else None
    category = m.group(1) if m else None
    if category not in CATEGORIES:
        errors.append(f"line 4 must be '//category: <{' | '.join(CATEGORIES)}>'")
    if len(lines) < 5 or lines[4] != FOOTER:
        errors.append(f"line 5 must be {FOOTER!r}")

    sections = [l.split()[0] for l in lines if l.startswith("@")]
    for sec in sorted(set(sections)):
        if sections.count(sec) > 1:
            errors.append(f"{sec} appears {sections.count(sec)} times; a section must appear once")

    header_end = next((i for i, l in enumerate(lines) if l.startswith("@")), len(lines))
    header = lines[:header_end]
    sliders = [l for l in header if re.match(r"slider\d+:", l)]
    if not sliders:
        errors.append("no sliders")
    for l in sliders:
        name = re.sub(r"^slider\d+:[^>]*>", "", l)
        if re.search(r"-\(|-%|\w-\w*\)?$", name.lstrip("-")) and "/" not in name:
            errors.append(f"slider label style must be 'Name (unit)': {name!r}")
    if category == "One Slider" and len(sliders) != 1:
        errors.append(f"One Slider plugin has {len(sliders)} sliders")
    if category in ("Essentials", "Advanced", "Instruments", "MIDI", "Assisted") and len(sliders) == 1:
        errors.append(f"{category} plugin has only one slider; should it be One Slider?")
    pins = [l.strip() for l in header if l.startswith(("in_pin:", "out_pin:"))]
    if category == "Instruments" and pins not in (INSTRUMENT_PINS, INSTRUMENT_GROUP_PINS):
        errors.append("instrument pins must be in_pin:none, out_pin:Left, out_pin:Right "
                      "(plus the Snare, Hats and Perc pairs for group outputs)")
    elif category != "Instruments" and pins not in (PINS, SIDECHAIN_PINS, SPLIT_PINS, BAND_PINS, PANNER_PINS, BED_PINS,
                                                    AMBI_ENCODER_PINS, AMBI_BINAURAL_PINS, AMBI_DECODER_PINS, AMBI_PINS,
                                                    AMBI_MIC_PINS, HOA_ENCODER_PINS, HOA_BINAURAL_PINS, HOA_PINS,
                                                    HOA_DECODER_PINS):
        errors.append("pins must be in_pin:Left, in_pin:Right, out_pin:Left, out_pin:Right "
                      "(plus in_pin:Sidechain Left/Right after the main inputs for sidechain plugins, "
                      "the Tonal Left/Right outputs of a split, the eight-channel band layout, a surround bed "
                      "or Ambisonics up to third order, "
                      "see the docstring)")

    # --- code ---
    code = strip_comments("\n".join(lines[header_end:]))
    # imported libraries (e.g. gfx/null_gfx.jsfx-inc) define functions and variables too
    lib_code = ""
    for name in re.findall(r"^import\s+(\S+)", "\n".join(header), flags=re.M):
        lib = path.parent / name
        if not lib.exists():
            errors.append(f"import {name}: file not found next to the plugin")
            continue
        lib_lines = lib.read_text(encoding="utf-8").split("\n")
        lib_start = next((i for i, l in enumerate(lib_lines) if l.startswith("@")), len(lib_lines))
        lib_code += "\n" + strip_comments("\n".join(lib_lines[lib_start:]))
    for pat, msg in [
        (r"\bif\s*\(", "C-style 'if' (EEL2 uses cond ? (a) : (b))"),
        (r"[{}]", "braces are not EEL2 syntax"),
        (r"\breturn\b", "'return' is not EEL2"),
        (r"\bint\s*\(", "'int()' is not EEL2 (use floor())"),
        (r"\belse\b", "'else' is not EEL2"),
    ]:
        if re.search(pat, code):
            errors.append(msg)
    if not re.search(r"\bspl0\s*(=|\+=|\*=|-=)", code) or not re.search(r"\bspl1\s*(=|\+=|\*=|-=)", code):
        errors.append("never writes spl0/spl1 (plugin output)")
    if "@sample" not in code:
        errors.append("no @sample section")
    # REAPER clears pdc_delay, pdc_bot_ch and pdc_top_ch when the sample rate changes, and with
    # ext_noinit = 1 @init does not run again to set them, so the latency goes uncompensated
    # (REAPER 7.86, 2026-12-20): a plugin with both sets all three again in @block.
    if re.search(r"\bext_noinit\s*=\s*1", code) and re.search(r"\bpdc_delay\s*=(?!=)", code):
        block = re.search(r"^@block\b(.*?)(?=^@|\Z)", code, flags=re.M | re.S)
        if not block or not all(re.search(rf"\b{v}\s*=(?!=)", block.group(1))
                                 for v in ("pdc_delay", "pdc_bot_ch", "pdc_top_ch")):
            errors.append("sets pdc_delay with ext_noinit = 1 but @block does not set pdc_delay, "
                          "pdc_bot_ch and pdc_top_ch again (REAPER clears them at a sample rate change)")

    # Variables read but never assigned anywhere evaluate to 0 in EEL2 (e.g. 'sr' instead of 'srate').
    code_all = code + lib_code
    assigned = set(re.findall(r"\b([A-Za-z_]\w*)(?:\.\w+)*\s*(?:=|\+=|-=|\*=|/=|\|=|&=)(?!=)", code_all))
    # midirecv(offset, msg1, msg2[, msg3]) writes its arguments
    for args in re.findall(r"\bmidirecv\s*\(([^)]*)\)", code_all):
        assigned |= {a.strip() for a in args.split(",") if re.fullmatch(r"[A-Za-z_]\w*", a.strip())}
    functions, params = set(), set()
    for name, args, extra in re.findall(r"function\s+([\w.]+)\s*\(([^)]*)\)\s*(?:(?:local|instance|static|global)\s*\(([^)]*)\))?", code_all):
        functions.add(name.split(".")[-1])
        params |= {a.strip() for a in (args + "," + extra).split(",") if a.strip()}
    code = re.sub(r'"[^"\n]*"', '""', code)  # words inside string literals are not variables
    used = set(re.findall(r"(?<![\w.$#@'\"])([A-Za-z_]\w*)\b(?!\s*\(|\.)", code))
    called = set(re.findall(r"(?<![\w.])([A-Za-z_]\w*)\s*\(", code))
    for name in sorted(used - assigned - BUILTINS - functions - params):
        if re.fullmatch(r"slider\d+|spl\d+|function|local|instance|static|global", name):
            continue
        errors.append(f"'{name}' is read but never assigned (EEL2 treats it as 0)")
    errors += check_display_memory(text)
    errors += check_accessibility(header)
    errors += check_rate_change(text, path)
    for name in sorted(called - functions - BUILTINS):
        if name in ("function", "local", "instance", "static", "global", "loop", "while"):
            continue
        errors.append(f"'{name}()' is not an EEL2 function")
    return errors


ROOT = Path(__file__).resolve().parent.parent
VERSION = re.search(r"v(\d+(?:\.\d+)+)", FOOTER).group(1)
# Places outside the plugins that show the release version; each must match FOOTER.
VERSION_SPOTS = [
    ("llms.txt", r"^- Version: (\S+)$"),
    ("index.html", r'id="release-version">v([^<]+)<'),
    ("index.html", r"Download NULL JSFX v(\S+?)<"),
]


def check_versions():
    errors = []
    for name, pattern in VERSION_SPOTS:
        path = ROOT / name
        if not path.exists():
            continue
        m = re.search(pattern, path.read_text(encoding="utf-8"), flags=re.M)
        if not m:
            errors.append(f"{name}: version not found (pattern {pattern!r})")
        elif m.group(1) != VERSION:
            errors.append(f"{name}: version {m.group(1)} does not match FOOTER {VERSION}")
    return errors


def check_compliance():
    """Privacy and licence notices (legal compliance check, 2026-11-23): the privacy page exists and
    every footer links it, the site asks no third party for anything on load, and both release zips
    carry LICENSE.md and THIRD_PARTY_NOTICES.md."""
    errors = []
    if not (ROOT / "privacy/index.html").exists():
        errors.append("privacy/index.html is missing")
    if not (ROOT / "THIRD_PARTY_NOTICES.md").exists():
        errors.append("THIRD_PARTY_NOTICES.md is missing")
    # the plugin pages' footers (English and Greek) live in tools/site_el.py since B28 (2026-12-25)
    for name in ("index.html", "support/index.html", "privacy/index.html", "tools/site_el.py", "tools/chain_pages.py"):
        path = ROOT / name
        if path.exists() and "/privacy/" not in path.read_text(encoding="utf-8") and 'href="privacy/"' not in path.read_text(encoding="utf-8"):
            errors.append(f"{name}: the footer does not link the privacy page")
        if path.exists() and "https://koulaxizis.gr/privacy/#controller" not in path.read_text(encoding="utf-8"):
            errors.append(f"{name}: the footer does not link the legal details on koulaxizis.gr")
    release_js = ROOT / "assets/js/release.js"
    if release_js.exists() and "api.github.com" in release_js.read_text(encoding="utf-8"):
        errors.append("assets/js/release.js asks api.github.com; the version comes from index.html")
    native = ROOT / ".github/workflows/native.yml"
    if native.exists() and native.read_text(encoding="utf-8").count('cp LICENSE.md THIRD_PARTY_NOTICES.md "$out/"') < 2:
        errors.append("native.yml: both zips must copy LICENSE.md and THIRD_PARTY_NOTICES.md")
    return errors


def main(paths):
    failed = 0
    version_errors = check_versions() + check_compliance()
    if version_errors:
        print("LINT version")
        for e in version_errors:
            print(f"    {e}")
    for p in map(Path, paths):
        errs = check(p)
        if errs:
            failed += 1
            print(f"LINT {p.name}")
            for e in errs:
                print(f"    {e}")
    print(f"\nlint: {failed} of {len(paths)} plugins have convention errors")
    if version_errors:
        print(f"lint: release version or compliance check failed outside the plugins (FOOTER says {VERSION})")
    return 1 if failed or version_errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

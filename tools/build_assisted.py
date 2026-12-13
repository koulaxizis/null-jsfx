#!/usr/bin/env python3
"""Writes the rule tables of the Assisted plugins from tools/assisted_targets.json.

The numbers (targets, sources, EQ flavours and source references, compressor reductions,
ratios, attack and release rules, loudness targets, reverb decays, sizes, pre-delays, filters,
levels and ducking, delay notes, repeats, filters, levels and ducking) live only in the JSON. This script writes
them into:

  * the generated block of each Assisted JSFX and its GFX version, between the lines
        // BEGIN tables (tools/build_assisted.py, do not edit)
        // END tables
    in @init (EEL2 memory tables: eel_eq, eel_comp, and FX_TABLES / FX_SCALARS for Reverb
    and Delay);
  * native/common/AssistedTargets.hpp, the same numbers for the VST3/CLAP ports;
  * since 4.3, the block between
        // BEGIN learn (tools/build_assisted.py, do not edit)
        // END learn
    in @init of the same files: the numbers of "detect" and then tools/assisted_learn.eel, the
    Learn analysis all four share (native/common/AssistedLearn.hpp is its C++ copy).

Assisted Monitor Correction (MONITOR) takes only the tables block, from the "monitor" section: it
measures speakers with its own sweep, so the shared Learn analysis has nothing to hear there.

It also checks that the Target and Source sliders of every Assisted JSFX list the targets and
sources of the JSON, in the same order.

Usage: build_assisted.py [--check]   (--check: exit 1 if a file is not up to date)
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "tools/assisted_targets.json"
LEARN = ROOT / "tools/assisted_learn.eel"
JSFX = ROOT / "DATA/Effects/null_jsfx"
HEADER = ROOT / "native/common/AssistedTargets.hpp"
PLUGINS = {"assisted_eq": "eq", "assisted_comp": "comp", "assisted_reverb": "reverb", "assisted_delay": "delay",
           "assisted_deesser": "deesser", "assisted_gate": "gate",
           "assisted_limiter": "limiter", "assisted_width": "width",
           "assisted_saturation": "saturation"}
# measures speakers with a sweep: its own tables ("monitor"), no shared Learn analysis, no Source
MONITOR = ["assisted_monitor_correction"]
# "monitor" scalars: (EEL2 variable, C++ constant, JSON key[, index])
MONITOR_SCALARS = [
    ("as_flo", "kMcLowest", "f_lowest"), ("as_bpo", "kMcBandsPerOctave", "bands_per_octave"), ("as_nb", "kMcBands", "bands"),
    ("as_sweep", "kMcSweep", "sweep_s"), ("as_pre", "kMcPreroll", "preroll_s"), ("as_tail", "kMcTail", "tail_s"),
    ("as_fade", "kMcFade", "fade_ms"), ("as_mid_lo", "kMcMidLo", "mid_range", 0), ("as_mid_hi", "kMcMidHi", "mid_range", 1),
    ("as_minsig", "kMcMinSignal", "min_signal"), ("as_nshare", "kMcNoiseShare", "noise_share"),
    ("as_fine", "kMcFine", "fine"), ("as_broad", "kMcBroad", "broad"), ("as_lowend", "kMcLowEnd", "low_end"), ("as_bmargin", "kMcBoostMargin", "boost_margin"),
    ("as_maxcut", "kMcMaxCut", "max_cut"), ("as_maxboost", "kMcMaxBoost", "max_boost"), ("as_dead", "kMcDeadband", "deadband"),
    ("as_lowhz", "kMcLowHz", "low_hz"), ("as_fullhz", "kMcFullHz", "full_hz"),
    ("as_nlow", "kMcLowBells", "low_bells"), ("as_lq_lo", "kMcLowQMin", "low_q", 0), ("as_lq_hi", "kMcLowQMax", "low_q", 1),
    ("as_nhigh", "kMcHighBells", "high_bells"), ("as_hq_lo", "kMcHighQMin", "high_q", 0), ("as_hq_hi", "kMcHighQMax", "high_q", 1),
]

# Assisted Reverb and Delay: (EEL2 table, C++ array, JSON key, "t" per target / "s" per source),
# one table every 8 slots from 0; then (EEL2 scalar, C++ constant, JSON key[, index])
FX_TABLES = {
    "reverb": [("as_dec", "kRvDecay", "decay", "t"), ("as_decm", "kRvDecayMul", "decay_mul", "s"),
               ("as_size", "kRvSize", "size", "t"), ("as_pdm", "kRvPredelayMul", "predelay_mul", "t"),
               ("as_lc", "kRvLowCut", "lowcut", "s"), ("as_lct", "kRvLowCutTarget", "lowcut_target", "t"),
               ("as_hc", "kRvHighCut", "highcut", "t"), ("as_mix", "kRvMix", "mix", "s"),
               ("as_mixm", "kRvMixMul", "mix_mul", "t"), ("as_duck", "kRvDuck", "duck", "s"),
               ("as_duckm", "kRvDuckMul", "duck_mul", "t")],
    "delay": [("as_note", "kDlNote", "note", "t"), ("as_pp", "kDlPingPong", "pingpong", "t"),
              ("as_rep", "kDlRepeats", "repeats", "t"), ("as_lc", "kDlLowCut", "lowcut", "s"),
              ("as_hc", "kDlHighCut", "highcut", "t"), ("as_mix", "kDlMix", "mix", "s"),
              ("as_mixm", "kDlMixMul", "mix_mul", "t"), ("as_duck", "kDlDuck", "duck", "s"),
              ("as_duckm", "kDlDuckMul", "duck_mul", "t")],
    # since 4.3 ("l": the JSON list as it is)
    "deesser": [("as_freq", "kDsFreq", "freq", "s"), ("as_share", "kDsShare", "share", "t"),
                ("as_range", "kDsRange", "range", "t"), ("as_ratio", "kDsRatio", "ratio", "s"),
                ("as_q", "kDsQ", "q", "s"), ("as_band", "kDsBands", "bands", "l")],
    "gate": [("as_share", "kGtShare", "share", "t"), ("as_range", "kGtRange", "range", "t"),
             ("as_relm", "kGtReleaseMul", "release_mul", "t"), ("as_att", "kGtAttack", "attack", "s"),
             ("as_rel", "kGtRelease", "release", "s"), ("as_hold", "kGtHold", "hold", "s"),
             ("as_hpf", "kGtKeyHpf", "key_hpf", "s")],
    # ("L": per loudness target, in the loudness order: "@lufs" its loudness, "@tp" its ceiling)
    "limiter": [("as_lufs", "kLmLufs", "@lufs", "L"), ("as_tp", "kLmCeiling", "@tp", "L"),
                ("as_rel", "kLmRelease", "release", "s")],
    "width": [("as_mono", "kWdMono", "mono", "s"), ("as_boost", "kWdMaxBoost", "max_boost", "s"),
              ("as_mid", "kWdMid", "mid", "t"), ("as_high", "kWdHigh", "high", "t")],
    "saturation": [("as_drive", "kStDrive", "drive", "t"), ("as_bias", "kStBias", "bias", "t"),
                   ("as_tilt", "kStTilt", "tilt", "t"), ("as_mixm", "kStMixMul", "mix_mul", "t"),
                   ("as_drm", "kStDriveMul", "drive_mul", "s"), ("as_mix", "kStMix", "mix", "s")],
}
FX_SCALARS = {
    "reverb": [("as_dec_on", "kRvDecayOnsets", "decay_onsets"), ("as_dec_min", "kRvDecayMin", "decay_min"),
               ("as_pd_share", "kRvPredelayShare", "predelay_share"), ("as_pd_lo", "kRvPredelayMin", "predelay_range", 0),
               ("as_pd_hi", "kRvPredelayMax", "predelay_range", 1), ("as_pd_none", "kRvPredelayNone", "predelay_none"),
               ("as_br_ref", "kRvBrightRef", "bright_ref"), ("as_br_db", "kRvBrightDb", "bright_db"),
               ("as_hc_lo", "kRvHighCutMin", "highcut_range", 0), ("as_hc_hi", "kRvHighCutMax", "highcut_range", 1)],
    "delay": [("as_slap", "kDlSlapMs", "slap_ms"), ("as_br_ref", "kDlBrightRef", "bright_ref"),
              ("as_br_db", "kDlBrightDb", "bright_db"), ("as_hc_lo", "kDlHighCutMin", "highcut_range", 0),
              ("as_hc_hi", "kDlHighCutMax", "highcut_range", 1)],
    "deesser": [("as_att", "kDsAttackMs", "attack_ms"), ("as_rel", "kDsReleaseMs", "release_ms"),
                ("as_f_lo", "kDsFreqMin", "freq_range", 0), ("as_f_hi", "kDsFreqMax", "freq_range", 1)],
    "gate": [("as_hyst", "kGtHyst", "hyst"), ("as_gap", "kGtGapMin", "gap_min"),
             ("as_hsh", "kGtHoldShare", "hold_share"), ("as_h_lo", "kGtHoldMin", "hold_range", 0),
             ("as_h_hi", "kGtHoldMax", "hold_range", 1), ("as_rsh", "kGtReleaseShare", "rel_share"),
             ("as_r_lo", "kGtReleaseMin", "rel_min")],
    "limiter": [("as_g_lo", "kLmGainMin", "gain_range", 0), ("as_g_hi", "kLmGainMax", "gain_range", 1),
                ("as_look", "kLmLookaheadMs", "lookahead_ms")],
    "width": [("as_split", "kWdHighSplit", "high_split"), ("as_cut", "kWdMaxCut", "max_cut"),
              ("as_monosm", "kWdMonoSm", "mono_sm"), ("as_corr", "kWdMinCorr", "min_corr")],
    "saturation": [("as_stage", "kStStageRef", "stage_ref"), ("as_stmax", "kStStageMax", "stage_max"),
                   ("as_cref", "kStCrestRef", "crest_ref"), ("as_ck", "kStCrestK", "crest_k"),
                   ("as_bref", "kStBrightRef", "bright_ref"), ("as_bk", "kStBrightK", "bright_k"),
                   ("as_tmax", "kStTiltMax", "tilt_max"), ("as_thz", "kStTiltHz", "tilt_hz"),
                   ("as_dchz", "kStDcHz", "dc_hz"), ("as_d_lo", "kStDriveMin", "drive_range", 0),
                   ("as_d_hi", "kStDriveMax", "drive_range", 1)],
}
# plugins whose Target lists the loudness targets, without Extra Target (since 4.3)
LOUDNESS_TARGETS = {"limiter"}


def all_targets(d):
    """The seven Target choices, then the Extra Target choices (since 4.3)."""
    return d["targets"] + d.get("more_targets", [])


def all_sources(d):
    """The five Source choices, then the Source Detail choices (since 4.3)."""
    return d["sources"] + list(d.get("details", {}))


def parents(d):
    """For every entry of all_sources: the index of the Source it belongs to."""
    return list(range(len(d["sources"]))) + [d["sources"].index(p) for p in d.get("details", {}).values()]


def value(d, v):
    """A number, or "@Name": the loudness section's lufs for Name (ACX: the middle of its RMS range)."""
    if isinstance(v, str) and v.startswith("@"):
        t = d["loudness"]["targets"][v[1:]]
        return t["lufs"] if "lufs" in t else (t["rms_min"] + t["rms_max"]) / 2
    return v


def per_t(d, table):
    return [value(d, table[k]) for k in all_targets(d)]


def per_s(d, table):
    """Per source; a Source Detail the table leaves out takes its source's value."""
    det = d.get("details", {})
    return [value(d, table[k] if k in table else table[det[k]]) for k in all_sources(d)]


def fx_values(d, kind, key, per):
    if per == "l":
        return d[kind][key]
    if per == "L":
        tg = d["loudness"]["targets"]
        if key == "@lufs":
            return [value(d, "@" + k) for k in d["loudness"]["order"]]
        return [tg[k]["tp"] if "tp" in tg[k] else tg[k]["peak"] for k in d["loudness"]["order"]]
    return per_t(d, d[kind][key]) if per == "t" else per_s(d, d[kind][key])


def layout(base, tables):
    """Offsets for (name, values) tables laid out from base, each on a multiple of 8."""
    out, at = [], base
    for name, vals in tables:
        out.append((name, at, vals))
        at += (len(vals) + 7) // 8 * 8
    return out, at


def emit(base, tables, d=None):
    lay, end = layout(base, tables)
    offs = [f"{n} = {o};" for n, o, _ in lay]
    if d is not None:
        offs += [f"as_nt = {len(d['targets'])};", f"as_ns = {len(d['sources'])};", f"as_end = {end};"]
    lines = [" ".join(offs[i:i + 8]) for i in range(0, len(offs), 8)]
    for n, _, vals in lay:
        lines += table(n, vals)
    return lines, end


def fx_scalar(d, kind, spec):
    v = d[kind][spec[2]]
    return v[spec[3]] if len(spec) > 3 else v


def eel_fx(d, kind):
    lines, _ = emit(0, [(t[0], fx_values(d, kind, t[2], t[3])) for t in FX_TABLES[kind]] + [("as_par", parents(d))], d)
    sc = [f"{s[0]} = {num(fx_scalar(d, kind, s))};" for s in FX_SCALARS[kind]]
    for i in range(0, len(sc), 6):
        lines.append(" ".join(sc[i:i + 6]))
    return lines


def mc_scalar(m, spec):
    v = m[spec[2]]
    return v[spec[3]] if len(spec) > 3 else v


def mc_shelves(d):
    m = d["monitor"]
    return [[m["shelves"][k][i] for k in m["targets"]] for i in range(4)]


def eel_monitor(d):
    m = d["monitor"]
    lines, _ = emit(0, list(zip(("as_lsg", "as_lsf", "as_hsg", "as_hsf"), mc_shelves(d))))
    lines.append(f"as_nt = {len(m['targets'])};")
    sc = [f"{s[0]} = {num(mc_scalar(m, s))};" for s in MONITOR_SCALARS]
    for i in range(0, len(sc), 6):
        lines.append(" ".join(sc[i:i + 6]))
    return lines


def cpp_monitor(d):
    m = d["monitor"]
    out = [f"inline constexpr int kMcTargets = {len(m['targets'])};  // " + ", ".join(m["targets"])]
    for cname, vals in zip(("kMcLowShelfDb", "kMcLowShelfHz", "kMcHighShelfDb", "kMcHighShelfHz"), mc_shelves(d)):
        out.append(cpp_array(cname, vals))
    for s in MONITOR_SCALARS:
        out.append(f"inline constexpr double {s[1]} = {num(mc_scalar(m, s))};")
    return out


def cpp_fx(d, kind):
    out = []
    for _, cname, key, per in FX_TABLES[kind]:
        out.append(cpp_array(cname, fx_values(d, kind, key, per)))
    for s in FX_SCALARS[kind]:
        out.append(f"inline constexpr double {s[1]} = {num(fx_scalar(d, kind, s))};")
    return out
NAMES = {"deesser": "De-Esser", "gate": "Gate", "limiter": "Limiter", "width": "Width",
         "saturation": "Saturation"}
# Assisted EQ keeps its tables from here (its own memory below 1000 is full)
EQ_BASE = 30000
BEGIN = "// BEGIN tables (tools/build_assisted.py, do not edit)"
END = "// END tables"
LBEGIN = "// BEGIN learn (tools/build_assisted.py, do not edit)"
LEND = "// END learn"

# "detect" of the JSON: (key, EEL2 variable, C++ constant)
DETECT = [("rel", "al_rel", "kLearnRel"), ("yin", "al_yth", "kLearnYin"), ("cons_high", "al_cons_hi", "kLearnConsHigh"),
          ("drums_crest", "al_dr_crest", "kDetDrumsCrest"), ("drums_onsets", "al_dr_onr", "kDetDrumsOnsets"),
          ("drums_voiced", "al_dr_voiced", "kDetDrumsVoiced"), ("drums_spread", "al_dr_spread", "kDetDrumsSpread"),
          ("drums_hspread", "al_dr_hspread", "kDetDrumsHighSpread"),
          ("drums_high", "al_dr_high", "kDetDrumsHigh"), ("hspread_floor", "al_hs_floor", "kDetHighSpreadFloor"), ("bass_low", "al_bs_low", "kDetBassLow"),
          ("bass_high", "al_bs_high", "kDetBassHigh"), ("bass_voiced", "al_bs_voiced", "kDetBassVoiced"),
          ("vocal_voiced", "al_vo_voiced", "kDetVocalVoiced"), ("vocal_cons", "al_vo_cons", "kDetVocalCons"),
          ("vocal_low", "al_vo_low", "kDetVocalLow"), ("mix_low", "al_mx_low", "kDetMixLow"),
          ("mix_high", "al_mx_high", "kDetMixHigh"), ("mix_voiced", "al_mx_voiced", "kDetMixVoiced"),
          ("mix_onsets", "al_mx_onr", "kDetMixOnsets"), ("kick_low", "al_kk_low", "kDetKickLow"),
          ("kick_onsets", "al_kk_onr", "kDetKickOnsets"), ("kick_voiced", "al_kk_voiced", "kDetKickVoiced"),
          ("kick_crest", "al_kk_crest", "kDetKickCrest"), ("vocal_f0_low", "al_vo_f0lo", "kDetVocalPitchLow"),
          ("vocal_f0_high", "al_vo_f0hi", "kDetVocalPitchHigh"), ("vocal_hspread", "al_vo_hspread", "kDetVocalHighSpread"),
          ("vocal_voiced_cons", "al_vo_voiced2", "kDetVocalVoicedCons"), ("vocal_cons_many", "al_vo_cons2", "kDetVocalConsMany")]


def eel_learn(d, ref_file=True):
    """ref_file: keep the block between "// BEGIN reference file" and "// END reference file"
    (since 4.3; only the plugins with a Reference File slider read files)"""
    sc = [f"{v} = {num(d['detect'][k])};" for k, v, _ in DETECT]
    lines = [" ".join(sc[i:i + 5]) for i in range(0, len(sc), 5)]
    skip = False
    for l in LEARN.read_text(encoding="utf-8").splitlines():
        if l.startswith("// BEGIN reference file"):
            skip = not ref_file
            continue
        if l.startswith("// END reference file"):
            skip = False
            continue
        if not skip:
            lines.append(l.rstrip())
    return lines


def num(v):
    v = float(v)
    return str(int(v)) if v == int(v) else repr(v)


def table(name, values):
    """One EEL2 line per 8 values: name[i] = v; ..."""
    out, row = [], []
    for i, v in enumerate(values):
        row.append(f"{name}[{i}] = {num(v)};")
        if len(row) == 8:
            out.append(" ".join(row))
            row = []
    if row:
        out.append(" ".join(row))
    return out


def eel_eq(d):
    e = d["eq"]
    flat = lambda tab: [v for k in all_sources(d) for v in (tab[k] if k in tab else tab[d["details"][k]])]
    lines, _ = emit(EQ_BASE, [
        ("as_flav", [v for k in all_targets(d) for v in e["flavor"][k]]),
        ("as_thp", per_t(d, e["hpf"])), ("as_tlp", per_t(d, e["lpf"])),
        ("as_sref", flat(e["source_ref"])),
        ("as_shpl", [r[0] for r in per_s(d, e["source_hpf"])]), ("as_shph", [r[1] for r in per_s(d, e["source_hpf"])]),
        ("as_rlo", [r[0] for r in per_s(d, e["res_range"])]), ("as_rhi", [r[1] for r in per_s(d, e["res_range"])]),
        ("as_par", parents(d))], d)
    lines.append(f"as_k = {num(e['correction'])}; as_dead = {num(e['deadband'])}; "
                 f"as_cut = {num(e['max_cut'])}; as_boost = {num(e['max_boost'])};")
    lines.append(f"as_rdb = {num(e['res_db'])}; as_rdead = {num(e['res_dead'])}; as_rk = {num(e['res_k'])}; "
                 f"as_rmax = {num(e['res_max'])}; as_rq = {num(e['res_q'])};")
    lines.append(f"as_sib_thr = {num(e['sib_thr'])}; as_sib_scale = {num(e['sib_scale'])};")
    return lines


def eel_comp(d):
    c = d["comp"]
    lines, _ = emit(0, [("as_red", per_t(d, c["reduction"])), ("as_ratio", per_s(d, c["ratio"])),
                        ("as_radd", per_t(d, c["ratio_add"])), ("as_amul", per_t(d, c["attack_mul"])),
                        ("as_loud", per_t(d, c["loudness"])), ("as_par", parents(d))], d)
    lines.append(f"as_att_lo = {num(c['attack'][0])}; as_att_hi = {num(c['attack'][1])}; "
                 f"as_rel = {num(c['release'])}; as_rel_min = {num(c['release_min'])}; "
                 f"as_rel_max = {num(c['release_max'])}; as_rel_none = {num(c['release_none'])}; "
                 f"as_lshare = {num(c['loudness_share'])};")
    return lines


def cpp_array(name, values, cols=None):
    if cols:
        rows = [values[i:i + cols] for i in range(0, len(values), cols)]
        body = ",\n".join("    { " + ", ".join(num(v) for v in r) + " }" for r in rows)
        return f"inline constexpr double {name}[{len(rows)}][{cols}] = {{\n{body}\n}};"
    return f"inline constexpr double {name}[{len(values)}] = {{ " + ", ".join(num(v) for v in values) + " };"


def header(d):
    t, s, e, c = d["targets"], d["sources"], d["eq"], d["comp"]
    out = [
        "/*",
        " * NULL JSFX - the rule tables of the Assisted plugins",
        " * GENERATED by tools/build_assisted.py from tools/assisted_targets.json; do not edit.",
        " * SPDX-License-Identifier: MIT",
        " */",
        "",
        "#pragma once",
        "",
        "namespace nullassisted {",
        "",
        f"inline constexpr int kTargets = {len(t)};  // " + ", ".join(t),
        f"inline constexpr int kSources = {len(s)};  // " + ", ".join(s),
        "// since 4.3: every table lists the Extra Target choices after the targets and the Source Detail",
        "// choices after the sources (kAllTargets, kAllSources); kSourceParent: the source of each",
        f"inline constexpr int kMoreTargets = {len(d.get('more_targets', []))};  // " + ", ".join(d.get("more_targets", [])),
        f"inline constexpr int kDetails = {len(d.get('details', {}))};  // " + ", ".join(d.get("details", {})),
        "inline constexpr int kAllTargets = kTargets + kMoreTargets;",
        "inline constexpr int kAllSources = kSources + kDetails;",
        f"inline constexpr int kSourceParent[{len(parents(d))}] = {{ " + ", ".join(str(x) for x in parents(d)) + " };",
        "",
        "// Assisted EQ: regions low, mud, honk, presence, air",
        cpp_array("kEqFlavor", [v for k in all_targets(d) for v in e["flavor"][k]], 5),
        cpp_array("kEqTargetHpf", per_t(d, e["hpf"])),
        cpp_array("kEqTargetLpf", per_t(d, e["lpf"])),
        cpp_array("kEqSourceRef", [v for r in per_s(d, e["source_ref"]) for v in r], 5),
        cpp_array("kEqSourceHpfLo", [r[0] for r in per_s(d, e["source_hpf"])]),
        cpp_array("kEqSourceHpfHi", [r[1] for r in per_s(d, e["source_hpf"])]),
        f"inline constexpr double kEqCorrection = {num(e['correction'])};",
        f"inline constexpr double kEqDeadband = {num(e['deadband'])};",
        f"inline constexpr double kEqMaxCut = {num(e['max_cut'])};",
        f"inline constexpr double kEqMaxBoost = {num(e['max_boost'])};",
        cpp_array("kEqResLo", [r[0] for r in per_s(d, e["res_range"])]),
        cpp_array("kEqResHi", [r[1] for r in per_s(d, e["res_range"])]),
        f"inline constexpr double kEqResDb = {num(e['res_db'])};",
        f"inline constexpr double kEqResDead = {num(e['res_dead'])};",
        f"inline constexpr double kEqResK = {num(e['res_k'])};",
        f"inline constexpr double kEqResMax = {num(e['res_max'])};",
        f"inline constexpr double kEqResQ = {num(e['res_q'])};",
        f"inline constexpr double kEqSibThr = {num(e['sib_thr'])};",
        f"inline constexpr double kEqSibScale = {num(e['sib_scale'])};",
        "",
        "// Assisted Comp",
        cpp_array("kCompReduction", per_t(d, c["reduction"])),
        cpp_array("kCompRatio", per_s(d, c["ratio"])),
        cpp_array("kCompRatioAdd", per_t(d, c["ratio_add"])),
        cpp_array("kCompAttackMul", per_t(d, c["attack_mul"])),
        cpp_array("kCompLoudness", per_t(d, c["loudness"])),
        f"inline constexpr double kCompAttackLo = {num(c['attack'][0])};",
        f"inline constexpr double kCompAttackHi = {num(c['attack'][1])};",
        f"inline constexpr double kCompRelease = {num(c['release'])};",
        f"inline constexpr double kCompReleaseMin = {num(c['release_min'])};",
        f"inline constexpr double kCompReleaseMax = {num(c['release_max'])};",
        f"inline constexpr double kCompReleaseNone = {num(c['release_none'])};",
        f"inline constexpr double kCompLoudnessShare = {num(c['loudness_share'])};",
        "",
        "// Assisted Reverb",
        *cpp_fx(d, "reverb"),
        "",
        "// Assisted Delay",
        *cpp_fx(d, "delay"),
        "",
        *[l for k in FX_TABLES if k not in ("reverb", "delay") for l in (f"// Assisted {NAMES[k]}", *cpp_fx(d, k), "")],
        *loudness_cpp(d),
        "// Assisted Monitor Correction (\"monitor\")",
        *cpp_monitor(d),
        "",
        "// the shared Learn analysis (AssistedLearn.hpp, \"detect\")",
        *[f"inline constexpr double {c} = {num(d['detect'][k])};" for k, _, c in DETECT],
        "",
        "} // namespace nullassisted",
        "",
    ]
    return "\n".join(out)


def loudness_cpp(d):
    """The shared loudness targets (\"loudness\"), in their append-only order."""
    lo = d.get("loudness")
    if not lo:
        return []
    order = lo["order"]
    tg = lo["targets"]
    lufs = [tg[k]["lufs"] for k in order if "lufs" in tg[k]]
    names = [k for k in order if "lufs" in tg[k]]
    acx = tg["ACX"]
    return [
        "// shared loudness targets (\"loudness\"; the order is append-only): " + ", ".join(names),
        f"inline constexpr int kLoudnessTargets = {len(names)};",
        cpp_array("kLoudnessLufs", lufs),
        cpp_array("kLoudnessTruePeak", [tg[k]["tp"] for k in names]),
        f"inline constexpr double kAcxRmsMin = {num(acx['rms_min'])};",
        f"inline constexpr double kAcxRmsMax = {num(acx['rms_max'])};",
        f"inline constexpr double kAcxPeak = {num(acx['peak'])};",
        f"inline constexpr double kAcxFloor = {num(acx['floor'])};",
        "",
    ]


def options(text, label):
    m = re.search(r"^slider\d+:[^<]*<[^{]*\{([^}]*)\}>-?" + re.escape(label) + r"\s*$", text, flags=re.M)
    return [o.strip() for o in m.group(1).split(",")] if m else None


def splice(text, lines, path, begin=BEGIN, end_mark=END):
    start, end = text.find(begin), text.find(end_mark)
    if start < 0 or end < start:
        sys.exit(f"build_assisted: {path.name}: no generated block ({begin!r} ... {end_mark!r})")
    indent = text[text.rfind("\n", 0, start) + 1:start]
    body = "".join(f"{indent}{l}\n" if l else "\n" for l in lines)
    return text[:start] + begin + "\n" + body + indent + text[end:]


def main(argv):
    check = "--check" in argv
    d = json.loads(SRC.read_text(encoding="utf-8"))
    stale, errors = [], []
    files = {}
    for stem, kind in PLUGINS.items():
        lines = eel_eq(d) if kind == "eq" else eel_comp(d) if kind == "comp" else eel_fx(d, kind)
        for path in (JSFX / f"{stem}.jsfx", JSFX / "gfx" / f"{stem}_gfx.jsfx"):
            if not path.exists():
                continue
            text = path.read_text(encoding="utf-8")
            targets = d["loudness"]["order"] if kind in LOUDNESS_TARGETS else d["targets"]
            if options(text, "Target") != targets:
                errors.append(f"{path.name}: the Target slider must list {', '.join(targets)}")
            if options(text, "Source") != d["sources"]:
                errors.append(f"{path.name}: the Source slider must list {', '.join(d['sources'])}")
            if kind not in LOUDNESS_TARGETS and options(text, "Extra Target") != ["Off"] + d["more_targets"]:
                errors.append(f"{path.name}: the Extra Target slider must list Off, {', '.join(d['more_targets'])}")
            if options(text, "Source Detail") != ["General"] + list(d["details"]):
                errors.append(f"{path.name}: the Source Detail slider must list General, {', '.join(d['details'])}")
            text = splice(text, lines, path)
            files[path] = splice(text, eel_learn(d, re.search(r"^slider\d+:\S*:none:-?Reference File$", text, re.M) is not None), path, LBEGIN, LEND)
    for stem in MONITOR:
        for path in (JSFX / f"{stem}.jsfx", JSFX / "gfx" / f"{stem}_gfx.jsfx"):
            if not path.exists():
                continue
            text = path.read_text(encoding="utf-8")
            if options(text, "Target") != d["monitor"]["targets"]:
                errors.append(f"{path.name}: the Target slider must list {', '.join(d['monitor']['targets'])}")
            files[path] = splice(text, eel_monitor(d), path)
    files[HEADER] = header(d)
    for e in errors:
        print(f"build_assisted: {e}")
    for path, new in files.items():
        old = path.read_text(encoding="utf-8") if path.exists() else None
        if old != new:
            stale.append(path)
            if not check:
                path.write_text(new, encoding="utf-8")
    if check and stale:
        for p in stale:
            print(f"build_assisted: {p.relative_to(ROOT)} is not up to date; run tools/build_assisted.py")
    if errors or (check and stale):
        return 1
    if not check:
        print(f"build_assisted: {len(stale)} file(s) written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
"""Writes the Tuning tables of the pitched instruments from tools/tuning.json (Bible B39, 4.5).

Into:
  * the generated block of each instrument JSFX and its GFX version, between the lines
        // BEGIN tuning (tools/build_tuning.py, do not edit)
        // END tuning
    in @init: tun_set(t, r) chooses table t (the Tuning slider) and root r (Tuning Root, 0 = C)
    and tun_s(n) gives the semitones key n moves (0 with Equal, so n + tun_s(n) is n exactly);
  * native/common/NullTuning.hpp, the same numbers and functions for the VST3/CLAP ports.
The Tuning slider of every instrument (and the TUNING selector of its GFX version) is rewritten to
list the tables of the JSON, in the same order, then User 1-8 (Scala files in Data/null_jsfx_tuning,
read by tun_user / nulltuning::readUser), then the tables of "after_users" (added after a release, so
the released options, User 1-8 included, keep their index).

Usage: build_tuning.py [--check]   (--check: exit 1 if a file is not up to date)
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "tools/tuning.json"
JSFX = ROOT / "DATA/Effects/null_jsfx"
HEADER = ROOT / "native/common/NullTuning.hpp"
PLUGINS = ["synth", "fm", "keys", "pluck", "bass", "organ", "string_ensemble", "wind", "violin", "choir",
           "modal_piano", "mallets", "music_box", "sample_keys", "sampler"]
USERS = 8
BEGIN = "// BEGIN tuning (tools/build_tuning.py, do not edit)"
END = "// END tuning"


def num(v):
    return str(int(v)) if float(v) == int(v) else repr(float(v))


def short(name):
    """The interface's short name (as the GFX selector)."""
    return name.upper().replace("DROMOS ", "").replace("MAKAM ", "MAK ").replace("MAQAM ", "MAQ ").replace("DASTGAH ", "DAS ")


def eel_block(tables, indent, after=()):
    i = indent
    out = [i + BEGIN,
           i + "// tun_set(t, r): table t of the Tuning slider, root r (0 = C); tun_s(n): the semitones key n",
           i + "// moves (cents / 100; 0 with Equal, so n + tun_s(n) is n exactly)",
           i + "// User 1-8: Data/null_jsfx_tuning/user-01.txt ... user-08.txt, a Scala scale (.scl text) of 12",
           i + "// notes: lines starting with ! are comments, then a description, the number of notes and one",
           i + "// pitch per line (cents with a dot, or a ratio such as 9/8 or 2); the 12th is the octave. Key k",
           i + "// moves by its pitch minus 100 k cents. A file missing or not of 12 notes plays Equal. Read",
           i + "// each time tun_set chooses the slot.",
           i + "// tun_num(): the number at the start of #tun_ln (after spaces): tun_x its value, tun_dot 1 with",
           i + "// a dot, tun_den the denominator after / (0 none); 0 when there is none",
           i + "function tun_num() local(i, n, c, sg, d, fi, fk)",
           i + "(",
           i + "  i = 0; n = strlen(#tun_ln);",
           i + "  c = n > 0 ? str_getchar(#tun_ln, 0) : 0;",
           i + "  while (i < n && (c == 32 || c == 9)) ( i += 1; c = i < n ? str_getchar(#tun_ln, i) : 0; );",
           i + "  sg = 1;",
           i + "  c == 45 ? ( sg = -1; i += 1; c = i < n ? str_getchar(#tun_ln, i) : 0; );",
           i + "  tun_x = 0; tun_dot = 0; tun_den = 0; d = 0;",
           i + "  while (i < n && c >= 48 && c <= 57) ( tun_x = tun_x * 10 + c - 48; d += 1; i += 1; c = i < n ? str_getchar(#tun_ln, i) : 0; );",
           i + "  c == 46 ? (",
           i + "    tun_dot = 1; fi = 0; fk = 0; i += 1; c = i < n ? str_getchar(#tun_ln, i) : 0;",
           i + "    while (i < n && c >= 48 && c <= 57) ( fi = fi * 10 + c - 48; fk += 1; i += 1; c = i < n ? str_getchar(#tun_ln, i) : 0; );",
           i + "    tun_x += fi / 10 ^ fk;",
           i + "  ) : c == 47 && d > 0 ? (",
           i + "    i += 1; c = i < n ? str_getchar(#tun_ln, i) : 0;",
           i + "    while (i < n && c >= 48 && c <= 57) ( tun_den = tun_den * 10 + c - 48; i += 1; c = i < n ? str_getchar(#tun_ln, i) : 0; );",
           i + "  );",
           i + "  tun_x *= sg;",
           i + "  d > 0 || tun_dot;",
           i + ");",
           i + "// tun_user(k): user slot k (1-8) into tc0..tc11, Equal unless its file is a good 12-note scale",
           i + "function tun_user(k) local(h, st, cnt, j, ok, v, w)",
           i + "(",
           i + "  tc0 = tc1 = tc2 = tc3 = tc4 = tc5 = tc6 = tc7 = tc8 = tc9 = tc10 = tc11 = 0;",
           i + "  sprintf(#tun_fn, \"null_jsfx_tuning/user-%02d.txt\", k);",
           i + "  h = file_open(#tun_fn);",
           i + "  h >= 0 ? (",
           i + "    st = 0; cnt = 0; j = 0; ok = 1; w = 0;",
           i + "    while (w < 1000 && j < 12 && file_string(h, #tun_ln) > 0) (",
           i + "      w += 1;",
           i + "      str_getchar(#tun_ln, 0) != 33 ? (",
           i + "        st == 0 ? st = 1 : st == 1 ? (",
           i + "          tun_num() ? cnt = tun_x : ok = 0;",
           i + "          st = 2;",
           i + "        ) : (",
           i + "          tun_num() && (tun_dot || (tun_x > 0 && tun_den >= 0)) ? (",
           i + "            v = tun_dot ? tun_x : 1200 * log(tun_x / (tun_den > 0 ? tun_den : 1)) / log(2);",
           i + "            v -= 100 * (j + 1);",
           i + "            j == 0 ? tun_u1 = v : j == 1 ? tun_u2 = v : j == 2 ? tun_u3 = v : j == 3 ? tun_u4 = v :",
           i + "            j == 4 ? tun_u5 = v : j == 5 ? tun_u6 = v : j == 6 ? tun_u7 = v : j == 7 ? tun_u8 = v :",
           i + "            j == 8 ? tun_u9 = v : j == 9 ? tun_u10 = v : j == 10 ? tun_u11 = v;",
           i + "          ) : ok = 0;",
           i + "          j += 1;",
           i + "        );",
           i + "      );",
           i + "    );",
           i + "    file_close(h);",
           i + "    ok && cnt == 12 && j == 12 ? (",
           i + "      tc1 = tun_u1; tc2 = tun_u2; tc3 = tun_u3; tc4 = tun_u4; tc5 = tun_u5; tc6 = tun_u6;",
           i + "      tc7 = tun_u7; tc8 = tun_u8; tc9 = tun_u9; tc10 = tun_u10; tc11 = tun_u11;",
           i + "    );",
           i + "  );",
           i + ");",
           i + "function tun_set(t, r)",
           i + "(",
           i + "  tun_r = r;"]
    for k, tb in enumerate(tables):
        vals = "; ".join(f"tc{j} = {num(v)}" for j, v in enumerate(tb["offsets"]))
        cond = "" if k == len(tables) - 1 else f"t == {k} ? "
        if k == 0:
            out.append(i + f"  t < 0.5 ? ( {vals}; ) :  // {tb['name']}")
        else:
            out.append(i + f"  t < {k}.5 ? ( {vals}; ) :  // {tb['name']}")
    if not after:
        out.append(i + f"  tun_user(floor(t + 0.5) - {len(tables) - 1});  // User 1-{USERS}")
    else:
        top = len(tables) + USERS - 1
        out.append(i + f"  t < {top}.5 ? tun_user(floor(t + 0.5) - {len(tables) - 1}) :  // User 1-{USERS}")
        for k, tb in enumerate(after):
            vals = "; ".join(f"tc{j} = {num(v)}" for j, v in enumerate(tb["offsets"]))
            if k == len(after) - 1:
                out.append(i + f"  ( {vals}; );  // {tb['name']}")
            else:
                out.append(i + f"  t < {top + k + 1}.5 ? ( {vals}; ) :  // {tb['name']}")
    out += [i + ");",
            i + "function tun_s(n) local(p)",
            i + "(",
            i + "  p = n - tun_r + 120;",
            i + "  p -= 12 * floor(p / 12);",
            i + "  (p < 0.5 ? tc0 : p < 1.5 ? tc1 : p < 2.5 ? tc2 : p < 3.5 ? tc3 : p < 4.5 ? tc4 : p < 5.5 ? tc5 :",
            i + "   p < 6.5 ? tc6 : p < 7.5 ? tc7 : p < 8.5 ? tc8 : p < 9.5 ? tc9 : p < 10.5 ? tc10 : tc11) / 100;",
            i + ");",
            i + END]
    return out


def header(tables, after=()):
    rows = "\n".join("    { " + ", ".join(num(v) for v in tb["offsets"]) + " },  // " + tb["name"]
                     for tb in list(tables) + list(after))
    users = [f"User {k}" for k in range(1, USERS + 1)]
    names = ", ".join(f'"{n}"' for n in [tb["name"] for tb in tables] + users + [tb["name"] for tb in after])
    shorts = ", ".join(f'"{n}"' for n in [short(tb["name"]) for tb in tables] + [u.upper() for u in users]
                       + [short(tb["name"]) for tb in after])
    return f"""/*
 * NULL JSFX - the Tuning tables of the pitched instruments (4.5)
 * GENERATED by tools/build_tuning.py from tools/tuning.json; do not edit.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace nulltuning {{

inline constexpr int kBefore = {len(tables)};     // the tables before User 1-{USERS}
inline constexpr int kUsers = {USERS};       // User 1-{USERS}: Scala files
inline constexpr int kAfter = {len(after)};      // the tables after User 1-{USERS}
inline constexpr int kFixed = kBefore + kAfter; // the tables below (before, then after)
inline constexpr int kTables = kFixed + kUsers; // the Tuning options
static const char* const kTuningOptions[kTables] = {{ {names} }};
static const char* const kTuningShort[kTables] = {{ {shorts} }};
static const char* const kRootOptions[12] = {{ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }};

// cents per key from the root (C, C# ... B above Tuning Root)
inline constexpr double kCents[kFixed][12] = {{
{rows}
}};

// the folders where the user slots are looked for: REAPER's Data/null_jsfx_tuning (where the
// JSFX finds them), then null_jsfx_tuning in the home folder
inline std::vector<std::string> userFolders()
{{
    std::vector<std::string> dirs;
#ifdef _WIN32
    if (const char* a = std::getenv("APPDATA"))
        dirs.push_back(std::string(a) + "\\\\REAPER\\\\Data\\\\null_jsfx_tuning\\\\");
    if (const char* h = std::getenv("USERPROFILE"))
        dirs.push_back(std::string(h) + "\\\\null_jsfx_tuning\\\\");
#else
    const char* h = std::getenv("HOME");
    const std::string home = h ? h : "";
# ifdef __APPLE__
    dirs.push_back(home + "/Library/Application Support/REAPER/Data/null_jsfx_tuning/");
# else
    const char* x = std::getenv("XDG_CONFIG_HOME");
    dirs.push_back((x && x[0] ? std::string(x) : home + "/.config") + "/REAPER/Data/null_jsfx_tuning/");
# endif
    dirs.push_back(home + "/null_jsfx_tuning/");
#endif
    return dirs;
}}

// as tun_num in the JSFX: the number at the start of a line (after spaces); x its value, dot true
// with a dot, den the denominator after / (0 none); false when there is none
inline bool parseNum(const std::string& ln, double& x, bool& dot, double& den)
{{
    const size_t n = ln.size();
    size_t i = 0;
    auto at = [&](size_t j) {{ return j < n ? double(static_cast<unsigned char>(ln[j])) : 0.0; }};
    double c = at(0);
    while (i < n && (c == 32 || c == 9))
        c = at(++i);
    double sg = 1;
    if (c == 45)
    {{
        sg = -1;
        c = at(++i);
    }}
    x = 0;
    dot = false;
    den = 0;
    double d = 0;
    while (i < n && c >= 48 && c <= 57)
    {{
        x = x * 10 + c - 48;
        d += 1;
        c = at(++i);
    }}
    if (c == 46)
    {{
        dot = true;
        double fi = 0, fk = 0;
        c = at(++i);
        while (i < n && c >= 48 && c <= 57)
        {{
            fi = fi * 10 + c - 48;
            fk += 1;
            c = at(++i);
        }}
        x += fi / std::pow(10.0, fk);
    }}
    else if (c == 47 && d > 0)
    {{
        c = at(++i);
        while (i < n && c >= 48 && c <= 57)
        {{
            den = den * 10 + c - 48;
            c = at(++i);
        }}
    }}
    x *= sg;
    return d > 0 || dot;
}}

// as tun_user in the JSFX: user slot k (1-{USERS}) into out (cents per key), Equal unless its file is
// a good 12-note scale. Not real-time safe: reads a file.
inline void readUser(int k, double* out)
{{
    for (int i = 0; i < 12; ++i)
        out[i] = 0;
    char name[32];
    std::snprintf(name, sizeof(name), "user-%02d.txt", k);
    for (const std::string& dir : userFolders())
    {{
        FILE* f = std::fopen((dir + name).c_str(), "rb");
        if (!f)
            continue;
        int st = 0, j = 0, w = 0;
        double cnt = 0, u[12] = {{}};
        bool ok = true;
        std::string ln;
        for (;;)
        {{
            if (w >= 1000 || j >= 12)
                break;
            ln.clear();
            int ch;
            while ((ch = std::fgetc(f)) != EOF)
            {{
                ln.push_back(char(ch));
                if (ch == '\\n')
                    break;
            }}
            if (ln.empty())
                break;
            w += 1;
            if (static_cast<unsigned char>(ln[0]) == 33)
                continue;
            double x, den;
            bool dot;
            if (st == 0)
                st = 1;
            else if (st == 1)
            {{
                if (parseNum(ln, x, dot, den))
                    cnt = x;
                else
                    ok = false;
                st = 2;
            }}
            else
            {{
                if (parseNum(ln, x, dot, den) && (dot || (x > 0 && den >= 0)))
                {{
                    double v = dot ? x : 1200 * std::log(x / (den > 0 ? den : 1)) / std::log(2.0);
                    v -= 100 * (j + 1);
                    if (j < 11)
                        u[j + 1] = v;
                }}
                else
                    ok = false;
                j += 1;
            }}
        }}
        std::fclose(f);
        if (ok && cnt == 12 && j == 12)
            for (int i = 1; i < 12; ++i)
                out[i] = u[i];
        return;
    }}
}}

// as tun_set / tun_s in the JSFX: the semitones key n moves (cents / 100; 0 with Equal)
struct Tuning
{{
    int table = 0;
    double root = 0;
    double user[kUsers][12] = {{}};

    // the user slots' files, read off the audio thread (when the plugin starts)
    void loadUser()
    {{
        for (int k = 0; k < kUsers; ++k)
            readUser(k + 1, user[k]);
    }}

    void set(double t, double r)
    {{
        table = t < 0.5 ? 0 : int(std::floor(t + 0.5));
        if (table > kTables - 1)
            table = kTables - 1;
        root = r;
    }}

    double semis(double n) const
    {{
        double p = n - root + 120;
        p -= 12 * std::floor(p / 12);
        const int k = p < 0.5 ? 0 : p < 1.5 ? 1 : p < 2.5 ? 2 : p < 3.5 ? 3 : p < 4.5 ? 4 : p < 5.5 ? 5 :
                      p < 6.5 ? 6 : p < 7.5 ? 7 : p < 8.5 ? 8 : p < 9.5 ? 9 : p < 10.5 ? 10 : 11;
        return (table < kBefore ? kCents[table][k]
                : table < kBefore + kUsers ? user[table - kBefore][k]
                : kCents[table - kUsers][k]) / 100;
    }}
}};

}} // namespace nulltuning
"""


def main():
    check = "--check" in sys.argv
    d = json.loads(SRC.read_text())
    tables = d["tables"]
    after = d.get("after_users", [])
    assert tables[0]["name"] == "Equal" and all(v == 0 for v in tables[0]["offsets"]), "Equal must be all zero"
    users = [f"User {k}" for k in range(1, USERS + 1)]
    names = ",".join([tb["name"] for tb in tables] + users + [tb["name"] for tb in after])
    shorts = "|".join([short(tb["name"]) for tb in tables] + [u.upper() for u in users]
                      + [short(tb["name"]) for tb in after])
    top = len(tables) + USERS + len(after) - 1
    bad = 0
    files = {HEADER: header(tables, after)}
    for p in PLUGINS:
        for f in (JSFX / f"{p}.jsfx", JSFX / "gfx" / f"{p}_gfx.jsfx"):
            if not f.exists():
                continue
            s = f.read_text()
            if BEGIN not in s:
                continue
            # the Tuning slider lists every option (the tables, then User 1-8)
            s, n = re.subn(r"(slider\d+:0<0,)\d+(,1\{)[^}]*(\}>-?Tuning\n)",
                           lambda m: f"{m.group(1)}{top}{m.group(2)}{names}{m.group(3)}", s)
            if n != 1:
                print(f"build_tuning: {f.relative_to(ROOT)}: no Tuning slider")
                bad += 1
            # the GFX selector: the short names
            s = re.sub(r'(ng_select_ctl\(\d+, "TUNING", ")[^"]*(")', lambda m: m.group(1) + shorts + m.group(2), s)
            a = s.index(BEGIN)
            line0 = s.rfind("\n", 0, a) + 1
            indent = s[line0:a]
            b = s.index(END, a) + len(END)
            files[f] = s[:line0] + "\n".join(eel_block(tables, indent, after)) + s[b:]
    for f, text in files.items():
        old = f.read_text() if f.exists() else None
        if old != text:
            if check:
                print(f"build_tuning: {f.relative_to(ROOT)} is out of date")
                bad += 1
            else:
                f.write_text(text)
                print(f"build_tuning: wrote {f.relative_to(ROOT)}")
    if bad:
        sys.exit(1)
    print(f"build_tuning: {'up to date' if check else 'done'}, {len(tables) + len(after)} tables and {USERS} user slots, {len(files) - 1} JSFX files")


if __name__ == "__main__":
    main()

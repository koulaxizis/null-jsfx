#!/usr/bin/env python3
"""Writes the transport block of every JSFX that follows the transport (Bible II.1, 2026-12-19).

REAPER gives a JSFX `tempo` in quarter notes per minute, but `beat_position` in the time
signature's beats (eighths in 9/8), summed over the project's signature changes with each section
counted in its own unit: after 8 bars of 4/4 a 9/8 section starts at beat_position 32, which is
quarter note 32, not 64 (measured in REAPER 7.86, 2026-12-19). A JSFX gets no quarter-note
position and no bar start, so the block learns each change of denominator while the transport
plays through it (where it happened, on a whole beat, and the quarter note it fell on) and keeps up
to 32 of them; `qn_pos` then counts on from the last one before `beat_position`. With none learnt
it is `beat_position * 4 / ts_denom`, bit for bit as before, so a project whose signature never
changes its denominator sounds exactly as it did (R17).

The block replaces the first statement of @block, between the lines
    // BEGIN transport (tools/build_transport.py, do not edit)
    // END transport
in every plain and GFX JSFX that has it. A file still carrying the old single line
    qn_pos = ts_denom > 0 ? beat_position * 4 / ts_denom : beat_position;
(with its two comment lines) right after @block is converted. The list of change points lives in
memory slots near the top of the plugin's memory (TOP - 128, the section starts at TOP - 32),
which no plugin uses.

Usage: build_transport.py [--check]   (--check: exit 1 if a file is not up to date)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
JSFX = ROOT / "DATA/Effects/null_jsfx"
BEGIN = "  // BEGIN transport (tools/build_transport.py, do not edit)"
END = "  // END transport"
OLD = ("  // REAPER counts beat_position in the time signature's beats (eighths in 9/8 or 7/8) and tempo\n"
       "  // in quarter notes: the position in quarter notes, as every beat below means (same in /4)\n"
       "  qn_pos = ts_denom > 0 ? beat_position * 4 / ts_denom : beat_position;\n")
MAXMEM = re.compile(r"^options:.*maxmem=(\d+)", re.M)

BODY = """\
  // qn_pos: the position in quarter notes, as every beat below means. REAPER counts tempo in
  // quarter notes but beat_position in the signature's beats (eighths in 9/8), summed over the
  // signature changes with each section in its own unit, so the changes of denominator are learnt
  // while playing through them: tsm_n change points (beat, quarter note, denominator) at tsm_t.
  // With none, qn_pos is beat_position * 4 / ts_denom, the same in every x/4 (Bible II.1).
  tsm_t = {base};
  tsm_d = ts_denom > 0 ? ts_denom : 0;
  tsm_on = play_state & 1;
  tsm_on && tsm_run && tsm_d > 0 && tsm_pd > 0 && tsm_d != tsm_pd && beat_position >= tsm_pb &&
  play_position > tsm_pp && play_position - tsm_pp < 1 ? (
    // x old beats, then the rest in new beats, add up to the beats moved and to the quarter notes
    // the tempo moved; the change falls on a whole beat
    tsm_a = 4 / tsm_pd;
    tsm_c = 4 / tsm_d;
    tsm_x = ((play_position - tsm_pp) * tsm_pt / 60 - (beat_position - tsm_pb) * tsm_c) / (tsm_a - tsm_c);
    tsm_bc = floor(tsm_pb + tsm_x + 0.5);
    tsm_x > -0.25 && tsm_x < beat_position - tsm_pb + 0.25 && abs(tsm_pb + tsm_x - tsm_bc) < 0.05 &&
    tsm_bc >= tsm_pb - 0.05 && tsm_bc <= beat_position + 0.05 ? (
      tsm_qc = tsm_pq + (tsm_bc - tsm_pb) * tsm_a;
      tsm_i = 0;
      while (tsm_i < tsm_n && tsm_t[3 * tsm_i] < tsm_bc - 0.5) (tsm_i += 1);
      tsm_i >= tsm_n || abs(tsm_t[3 * tsm_i] - tsm_bc) > 0.5 ? (
        tsm_n >= 32 ? (tsm_n = 31; tsm_i = min(tsm_i, tsm_n));
        tsm_j = tsm_n;
        while (tsm_j > tsm_i) (
          tsm_t[3 * tsm_j] = tsm_t[3 * tsm_j - 3];
          tsm_t[3 * tsm_j + 1] = tsm_t[3 * tsm_j - 2];
          tsm_t[3 * tsm_j + 2] = tsm_t[3 * tsm_j - 1];
          tsm_j -= 1;
        );
        tsm_n += 1;
      );
      tsm_t[3 * tsm_i] = tsm_bc;
      tsm_t[3 * tsm_i + 1] = tsm_qc;
      tsm_t[3 * tsm_i + 2] = tsm_d;
    );
  );
  qn_pos = ts_denom > 0 ? beat_position * 4 / ts_denom : beat_position;
  tsm_n > 0 && tsm_d > 0 ? (
    tsm_i = tsm_n - 1;
    while (tsm_i >= 0 && tsm_t[3 * tsm_i] > beat_position + 0.000001) (tsm_i -= 1);
    tsm_i >= 0 ? (
      tsm_t[3 * tsm_i + 2] == tsm_d ? (
        qn_pos = tsm_t[3 * tsm_i + 1] + (beat_position - tsm_t[3 * tsm_i]) * 4 / ts_denom;
      ) : beat_position - tsm_t[3 * tsm_i] > 1 ? (
        // another denominator well inside the section: the signatures were edited, forget it
        tsm_n = tsm_i;
      );
    );
  );
  // qn_org: the quarter note where the current meter section began (Bible B39, Π14): the bar
  // line at which the signature (numerator or denominator) last changed, learnt while playing
  // through it, at most 16 of them at tso_t (quarter note, num * 1000 + den). REAPER reports the
  // new signature from the first block that starts after the change, so the bar line is found on
  // the old meter's bar grid, counted from the section before. With none it is 0, and a plugin
  // that counts its cycles from qn_pos - qn_org plays exactly as before.
  tso_t = {obase};
  tsm_m = ts_num > 0 ? ts_num : 0;
  tsm_on && tsm_run && tsm_d > 0 && tsm_pd > 0 && tsm_m > 0 && tsm_pm > 0 && (tsm_m != tsm_pm || tsm_d != tsm_pd) &&
  play_position > tsm_pp && play_position - tsm_pp < 1 && qn_pos >= tsm_pq ? (
    tso_l = tsm_pm * 4 / tsm_pd;
    tso_q = tsm_po + ceil((tsm_pq - tsm_po) / tso_l - 0.000001) * tso_l;
    tso_q <= qn_pos + 0.000001 ? (
      tso_i = 0;
      while (tso_i < tso_n && tso_t[2 * tso_i] < tso_q - 0.001) (tso_i += 1);
      tso_i >= tso_n || abs(tso_t[2 * tso_i] - tso_q) > 0.001 ? (
        tso_n >= 16 ? (tso_n = 15; tso_i = min(tso_i, tso_n));
        tso_j = tso_n;
        while (tso_j > tso_i) (
          tso_t[2 * tso_j] = tso_t[2 * tso_j - 2];
          tso_t[2 * tso_j + 1] = tso_t[2 * tso_j - 1];
          tso_j -= 1;
        );
        tso_n += 1;
      );
      tso_t[2 * tso_i] = tso_q;
      tso_t[2 * tso_i + 1] = tsm_m * 1000 + tsm_d;
    );
  );
  qn_org = 0;
  tso_n > 0 && tsm_m > 0 && tsm_d > 0 ? (
    tso_i = tso_n - 1;
    while (tso_i >= 0 && tso_t[2 * tso_i] > qn_pos + 0.000001) (tso_i -= 1);
    tso_i >= 0 ? (
      tso_t[2 * tso_i + 1] == tsm_m * 1000 + tsm_d ? qn_org = tso_t[2 * tso_i] :
      qn_pos - tso_t[2 * tso_i] > 4 * tsm_m * 4 / tsm_d ? (
        // another signature well inside the section: the signatures were edited, forget it
        tso_n = tso_i;
      );
    );
  );
  tsm_po = qn_org;
  tsm_pm = tsm_m;
  tsm_run = tsm_on;
  tsm_pb = beat_position;
  tsm_pp = play_position;
  tsm_pt = tempo > 0 ? tempo : 120;
  tsm_pq = qn_pos;
  tsm_pd = tsm_d;
"""


def block(text):
    m = MAXMEM.search(text)
    top = int(m.group(1)) if m else 8388608
    return BEGIN + "\n" + BODY.format(base=top - 128, obase=top - 32) + END + "\n"


def update(text):
    if BEGIN in text:
        start = text.index(BEGIN)
        end = text.index(END, start) + len(END) + 1
        return text[:start] + block(text) + text[end:]
    if "@block\n" + OLD in text:
        return text.replace("@block\n" + OLD, "@block\n" + block(text), 1)
    return None


def main():
    check = "--check" in sys.argv[1:]
    stale, count = [], 0
    for path in sorted(list(JSFX.glob("*.jsfx")) + list(JSFX.glob("gfx/*.jsfx"))):
        text = path.read_text(encoding="utf-8")
        new = update(text)
        if new is None:
            if "beat_position" in text and "qn_pos" in text:
                print(f"{path.relative_to(ROOT)}: reads qn_pos but has no transport block", file=sys.stderr)
                stale.append(path)
            continue
        count += 1
        if new != text:
            stale.append(path)
            if not check:
                path.write_text(new, encoding="utf-8")
    if check and stale:
        for p in stale:
            print(f"not up to date: {p.relative_to(ROOT)}", file=sys.stderr)
        print("run python3 tools/build_transport.py", file=sys.stderr)
        return 1
    print(f"{count} files with the transport block, {len(stale)} {'stale' if check else 'written'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

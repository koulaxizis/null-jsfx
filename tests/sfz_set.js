#!/usr/bin/env node
// NULL JSFX - the test set of format 2: a small SFZ instrument made of synthetic tones that uses
// every opcode of the subset (key and velocity ranges, volume, pan, tune, transpose, key and
// velocity tracking, offset, the whole envelope, the four loop modes, release triggers,
// sequential and random round robin, group/off_by, default_path, note names), converted by
// tools/sfz2null.js into <data>/null_jsfx_keys/studio/sfz-test.{txt,json} and
// studio/audio/sfz-test.wav. <data> stands for REAPER's Data folder in the tests that play it
// with Source Set File (native/test: compare --data-root, the CLAP's "setfile" state; web/test);
// default tests/.build/sfz-data. Not DATA/Data: there the JSFX's Set File would find it in every
// other Sample Keys test too, where the CLAP has no set file.
//   node tests/sfz_set.js [<data>]
"use strict";
var fs = require("fs");
var os = require("os");
var path = require("path");
var cp = require("child_process");

var root = path.join(__dirname, "..");
var data = path.resolve(process.argv[2] || path.join(root, "tests", ".build", "sfz-data"));
var tmp = fs.mkdtempSync(path.join(os.tmpdir(), "null-sfz-"));
fs.mkdirSync(path.join(tmp, "samples"));

// a WAV of n frames: fn(i, c) -> -1..1; kind 16, 24 or "f32"
function writeWav(file, rate, ch, n, kind, fn) {
  var bytes = kind === 16 ? 2 : 3, fl = kind === "f32";
  if (fl) bytes = 4;
  var b = Buffer.alloc(44 + n * ch * bytes);
  b.write("RIFF", 0); b.writeUInt32LE(36 + n * ch * bytes, 4); b.write("WAVE", 8);
  b.write("fmt ", 12); b.writeUInt32LE(16, 16); b.writeUInt16LE(fl ? 3 : 1, 20); b.writeUInt16LE(ch, 22);
  b.writeUInt32LE(rate, 24); b.writeUInt32LE(rate * ch * bytes, 28); b.writeUInt16LE(ch * bytes, 32);
  b.writeUInt16LE(bytes * 8, 34); b.write("data", 36); b.writeUInt32LE(n * ch * bytes, 40);
  for (var i = 0; i < n; i++)
    for (var c = 0; c < ch; c++) {
      var v = Math.max(-1, Math.min(1, fn(i, c))), o = 44 + (i * ch + c) * bytes;
      if (fl) b.writeFloatLE(v, o);
      else if (bytes === 2) b.writeInt16LE(Math.round(v * 32767), o);
      else b.writeIntLE(Math.round(v * 8388607), o, 3);
    }
  fs.writeFileSync(file, b);
}
var TAU = 2 * Math.PI;
// tones whose pitch the tests can hear: a decaying sine, a stereo saw, a square, a noise click
writeWav(path.join(tmp, "samples", "sine a4.wav"), 44100, 1, 44100, 16, function (i) { return 0.6 * Math.sin(TAU * 440 * i / 44100) * Math.exp(-i / 30000); });
writeWav(path.join(tmp, "samples", "saw-a3.wav"), 48000, 2, 48000, 24, function (i, c) { var x = (220 * (1 + c * 0.003) * i / 48000) % 1; return 0.4 * (2 * x - 1); });
writeWav(path.join(tmp, "samples", "square-c5.wav"), 22050, 1, 22050, "f32", function (i) { return 0.3 * (Math.sin(TAU * 523.25 * i / 22050) >= 0 ? 1 : -1); });
var seed = 7;
writeWav(path.join(tmp, "samples", "click.wav"), 44100, 2, 2205, 16, function (i) { seed = (seed * 16807) % 2147483647; return (seed / 1073741824 - 1) * Math.exp(-i / 200); });
writeWav(path.join(tmp, "samples", "sine-e3.wav"), 44100, 2, 66150, 16, function (i, c) { return 0.5 * Math.sin(TAU * 164.81 * i / 44100 + c * 0.5); });

var sfz = [
  "// NULL JSFX test instrument: every opcode of the subset",
  "<control> default_path=samples/",
  "<global> ampeg_release=0.2",
  "/* low keys: soft sine, loud saw */",
  "<group> lokey=c0 hikey=b3",
  "<region> sample=sine a4.wav pitch_keycenter=a4 lovel=1 hivel=63 volume=-3 pan=-40 ampeg_attack=0.01 ampeg_decay=0.2 ampeg_sustain=50",
  "<region> sample=saw-a3.wav pitch_keycenter=57 lovel=64 hivel=127 tune=-20 amp_veltrack=60 pan=50 loop_mode=loop_continuous loop_start=4800 loop_end=19199 offset=480",
  "<group> lokey=c4 hikey=g9 seq_length=2",
  "<region> sample=square-c5.wav pitch_keycenter=c5 seq_position=1 ampeg_delay=0.05 ampeg_hold=0.1 ampeg_decay=0.3 ampeg_sustain=30 loop_mode=loop_sustain loop_start=2205 loop_end=6614",
  "<region> sample=sine-e3.wav pitch_keycenter=e3 seq_position=2 transpose=12 pitch_keytrack=50 amp_veltrack=-30 ampeg_release=0.5",
  "<region> sample=click.wav lokey=c4 hikey=g9 trigger=release volume=-12 loop_mode=one_shot",
  "<group> lokey=c#1 hikey=d#1",
  "<region> sample=click.wav lorand=0 hirand=0.5 pan=-100",
  "<region> sample=square-c5.wav pitch_keycenter=c5 lorand=0.5 hirand=1 pan=100 volume=-6",
  "<group> key=e1 group=1 off_by=2",
  "<region> sample=saw-a3.wav pitch_keycenter=a3 loop_mode=loop_continuous loop_start=0 loop_end=47999",
  "<group> key=f1 group=2 loop_mode=one_shot",
  "<region> sample=sine-e3.wav pitch_keycenter=e3 ampeg_attack=0.002",
  "<region> sample=nothing.wav unknown_opcode=1 key=g1",
  ""
].join("\n");
fs.writeFileSync(path.join(tmp, "sfz-test.sfz"), sfz);

var out = path.join(data, "null_jsfx_keys", "studio");
var r = cp.spawnSync(process.execPath, [path.join(root, "tools", "sfz2null.js"), path.join(tmp, "sfz-test.sfz"), "--out", out], { encoding: "utf8" });
fs.rmSync(tmp, { recursive: true, force: true });
process.stdout.write(r.stdout);
if (r.status !== 0) { process.stderr.write(r.stderr); process.exit(1); }

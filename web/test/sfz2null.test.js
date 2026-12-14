// Checks of the SFZ converter (web/runtime/sfz2null.js, also run by tools/sfz2null.js and orOS
// Studio): the parser's subset and inheritance, the map of format 2 (header, audio path, the 29
// values per zone), where each sample lands in the audio, the skipped lead, resampling, loops and
// the warnings. Sample Keys' playing of such a set is checked by the null tests (Set File).
// Run: node --test web/test/*.test.js
"use strict";
var test = require("node:test");
var assert = require("node:assert");
var S = require("../runtime/sfz2null.js");

// a mono buffer of n frames at rate: f(i) -> value
function buf(rate, n, f, channels) {
  var ch = channels || 1, data = new Float64Array(n * ch);
  for (var i = 0; i < n; i++) for (var c = 0; c < ch; c++) data[i * ch + c] = f(i, c);
  return { channels: ch, srate: rate, data: data };
}

var SFZ = [
  "// a test instrument",
  "<control> default_path=s/ note_offset=0",
  "<global> ampeg_release=0.25 volume=-1",
  "<group> lokey=c3 hikey=b3",
  "<region> sample=a.wav pitch_keycenter=a3 lovel=1 hivel=80 pan=-30 tune=5 transpose=-1",
  "<region> sample=a.wav pitch_keycenter=a3 lovel=81 hivel=127 loop_mode=loop_continuous loop_start=10 loop_end=89 offset=4",
  "<group> key=60 seq_length=2 group=3 off_by=4",
  "<region> sample=b.wav seq_position=2 ampeg_delay=0.1 ampeg_attack=0.2 ampeg_hold=0.3 ampeg_decay=0.4 ampeg_sustain=50",
  "<region> sample=b.wav trigger=release lorand=0.25 hirand=0.75 loop_mode=one_shot amp_veltrack=-40 pitch_keytrack=0",
  "<region> sample=missing.wav key=61 strange_opcode=1",
  ""
].join("\n");

test("parse: inheritance, note names, transpose in tune, unknown opcodes warned", function () {
  var p = S.parse(SFZ);
  assert.strictEqual(p.regions.length, 5);
  var r = p.regions[0];
  assert.strictEqual(r.sample, "s/a.wav");
  assert.deepStrictEqual([r.lokey, r.hikey, r.center, r.lovel, r.hivel], [48, 59, 57, 1, 80]);
  assert.strictEqual(r.volume, -1);
  assert.strictEqual(r.tune, 5 - 100);
  assert.strictEqual(r.release, 0.25);
  var g = p.regions[2];
  assert.deepStrictEqual([g.lokey, g.hikey, g.seqLength, g.seqPos, g.group, g.offBy], [60, 60, 2, 2, 3, 4]);
  assert.strictEqual(p.regions[3].trigger, "release");
  assert.ok(p.warnings.some(function (w) { return /strange_opcode/.test(w); }), p.warnings.join("; "));
});

test("build: map of format 2, each sample once, lead skipped, missing samples warned", function () {
  var p = S.parse(SFZ);
  // a.wav: 3 frames of silence (the lead), then 97 of sound; b.wav: stereo, at 22050 Hz
  var a = buf(44100, 100, function (i) { return i < 3 ? 0 : 0.5; });
  var b = buf(22050, 50, function (i, c) { return c ? -0.25 : 0.25; }, 2);
  var set = S.build(p.regions, { "s/a.wav": a, "s/b.wav": b }, { rate: 44100, audio: "studio/audio/t.wav" });
  assert.ok(set.warnings.some(function (w) { return /missing\.wav/.test(w); }));
  assert.strictEqual(set.zones, 4);
  // a.wav at 44.1 kHz as is (100 frames), b.wav resampled to 44.1 kHz (100 frames)
  assert.strictEqual(set.frames, 200);
  var lines = set.text.trim().split("\n");
  assert.strictEqual(lines[0], "2,44100,2,200,4");
  var path = lines[1].split(",").map(Number);
  assert.strictEqual(path[0], "studio/audio/t.wav".length);
  assert.strictEqual(String.fromCharCode.apply(null, path.slice(1)), "studio/audio/t.wav");
  var z = lines.slice(2).map(function (l) { return l.split(",").map(Number); });
  z.forEach(function (v) { assert.strictEqual(v.length, S.ZONE_VALUES); });
  // zone 0: starts after the lead (3 frames), pan, tune with transpose, no loop
  assert.deepStrictEqual(z[0].slice(0, 11), [48, 59, 57, 1, 80, 1, 3, 97, 0, 0, 0]);
  assert.deepStrictEqual([z[0][11], z[0][12], z[0][13], z[0][21], z[0][22]], [-1, -30, -95, 0.25, 0]);
  // zone 1: offset 4 after the lead; the loop 10..89 inclusive, from the zone's start
  assert.deepStrictEqual(z[1].slice(6, 10), [7, 93, 6, 80]);
  assert.strictEqual(z[1][22], 2);
  // zone 2: b.wav after a.wav, its envelope, sequence and group
  assert.deepStrictEqual(z[2].slice(0, 8), [60, 60, 60, 0, 127, 2, 100, 100]);
  assert.deepStrictEqual(z[2].slice(16, 21), [0.1, 0.2, 0.3, 0.4, 50]);
  assert.deepStrictEqual([z[2][26], z[2][27], z[2][28]], [3, 4, 2]);
  // zone 3: a release trigger, one-shot, random range, negative velocity tracking, no key tracking
  assert.deepStrictEqual([z[3][14], z[3][15], z[3][22], z[3][23], z[3][24], z[3][25]], [0, -40, 1, 1, 0.25, 0.75]);
  // the map numbers are the text's
  assert.strictEqual(set.map.length, 5 + 1 + path[0] + 4 * S.ZONE_VALUES);
  // the audio: interleaved stereo, a.wav on both sides, b.wav keeps its two channels
  assert.strictEqual(set.audio.length, 400);
  assert.strictEqual(set.audio[10 * 2], 0.5);
  assert.strictEqual(set.audio[10 * 2 + 1], 0.5);
  assert.ok(Math.abs(set.audio[150 * 2] - 0.25) < 0.01 && Math.abs(set.audio[150 * 2 + 1] + 0.25) < 0.01);
});

test("build: a loop outside the sample is dropped with a warning; an offset past the end drops the zone", function () {
  var p = S.parse("<region> sample=x.wav loop_mode=loop_sustain loop_start=10 loop_end=500\n<region> sample=x.wav offset=1000 key=70\n");
  var set = S.build(p.regions, { "x.wav": buf(44100, 100, function () { return 0.1; }) }, { audio: "studio/audio/x.wav" });
  assert.strictEqual(set.zones, 1);
  var z = set.text.trim().split("\n")[2].split(",").map(Number);
  assert.deepStrictEqual([z[8], z[9], z[22]], [0, 0, 0]);
  assert.ok(set.warnings.some(function (w) { return /loop outside/.test(w); }));
  assert.ok(set.warnings.some(function (w) { return /offset past/.test(w); }));
});

test("wav: a 32-bit float stereo file", function () {
  var w = S.wav(new Float32Array([0.5, -0.5, 0.25, -0.25]), 44100);
  var dv = new DataView(w.buffer);
  assert.strictEqual(String.fromCharCode(w[0], w[1], w[2], w[3]), "RIFF");
  assert.strictEqual(dv.getUint16(20, true), 3);
  assert.strictEqual(dv.getUint16(22, true), 2);
  assert.strictEqual(dv.getUint32(24, true), 44100);
  assert.strictEqual(dv.getFloat32(44 + 12, true), -0.25);
});

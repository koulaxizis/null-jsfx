// NULLState (web/runtime/null-state.js): the web runtime's saved state <-> the DPF state keys.
// The sound check against the native plugins is web/test/state_check.js (native ctest statemap_*).
// Run: node --test web/test/*.test.js
"use strict";
var test = require("node:test");
var assert = require("node:assert");
var path = require("path");
var R = require("../runtime/eel-rt.js");
var HOST = require("../runtime/null-fx.js");
var S = require("../runtime/null-state.js");

function fx(id) { require(path.join(__dirname, "../fx", id + ".js")); return globalThis.NULLFX[id]; }
function f32(a) { return a.map(Math.fround); }

test("it knows every plugin whose JSFX saves @serialize data", function () {
  var index = require("../fx/params.json").plugins;
  var ser = Object.keys(index).filter(function (id) { return index[id].jsfx && index[id].jsfx.serialize; }).sort();
  assert.deepStrictEqual(S.ids.slice().sort(), ser);
  ser.forEach(function (id) {
    var keys = (index[id].states || []).map(function (s) { return s.key || s; }).sort();
    if (keys.length) assert.deepStrictEqual(S.keys(id).sort(), keys, id + " keys");
  });
});

test("Noise Reduction: the profile as NoiseFile.hpp lays it out, and back", function () {
  var a = [1312, 1, 2, 44100, 1.5, 1, 0];
  for (var k = 0; k < 1025; k++) a.push(Math.fround(k / 1024));
  var d = S.toDpf("noise_reduction", a);
  var b = Buffer.from(d.noiseprofile, "base64");
  assert.strictEqual(b.length, 12 + 4 * 1025);
  assert.deepStrictEqual([b[0], b[1], b[2], b[3]], [1, 2, 1, 0]);
  assert.strictEqual(b.readFloatLE(4), 44100);
  assert.strictEqual(b.readFloatLE(8), 1.5);
  assert.strictEqual(b.readFloatLE(12 + 4 * 1024), 1);
  assert.strictEqual(d.noiseprofile, b.toString("base64"));
  assert.ok(!("noisefile" in d));
  assert.deepStrictEqual(S.fromDpf("noise_reduction", d), a);
  assert.strictEqual(S.toDpf("noise_reduction", a, { noisefile: "C:/room.wav" }).noisefile, "C:/room.wav");
  // nothing learnt: an empty profile, and an empty profile reads as nothing to load
  assert.deepStrictEqual(S.toDpf("noise_reduction", [1312, 1, 0, 48000, 0, 0, 0]), { noiseprofile: "" });
  assert.strictEqual(S.fromDpf("noise_reduction", { noisefile: "", noiseprofile: "" }), null);
  assert.strictEqual(S.fromDpf("noise_reduction", { noiseprofile: "AQID" }), null);
  assert.strictEqual(S.toDpf("noise_reduction", [7, 1, 2]), null);
});

test("Room Tone: the profile as RoomToneState.hpp lays it out, and back", function () {
  var a = [1312, 1, 48000, 37];
  for (var k = 0; k < 4 * 1025; k++) a.push(Math.fround((k % 97) / 7 - 3));
  var d = S.toDpf("room_tone", a), b = Buffer.from(d.roomtoneprofile, "base64");
  assert.strictEqual(b.length, 12 + 16 * 1025);
  assert.deepStrictEqual([b[0], b[1], b[2], b[3]], [1, 0, 0, 0]);
  assert.strictEqual(b.readFloatLE(4), 48000);
  assert.strictEqual(b.readFloatLE(8), 37);
  assert.deepStrictEqual(S.fromDpf("room_tone", d), a);
  assert.deepStrictEqual(S.toDpf("room_tone", [1312, 1, 48000, 0]), { roomtoneprofile: "" });
  assert.strictEqual(S.fromDpf("room_tone", { roomtoneprofile: "" }), null);
});

test("Drum Machine: pattern and song as drum_machine/Plugin.cpp writes them, and back", function () {
  var e = new HOST.Effect(fx("drum_machine"), R, { srate: 48000, blockSize: 256 });
  var a = e.getState();
  assert.strictEqual(a.length, 517);
  a[187 + 5] = 10; a[347 + 9] = 3; a[507 + 2] = 1; // Not First, four hits, x1/2 (after 4.6)
  var d = S.toDpf("drum_machine", a);
  assert.strictEqual(d.pattern.split(" ").length, 170);
  assert.strictEqual(d.song.split(" ").length, 16);
  assert.strictEqual(d.steps.split(" ").length, 330);
  assert.deepStrictEqual(S.fromDpf("drum_machine", d), a);
  // version 2 (no steps): the steps key is left out, and a state without one reads as version 2
  var v2 = S.toDpf("drum_machine", [2].concat(a.slice(1, 187)));
  assert.ok(!("steps" in v2));
  assert.deepStrictEqual(S.fromDpf("drum_machine", v2), [2].concat(a.slice(1, 187)));
  // steps out of range are held as the native decodeSteps holds them
  var bs = S.fromDpf("drum_machine", { pattern: d.pattern, song: d.song, steps: Array(331).join("99 ").trim() });
  assert.strictEqual(bs[187], 10); assert.strictEqual(bs[347], 3); assert.strictEqual(bs[516], 3);
  // version 1 (no song): the song key is left out, and a state without one reads as version 1
  var v1 = S.toDpf("drum_machine", [1].concat(a.slice(1, 171)));
  assert.ok(!("song" in v1));
  assert.deepStrictEqual(S.fromDpf("drum_machine", v1), [1].concat(a.slice(1, 171)));
  // values out of range are held as the native decode holds them
  var bad = S.fromDpf("drum_machine", { pattern: Array(171).join("9 ").trim(), song: Array(17).join("99 ").trim() });
  var top = fx("drum_machine").sliders[0].max;
  assert.strictEqual(bad[1], 5); assert.strictEqual(bad[161], 9); assert.strictEqual(bad[171], top); assert.strictEqual(bad[186], 16);
  // every Pattern option is a song section, up to the slider's last (Waltz); one past it is held there
  var w = a.slice(); w[171] = 22; w[172] = top; w[173] = top + 1;
  var dw = S.toDpf("drum_machine", w);
  assert.deepStrictEqual(dw.song.split(" ").slice(0, 3), ["22", String(top), String(top)]);
  w[173] = top;
  assert.deepStrictEqual(S.fromDpf("drum_machine", dw), w);
  assert.strictEqual(S.fromDpf("drum_machine", { pattern: "1 2 3" }), null);
});

test("Spectral Edit: the native edits text (%.17g) reads as the JSFX's @serialize numbers", function () {
  // the pair native/plugins/spectral_edit/compare_args.txt gives the JSFX and the CLAP
  var jsfx = [1313, 1, 2, 1, 0, 1, 0.5, 200, 2000, -18, 2, 0.25, 2, 0.75, 4000, 12000, 6];
  var clap = "1 1.5 200 2000 -18;2.25 2.75 4000 12000 6;";
  assert.deepStrictEqual(S.fromDpf("spectral_edit", { edits: clap }), jsfx);
  assert.strictEqual(S.toDpf("spectral_edit", jsfx).edits, clap);
  assert.deepStrictEqual(S.fromDpf("spectral_edit", { edits: "1.0000000000000000 2.5 100 200 -6;" }), f32([1313, 1, 1, 1, 0, 2, 0.5, 100, 200, -6]));
  assert.deepStrictEqual(S.fromDpf("spectral_edit", { edits: "" }), [1313, 1, 0]);
  assert.deepStrictEqual(S.fromDpf("spectral_edit", { edits: "1 2 3;" }), [1313, 1, 0]);
});

test("Riff: the edited pattern, the JSFX's @serialize numbers and the native text", function () {
  // the pair native/plugins/riff/compare_args.txt gives the JSFX and the CLAP
  var args = require("fs").readFileSync(require("path").join(__dirname, "../../native/plugins/riff/compare_args.txt"), "utf8");
  var jsfx = args.match(/--jsfx-state ([^ ]+)/)[1].split(",").map(Number);
  var clap = args.match(/"pattern=([^"]+)"/)[1];
  assert.strictEqual(jsfx.length, 163);
  assert.strictEqual(S.toDpf("riff", jsfx).pattern, clap);
  assert.deepStrictEqual(S.fromDpf("riff", { pattern: clap }), jsfx);
  // nothing edited, a wrong version or too few numbers
  assert.deepStrictEqual(S.fromDpf("riff", { pattern: "" }).slice(0, 3), [1314, 1, 0]);
  assert.strictEqual(S.fromDpf("riff", { pattern: "2 1" }), null);
  assert.strictEqual(S.toDpf("riff", [1313, 1, 0]), null);
  // values out of range are held as the native decode holds them
  var bad = S.fromDpf("riff", { pattern: "1 1 " + Array(161).join("5000 ").trim() });
  assert.strictEqual(bad[3], 1); assert.strictEqual(bad[35], 63); assert.strictEqual(bad[67], 1000); assert.strictEqual(bad[162], 1);
});

test("Sampler: the dropped file's path, byte by byte as the JSFX saves it, and back", function () {
  var path = "C:/Ήχοι/kick 1.wav", bytes = Array.from(Buffer.from(path, "utf8"));
  var a = [7351, 1, bytes.length].concat(bytes);
  assert.deepStrictEqual(S.toDpf("sampler", a), { sample: path });
  assert.deepStrictEqual(S.fromDpf("sampler", { sample: path }), a);
  assert.deepStrictEqual(S.fromDpf("sampler", { sample: "" }), [7351, 1, 0]);
  assert.strictEqual(S.toDpf("sampler", [7351, 1, 0]), null);
  var e = new HOST.Effect(fx("sampler"), R, { srate: 48000, blockSize: 256 });
  e.setState(a);
  assert.deepStrictEqual(e.getState(), a);
});

test("a state set through fromDpf(toDpf()) sounds like the state itself (web, tolerance 0)", function () {
  var sr = 48000, n = sr, id = "noise_reduction", FX = fx(id);
  var x = [new Float64Array(n), new Float64Array(n)], s = 1;
  for (var i = 0; i < n; i++) { s = s * 16807 % 2147483647; x[0][i] = (s / 2147483647 - 0.5) * 0.1; x[1][i] = x[0][i] * 0.7; }
  function run(e) {
    var o = [new Float64Array(n), new Float64Array(n)];
    for (var p = 0; p < n; p += 256) e.process([x[0].subarray(p, p + 256), x[1].subarray(p, p + 256)], [o[0].subarray(p, p + 256), o[1].subarray(p, p + 256)], 256, 2);
    return o;
  }
  var learn = new HOST.Effect(FX, R, { srate: sr, blockSize: 256, playing: true, sliders: { 1: 1 } });
  run(learn); learn.setSlider(1, 0);
  var st = learn.getState();
  assert.ok(st.length > 7 && st[2] === 2, "Learn left a profile");
  var a = new HOST.Effect(FX, R, { srate: sr, blockSize: 256, playing: true, state: st });
  var b = new HOST.Effect(FX, R, { srate: sr, blockSize: 256, playing: true });
  b.setState(S.fromDpf(id, S.toDpf(id, st)));
  a.setState(st);
  var ya = run(a), yb = run(b);
  assert.deepStrictEqual(Array.from(yb[0]), Array.from(ya[0]));
  assert.deepStrictEqual(Array.from(yb[1]), Array.from(ya[1]));
});

test("unknown plugins and empty input give null", function () {
  assert.strictEqual(S.toDpf("glue_comp", [1, 2]), null);
  assert.strictEqual(S.fromDpf("glue_comp", {}), null);
  assert.strictEqual(S.fromDpf("noise_reduction", null), null);
  assert.strictEqual(S.toDpf("room_tone", null), null);
  assert.strictEqual(S.keys("glue_comp"), null);
});

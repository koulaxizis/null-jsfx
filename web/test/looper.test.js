// The Looper in the web runtime (orOS Studio and its Pocket): a loop recorded, closed and played
// with Mode changes and with MIDI notes, at the samples the JSFX acts on, the transport keeping
// the loop, and the Pocket Kits file (web/kits/pocket_kits.json) loading in the runtime. The null
// test compares the effect with ysfx at fixed settings; tests/looper_test.cpp does the JSFX,
// the GFX and the native DSP with changes.
// Run: node --test web/test/*.test.js
"use strict";
var test = require("node:test");
var assert = require("node:assert");
var path = require("path");
var R = require("../runtime/eel-rt.js");
var HOST = require("../runtime/null-fx.js");

var FXDIR = path.join(__dirname, "../fx");
function fx(id) { require(path.join(FXDIR, id + ".js")); return globalThis.NULLFX[id]; }

function noise(n, seed) {
  var out = new Float64Array(n), s = seed >>> 0;
  for (var i = 0; i < n; i++) { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; out[i] = (s / 4294967296 - 0.5) * 0.5; }
  return out;
}

var B = 256;
// runs blocks of B; at(blockStart) may set sliders, the time or return the block's MIDI
function run(e, x, n, at, after) {
  var y = [new Float64Array(n), new Float64Array(n)];
  for (var o = 0; o < n; o += B) {
    var midi = at ? at(o) : null;
    e.process([x[0].subarray(o, o + B), x[1].subarray(o, o + B)], [y[0].subarray(o, o + B), y[1].subarray(o, o + B)], B, 2, midi || undefined);
    if (after) after(o);
  }
  return y;
}

test("Looper: Record then Play gives back the recorded audio, pass after pass", function () {
  var sr = 48000, n = 120 * B, e = new HOST.Effect(fx("looper"), R, { srate: sr, blockSize: B, sliders: { 5: -60, 8: 0 } });
  var x = [noise(n, 1), noise(n, 2)], r0 = 10 * B, r1 = 40 * B, L = r1 - r0;
  var y = run(e, x, n, function (o) {
    if (o === r0) e.setSlider(1, 1);
    if (o === r1) e.setSlider(1, 3);
  });
  for (var k = 0; k < 2 * L && r1 + k < n; k++) {
    assert.strictEqual(y[0][r1 + k], x[0][r0 + (k % L)]);
    assert.strictEqual(y[1][r1 + k], x[1][r0 + (k % L)]);
  }
  for (var j = 0; j < r1; j++) assert.strictEqual(y[0][j], 0, "Record with Dry off is silent");
});

test("Looper: MIDI notes C1 and E1 start and close a loop at their samples", function () {
  var sr = 44100, n = 100 * B, e = new HOST.Effect(fx("looper"), R, { srate: sr, blockSize: B, sliders: { 5: -60, 8: 0, 9: 1 } });
  var x = [noise(n, 3), noise(n, 4)], r0 = 5 * B + 17, r1 = 30 * B + 200, L = r1 - r0;
  var y = run(e, x, n, function (o) {
    var m = [];
    if (r0 >= o && r0 < o + B) m.push([r0 - o, 0x90, 36, 100]);
    if (r1 >= o && r1 < o + B) m.push([r1 - o, 0x90, 40, 100]);
    return m.length ? m : null;
  });
  for (var k = 0; k < L && r1 + k < n; k++) assert.strictEqual(y[0][r1 + k], x[0][r0 + k]);
});

test("Looper: a transport start keeps the loop and plays it from the beginning", function () {
  var sr = 48000, n = 120 * B, e = new HOST.Effect(fx("looper"), R, { srate: sr, blockSize: B, sliders: { 5: -60, 8: 0 } });
  var x = [noise(n, 5), noise(n, 6)], r0 = 4 * B, r1 = 34 * B, play = 51 * B, L = r1 - r0;
  var y = run(e, x, n, function (o) {
    if (o === r0) e.setSlider(1, 1);
    if (o === r1) e.setSlider(1, 3);
    if (o === play) e.setTime({ playing: true, tempo: 120 });
  });
  for (var k = 0; k < L && play + k < n; k++) assert.strictEqual(y[0][play + k], x[0][r0 + k]);
});

test("Pocket Kits: every track of every kit loads and plays in the runtime", function () {
  var kits = require("../kits/pocket_kits.json").kits;
  assert.strictEqual(kits.length, 6);
  kits.forEach(function (kit) {
    assert.strictEqual(kit.tracks.length, 2);
    kit.tracks.forEach(function (t) {
      // each plugin gets the audio and the MIDI the one before it sent (MIDI effects into the
      // instrument), the first a held C major chord's root
      var n = 4 * 48000, sig = [new Float64Array(n), new Float64Array(n)], q = { 0: [[0, 0x90, 60, 100]] };
      t.chain.forEach(function (f) {
        var FX = fx(f.id), sl = {}, next = {};
        for (var k in f.sliders) sl[k] = f.sliders[k];
        var e = new HOST.Effect(FX, R, { srate: 48000, blockSize: B, sliders: sl, playing: true });
        var y = run(e, sig, n, function (o) {
          e.setTime({ playing: true, tempo: kit.tempo, position: o / 48000, beat: o / 48000 * kit.tempo / 60,
                      num: kit.signature[0], denom: kit.signature[1] });
          return q[o] || null;
        }, function (o) { next[o] = e.midiOut.slice(); });
        for (var j = 0; j < n; j++) assert.ok(isFinite(y[0][j]) && isFinite(y[1][j]), kit.id + " " + f.id + " finite");
        sig = y;
        q = next;
      });
      var e2 = 0;
      for (var j = 0; j < n; j++) e2 += sig[0][j] * sig[0][j];
      assert.ok(e2 > 0, kit.id + " " + t.name + " makes sound");
    });
  });
});

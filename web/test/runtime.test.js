// Checks of the web runtime that the null test (ysfx vs JS) cannot cover: files handed over
// by the page, the @gfx interface driving a slider, and memory edge cases.
// Run: node --test web/test/*.test.js
"use strict";
var test = require("node:test");
var assert = require("node:assert");
var path = require("path");
var R = require("../runtime/eel-rt.js");
var HOST = require("../runtime/null-fx.js");
var GFX = require("../runtime/null-gfx.js");

var FXDIR = path.join(__dirname, "../fx");
function fx(id) { require(path.join(FXDIR, id + ".js")); return globalThis.NULLFX[id]; }

function noise(n, seed) {
  var out = new Float64Array(n), s = seed >>> 0;
  for (var i = 0; i < n; i++) { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; out[i] = (s / 4294967296 - 0.5) * 0.5; }
  return out;
}

function run(e, ins, n) {
  var outs = [new Float64Array(n), new Float64Array(n)];
  for (var o = 0; o < n; o += 256) {
    var c = Math.min(256, n - o);
    e.process([ins[0].subarray(o, o + c), ins[1].subarray(o, o + c)], [outs[0].subarray(o, o + c), outs[1].subarray(o, o + c)], c, 2);
  }
  return outs;
}

test("Convolution reads an IR file handed over by the page", function () {
  var sr = 48000, n = sr, FX = fx("convolution");
  // IR: one impulse, so the wet signal is the input delayed by the effect's latency
  var ir = new Float64Array(4800); ir[0] = 1;
  var e = new HOST.Effect(FX, R, { srate: sr, blockSize: 256, playing: true,
    sliders: { 1: 5, 2: 1, 5: 20, 6: 20000, 7: 100, 8: 0 },
    files: { slider2: { channels: 1, srate: sr, data: ir } } });
  var read = 0, fileMem = e.H.fileMem;
  e.H.fileMem = function () { var r = fileMem.apply(this, arguments); read += r; return r; };
  var x = [noise(n, 1), noise(n, 2)];
  var y = run(e, x, n), d = e.pdc();
  assert.strictEqual(d, 1024);
  assert.strictEqual(read, 4800, "the whole IR was read");
  // wet = input delayed, apart from the 20 Hz low cut and 20 kHz high cut that stay in the
  // wet path (about 1% of white noise's energy)
  var peak = 0;
  for (var j = 0; j < n; j++) peak = Math.max(peak, Math.abs(y[0][j]));
  assert.ok(peak > 0, "the wet path is not silent");
  {
    var err = 0, ref = 0;
    for (var i = sr / 10; i < n; i++) { var t = x[0][i - d]; err += (y[0][i] - t) * (y[0][i] - t); ref += t * t; }
    assert.ok(err / ref < 0.03, "wet = input delayed (relative error " + (err / ref) + ")");
  }
});

// 4.2: Noise Reduction learns its profile from a noise file handed over by the page (slider10,
// "Noise File", with slider11 "Use Noise File" On) and saves it with @serialize
function roomTone(n, ch, seed) {
  // 16-bit values (k / 32768), as a WAV file is read; a low-passed noise per channel
  var d = new Float64Array(n * ch), s = seed, lp = [0, 0];
  for (var i = 0; i < n; i++)
    for (var c = 0; c < ch; c++) {
      s = (s * 16807) % 2147483647;
      var x = s / 2147483647 * 2 - 1;
      lp[c] = lp[c] * 0.9 + x * 0.1;
      d[i * ch + c] = Math.round((0.06 * lp[c] + 0.004 * x) * 32767) / 32768;
    }
  return d;
}

test("Noise Reduction: the profile from a Noise File is Learn's, and comes back from the saved state", function () {
  var FX = fx("noise_reduction"), sr = 48000, n = 3 * sr, BLK = 256;
  assert.ok(FX.serialize && FX.usesFile);
  var file = { channels: 2, srate: sr, data: roomTone(n, 2, 4242) };
  var room = [new Float64Array(n), new Float64Array(n)];
  for (var i = 0; i < n; i++) { room[0][i] = file.data[2 * i]; room[1][i] = file.data[2 * i + 1]; }
  // the file, Use Noise File On
  var a = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK, sliders: { 11: 1 }, files: { slider10: file } });
  var ya = run(a, room, n);
  var sa = a.getState();
  assert.deepStrictEqual(sa.slice(0, 3), [1312, 1, 1], "mark, version, source: the file");
  assert.strictEqual(sa[3], sr);
  assert.strictEqual(sa.length, 7 + 1025);
  // Learn while the same file plays from its first sample gives exactly the same profile
  var l = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK, sliders: { 1: 1 } });
  run(l, room, n);
  l.setSlider(1, 0);
  run(l, [new Float64Array(BLK), new Float64Array(BLK)], BLK);
  var sl = l.getState();
  assert.strictEqual(sl[2], 2, "source: Learn");
  assert.deepStrictEqual(sl.slice(7), sa.slice(7), "the file's profile is Learn's");
  // the profile works: the room tone comes down against the same render without it
  var off = run(new HOST.Effect(FX, R, { srate: sr, blockSize: BLK }), room, n);
  var e1 = 0, e0 = 0;
  for (var j = sr; j < n; j++) { e1 += ya[0][j] * ya[0][j]; e0 += off[0][j] * off[0][j]; }
  assert.ok(e1 < 0.25 * e0, "the room tone comes down by more than 6 dB (" + (10 * Math.log10(e1 / e0)).toFixed(1) + " dB)");
  // saved state without the file: the same profile, the same sound
  var b = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK, sliders: { 11: 1 } });
  b.setState(sa);
  var yb = run(b, room, n);
  var c = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK, sliders: { 11: 1 }, files: { slider10: file } });
  c.setState(sa);
  var yc = run(c, room, n), d = 0;
  for (var k = 0; k < n; k++) d = Math.max(d, Math.abs(yb[0][k] - yc[0][k]), Math.abs(yb[1][k] - yc[1][k]));
  assert.strictEqual(d, 0, "with and without the file, a saved profile sounds the same");
  assert.deepStrictEqual(b.getState(), sa);
  // at another rate the saved profile is mapped by frequency (no file) or read again (file)
  var m = new HOST.Effect(FX, R, { srate: 44100, blockSize: BLK, sliders: { 11: 1 } });
  m.setState(sa);
  run(m, room, BLK);
  var sm = m.getState();
  assert.strictEqual(sm[2], 1);
  assert.strictEqual(sm[3], 44100);
  // Use Noise File Off empties the profile
  a.setSlider(11, 0);
  run(a, room, BLK);
  assert.strictEqual(a.getState()[2], 0, "Off: no profile");
  assert.strictEqual(a.getState().length, 7);
  // an older state (no @serialize data) changes nothing
  var o = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK });
  o.setState([]);
  assert.strictEqual(o.getState()[2], 0);
});

// 4.3: Room Tone saves its learnt profile with @serialize (mark, version, sample rate, frames,
// then 4 x 1025 sums); a fresh effect loaded with it fills the same, also at another rate
test("Room Tone: the learnt profile comes back from the saved state", function () {
  var FX = fx("room_tone"), sr = 48000, n = 2 * sr, BLK = 256;
  assert.ok(FX.serialize);
  var d = roomTone(n, 2, 777), room = [new Float64Array(n), new Float64Array(n)];
  for (var i = 0; i < n; i++) { room[0][i] = d[2 * i]; room[1][i] = d[2 * i + 1]; }
  var silent = [new Float64Array(n), new Float64Array(n)];
  var a = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK, sliders: { 1: 1 } });
  run(a, room, n);
  a.setSlider(1, 0);
  run(a, [new Float64Array(BLK), new Float64Array(BLK)], BLK);
  var sa = a.getState();
  assert.deepStrictEqual(sa.slice(0, 3), [1312, 1, sr], "mark, version, sample rate");
  assert.ok(sa[3] > 100, "frames learnt");
  assert.strictEqual(sa.length, 4 + 4 * 1025);
  // the bed alone (Constant bed, Fill only): the saved profile sounds as the learnt one
  var bed = { 1: 0, 6: 1, 7: 1 };
  var b = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK, sliders: bed });
  b.setState(sa);
  assert.deepStrictEqual(b.getState(), sa, "the reloaded effect saves the same state");
  var yb = run(b, silent, n), e = 0, eRoom = 0;
  for (var j = sr / 2; j < n; j++) { e += yb[0][j] * yb[0][j]; eRoom += room[0][j] * room[0][j]; }
  assert.ok(Math.abs(10 * Math.log10(e / eRoom)) < 1, "the fill has the room tone's level (" + (10 * Math.log10(e / eRoom)).toFixed(2) + " dB)");
  // at another rate: mapped by frequency, the same level
  var m = new HOST.Effect(FX, R, { srate: 44100, blockSize: BLK, sliders: bed });
  m.setState(sa);
  var ym = run(m, silent, n), em = 0;
  for (var k = 44100 / 2; k < n; k++) em += ym[0][k] * ym[0][k];
  em *= (n - sr / 2) / (n - 44100 / 2);
  assert.strictEqual(m.getState()[2], 44100);
  assert.ok(Math.abs(10 * Math.log10(em / e)) < 0.5, "mapped: the same level (" + (10 * Math.log10(em / e)).toFixed(2) + " dB)");
  // an older state (no @serialize data) changes nothing: no profile, no fill
  var o = new HOST.Effect(FX, R, { srate: sr, blockSize: BLK, sliders: bed });
  o.setState([]);
  assert.strictEqual(o.getState()[3], 0);
  var yo = run(o, silent, BLK * 8);
  for (var q = 0; q < BLK * 8; q++) assert.strictEqual(yo[0][q], 0);
});

// a canvas stand-in: records nothing, measures text as 7 px per character
function fakeCanvas() {
  var handlers = {};
  var ctx = {
    measureText: function (s) { return { width: s.length * 7, fontBoundingBoxAscent: 97, fontBoundingBoxDescent: 24 }; },
    setTransform: function () {}, fillRect: function () {}, strokeRect: function () {}, beginPath: function () {},
    moveTo: function () {}, lineTo: function () {}, arcTo: function () {}, arc: function () {}, closePath: function () {},
    stroke: function () {}, fill: function () {}, fillText: function () {}, createLinearGradient: function () { return { addColorStop: function () {} }; }
  };
  return {
    width: 0, height: 0, clientWidth: 360, clientHeight: 240, style: {},
    getContext: function () { return ctx; },
    addEventListener: function (k, f) { handlers[k] = f; }, removeEventListener: function (k) { delete handlers[k]; },
    getBoundingClientRect: function () { return { left: 0, top: 0 }; },
    setPointerCapture: function () {},
    fire: function (k, e) { e.preventDefault = function () {}; handlers[k](e); }
  };
}

test("Drum Kit plays a tiny kit handed over with setFiles, silent before it", function () {
  var sr = 44100, FX = fx("drum_kit");
  assert.strictEqual(FX.filenames["0"], "null_jsfx_kits/unruly-sticks.flac");
  assert.strictEqual(FX.filenames["32"], "null_jsfx_kits/unruly-sticks.txt");
  // a kick zone on key 36 (all velocities): 100 frames of a constant 0.5 on both channels
  var map = HOST.parseNumbers("1\n44100\n2\n100\n1\n36,36,36,1,127,1,0,100,0,0,0\n");
  assert.deepStrictEqual(Array.from(map.subarray(0, 6)), [1, 44100, 2, 100, 1, 36]);
  var hits = new Float64Array(200).fill(0.5);
  var e = new HOST.Effect(FX, R, { srate: sr, blockSize: 64, playing: true, sliders: { 3: 0 } });
  function hit() {
    var outs = [];
    for (var c = 0; c < 8; c++) outs.push(new Float64Array(64));
    e.process([], outs, 64, 0, [[0, 0x90, 36, 100]]);
    return outs[0][10];
  }
  assert.strictEqual(hit(), 0, "no kit yet: silent");
  e.setFiles({ 0: { channels: 2, srate: 44100, data: hits }, 32: { channels: 0, srate: 0, data: map } });
  // centre pan: 0.5 * sqrt(2) * cos(pi / 4), Velocity 0%: full level
  assert.ok(Math.abs(hit() - 0.5) < 1e-12, "the kit plays after setFiles");
});

test("Sample Keys plays a tiny instrument a fifth up from its root, and the pedal holds it", function () {
  var sr = 44100, FX = fx("sample_keys");
  assert.strictEqual(FX.filenames["0"], "null_jsfx_keys/concert-grand.flac");
  assert.strictEqual(FX.filenames["32"], "null_jsfx_keys/concert-grand.txt");
  // one zone over every key, root 60: 20000 frames of a constant 0.5 on both channels
  var map = HOST.parseNumbers("1\n44100\n2\n20000\n1\n0,127,60,1,127,1,0,20000,0,0,0\n");
  var notes = new Float64Array(40000).fill(0.5);
  // Velocity 0 %, Volume 0 dB, Release 10 ms
  var e = new HOST.Effect(FX, R, { srate: sr, blockSize: 64, playing: true, sliders: { 2: 0, 3: 0, 7: 10 } });
  function block(midi) {
    var outs = [new Float64Array(64), new Float64Array(64)];
    e.process([], outs, 64, 0, midi || []);
    return outs[0][63];
  }
  assert.strictEqual(block([[0, 0x90, 67, 100]]), 0, "no instrument yet: silent");
  e.setFiles({ 0: { channels: 2, srate: 44100, data: notes }, 32: { channels: 0, srate: 0, data: map } });
  assert.ok(Math.abs(block([[0, 0x90, 67, 100]]) - 0.5) < 1e-12, "the instrument plays after setFiles");
  // the pedal down, the key let go: the note holds
  block([[0, 0xB0, 64, 127], [1, 0x80, 67, 0]]);
  assert.ok(Math.abs(block() - 0.5) < 1e-12, "held by the pedal");
  // the pedal up: the note fades out over the 10 ms release
  for (var i = 0; i < 20; i++) block(i ? [] : [[0, 0xB0, 64, 0]]);
  assert.ok(Math.abs(block()) < 1e-3, "released after the pedal lifts");
});

test("dragging the slider in a GFX interface moves slider1 and tells the page", function () {
  globalThis.NULLRT = R; globalThis.NULLFXHost = HOST;
  var FX = fx("tilt"), cv = fakeCanvas(), got = [];
  var view = new GFX.View(FX, cv, { srate: 48000, sliders: { 1: 0 }, onSlider: function (i, v) { got.push([i, v]); } });
  view.draw();
  // the One Slider track runs from design x 74 to 286 at y 210 (360 x 240 design, scale 1)
  cv.fire("pointerdown", { clientX: 180, clientY: 210, button: 0 }); view.draw();
  cv.fire("pointermove", { clientX: 240, clientY: 210, button: 0 }); view.draw();
  cv.fire("pointerup", { clientX: 240, clientY: 210, button: 0 }); view.draw();
  assert.ok(got.length > 0, "onSlider called");
  var last = got[got.length - 1];
  assert.strictEqual(last[0], 1);
  assert.ok(last[1] > 40 && last[1] <= 100, "slider1 moved right: " + last[1]);
  assert.strictEqual(view.fx.inst.getSlider(1), last[1]);
  // the mirror re-ran @slider: tilt's high-shelf gain follows the new value
  assert.ok(Math.abs(view.fx.inst.getVar("g_high") - Math.pow(10, last[1] / 100 * 6 / 20)) < 1e-12);
  view.destroy();
});

test("the wheel steps the slider by one", function () {
  var FX = fx("tilt"), cv = fakeCanvas(), got = [];
  var view = new GFX.View(FX, cv, { srate: 48000, sliders: { 1: 10 }, onSlider: function (i, v) { got.push(v); } });
  view.draw();
  cv.fire("pointermove", { clientX: 180, clientY: 210 });
  cv.fire("wheel", { clientX: 180, clientY: 210, deltaY: -100 });
  view.draw();
  assert.deepStrictEqual(got, [11]);
});

test("the preset box in the GFX header steps through and lists the factory presets", function () {
  var FX = fx("tilt"), cv = fakeCanvas(), got = [];
  var view = new GFX.View(FX, cv, { srate: 48000, sliders: { 1: 0 }, onSlider: function (i, v) { got.push(v); } });
  function click(x, y) {
    cv.fire("pointermove", { clientX: x, clientY: y, button: 0 });
    cv.fire("pointerdown", { clientX: x, clientY: y, button: 0 }); view.draw();
    cv.fire("pointerup", { clientX: x, clientY: y, button: 0 }); view.draw(); view.draw();
  }
  view.draw(); view.draw();
  // the box spans design x 196..346, y 21..37 (360 x 240 design, scale 1); arrows 22 wide
  click(335, 29);  // next: Default -> "Vintage Dark" (-70)
  assert.strictEqual(view.fx.inst.getSlider(1), -70);
  click(205, 29);  // previous: back to Default (0)
  assert.strictEqual(view.fx.inst.getSlider(1), 0);
  click(270, 29);  // the name opens the list; rows of 15 from y 44
  click(250, 44 + 3 * 15 + 7);  // fourth preset, "Mastering Dark Nudge" (-15)
  assert.strictEqual(view.fx.inst.getSlider(1), -15);
  assert.deepStrictEqual(got, [-70, 0, -15]);
  view.destroy();
});

test("str_getchar / str_setchar keep doubles and unsigned shorts like EEL2", function () {
  var S = new R.Strings([]), h = 90001;
  S.put(h, "");
  S.setchar(h, 0, 0.1, 100); S.setchar(h, 8, -1234.5678, 100);        // 'd'
  S.setchar(h, 16, 300, 0x7573); S.setchar(h, 18, 70000, 0x7573);      // 'us' (70000 wraps)
  assert.strictEqual(S.len(h), 20);
  assert.strictEqual(S.getchar(h, 0, 100), 0.1);
  assert.strictEqual(S.getchar(h, 8, 100), -1234.5678);
  assert.strictEqual(S.getchar(h, 16, 0x7573), 300);
  assert.strictEqual(S.getchar(h, 18, 0x7573), 70000 - 65536);
  assert.strictEqual(S.getchar(h, 16, 0x73), 300);                    // 's', signed
  S.setchar(h, 0, -1, 0x63);                                          // 'c' in place
  assert.strictEqual(S.getchar(h, 0, 0x63), -1);
  assert.strictEqual(S.getchar(h, 0), 255);
  assert.strictEqual(S.getchar(h, 14, 100), 0, "a read past the end gives 0");
});

test("undo, redo and A/B in the GFX header", function () {
  var FX = fx("tilt"), cv = fakeCanvas(), got = [];
  var view = new GFX.View(FX, cv, { srate: 48000, sliders: { 1: 0 }, onSlider: function (i, v) { got.push(v); } });
  function click(x, y) {
    cv.fire("pointermove", { clientX: x, clientY: y, button: 0 });
    cv.fire("pointerdown", { clientX: x, clientY: y, button: 0 }); view.draw();
    cv.fire("pointerup", { clientX: x, clientY: y, button: 0 }); view.draw(); view.draw();
  }
  function wheel(d) {
    cv.fire("pointermove", { clientX: 180, clientY: 210 });
    cv.fire("wheel", { clientX: 180, clientY: 210, deltaY: d }); view.draw(); view.draw();
  }
  var sl = function () { return view.fx.inst.getSlider(1); };
  view.draw(); view.draw();
  // a drag is one step
  cv.fire("pointerdown", { clientX: 180, clientY: 210, button: 0 }); view.draw();
  cv.fire("pointermove", { clientX: 200, clientY: 210, button: 0 }); view.draw();
  cv.fire("pointermove", { clientX: 240, clientY: 210, button: 0 }); view.draw();
  cv.fire("pointerup", { clientX: 240, clientY: 210, button: 0 }); view.draw(); view.draw();
  var v1 = sl();
  assert.ok(v1 > 40, "dragged to " + v1);
  // the buttons: undo 129..143, redo 145..159, A 165..179, B 181..195, copy 197..217, y 9.5..20.5
  click(136, 15);
  assert.strictEqual(sl(), 0, "undo");
  click(152, 15);
  assert.strictEqual(sl(), v1, "redo");
  click(188, 15);                    // B starts as a copy of A
  assert.strictEqual(sl(), v1);
  wheel(-100);
  assert.strictEqual(sl(), v1 + 1);
  click(172, 15);                    // back to A
  assert.strictEqual(sl(), v1);
  click(188, 15);                    // and to B
  assert.strictEqual(sl(), v1 + 1);
  click(136, 15);                    // undo the switch to B
  assert.strictEqual(sl(), v1);
  assert.strictEqual(got[got.length - 1], v1, "the page heard every change");
  view.destroy();
});

test("freembuf(0) clears block 0 without detaching it", function () {
  var m = R.memory(), b0 = m.b[0];
  m.w(5, 3); m.w(70000, 4);
  m.free(0);
  assert.strictEqual(m.b[0], b0);
  assert.strictEqual(m.r(5), 0);
  assert.strictEqual(m.r(70000), 0);
  m.w(5, 2);
  assert.strictEqual(b0[5], 2);
});

test("memory reads and writes outside the 8M slots share one scratch slot", function () {
  var m = R.memory();
  m.w(m.i(-5), 7);
  assert.strictEqual(m.r(-5), 7);
  assert.strictEqual(m.r(9e6), 7);
});

test("options:maxmem raises the memory to 32M slots, as in EEL2", function () {
  var m = R.memory(33554432);
  m.w(m.i(9e6), 5);
  assert.strictEqual(m.r(9e6), 5);
  assert.strictEqual(m.scratch, 0);
  m.w(m.i(33554432), 6); // past the end: the scratch slot
  assert.strictEqual(m.r(4e7), 6);
  m.set(33554430, 1, 10); // clipped at the end
  assert.strictEqual(m.r(33554431), 1);
  // the translated effects ask for it from their header
  assert.ok(/R\.memory\(33554432\)/.test(fx("slicer").create.toString()));
  assert.ok(/R\.memory\(\)/.test(fx("tilt").create.toString()));
});

// ---- transport start: @init runs again only where the effect did not set ext_noinit ---------

test("ext_noinit: a Delay starts fresh at Play, a Loudness Meter goes on", function () {
  // REAPER resets the VST3/CLAP at Play, seek and render, and runs @init of a JSFX without
  // ext_noinit then (measured in REAPER 7.86, 2026-12-21, Bible II.1); Delay no longer sets it
  var sr = 48000, n = sr / 2;
  var d = new HOST.Effect(fx("delay"), R, { srate: sr, blockSize: 256, sliders: { 1: 250, 3: 100 } });
  var x = [new Float64Array(n), new Float64Array(n)];
  x[0][0] = x[1][0] = 1;
  d.setTime({ tempo: 120, playing: false });
  run(d, x, 256);                            // the impulse goes in with the transport stopped
  d.setTime({ tempo: 120, playing: true, position: 0, beat: 0 });
  assert.strictEqual(d.mustInit, true);
  var y = run(d, [x[0].subarray(256), x[1].subarray(256)], n - 256), peak = 0;
  for (var i = 0; i < y[0].length; i++) peak = Math.max(peak, Math.abs(y[0][i]), Math.abs(y[1][i]));
  assert.strictEqual(peak, 0, "no echo of the impulse from before Play");
  assert.ok(!d.inst.getHost("ext_noinit"));
  // an effect that keeps its state through Play (a running measurement) still sets it
  var e = new HOST.Effect(fx("loudness_meter"), R, { srate: sr, blockSize: 256 });
  e.setTime({ tempo: 120, playing: false });
  e.setTime({ tempo: 120, playing: true });
  assert.strictEqual(e.inst.getHost("ext_noinit"), 1);
  assert.ok(!e.mustInit);
});

// ---- instruments: MIDI, transport, @serialize, the interface's shared state ----------------

// runs an instrument like the worklet does: events from a Sched, block by block
function play(e, sched, sr, n, t0) {
  var out = [new Float64Array(n), new Float64Array(n)], BLK = 128, T = { playing: false, position: 0 };
  for (var o = 0; o < n; o += BLK) {
    var c = Math.min(BLK, n - o), due = sched.block(t0 + o / sr, c, sr);
    if (due.time) T = { playing: due.time.playing, position: due.time.position };
    e.setTime({ tempo: 120, playing: T.playing, position: T.position, beat: T.position * 2 });
    e.process([], [out[0].subarray(o, o + c), out[1].subarray(o, o + c)], c, 0, due.midi);
    if (T.playing) T.position += c / sr;
  }
  return out;
}
function firstSound(y) { for (var i = 0; i < y[0].length; i++) if (y[0][i] !== 0 || y[1][i] !== 0) return i; return -1; }

test("Sched hands MIDI and transport changes over at their samples", function () {
  var s = new HOST.Sched(), sr = 48000;
  s.addMidi([[1.0 + 300 / sr, 0x90, 36, 100], [0.5, 0x90, 38, 90], [1.0 + 10 / sr, 0x80, 36, 0]]);
  s.addTime({ at: 1.0 + 64 / sr, playing: true, position: 2 });
  var b = s.block(1.0, 128, sr);
  assert.deepStrictEqual(b.midi, [[0, 0x90, 38, 90], [10, 0x80, 36, 0]], "late events play at the first sample, in time order");
  assert.ok(Math.abs(b.time.position - (2 - 64 / sr)) < 1e-12, "the position is moved back to the block's start");
  assert.strictEqual(b.time.playing, true);
  b = s.block(1.0 + 128 / sr, 128, sr);
  assert.strictEqual(b.midi, null);
  b = s.block(1.0 + 256 / sr, 128, sr);
  assert.deepStrictEqual(b.midi, [[44, 0x90, 36, 100]]);
});

test("Drum Machine: a MIDI note sounds from its sample on, the pattern starts with the transport", function () {
  var FX = fx("drum_machine"), sr = 48000, s = new HOST.Sched();
  assert.ok(FX.usesMidi && FX.serialize && FX.inPins.length === 0);
  // Pattern Off: only MIDI
  var e = new HOST.Effect(FX, R, { srate: sr, blockSize: 128, sliders: { 1: 0 } });
  s.addMidi([[300 / sr, 0x99, 36, 127]]);
  var y = play(e, s, sr, 4800, 0);
  assert.strictEqual(firstSound(y), 300, "the kick starts at the note's sample");
  // House (the default) plays the kick on step 1 when the transport starts there
  e = new HOST.Effect(FX, R, { srate: sr, blockSize: 128 });
  s = new HOST.Sched();
  s.addTime({ at: 1000 / sr, playing: true, position: 0 });
  y = play(e, s, sr, 9600, 0);
  assert.strictEqual(firstSound(y), 1000, "step 1 at the transport start");
});

test("Drum Machine: the User pattern goes through @serialize", function () {
  var FX = fx("drum_machine"), sr = 48000;
  var a = new HOST.Effect(FX, R, { srate: sr });
  var st = a.getState();
  assert.strictEqual(st.length, 517, "version, then 170 values, the song's 16, then 330 step conditions, ratchets and speeds");
  assert.strictEqual(st[0], 3, "version 3 (after 4.6)");
  assert.ok(st.slice(187).every(function (v) { return v === 0; }), "every step Always, 1 hit, every track x1");
  assert.deepStrictEqual(st.slice(1, 17), [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0], "the basic beat's kick");
  assert.deepStrictEqual(st.slice(171, 173).concat(st.slice(179, 181)), [2, 6, 3, 1], "the song: House for 3 bars, Breakbeat for 1");
  st[1 + 3] = 2;                 // an accent on kick step 4
  st[1 + 160] = 12;              // kick length 12
  st[171 + 2] = 4;               // a third section: Techno
  st[187 + 3] = 7;               // kick step 4: Fill
  st[347 + 3] = 2;               // and three hits
  st[507 + 4] = 3;               // closed hat at x2
  var b = new HOST.Effect(FX, R, { srate: sr });
  b.setState(st);
  assert.strictEqual(b.inst.mem.r(3), 2);
  assert.strictEqual(b.inst.mem.r(160), 12);
  assert.strictEqual(b.inst.mem.r(9622), 4);
  assert.strictEqual(b.inst.mem.r(30003), 7);
  assert.strictEqual(b.inst.mem.r(30163), 2);
  assert.strictEqual(b.inst.mem.r(30324), 3);
  // @init again (transport start) keeps it, as in REAPER
  b.init();
  assert.deepStrictEqual(b.getState(), st);
  // a version 1 state (before the song) keeps the default song
  var c = new HOST.Effect(FX, R, { srate: sr });
  c.setState([1].concat(st.slice(1, 171)));
  assert.strictEqual(c.inst.mem.r(3), 2);
  assert.strictEqual(c.inst.mem.r(9622), 0);
  assert.strictEqual(c.getState()[0], 3, "saved again as version 3");
  // a version 2 state (before the step conditions) clears them, even over earlier ones
  b.setState(st.slice(0, 187).map(function (v, i) { return i === 0 ? 2 : v; }));
  assert.strictEqual(b.inst.mem.r(3), 2);
  assert.strictEqual(b.inst.mem.r(30003), 0);
  assert.strictEqual(b.inst.mem.r(30324), 0);
});

test("Drum Machine interface: a step edit is state to save, a name click a voice to hear", function () {
  globalThis.NULLRT = R; globalThis.NULLFXHost = HOST;
  var FX = fx("drum_machine"), cv = fakeCanvas(), got = [];
  cv.clientWidth = 640; cv.clientHeight = 614;
  var view = new GFX.View(FX, cv, { srate: 48000, onSlider: function (i, v) { got.push([i, v]); } });
  function click(x, y) {
    cv.fire("pointermove", { clientX: x, clientY: y, button: 0 });
    cv.fire("pointerdown", { clientX: x, clientY: y, button: 0 }); view.draw();
    cv.fire("pointerup", { clientX: x, clientY: y, button: 0 }); view.draw();
  }
  view.draw();
  assert.strictEqual(view.takeState(), null, "nothing changed yet");
  click(171, 89);                // kick, step 3 (cell x 112 + 2 * 27, row y 82)
  assert.deepStrictEqual(got[got.length - 1], [1, 1], "an edit of a factory pattern switches to User");
  var st = view.takeState();
  assert.ok(st, "the edit is state to save");
  assert.strictEqual(st[1 + 2], 1, "a hit on kick step 3");
  assert.strictEqual(st[1 + 4], 1, "the rest is a copy of House");
  assert.strictEqual(view.takeState(), null, "taken once");
  click(50, 106);                // the SNARE name
  assert.deepStrictEqual(view.takePokes(), { dm_preview: 2 });
  assert.strictEqual(view.takePokes(), null, "taken once");
  // flash: what the audio hit since the last peek lights the name, zeros leave the page's value
  view.setLive({ live: new Float64Array(FX.live.length), flash: [{ base: view.fx.inst.getVar("hit"), data: Float64Array.from([0, 0, 0.7, 0, 0, 0, 0, 0, 0, 0]) }] });
  assert.strictEqual(view.fx.inst.mem.r(5052), 0.7);
  view.setState(st.map(function (v, i) { return i === 1 ? 0 : v; }));
  assert.strictEqual(view.fx.inst.mem.r(0), 0, "a saved state shows");
  assert.strictEqual(view.takeState(), null, "and is not state to save again");
  view.destroy();
});

// REAPER gives beat_position in the time signature's beats (eighths in 9/8) and the tempo in
// quarter notes; the worklet does the same, and the effects count quarter notes (2026-12-16)
test("Drum Machine in 9/8 and 7/8 plays at the speed it has in 4/4", function () {
  var FX = fx("drum_machine"), sr = 48000, n = 48000 * 3;
  function render(num, denom) {
    var e = new HOST.Effect(FX, R, { srate: sr, blockSize: 128 });
    var out = [new Float64Array(n), new Float64Array(n)];
    for (var o = 0; o < n; o += 128) {
      var q = 2 + o / sr * 2; // quarter notes at 120 bpm, from beat 2
      e.setTime({ tempo: 120, playing: true, position: o / sr, beat: q * denom / 4, num: num, denom: denom });
      e.process([], [out[0].subarray(o, o + 128), out[1].subarray(o, o + 128)], 128, 0, null);
    }
    return out;
  }
  var ref = render(4, 4), peak = 0;
  for (var i = 0; i < n; i++) peak = Math.max(peak, Math.abs(ref[0][i]));
  assert.ok(peak > 0.05, "the pattern plays");
  [[9, 8], [7, 8], [2, 2]].forEach(function (s) {
    var y = render(s[0], s[1]);
    for (var i = 0; i < n; i++)
      if (y[0][i] !== ref[0][i] || y[1][i] !== ref[1][i]) assert.fail(s[0] + "/" + s[1] + " differs from 4/4 at sample " + i);
  });
});

// Changes (after 4.6): the audio's progression state reaches a page (orOS Studio's pads, the
// GFX view) through FX.view, copied at every peek, as a pads interface would read it
test("Changes: a chord key moves the current step, and VIEW tells a pads page", function () {
  globalThis.NULLRT = R; globalThis.NULLFXHost = HOST;
  var FX = fx("changes"), sr = 48000;
  assert.deepStrictEqual(FX.view, [["view", 128], ["cnt", 2048]]);
  // Progression Pop (I V7 vi IV), Extensions Triad, Bass Off
  var e = new HOST.Effect(FX, R, { srate: sr, blockSize: 64, sliders: { 3: 1, 8: 0, 13: 0 } });
  function block(midi) {
    var outs = [new Float64Array(64), new Float64Array(64)];
    e.process([outs[0], outs[1]], outs, 64, 2, midi || []);
    return e.midiOut;
  }
  block();
  var base = e.inst.getVar("view");
  assert.strictEqual(e.inst.mem.r(base), 4, "four steps");
  // E2 (MIDI 40) is the third white key of the chord octave: step 3, A minor in C
  assert.deepStrictEqual(block([[0, 0x90, 40, 100]]), [[0, 0x90, 57, 100], [0, 0x90, 60, 100], [0, 0x90, 64, 100]]);
  assert.strictEqual(e.inst.mem.r(base + 1), 2, "the current step");
  assert.strictEqual(e.inst.mem.r(base + 3), 7, "step 2's root is G (V7)");
  assert.strictEqual(e.inst.mem.r(base + 4), 9, "step 3's root is A");
  // the first lead key of the Inside zone (Penta over A minor) plays A3 (a root from F# up
  // starts the zone an octave lower), on Lead Channel 3
  assert.strictEqual(e.inst.mem.r(base + 24), 57);
  assert.deepStrictEqual(block([[0, 0x90, 60, 90]]), [[0, 0x92, 57, 90]]);
  // a page view copies the memory from a peek
  var cv = fakeCanvas();
  var view = new GFX.View(FX, cv, { srate: sr, sliders: { 3: 1, 8: 0, 13: 0 } });
  var data = e.inst.mem.read(base, 128);
  view.setLive({ live: new Float64Array(FX.live.length), view: [{ base: base, data: data }] });
  assert.strictEqual(view.fx.inst.mem.r(base + 1), 2);
  view.destroy();
});

// NULLRender.render (runtime/null-render.js), the offline render without an AudioWorklet that
// orOS Studio Pocket prints the effects with: the same output as the worklet, sample for sample,
// plus its loop and latency options. Run: node --test web/test/render.test.js
"use strict";
var test = require("node:test");
var assert = require("node:assert");
var path = require("path");
var R = require("../runtime/eel-rt.js");
var HOST = require("../runtime/null-fx.js");
var REN = require("../runtime/null-render.js");

var FXDIR = path.join(__dirname, "../fx");
function fx(id) { require(path.join(FXDIR, id + ".js")); return globalThis.NULLFX[id]; }
void R; void HOST;

function noise(n, seed) {
  var out = new Float32Array(n), s = seed >>> 0;
  for (var i = 0; i < n; i++) { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; out[i] = (s / 4294967296 - 0.5) * 0.5; }
  return out;
}

// the worklet's processor, driven the way an OfflineAudioContext drives it
var Proc = null;
function loadWorklet() {
  if (Proc) return Proc;
  globalThis.AudioWorkletProcessor = function () { this.port = { postMessage: function () {} }; };
  globalThis.registerProcessor = function (name, C) { Proc = C; };
  globalThis.sampleRate = 48000;
  globalThis.currentTime = 0;
  require("../runtime/null-worklet.js");
  return Proc;
}
function viaWorklet(job) {
  var P = loadWorklet(), sr = job.srate, n = job.length;
  globalThis.sampleRate = sr;
  var p = new P({ processorOptions: { chain: job.chain, time: job.time || null, midi: job.midi || null, times: job.times || null } });
  var L = new Float32Array(n), Rr = new Float32Array(n);
  for (var o = 0; o < n; o += 128) {
    globalThis.currentTime = o / sr;
    var c = Math.min(128, n - o), ins = [];
    if (job.input) ins = [job.input[0].subarray(o, o + 128), job.input[1].subarray(o, o + 128)];
    var outs = [[new Float32Array(128), new Float32Array(128)]];
    p.process([ins], outs);
    L.set(outs[0][0].subarray(0, c), o); Rr.set(outs[0][1].subarray(0, c), o);
  }
  return [L, Rr];
}
function maxDiff(a, b) { var m = 0; for (var i = 0; i < a.length; i++) m = Math.max(m, Math.abs(a[i] - b[i])); return m; }

test("an effect chain renders as the worklet plays it", function () {
  fx("tilt"); fx("reverb"); fx("delay");
  var sr = 48000, n = sr * 2;
  var job = { srate: sr, length: n, input: [noise(n, 1), noise(n, 2)],
    time: { tempo: 97, playing: true, position: 3.5 },
    chain: [{ uid: "a", id: "tilt", sliders: { 1: 40 } }, { uid: "b", id: "delay" }, { uid: "c", id: "reverb" }] };
  var w = viaWorklet(job), r = REN.render(job);
  assert.deepStrictEqual(r.errors, []);
  assert.strictEqual(maxDiff(w[0], r.outputs[0]), 0);
  assert.strictEqual(maxDiff(w[1], r.outputs[1]), 0);
  assert.ok(maxDiff(r.outputs[0], new Float32Array(n)) > 0.01, "it makes sound");
});

test("an instrument renders its MIDI and pattern as the worklet plays them", function () {
  fx("drum_machine");
  var sr = 44100, n = sr * 2;
  var job = { srate: sr, length: n, time: { tempo: 120, playing: true, position: 0 },
    chain: [{ uid: "d", id: "drum_machine", sliders: { 1: 2 } }],
    midi: [[0.3, 0x99, 38, 120], [0.31, 0x89, 38, 0]] };
  var w = viaWorklet(job), r = REN.render(job);
  assert.strictEqual(maxDiff(w[0], r.outputs[0]), 0);
  assert.strictEqual(maxDiff(w[1], r.outputs[1]), 0);
  assert.ok(maxDiff(r.outputs[0], new Float32Array(n)) > 0.01);
  assert.ok(r.states.d && r.states.d.length > 0, "the instrument's saved state comes back");
});

test("compensate takes the chain's latency out", function () {
  var FX = fx("limiter");
  var sr = 48000, n = 24000, x = noise(n, 3);
  var job = { srate: sr, length: n, input: [x, x], chain: [{ uid: "l", id: "limiter" }] };
  var plain = REN.render(job);
  assert.ok(plain.pdc > 0, "Limiter has latency (" + FX.name + ")");
  job.compensate = true;
  var comp = REN.render(job), d = plain.pdc;
  assert.strictEqual(comp.pdc, d);
  for (var i = 0; i < n - d; i++) if (comp.outputs[0][i] !== plain.outputs[0][i + d]) assert.fail("sample " + i);
});

test("loop: the tail of the end sounds at the start, the transport jumps back", function () {
  fx("reverb");
  var sr = 48000, n = sr, x = new Float32Array(n);
  for (var i = n - 2400; i < n; i++) x[i] = 0.5 * Math.sin(i * 0.05);   // a burst at the very end
  var job = { srate: sr, length: n, input: [x, x], chain: [{ uid: "r", id: "reverb", sliders: {} }], time: { playing: true, position: 0 } };
  var once = REN.render(job);
  job.loop = true;
  var loop = REN.render(job);
  var head = function (y) { var m = 0; for (var k = 0; k < 4800; k++) m = Math.max(m, Math.abs(y[k])); return m; };
  assert.strictEqual(head(once.outputs[0]), 0, "without loop the start is silent");
  assert.ok(head(loop.outputs[0]) > 1e-4, "with loop the reverb tail of the end sounds at the start");
  // the loop pass equals a render of two passes with the jump given as a transport change
  var two = REN.render({ srate: sr, length: 2 * n, input: [cat(x, x), cat(x, x)], chain: job.chain, time: job.time,
    times: [{ at: 1, position: 0, playing: true }] });
  assert.strictEqual(maxDiff(loop.outputs[0], two.outputs[0].subarray(n)), 0);
});
function cat(a, b) { var o = new Float32Array(a.length + b.length); o.set(a); o.set(b, a.length); return o; }

test("a missing effect is reported, the rest still renders", function () {
  fx("tilt");
  var r = REN.render({ srate: 48000, length: 256, chain: [{ uid: "x", id: "no_such_fx" }, { uid: "t", id: "tilt" }] });
  assert.deepStrictEqual(r.errors.map(function (e) { return e.uid; }), ["x"]);
  assert.strictEqual(r.outputs[0].length, 256);
});

test("the render worker loads the files it is told and renders a job", function () {
  var vm = require("vm"), fs = require("fs"), base = path.join(__dirname, "..") + "/";
  var posted = [], ctx = { console: console, Float32Array: Float32Array, Float64Array: Float64Array };
  ctx.self = ctx; ctx.globalThis = ctx;
  ctx.postMessage = function (m) { posted.push(m); };
  ctx.importScripts = function () { for (var i = 0; i < arguments.length; i++) vm.runInContext(fs.readFileSync(arguments[i], "utf8"), ctx, { filename: arguments[i] }); };
  vm.createContext(ctx);
  vm.runInContext(fs.readFileSync(base + "runtime/null-render-worker.js", "utf8"), ctx);
  ctx.onmessage({ data: { type: "render", req: 1, job: {} } });
  assert.strictEqual(posted[0].type, "error", "render before load is refused");
  ctx.onmessage({ data: { type: "load", req: 2, base: base, ids: ["../x"] } });
  assert.strictEqual(posted[1].type, "error", "a bad id is refused");
  ctx.onmessage({ data: { type: "load", req: 3, base: base, ids: ["tilt"] } });
  assert.strictEqual(posted[2].type, "done");
  var x = noise(1000, 4);
  ctx.onmessage({ data: { type: "render", req: 4, job: { srate: 48000, length: 1000, input: [x, x], chain: [{ uid: "t", id: "tilt", sliders: { 1: 40 } }] } } });
  assert.strictEqual(posted[3].type, "done");
  assert.strictEqual(posted[3].req, 4);
  var direct = REN.render({ srate: 48000, length: 1000, input: [x, x], chain: [{ uid: "t", id: "tilt", sliders: { 1: 40 } }] });
  assert.strictEqual(maxDiff(posted[3].result.outputs[0], direct.outputs[0]), 0);
});

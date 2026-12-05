// web/fx/params.json against real REAPER chunks: every NULL JSFX CLAP of a REAPER 7.86 project
// (fixtures/kithares3_null_clap.txt) decodes as web/STATE_FORMATS.md says, every saved symbol is
// in the map, and every value lands inside its slider's range and on its step once snapped the
// way the native plugins rebuild the JSFX's double (NullSliders.hpp jsfxValue). Also the map's
// own shape: one entry per web effect, file sliders without symbols, positions 0..n-1.
"use strict";
var test = require("node:test");
var assert = require("node:assert");
var fs = require("fs"), path = require("path");

var root = path.resolve(__dirname, "../..");
var map = JSON.parse(fs.readFileSync(path.join(root, "web/fx/params.json"), "utf8"));
var index = JSON.parse(fs.readFileSync(path.join(root, "web/fx/index.json"), "utf8"));

// DPF's state (STATE_FORMATS.md, "The DPF state"): NUL-ended strings, optional state section,
// parameter section, then 0xFE 0x00
function decodeDpf(bytes) {
  if (bytes.length < 2 || bytes[bytes.length - 2] !== 0xfe || bytes[bytes.length - 1] !== 0)
    throw new Error("the state does not end with 0xFE 0x00");
  var parts = [], start = 0;
  for (var i = 0; i < bytes.length - 2; i++) {
    if (bytes[i] === 0) { parts.push(Buffer.from(bytes.slice(start, i)).toString("utf8")); start = i + 1; }
  }
  if (start !== bytes.length - 2) throw new Error("bytes after the last NUL before 0xFE");
  var k = 0, states = {}, params = [];
  if (parts[k] === "__dpf_program__") k += 2; // the Rack only
  if (parts[k] === "__dpf_state_begin__") {
    for (k++; parts[k] !== "__dpf_state_end__"; k += 2) {
      if (k + 1 >= parts.length) throw new Error("no __dpf_state_end__");
      states[parts[k]] = parts[k + 1];
    }
    k++;
  }
  if (k < parts.length) {
    if (parts[k] !== "__dpf_parameters_begin__") throw new Error("expected __dpf_parameters_begin__, got " + parts[k]);
    for (k++; parts[k] !== "__dpf_parameters_end__"; k += 2) {
      if (k + 1 >= parts.length) throw new Error("no __dpf_parameters_end__");
      params.push([parts[k], parts[k + 1]]);
    }
    k++;
  }
  if (k !== parts.length) throw new Error("strings after the parameter section");
  return { states: states, params: params };
}

// the value the JSFX holds for a saved float (NullSliders.hpp jsfxValue, then 12 digits)
function snap(s, v) {
  if (!(s.step > 0)) return v;
  var n = Math.round((v - s.min) / s.step);
  var x = Math.min(s.max, Math.max(s.min, s.min + n * s.step));
  return Number(x.toPrecision(12));
}

function chunks() {
  var text = fs.readFileSync(path.join(__dirname, "fixtures/kithares3_null_clap.txt"), "utf8");
  var re = /^<CLAP "([^"]*)" (\S+) ""\nCFG [^\n]*\n<STATE\n([\s\S]*?)\n>\n>$/gm, m, out = [];
  while ((m = re.exec(text))) out.push({ display: m[1], id: m[2], b64: m[3].replace(/\s+/g, "") });
  return out;
}

test("params.json covers every web plugin and is well formed", function () {
  assert.strictEqual(map.format, 1);
  assert.match(map.suite, /^\d+(\.\d+)+$/);
  var webIds = [].concat(index.effects, index.instruments, index.midi || []).map(function (e) { return e.id; }).sort();
  assert.deepStrictEqual(Object.keys(map.plugins).sort(), webIds);
  Object.keys(map.plugins).forEach(function (id) {
    var p = map.plugins[id], n = 0, seen = {};
    assert.ok(/^tech\.nulljsfx\.[a-z0-9_-]+$/.test(p.clap.id), id + " clap id");
    assert.strictEqual(p.jsfx.path, "null_jsfx/" + id + ".jsfx");
    p.sliders.forEach(function (s) {
      if (s.file) { assert.strictEqual(s.symbol, null); assert.strictEqual(s.param, null); return; }
      assert.strictEqual(s.param, n++, id + " " + s.symbol + " position");
      assert.ok(!seen[s.symbol], id + " duplicate symbol " + s.symbol);
      seen[s.symbol] = true;
      assert.ok(s.min <= s.def && s.def <= s.max, id + " " + s.symbol + " default in range");
      if (s.enums) assert.strictEqual(s.enums.length, Math.round(s.max - s.min) + 1, id + " " + s.symbol + " options");
    });
  });
});

test("every NULL CLAP chunk of a real REAPER project maps through params.json", function () {
  var list = chunks();
  assert.ok(list.length >= 30, "fixture chunks: " + list.length);
  var byClap = {};
  Object.keys(map.plugins).forEach(function (id) { byClap[map.plugins[id].clap.id] = id; });
  list.forEach(function (c) {
    var id = byClap[c.id];
    assert.ok(id, "unknown CLAP id " + c.id);
    var p = map.plugins[id];
    assert.strictEqual(c.display, p.clap.reaper, id + " REAPER name");
    var st = decodeDpf(Buffer.from(c.b64, "base64"));
    var bySymbol = {};
    p.sliders.forEach(function (s) { if (s.symbol) bySymbol[s.symbol] = s; });
    st.params.forEach(function (pair, k) {
      var s = bySymbol[pair[0]];
      assert.ok(s, id + ": saved symbol " + pair[0] + " is not in the map");
      assert.strictEqual(s.param, k, id + ": " + pair[0] + " saved at position " + k);
      var v = Number(pair[1]);
      assert.ok(isFinite(v), id + ": " + pair[0] + " = " + pair[1]);
      var x = snap(s, v);
      assert.ok(Math.abs(x - v) <= 1e-5 * Math.max(1, Math.abs(v)), id + ": " + pair[0] + " " + v + " is off its step");
      assert.ok(x >= s.min && x <= s.max, id + ": " + pair[0] + " " + x + " outside its range");
      if (s.enums) assert.ok(Number.isInteger(x), id + ": option " + pair[0] + " = " + pair[1]);
    });
    // an older plugin version may have saved fewer parameters, never more
    assert.ok(st.params.length <= p.sliders.filter(function (s) { return s.symbol; }).length, id + " parameter count");
    Object.keys(st.states).forEach(function (key) { assert.ok(p.states.indexOf(key) >= 0, id + ": state " + key); });
  });
});

test("the DPF decoder refuses what DPF never writes", function () {
  var ok = Buffer.from("__dpf_parameters_begin__\0a\x001\0__dpf_parameters_end__\0\xfe\0", "latin1");
  assert.deepStrictEqual(decodeDpf(ok).params, [["a", "1"]]);
  var withState = Buffer.from("__dpf_state_begin__\0sample\0/x.wav\0__dpf_state_end__\0__dpf_parameters_begin__\0a\x001\0__dpf_parameters_end__\0\xfe\0", "latin1");
  assert.deepStrictEqual(decodeDpf(withState).states, { sample: "/x.wav" });
  assert.throws(function () { decodeDpf(Buffer.from("__dpf_parameters_begin__\0a\x001\0__dpf_parameters_end__\0", "latin1")); });
  assert.throws(function () { decodeDpf(Buffer.from("junk\0\xfe\0", "latin1")); });
});

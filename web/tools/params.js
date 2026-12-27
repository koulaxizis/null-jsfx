// Builds web/fx/params.json: the parameter map of every NULL JSFX plugin across its forms, so a
// host that imports a project (orOS Studio reading a REAPER .rpp) maps each saved value to the
// right slider with no guessing. The format and how REAPER stores each form are in
// web/STATE_FORMATS.md.
//
// Sources (nothing here is typed by hand):
//  - the plain JSFX in DATA/Effects/null_jsfx/: slider numbers, names, ranges, steps, options,
//    hidden and file sliders, @serialize;
//  - native/param_symbols.json: what each built CLAP/VST3 stores (DPF symbols in their saved
//    order, ranges, options, DPF state keys), written from the built plugins by
//    native/scripts/param_symbols.py and checked against them by the native ctest param_symbols;
//  - native/plugins/<id>/DistrhoPluginInfo.h: the LV2 URI;
//  - tools/param_migrations.json: the symbol changes since a release (tests/param_stability.py);
//  - tools/xy_pairs.json: the XY pad pairs that the first two continuous sliders do not give.
// The k-th slider that is not a file slider is the k-th native parameter (as native/test/compare
// .cpp drives them); every range and option list must agree, else the build stops.
"use strict";
var fs = require("fs"), path = require("path");

var FORMAT = 1;

function readJson(file) { return JSON.parse(fs.readFileSync(file, "utf8")); }

// the same number as a float: DPF keeps parameters as float, the JSFX as double
function sameFloat(a, b) { return Math.fround(a) === Math.fround(b); }

function unitOf(label) {
  var m = /\(([^()]*)\)\s*$/.exec(label);
  return m ? m[1] : "";
}

function bareName(label) { return label.replace(/\s*\([^()]*\)\s*$/, ""); }

// the sliders not worth an XY pad: options, files, hidden, levels and seeds
var NOT_XY = /^(mix|output|volume|gain|dry|wet|input|level|seed|bypass|learn|trim|makeup|ceiling)\b/i;

// the two sliders an XY pad drives (orOS Studio Pocket): tools/xy_pairs.json where it names a
// pair (or null: no pad), else the first two continuous sliders that are not levels or seeds;
// { x, y } as slider numbers, y null when there is one such slider, or null with none
function xyPair(id, sliders, pairs) {
  if (Object.prototype.hasOwnProperty.call(pairs, id)) {
    var want = pairs[id];
    if (want === null) return null;
    var nums = want.map(function (name) {
      var s = sliders.filter(function (x) { return x.name === name && !x.file && !x.hidden; })[0];
      if (!s) throw new Error("params.json: " + id + ": tools/xy_pairs.json names \"" + name + "\", which is not a visible slider");
      return s.slider;
    });
    return { x: nums[0], y: nums.length > 1 ? nums[1] : null };
  }
  var c = sliders.filter(function (s) { return !s.hidden && !s.file && !s.enums && s.max > s.min && !NOT_XY.test(s.name); });
  if (!c.length) return null;
  return { x: c[0].slider, y: c.length > 1 ? c[1].slider : null };
}

// one plugin: header = readJsfx(plain).header, native = its param_symbols.json entry
function pluginMap(id, header, sections, native, info, kind) {
  var where = "params.json: " + id + ": ";
  if (!native) throw new Error(where + "no entry in native/param_symbols.json (build the plugin, then native/scripts/param_symbols.py --write)");
  var instrument = kind === "instrument";
  var sliders = [], k = 0;
  header.sliders.forEach(function (s) {
    var o = { slider: s.index, name: bareName(s.name), label: s.name };
    if (s.path !== null) {
      // a file slider: in the JSFX the number of a file in the folder, in the CLAP a DPF state
      o.file = s.path;
      o.symbol = null;
      o.param = null;
    } else {
      var p = native.params[k];
      if (!p) throw new Error(where + "slider" + s.index + " (" + s.name + ") has no native parameter");
      if (!sameFloat(p.min, s.min) || !sameFloat(p.max, s.max) || !sameFloat(p.def, s.def))
        throw new Error(where + "slider" + s.index + " is " + s.def + " <" + s.min + "," + s.max + "> in the JSFX, " +
          p.symbol + " " + p.def + " <" + p.min + "," + p.max + "> in the native plugin");
      var jsEnums = s.enums || null, nEnums = p.enums || null;
      // a JSFX option list needs the same number of native options; a plain JSFX number may
      // show labels in the native plugin (Reverb's Bypass: OFF, ON), which changes no value
      if (jsEnums && (nEnums ? nEnums.length : 0) !== jsEnums.length)
        throw new Error(where + "slider" + s.index + " has " + (jsEnums ? jsEnums.length : 0) + " options in the JSFX, " + (nEnums ? nEnums.length : 0) + " in the native plugin");
      // what a host and a screen reader read is the JSFX's option name (B55a; letter case aside,
      // so OFF and Off agree); the native window may still draw a short text (hostOptions)
      if (jsEnums) jsEnums.forEach(function (e, i) {
        if (String(e).toLowerCase() !== String(nEnums[i]).toLowerCase())
          throw new Error(where + "slider" + s.index + " option " + i + " is \"" + e + "\" in the JSFX, \"" + nEnums[i] +
            "\" in the native plugin (give the native slider hostOptions with the JSFX names)");
      });
      o.symbol = p.symbol;
      o.param = k;
      k++;
    }
    o.unit = unitOf(s.name);
    o.min = s.min; o.max = s.max; o.def = s.def; o.step = s.inc;
    if (s.enums) o.enums = s.enums;
    if (s.shape !== "lin") o.shape = s.shape + (s.shapeArg !== undefined ? "=" + s.shapeArg : "");
    if (s.hidden) o.hidden = true;
    sliders.push(o);
  });
  if (k !== native.params.length)
    throw new Error(where + "the JSFX has " + k + " sliders that are not file sliders, the native plugin " + native.params.length + " parameters");
  var name = native.name;
  return {
    name: name,
    category: header.category,
    kind: kind,
    jsfx: {
      desc: header.desc,
      path: "null_jsfx/" + id + ".jsfx",
      gfx: info.gfx ? "null_jsfx/gfx/" + id + "_gfx.jsfx" : null,
      serialize: sections.serialize.length > 0
    },
    clap: { id: native.clap, reaper: (instrument ? "CLAPi: " : "CLAP: ") + name + " (NULL JSFX)" },
    vst3: { file: "null_jsfx_" + id + ".vst3", reaper: (instrument ? "VST3i: " : "VST3: ") + name + " (NULL JSFX)" },
    lv2: info.uri,
    states: native.states,
    xy: xyPair(id, sliders, info.xy),
    sliders: sliders
  };
}

// root: the repo; ids: { id: kind } of the plugins the web build translates; T: eel2js
function build(root, kinds, T) {
  var src = path.join(root, "DATA/Effects/null_jsfx");
  var native = readJson(path.join(root, "native/param_symbols.json"));
  if (native.format !== 1) throw new Error("params.json: native/param_symbols.json has format " + native.format);
  var migrations = readJson(path.join(root, "tools/param_migrations.json"));
  var xy = readJson(path.join(root, "tools/xy_pairs.json")).pairs;
  Object.keys(xy).forEach(function (id) { if (!kinds[id]) throw new Error("params.json: tools/xy_pairs.json names " + id + ", which is not a plugin"); });
  var suite = null, plugins = {};
  Object.keys(kinds).sort().forEach(function (id) {
    var plain = path.join(src, id + ".jsfx");
    var r = T.readJsfx(plain);
    var text = fs.readFileSync(plain, "utf8");
    var v = /^\/\/NULL JSFX v(\S+) /m.exec(text);
    if (!v) throw new Error("params.json: " + id + ": no version footer");
    if (suite === null) suite = v[1];
    else if (suite !== v[1]) throw new Error("params.json: " + id + " is v" + v[1] + ", others v" + suite);
    var infoFile = path.join(root, "native/plugins", id, "DistrhoPluginInfo.h");
    var uri = /^#define DISTRHO_PLUGIN_URI\s+"([^"]+)"/m.exec(fs.readFileSync(infoFile, "utf8"));
    if (!uri) throw new Error("params.json: " + id + ": no DISTRHO_PLUGIN_URI");
    plugins[id] = pluginMap(id, r.header, r.sections, native.plugins[id], {
      gfx: fs.existsSync(path.join(src, "gfx", id + "_gfx.jsfx")),
      uri: uri[1],
      xy: xy
    }, kinds[id]);
  });
  var out = {
    format: FORMAT,
    suite: suite,
    spec: "https://github.com/koulaxizis/null-jsfx/blob/main/web/STATE_FORMATS.md",
    plugins: plugins,
    migrations: migrations.migrations
  };
  // one plugin per block and one slider per line: a diff shows exactly what moved
  var ids = Object.keys(plugins);
  var lines = ["{", ' "format": ' + out.format + ",", ' "suite": ' + JSON.stringify(out.suite) + ",",
    ' "spec": ' + JSON.stringify(out.spec) + ",", ' "plugins": {'];
  ids.forEach(function (id, n) {
    var p = plugins[id], head = {};
    Object.keys(p).forEach(function (key) { if (key !== "sliders") head[key] = p[key]; });
    var h = JSON.stringify(head);
    lines.push("  " + JSON.stringify(id) + ": " + h.slice(0, -1) + ', "sliders": [');
    p.sliders.forEach(function (s, k) { lines.push("   " + JSON.stringify(s) + (k + 1 < p.sliders.length ? "," : "")); });
    lines.push("  ]}" + (n + 1 < ids.length ? "," : ""));
  });
  lines.push(" },");
  lines.push(' "migrations": ' + JSON.stringify(out.migrations));
  lines.push("}");
  return lines.join("\n") + "\n";
}

module.exports = { build: build, FORMAT: FORMAT };

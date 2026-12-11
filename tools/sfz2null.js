#!/usr/bin/env node
// NULL JSFX - converts an SFZ instrument into a NULL sample set of format 2 for Sample Keys
// (Source: Set File). Copyright (C) 2026 Christos Koulaxizis / NULL JSFX. MIT.
//
//   node tools/sfz2null.js <instrument.sfz> [--out DIR] [--name NAME] [--folder studio] [--rate 44100]
//
// Writes NAME.txt (the map), NAME.json (the zones with their source files, for people) and
// audio/NAME.wav (every sample, stereo, 32-bit float) into DIR (default: the current folder).
// Put them in REAPER's Data/null_jsfx_keys/<folder> (default studio, the folder Set File lists;
// the audio in its subfolder, so Set File lists only the maps); the map names its audio as
// <folder>/audio/NAME.wav. The conversion itself is web/runtime/sfz2null.js, the
// same code orOS Studio runs. Samples: WAV (PCM or float) directly; FLAC, OGG and others
// through ffmpeg when it is installed.
"use strict";
var fs = require("fs");
var path = require("path");
var cp = require("child_process");
var S = require("../web/runtime/sfz2null.js");

function usage(msg) {
  if (msg) console.error("sfz2null: " + msg);
  console.error("usage: node tools/sfz2null.js <instrument.sfz> [--out DIR] [--name NAME] [--folder studio] [--rate 44100]");
  process.exit(2);
}

// a WAV file -> { channels, srate, data } (PCM 8/16/24/32-bit, float 32/64-bit)
function readWav(b) {
  var dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  function tag(o) { return String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]); }
  if (b.length < 12 || tag(0) !== "RIFF" || tag(8) !== "WAVE") return null;
  var fmtc = 0, ch = 0, rate = 0, bits = 0, data = null;
  for (var o = 12; o + 8 <= b.length;) {
    var id = tag(o), size = dv.getUint32(o + 4, true);
    if (id === "fmt ") {
      fmtc = dv.getUint16(o + 8, true); ch = dv.getUint16(o + 10, true); rate = dv.getUint32(o + 12, true);
      bits = dv.getUint16(o + 22, true);
      if (fmtc === 0xfffe && size >= 26) fmtc = dv.getUint16(o + 32, true);
    } else if (id === "data") data = { o: o + 8, n: Math.min(size, b.length - o - 8) };
    o += 8 + size + (size & 1);
  }
  if (!data || !ch || !rate || (fmtc !== 1 && fmtc !== 3)) return null;
  var bytes = bits / 8, count = Math.floor(data.n / bytes), out = new Float64Array(count);
  for (var i = 0; i < count; i++) {
    var p = data.o + i * bytes;
    if (fmtc === 3) out[i] = bytes === 8 ? dv.getFloat64(p, true) : dv.getFloat32(p, true);
    else if (bytes === 1) out[i] = (b[p] - 128) / 128;
    else if (bytes === 2) out[i] = dv.getInt16(p, true) / 32768;
    else if (bytes === 3) out[i] = ((b[p] | (b[p + 1] << 8) | (b[p + 2] << 16)) << 8 >> 8) / 8388608;
    else out[i] = dv.getInt32(p, true) / 2147483648;
  }
  return { channels: ch, srate: rate, data: out };
}

function readSample(file) {
  var b = fs.readFileSync(file);
  var w = readWav(b);
  if (w) return w;
  // anything else through ffmpeg, as 64-bit float WAV at the file's own rate
  var r = cp.spawnSync("ffmpeg", ["-v", "error", "-i", file, "-f", "wav", "-acodec", "pcm_f64le", "-"], { maxBuffer: 1 << 30 });
  if (r.error || r.status !== 0) throw new Error(file + ": not a WAV file, and ffmpeg could not read it");
  w = readWav(r.stdout);
  if (!w) throw new Error(file + ": ffmpeg gave no audio");
  return w;
}

function main(argv) {
  var a = { out: ".", folder: "studio", rate: 44100 }, file = null;
  for (var i = 0; i < argv.length; i++) {
    var k = argv[i];
    if (k === "--out") a.out = argv[++i];
    else if (k === "--name") a.name = argv[++i];
    else if (k === "--folder") a.folder = argv[++i];
    else if (k === "--rate") a.rate = +argv[++i];
    else if (k.charAt(0) === "-") usage("unknown option " + k);
    else file = k;
  }
  if (!file) usage();
  if (!(a.rate >= 8000 && a.rate <= 192000)) usage("--rate between 8000 and 192000");
  var name = (a.name || path.basename(file, path.extname(file))).toLowerCase().replace(/[^a-z0-9._-]+/g, "-").replace(/^-+|-+$/g, "") || "set";
  var folder = String(a.folder || "").replace(/\\/g, "/").replace(/^\/+|\/+$/g, "");
  var p = S.parse(fs.readFileSync(file, "utf8"));
  if (!p.regions.length) throw new Error(file + ": no region plays");
  var dir = path.dirname(file), buffers = {};
  S.samples(p.regions).forEach(function (s) {
    var f = path.join(dir, s);
    if (fs.existsSync(f)) buffers[s] = readSample(f); // a missing one: build() warns and leaves its zones out
  });
  var audioName = (folder ? folder + "/" : "") + "audio/" + name + ".wav";
  var set = S.build(p.regions, buffers, { rate: a.rate, audio: audioName });
  fs.mkdirSync(a.out, { recursive: true });
  fs.mkdirSync(path.join(a.out, "audio"), { recursive: true });
  fs.writeFileSync(path.join(a.out, "audio", name + ".wav"), S.wav(set.audio, set.rate));
  fs.writeFileSync(path.join(a.out, name + ".txt"), set.text);
  fs.writeFileSync(path.join(a.out, name + ".json"), JSON.stringify({
    format: S.FORMAT, source: path.basename(file), audio: audioName, rate: set.rate, frames: set.frames,
    zones: p.regions.slice(0, set.zones).map(function (r) { return r; }), warnings: p.warnings.concat(set.warnings)
  }, null, 1) + "\n");
  p.warnings.concat(set.warnings).forEach(function (w) { console.error("sfz2null: " + w); });
  console.log(name + ": " + set.zones + " zones, " + (set.frames / set.rate).toFixed(1) + " s at " + set.rate + " Hz -> " +
    path.join(a.out, name) + ".{txt,json} and audio/" + name + ".wav (the map names " + audioName + ")");
}

if (require.main === module) {
  try { main(process.argv.slice(2)); } catch (e) { console.error("sfz2null: " + e.message); process.exit(1); }
}
module.exports = { readWav: readWav };

// NULLState against the native plugins: the state a plugin saved in the web runtime, turned into
// DPF state keys by web/runtime/null-state.js, must make the CLAP sound like the JSFX that loads
// the same @serialize numbers (native/test compare, its usual tolerance).
//
//   node web/test/state_check.js <id>                        print the JSFX state and the DPF keys
//   node web/test/state_check.js <id> <compare> <jsfx> <clap> [extra compare args...]
//
// The states come from the web runtime itself (Learn on fixed noise, an edited pattern, edits),
// so this also checks that what Studio gets from chain.getState(uid) carries over.
"use strict";
var path = require("path");
var cp = require("child_process");
var fs = require("fs");
var os = require("os");
var R = require("../runtime/eel-rt.js");
var HOST = require("../runtime/null-fx.js");
var NULLState = require("../runtime/null-state.js");

function fx(id) { require(path.join(__dirname, "../fx", id + ".js")); return globalThis.NULLFX[id]; }

// coloured, partly correlated stereo noise (Park-Miller), the same on every run
function noise(n) {
  var l = new Float64Array(n), r = new Float64Array(n), s = 1, pl = 0, pr = 0;
  for (var i = 0; i < n; i++) {
    s = s * 16807 % 2147483647; var a = s / 2147483647 - 0.5;
    s = s * 16807 % 2147483647; var b = s / 2147483647 - 0.5;
    pl = 0.7 * pl + 0.3 * a; pr = 0.7 * pr + 0.3 * (0.6 * a + 0.4 * b);
    l[i] = 0.05 * pl; r[i] = 0.05 * pr;
  }
  return [l, r];
}

function play(e, ins, from, n) {
  var o = [new Float64Array(256), new Float64Array(256)];
  for (var p = from; p < from + n; p += 256) {
    var c = Math.min(256, from + n - p);
    e.process([ins[0].subarray(p, p + c), ins[1].subarray(p, p + c)], [o[0].subarray(0, c), o[1].subarray(0, c)], c, 2);
  }
}

// a learnt state: Learn On (slider 1) for 1.5 s of noise, then Off for 0.5 s
function learnt(id, sliders) {
  var sr = 48000, x = noise(2 * sr), e = new HOST.Effect(fx(id), R, { srate: sr, blockSize: 256, playing: true, sliders: sliders });
  e.setSlider(1, 1); play(e, x, 0, 1.5 * sr);
  e.setSlider(1, 0); play(e, x, 1.5 * sr, 0.5 * sr);
  return e.getState();
}

var CASES = {
  noise_reduction: {
    state: function () { return learnt("noise_reduction", { 1: 0, 2: 0, 3: 18, 11: 0 }); },
    // Learn Off in every setting, so the loaded profile is what both play with
    args: ["--sets", "0,0,18,3,50,10,150,0,100,0,0,0;0,1,24,6,20,5,300,0,100,0,0,0;0,0,12,0,80,20,100,1,70,0,0,0;0,1,18,6,50,5,60,0,100,0,0,1"]
  },
  room_tone: {
    state: function () { return learnt("room_tone", { 1: 0, 6: 1 }); },
    // Learn Off; Constant bed and Fill gaps, so the loaded profile is heard
    args: ["--sets", "0,-50,0,40,80,1,0;0,-30,-6,20,40,0,0;0,-50,0,40,80,1,1"]
  },
  drum_machine: {
    state: function () {
      var e = new HOST.Effect(fx("drum_machine"), R, { srate: 48000, blockSize: 256 });
      var a = e.getState();
      // an edited User pattern (every track, all five step values, odd lengths) and a song
      for (var k = 0; k < 160; k++) a[1 + k] = (k * 7 + (k >> 4)) % 6;
      for (k = 0; k < 10; k++) a[161 + k] = [16, 12, 7, 16, 9, 3, 16, 5, 11, 1][k];
      // the song: two bars of the User pattern, then sections past Industrial (19) up to the
      // last option (Waltz, 50), so the whole Pattern list carries over (fromDpf(toDpf) must give
      // them back, and the CLAP plays them)
      if (a.length >= 187) [1, 22, 5, 50, 19, 37, 3, 0, 2, 4, 1, 16, 1, 3, 1, 1].forEach(function (v, i) { a[171 + i] = v; });
      // (after 4.7) step conditions (every one, Fill and Not Fill too), ratchets and track speeds
      if (a.length >= 517) {
        for (k = 0; k < 160; k++) { a[187 + k] = (k * 5 + (k >> 4)) % 11; a[347 + k] = (k * 3 + (k >> 3)) % 4; }
        [0, 1, 0, 3, 2, 0, 1, 3, 0, 2].forEach(function (v, t) { a[507 + t] = v; });
      }
      return a;
    },
    // the User pattern at its defaults, with Swing, Accent and Probability, and in the song; A1
    // asks for the pattern's own fill
    args: (function () {
      var d = "1,50,50,0,0,0,0,0,50,50,0,0,0,50,50,0,0,0,50,50,0,0,0,50,0,-15,0,0,50,30,20,0,0,50,30,20,0,0,50,30,-25,0,0,50,30,25,0,0,50,50,-10,0,0,50,50,10,100,1,0,50,0,0,0,0".split(",");
      var sw = d.slice(); sw[1] = 62; sw[2] = 80; sw[56] = 70; sw[57] = 7;
      var so = d.slice(); so[63] = 1; so[1] = 58;
      return ["--notes", "36,42,33,38,46,39,37,41,47,56,49,35,44,40,45,48", "--sets", [d, sw, so].map(function (x) { return x.join(","); }).join(";")];
    })()
  },
  sampler: {
    // a dropped file outside every Data folder: a short 16-bit stereo WAV written here, with a
    // non-ASCII name so the UTF-8 bytes of the path are checked too
    state: function () {
      var dir = fs.mkdtempSync(path.join(os.tmpdir(), "null-state-")), file = path.join(dir, "δείγμα 1.wav");
      var sr = 44100, n = sr / 2, b = Buffer.alloc(44 + 4 * n), s = 7;
      b.write("RIFF", 0); b.writeUInt32LE(36 + 4 * n, 4); b.write("WAVEfmt ", 8);
      b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(2, 22); b.writeUInt32LE(sr, 24);
      b.writeUInt32LE(4 * sr, 28); b.writeUInt16LE(4, 32); b.writeUInt16LE(16, 34); b.write("data", 36); b.writeUInt32LE(4 * n, 40);
      for (var i = 0; i < n; i++) {
        s = s * 16807 % 2147483647;
        var env = Math.exp(-6 * i / n), v = Math.sin(2 * Math.PI * 220 * i / sr) * env + (s / 2147483647 - 0.5) * 0.2 * env;
        b.writeInt16LE(Math.round(v * 20000), 44 + 4 * i); b.writeInt16LE(Math.round(-v * 15000), 46 + 4 * i);
      }
      fs.writeFileSync(file, b);
      return NULLState.fromDpf("sampler", { sample: file });
    },
    args: []
  },
  riff: {
    // (4.5) an edited pattern made in the web runtime's own state: notes, rests, ties, accents,
    // velocity draws, degrees above the range
    state: function () {
      var e = new HOST.Effect(fx("riff"), R, { srate: 48000, blockSize: 256 });
      var a = e.getState();
      a[2] = 1;
      for (var i = 0; i < 32; i++) {
        var tie = i % 5 === 1 || i % 7 === 3;
        a[3 + i] = tie || i % 4 === 2 ? 0 : 1;
        a[35 + i] = (i * 3) % 17;
        a[67 + i] = (i * 211) % 1001;
        a[99 + i] = i % 3 === 0 ? 1 : 0;
        a[131 + i] = tie ? 1 : 0;
      }
      return a;
    },
    args: ["--sets", "0,0,1,75,16,1,1,80,0,30,25,50,0,1,0,0,0,1,0,0,60,2;3,1,7,100,32,4,2,100,0,0,0,80,60,1,1,0,3,1,-7,0,60,2;0,9,11,60,8,0,1,50,0,0,0,50,0,0,1,1,0,1,3,1,64,2"]
  },
  pattern_morph: {
    // patterns made in the web runtime's own state: notes on several channels, full steps,
    // velocities up to 127, played with Morph sweeping
    state: function () {
      var e = new HOST.Effect(fx("pattern_morph"), R, { srate: 48000, blockSize: 256 });
      var a = e.getState();
      for (var i = 0; i < 64; i++) {
        var n = i % 9 === 4 ? 8 : (i * 5) % 4, at = 1 + 9 * i;
        a[at] = n;
        for (var j = 0; j < 8; j++)
          a[at + 1 + j] = j < n ? (36 + (i * 7 + j * 3) % 48) + 128 * (1 + (i * 37 + j) % 127) + 16384 * ((i + j) % 16) : 0;
      }
      return a;
    },
    args: ["--sets", "0,1,0,16,2,50,0,1;50,7,0,32,2,40,0,1;100,1,0,24,4,90,1,1"]
  },
  spectral_edit: {
    state: function () {
      return [1313, 1, 3, 1, 0.5, 1, 0.75, 200, 2000, -18, 2, 0.25, 2, 0.875, 4000, 12000, 6, 0, 0.125, 3, 0, 50, 400, -60];
    },
    args: ["--play", "1", "--sets", "100,1,0,1,0;100,1,0,1.5,0;200,1,0,1,2;100,1,1,1,0"]
  }
};

function main(argv) {
  var id = argv[0], c = CASES[id];
  if (!c) { console.error("usage: state_check.js <" + Object.keys(CASES).join("|") + "> [compare jsfx clap ...]"); return 2; }
  var st = c.state();
  var dpf = NULLState.toDpf(id, st);
  if (!dpf) { console.error(id + ": toDpf gave nothing"); return 1; }
  var back = NULLState.fromDpf(id, dpf);
  if (JSON.stringify(back) !== JSON.stringify(st.map(Math.fround))) { console.error(id + ": fromDpf(toDpf(state)) differs"); return 1; }
  if (argv.length < 4) { console.log(JSON.stringify({ state: st, dpf: dpf })); return 0; }
  var args = [argv[2], argv[3], "--jsfx-state", st.join(",")];
  Object.keys(dpf).forEach(function (k) { args.push("--clap-state", k + "=" + dpf[k]); });
  args = args.concat(c.args, argv.slice(4));
  var r = cp.spawnSync(argv[1], args, { stdio: "inherit" });
  return r.status === null ? 1 : r.status;
}

process.exitCode = main(process.argv.slice(2));

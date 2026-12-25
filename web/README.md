# NULL JSFX for the web

The NULL JSFX effects as plain JavaScript, for browsers (AudioWorklet) and Node. The
effects are not rewritten by hand: `tools/eel2js.js` translates each JSFX's EEL2 code, so
the web version always follows the JSFX in `DATA/`. The first user is the Studio app of
[orOS](https://github.com/koulaxizis/oros).

## What is here

| Path | What it is |
| --- | --- |
| `tools/eel2js.js` | EEL2 → JavaScript translator (JSFX header, sliders, `@init`/`@slider`/`@block`/`@sample`/`@gfx`, functions, namespaces, `local`/`instance`, pass-by-reference) |
| `tools/build.js` | Translates every effect into `fx/<id>.js` and writes `fx/index.json` and `fx/params.json`. `--check` fails when `fx/` is out of date |
| `fx/` | Generated effects (do not edit). Each registers `globalThis.NULLFX[id]` |
| `fx/params.json` | Generated parameter map of every plugin across its forms: JSFX slider numbers, the DPF symbols CLAP/VST3 store, ranges, options, ids (`tools/params.js`) |
| `STATE_FORMATS.md` | How REAPER and other hosts store each form of a plugin, and how to read `params.json` |
| `runtime/eel-rt.js` | EEL2 runtime: maths with EEL2's rounding rules, the 8M-slot memory, strings, FFT in WDL's order |
| `runtime/null-fx.js` | Runs one effect the way REAPER does (`@init` on load and at transport start unless `ext_noinit` is set, `@slider` on change, latency) |
| `runtime/null-worklet.js` | AudioWorklet processor `null-fx-chain`: a chain of effects with bypass, sliders, tempo/transport and IR files |
| `runtime/null-node.js` | Page side of the worklet: loads the files into an `AudioContext` and wraps the node |
| `runtime/null-render.js` | `NULLRender.render(job)`: a chain rendered offline into buffers, without an AudioWorklet, sample for sample as the worklet plays it; `NULLRender.Worker`: the same in a Web Worker |
| `runtime/null-render-worker.js` | The Web Worker behind `NULLRender.Worker` |
| `runtime/null-state.js` | `NULLState.toDpf(id, state)` / `fromDpf(id, keys)`: a plugin's saved state (`getState`) to the DPF state keys of its CLAP/VST3 and back (`STATE_FORMATS.md` 7). Pure functions, no dependencies; `require()` or `globalThis.NULLState` |
| `runtime/null-gfx.js` | Draws `@gfx` on a `<canvas>` like REAPER's LICE, and `View`: the interface of an effect with mouse and wheel |
| `test/` | Null test against ysfx, runtime tests, `run.sh` |

## Use

```html
<script src="web/runtime/null-node.js"></script>
<script>
var ctx = new AudioContext();
NULLFXNode.load(ctx, "web/", ["tilt", "reverb"]).then(function () {
  var chain = new NULLFXNode.Chain(ctx, { chain: [
    { uid: "1", id: "tilt", sliders: { 1: 40 } },
    { uid: "2", id: "reverb" }
  ] });
  source.connect(chain.node);
  chain.node.connect(ctx.destination);
  chain.setSlider("1", 1, -20);       // slider1 of the first effect
  chain.setTime({ playing: true, tempo: 120, position: 0 });
});
</script>
```

An effect's interface: load `eel-rt.js`, `null-fx.js`, `null-gfx.js` and `fx/<id>.js` on the
page, then `new NULLGfx.View(NULLFX[id], canvas, { srate, sliders, onSlider })`. Call
`view.setLive(await chain.peek(uid))` and `view.draw()` on each animation frame; the view runs
its own copy of `@init`/`@slider` for what `@gfx` computes, and the worklet sends the values
the audio produces (meters, scopes).

## Offline render, without an AudioWorklet

Where an AudioWorklet cannot play live (orOS Studio Pocket on Android phones, where worklets
drop out), the effects and instruments are printed into buffers and played as plain
`AudioBufferSourceNode`s. `NULLRender.render(job)` runs the worklet's block loop as a function,
so the output is the worklet's, sample for sample (`test/render.test.js`):

```js
var w = new NULLRender.Worker("web/");          // or NULLRender.render(job) in Node
w.load(["drum_machine", "reverb"]).then(function () {
  return w.render({
    srate: 48000, length: 4 * 48000,             // frames: two bars at 120
    chain: [{ uid: "d", id: "drum_machine", sliders: { 1: 2 } }, { uid: "r", id: "reverb" }],
    time: { tempo: 120, playing: true, position: 0 },
    midi: [[1.5, 0x99, 38, 120]],                // seconds from the start of the render
    input: null,                                 // or [left, right] for effects
    loop: true,                                  // seamless: the end's tails sound at the start
    compensate: true                             // the chain's latency taken out
  });
}).then(function (out) { /* out.outputs: [Float32Array, Float32Array]; out.pdc; out.states; out.errors */ });
```

Chain items are as in `NULLFXNode.Chain` plus `files` (`{ sliderN or N: { channels, srate, data } }`,
what `setFile`/`setFiles` hand over). `loop` plays the job twice, the transport jumping back to
`time.position` at the end of the first pass as a REAPER loop does, and returns the second pass.
`states` holds what each effect saves afterwards (`getState()`), `errors` the effects that were
missing or failed. A change of a knob is heard after the next render, not while it plays.

## How close to REAPER

`test/nulltest.js` renders every effect (and GFX version) in ysfx, the JSFX engine REAPER's
code is built on, and in JavaScript: defaults, every slider at its minimum and maximum and
seeded random settings, at 44.1 and 96 kHz. The largest difference must stay below 1e-6
(−120 dB); most effects are bit-identical. The interfaces were compared with the reference
images in `assets/img/gfx/` (rendered by `tools/render_gfx_shots.sh`); the only differences
are from font hinting.

The translator keeps EEL2's own rules: `==` within 0.00001, `%` and bit operators on integers,
memory indexes rounded by +0.00001, denormals flushed where EEL2 flushes them, `rand()` from
the same Mersenne Twister and seed, `^` as power, and the operator precedence of EEL2's
grammar. Nothing is evaluated at runtime: effects are translated ahead of time into static
files.

## Instruments, MIDI and saved state

Instruments (no audio inputs, such as `drum_machine`) are listed under `instruments` in
`fx/index.json`. `midirecv`/`midisend` work: send events with `chain.midi([[time, msg1, msg2,
msg3], ...])` (times in seconds on the audio clock; `chain.midiClear()` drops the ones not
played yet; `chain.setTimeAt(time, transport)` moves the transport at an exact sample), or pass `midi` and `times` in `processorOptions` for an offline render.
The null test plays the same MIDI into ysfx and JavaScript.

`@serialize` runs too: `effect.getState()` returns the values the effect writes (a plain
array, in single precision as REAPER saves them), `effect.setState(state)` reads them back,
and `chain.setState(uid, state)` does it in the worklet; `await chain.getState(uid)` reads
what an effect in the worklet saves now (4.2: the noise profile Noise Reduction learnt while it
played, or read from its Noise File), for the page to store with its project. A GFX view that edits state (the drum pattern) hands changes over with
`view.takeState()`; values the page sends to the audio (`pokes`) and short flags the audio
sends back (`flash`) are listed per effect in `tools/build.js`, and so is memory the audio
keeps up to date for the view (`view`, copied at every peek): Changes (after 4.6) hands over
`VIEW` (its progression and the 36 lead notes of the current chord, layout in `cg_view` of
`changes.jsfx`) and `CNT` (the notes sounding per channel), which a pads page reads from the
`live` message as `m.view` (`[{ base, data }]`).

Files of `filename:N,path` lines (Drum Kit's kits, 4.3) are handed over by the page:
`FX.filenames` lists them (`{ N: "null_jsfx_kits/swirly.flac", ... }`),
`NULLFXNode.fetchFiles(FX, base, [N, ...])` fetches and decodes them from `base` + path, or
`base(path)` when it is a function (the kits and Sample Keys' instruments: `"https://raw.githubusercontent.com/koulaxizis/null-jsfx-sounds/<commit>/" + path.replace("null_jsfx_kits/", "sets/kits/").replace("null_jsfx_keys/", "sets/keys/")`, the commit of `sounds.lock`) (audio
at the file's own rate through an `OfflineAudioContext` at that rate, so the browser does not
resample it; a `.txt` as its numbers, read like `file_var`), and `chain.setFiles(uid, files)`
gives them to the effect, which runs `@init` again and reads them. Drum Kit reads kit `k` from
files `k` (the FLAC) and `k + 32` (its map): fetch those two when its Kit slider changes (Sample
Keys likewise, when its Instrument slider changes). The worklet has two outputs, so Drum Kit's Groups outputs 3-8 are not heard on the web yet. The null
test reads the same files from `DATA/Data` (`tools/fetch_sounds.sh`), decoded by
`test/decode_audio.cpp` with the native plugins' reader.

Not supported yet: keyboard input in `@gfx` (`gfx_getchar`), `gfx_showmenu` and images
(`gfx_blit` and friends).

## Check

```sh
web/test/run.sh          # build check, runtime tests, null test (builds ysfx once)
node web/tools/build.js  # after changing anything in DATA/ or tools/
```

MIT License, like NULL JSFX.

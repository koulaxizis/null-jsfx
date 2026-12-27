# NULL JSFX: GFX, VST3 and CLAP versions

Every NULL JSFX plugin can have two extra versions next to the original JSFX in
`DATA/Effects/null_jsfx/`:

| Version | Where | Name in the host |
|---|---|---|
| JSFX GFX | `DATA/Effects/null_jsfx/gfx/<name>_gfx.jsfx` | `JS: NULL <Name> GFX` |
| VST3 / CLAP | `native/plugins/<name>/` | `<Name>` by `NULL JSFX` |

All three sound the same. CI checks it: `gfx_<name>` must match the JSFX exactly and
`compare_<name>` (the CLAP build) to within 1e-5 at 44.1 and 96 kHz.

They also look the same. One Slider plugins draw the same 360x240 design: the nulljsfx.tech dark palette
with a silver accent (never the site purple), a header with the logo, "NULL JSFX" above the
plugin name and the category on the right. One Slider plugins have a display card on top and
a horizontal slider card below. The look lives in two files that must stay in step:

- `DATA/Effects/null_jsfx/gfx/null_gfx.jsfx-inc` for the GFX JSFX (`ng_*` functions, `NG_*` colours)
- `native/common/NullUI.hpp` and `NullTheme.hpp` for VST3/CLAP (the same helpers by the same names)

`plugins/tilt` and `gfx/tilt_gfx.jsfx` are the reference for everything below.

## Adding a One Slider plugin

### 1. GFX JSFX: `DATA/Effects/null_jsfx/gfx/<name>_gfx.jsfx`

- Start from the plain JSFX. The audio code (`@init`, `@slider`, `@block`, `@sample`) stays
  **identical**. The `gfx_<name>` test renders both versions and compares them with tolerance 0.
- Header: `desc:NULL <Name> GFX`, add `gui` to the tags, the same category and footer lines,
  then `import null_gfx.jsfx-inc` after the footer. Give the slider label a `-` prefix
  (`slider1:50<0,100,1>-Amount`) so REAPER hides its own slider and shows the interface.
- Set `gfx_ext_retina = 1;` in `@init`. Move the `@slider` code into `function update()` and
  call `update();` from `@slider`, so the interface can re-run it after a change.
- Meters and scopes may read audio in `@sample` (`ng_tap(spl0, spl1)`, peak followers into
  new variables), but must never change what the plugin outputs. Use variables of your own
  (not ones the audio code uses) and a memory area the plugin does not use for `ng_tap_init`.
- `@gfx 360 240`, then:
  ```
  ng_one_slider_begin("NAME");      // header + display card (interior 24..336 x 62..156)
  ... the display ...
  ng_set_slider(ng_one_slider_control("LABEL", #caption, #value, "LEFT", "RIGHT",
                slider1, lo, hi, default, bipolar), step) ? update();
  ng_end();
  ```
- The display shows what the plugin does, and every plugin shows something meaningful: a
  frequency response (`ng_plot`, `ng_grid_freq`, `ng_freq_x`, `ng_lin_y`, `ng_line_to`), a
  transfer curve (`ng_grid`), level and gain-reduction meters (`ng_meter`, `ng_gr_meter`), a
  waveform (`ng_scope`) or a vectorscope for stereo plugins (`ng_vector`).

### 2. VST3/CLAP: `native/plugins/<name>/`

- `DistrhoPluginInfo.h`: copy Tilt's and change the name (the plugin name without "NULL"),
  URI `https://nulljsfx.tech/plugins/<name>`, CLAP id `tech.nulljsfx.<name>`, a unique
  4-character `DISTRHO_PLUGIN_UNIQUE_ID` (not used by any other plugin in `plugins/`), and the
  VST3 categories and CLAP features. Keep `DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1`. If the JSFX
  sets `pdc_delay`, set `DISTRHO_PLUGIN_WANT_LATENCY 1` and report the same latency.
- `<Name>DSP.hpp`: a framework-free C++ port of the JSFX audio code, computed in `double` like
  EEL2, with the same order of operations so the output matches. Things that bite:
  - EEL2 `==` and `!=` are fuzzy (|a - b| < 0.00001); `===` is exact. `x % y` works on
    integers (both sides truncated). `a ^ b` is pow. Memory and unset variables start at 0.
  - `@init` runs at load and on every sample-rate change or reset; `@slider` runs after it
    and whenever the slider moves; `@block` before every block (ysfx uses 512-sample blocks
    in the test); `@sample` per sample.
  - `srate` is the sample rate; `$pi` is `3.141592653589793`.
  - Arrays in JSFX memory become `std::vector<double>` (or fixed arrays) sized for the
    largest sample rate the code supports; allocate in `setSampleRate`, never in `process`.
- `Plugin.cpp`: derive from `NullOneSliderPlugin` (`common/NullPlugin.hpp`) with the slider's
  name, symbol, min, max, default and unit, exactly as in the JSFX. Implement `getLabel`,
  `getDescription`, `getUniqueId`, `valueChanged`, `onActivate`, `sampleRateChanged` and
  `process` (the base class owns DPF's `activate` and `run`: it applies the parameter changes
  first, on the audio thread, so `valueChanged` never races `process`). In `process`, also fill `taps` (`taps.push(l, r)`, `inLevel`, `outLevel`, `gr`) if the
  display needs them.
- `UI.cpp`: derive from `NullOneSliderUI` (`common/NullUI.hpp`) and draw the **same display**
  as the GFX JSFX in `drawDisplay()` with the matching helpers (`setPlot`, `gridFreq`,
  `freqX`, `linY`, `curve`, `grid`, `meter`, `grMeter`, `scope`, `vectorscope`). Set
  `animated = true` in the Info when the display shows live audio. Override `formatCaption`
  and `formatValue` to match the GFX JSFX's texts.
- The default comparison tolerance is 1e-5. If a plugin cannot reach it for a reason that
  is not a bug (say, a float-only library function), put the arguments in
  `plugins/<name>/compare_args.txt` (e.g. `--tol 1e-4`) with a comment line explaining why.

### 3. Check

```sh
tests/run.sh DATA/Effects/null_jsfx/gfx/<name>_gfx.jsfx            # lint + render the GFX JSFX
native/scripts/build.sh --test --plugins "<name>"                  # build + compare_<name> + gfx_<name>
tools/gfx_render/build.sh                                          # once; prints the renderer path
tests/.build/gfx_render DATA/Effects/null_jsfx/gfx/<name>_gfx.jsfx out.png 720 480 <value>
native/scripts/screenshot.sh <name> out.png <value>                # the VST3/CLAP interface (Linux)
```

Look at both screenshots side by side: they should match.

## Adding an Essentials or Advanced plugin (knob layout)

`plugins/delay` and `gfx/delay_gfx.jsfx` are the reference. The layout is a header, a display
card (height `display`) and a controls card of rows of 6 cells: knobs for numeric sliders,
selectors (pill with arrows) for enum sliders. More than 2 rows of controls go on tabs. The width
is 480 and the height fits the display and the rows: the example below is one row without tabs
(480x294, like Vibrato); Delay, with two rows on tabs, is 480x408. Instruments and meters are wider.

### 1. GFX JSFX: `DATA/Effects/null_jsfx/gfx/<name>_gfx.jsfx`

Copy `<name>.jsfx`, prefix every slider label with `-`, `import null_gfx.jsfx-inc`, move the
`@slider` code into `function update()` (called from `@slider`), then:

```
@gfx 480 294
ng_knobs_begin("DELAY", "ESSENTIALS", 480, 120, 1, 0);    // name, category, width, display h, rows, tabs (delay_gfx: 2, 1)
// draw the display in ng_vx, ng_vy, ng_vw, ng_vh
ng_row(5);
ng_knob_ctl(1, "TIME", #v, 0, 2000, 250, 1, 0) ? update(); // slider index, label, value text, range, default, step, bipolar
ng_select_ctl(4, "SYNC", "OFF|ON", 0) ? update();
```

`ng_tabs("BAND 1|BAND 2", sel)` before the rows switches pages. Never call `slider()` directly
(the lint rejects it); write sliders with `ng_slider_set(idx, v)`.

### 2. VST3/CLAP: `native/plugins/<name>/`

- `<Name>Sliders.hpp`: one `SliderInfo` per JSFX slider in order (`step`, and `options` for enums).
- `<Name>DSP.hpp`: the JSFX maths in C++, in double where the JSFX computes. Snap 0.1-step
  parameters back to the JSFX grid in double before use (a float 0.3 detunes LFOs).
- `Plugin.cpp`: a `NullMultiPlugin`; `valueChanged` re-runs the `@slider` code; `setLatency`
  where the JSFX sets `pdc_delay`; `DISTRHO_PLUGIN_WANT_TIMEPOS` for tempo; values for the
  display go through `taps` (or a plugin-local struct for more than the Taps hold).
- `UI.cpp`: a `NullKnobsUI` with a `Layout` (title, category, width, display, tabs, rows,
  sliders, controls) and the same display in `drawDisplay()`; `formatValue` for custom text.
- `DistrhoPluginInfo.h`: plain name, unique ID, categories, UI size = the `@gfx` size.

`rand()` cannot be matched natively: use an exact Park-Miller step in doubles, as `riser.jsfx`.

### 3. Check

`compare_<name>` sets every slider (defaults, each at min and max, random sets) at 44.1 and
96 kHz, and `state_<name>` checks that the saved state comes back exactly through short stream
reads and writes. Build with `cmake -S native -B native/build-x -DNULL_TESTS=ON -DNULL_PLUGINS="<name>"`
and `ctest`, then compare `gfx_render` (at 2x the `@gfx` size) with `screenshot.sh <name> out.png ""`.

## Adding an instrument (`drum_machine` is the model)

An instrument is a JSFX with `//category: Instruments`, `in_pin:none` and stereo `out_pin`s that
plays from MIDI (`midirecv` in `@block`, queued and played at its offset in `@sample`; every
message received is also sent on with `midisend`, so a second instrument after it can be
layered) and,
where it has a sequencer, from the transport (`play_state`, `beat_position`, `tempo`). REAPER
re-runs `@init` at every transport start, so state the user edits (a pattern) is guarded by a
flag and kept with `@serialize`. The lint accepts the category, the pins and the MIDI builtins;
`jsfx_test` sends instruments a GM note every 1/8 s; the web build lists them under `instruments` in
`web/fx/index.json`, and orOS Studio plays them on instrument tracks.

The VST3/CLAP sets `DISTRHO_PLUGIN_IS_SYNTH`, `WANT_MIDI_INPUT`, `WANT_MIDI_OUTPUT` (`process()`
first writes every incoming event back out with `writeMidiEvent`), `WANT_TIMEPOS` and, for edited
data, `WANT_STATE` (`NullMultiPlugin(sliders, count, states)`, the state as text). `process()` turns
the transport into a beat position like the JSFX and calls `reset()` on a play start, as REAPER
re-runs `@init`. The UI reads live values from `NullTaps::aux[]`/`extra` and asks the DSP for
one-off actions (a preview) through `NullTaps::request`. `compare_<name>` detects an instrument
by its pins and plays notes into both builds with the transport running at 120 bpm, and checks
the MIDI passed on byte for byte, at the same sample. An
instrument gets no Rack module.

## Adding a MIDI effect (`chords` and `scale` are the models)

A MIDI effect is a JSFX with `//category: MIDI` and the four standard pins: MIDI in, MIDI out,
the audio passes through untouched (`spl0 = spl0;` so the lint sees an output). All its work is in
`@block`: every message from `midirecv` gets an absolute time (samples since `@init` plus its
offset), what it causes goes into a queue ordered by time (stable for equal times), and the
messages due before the end of the block go out with `midisend` at their offsets. So a strum or a
delay can reach past the block, and the result does not depend on the host's block size. Every
note-on sent is remembered with the key (channel * 128 + note) that made it: the key's note-off
ends exactly those notes (a strum note still waiting is dropped instead), a pitch two keys share
starts again and ends with the last key, all notes off (CC 120/123) releases the channel's keys
first; everything else passes through in order. `ext_noinit = 1` keeps notes in flight across a
transport start. `native/common/NullMidiNotes.hpp` is that engine in C++ (the same steps as the
JSFX's `cd_*`/`sc_*` functions), `NullMidiTaps.hpp` sends its output through DPF (SysEx, which a
JSFX never sees, passes through at its frame) and puts the sounding notes and held keys into
`Taps::aux[]` as bits, and `NullKeyboardUI.hpp` draws the display's keyboard and chips.

The VST3/CLAP sets `DISTRHO_PLUGIN_WANT_MIDI_INPUT` and `_OUTPUT`, keeps 2 inputs and 2 outputs
(hosts that only load effects into an effect slot accept it), VST3 category `Fx|Tools` and CLAP
features `note-effect`, `utility`. `compare_<name>`, `presets_<name>` and `gfx_<name>` detect the
category and send a stream of MIDI (overlapping notes on three channels, repeated note-ons,
velocity-0 note-offs, pressure, pitch bend, sustain, program changes, all notes off) and compare
every message sent, byte for byte and at the same sample, besides the audio; the web null test
(`web/test/nulltest.js`) does the same against the translated JavaScript. The web build lists MIDI
effects apart in `web/fx/index.json` (`"midi"`). A MIDI effect gets no Rack module.

## Factory presets (`tools/presets/<name>.json`)

Every plugin's presets live in `tools/presets/<name>.json` as `[["Preset Name", {"Slider": value}], ...]`
(slider names as in the `.jsfx` without the unit, enum sliders by option label, values on the
slider's step; anything not given keeps the default; a "Default" preset comes first by itself).
`tools/build_presets.py` writes from them `<name>.jsfx.rpl` and `gfx/<name>_gfx.jsfx.rpl` (REAPER's
preset menu), the preset block at the end of `@init` of the GFX JSFX plus the `ng_presets()` call
at the end of its `@gfx` (the selector in the header, `ng_pre_*` in `null_gfx.jsfx-inc`), and
`plugins/<name>/FactoryPresets.hpp`, which `NullUI` picks up for the same selector in the VST3/CLAP.
CI runs `build_presets.py --check`; `presets_<name>` renders every preset in the JSFX and the CLAP.
A plugin UI that overrides `onMouse` calls `presetMouse(ev)` first, and one that draws over the
base in `onNanoDisplay` calls `drawPresetMenu()` at the end.

## The Rack (`plugins/rack/`)

"Rack" by NULL JSFX is a VST3/CLAP host for up to 8 NULL modules, like Kilohearts Snap Heap;
REAPER users get the same chains as FX chains (`tools/build_chains.py`). There is no rack.jsfx.
Each slot has On, Mix, Band (Full, Low, Mid, High on the rack's two crossovers), Channel
(Stereo, Mid, Side, Left, Right) and Lane (A, B); 8 macros, 2 LFOs, an envelope follower and a
16-step sequencer drive up to 32 modulation routes.

- **Lanes**: with every slot on lane A (the default) the slots run in series. Put slots on lane
  B and lane A and lane B each run the rack input through their own slots, in slot order; the
  shorter lane is delayed to line up with the longer one (the rack reports the longer lane's
  latency) and Lane Mix blends them (0 = A, 100 = B). With no slot on B, Lane Mix does nothing.
- **Feedback loop**: Feedback (0..95 %) sends the output of slot Feedback To back into the input
  of slot Feedback From (either order), one 128-sample processing chunk later, through a DC
  blocker, a 40 Hz low cut, a 12 kHz high cut and a soft clip. At 0 nothing changes.
- **Step sequencer**: source `seq`: 16 step values (0..1), Steps (1..16), Rate (Hz) or Sync
  (the LFO note values; synced, the steps follow the host's beat), Glide (a ramp from the
  previous step over that share of each step). The UI draws the steps as bars to drag over.
- **Parameters** are numbered for good (hosts store them by index): 22 globals, then 29 per
  slot (On, Mix, Band, Channel, Value 1-25), then, appended after them, Seq Steps, Seq Rate,
  Seq Sync, Seq Glide, Seq Step 1-16, Lane Mix, Feedback, Feedback From, Feedback To and
  S1-S8 Lane (254..285). New parameters only ever go at the end, and every new feature must
  sound like nothing at its default, so older sessions load and sound the same.
- **State**: "slots" (8 module ids, comma separated), "routes" (`source>slot.value:depth`,
  `;` separated, e.g. `seq>2.1:0.5`) and "preset". New features add keys or sources, never
  change what an existing string means.
- `modules/<id>.hpp`: one adapter per plugin (`nulljsfx::Module`, `common/NullModule.hpp`)
  that drives the plugin's DSP exactly like its `Plugin.cpp`. CMake lists them in
  `generated/NullModules.hpp`; `-DNULL_MODULES="a;b"` limits the list for a quick build.
  `module_<id>` checks each adapter against its JSFX like `compare_<id>`. A new plugin gets
  a module unless it is a meter or needs buses other than a sidechain. A plugin with a
  sidechain input also derives from
  `rack::KeyedModule` (`RackKeyed.hpp`): the Rack gives it the rack input (the dry signal,
  lined up with the module) as its key, and `module_<id>` feeds the JSFX the track on its
  sidechain pins (Sidechain Ducker). A file slider is not a module value (Convolution: the
  built-in rooms only; build_chains.py numbers module values without file sliders).
- `RackEngine.hpp`: the engine, framework-free; `Plugin.cpp` and `UI.cpp` around it.
- `RackPresets.hpp`: generated by `tools/build_chains.py` from the FX chains plus its
  `RACK_PRESETS` (routing and macro presets REAPER chains cannot hold); `--check` in CI. A
  `RACK_PRESETS` entry can put slots on `lane="B"`, set the globals `lane_mix`, `feedback`,
  `fb_from`, `fb_to`, `seq_steps`, `seq_rate`, `seq_sync`, `seq_glide` and `seq` (a list of up
  to 16 step values) and route from `seq`; a preset that uses lanes, the loop or the sequencer
  gets no .RfxChain (Rack only, like `RACK_ONLY`). A plugin that is not a Rack module (Loudness
  Meter) can be a slot: the REAPER chain keeps it, the Rack preset leaves it out. Macro 1 of
  the multi-module presets is the amount of the effect and Macro 2 a second character control
  (named in `tools/site_chains.json`); a REAPER chain holds one route per slider.
- `test/rack_test.cpp` (`rack_test`): every preset renders, a single slot is bit-exact with
  its module, band splits sum flat, channel routing leaves the other side untouched, modulation,
  lanes line up, the loop repeats and decays, the sequencer steps, the ducker's key lines up.
  `test/RackEngineV1.hpp` is a frozen copy of the 2.1 engine: every preset that does not use
  the newer features must render bit for bit like it (also with Lane Mix, the loop's ends and
  the sequencer moved), which keeps older sessions sounding the same.

## Building

```sh
native/scripts/build.sh                 # every plugin, VST3 + CLAP -> native/dist/{VST3,CLAP}/NULL JSFX/
native/scripts/build.sh --test          # also the comparison tests (Linux/macOS; builds ysfx if needed)
native/scripts/build.sh --plugins "a;b" # only some plugins
native/scripts/build.sh --dpf DIR       # offline: a local DPF checkout (with dgl/src/pugl-upstream)
```

DPF is fetched at the pinned commit and every `third_party/dpf/*.patch` is applied on top, in name
order. A local `--dpf` checkout needs them applied by hand (`git apply`). `state-load.patch`: the
CLAP and VST3 state parser no longer ends a string early when the host hands the state over in
short reads. `state-reject.patch`: the CLAP wrapper rejects a state that holds none of the
sections it writes (random bytes, another plugin's data) instead of accepting it.
`single-sample-blocks.patch`: a host block size of 1 sample is legal and no longer prints a DPF
assertion. `surround-bus.patch`: a 12-channel VST3 bus (the surround beds) is a 7.1.4 speaker
arrangement and a 16-channel one (Ambi HOA Decoder's outputs) 9.1.6 (Steinberg `k91_6_W`: the 7.1.4
bed, then Tsl Tsr Lw Rw); DPF gave them none, which failed pluginval's bus layout test. `program-state.patch`: after a VST3
state load the Current Program parameter reports the program the state restored (DPF loaded it
but kept reporting the old one, which failed pluginval's discrete state test at strictness 10).
`ambisonic-bus.patch`: a VST3 bus of four ports whose port group has the symbol `ambix_foa`
(Ambi Encoder's outputs, Ambi Binaural's inputs) is first-order Ambisonics in ACN order
(`kAmbi1stOrderACN`); DPF called every 4-port bus quadraphonic. Sixteen ports in a group
`ambix_hoa3` are third order (`kAmbi3rdOrderACN`: ACN 0 to 3 on bits 20 to 23, ACN 4 to 15 on bits
38 to 49). DPF calls `initPortGroup()` only for a group id below the number of groups, so a plugin
whose only group is the Ambisonics one must give it the id 0, or the group keeps no symbol. CLAP
and LV2 see plain channels in one port. `vst3-idle-params.patch`: a parameter the host sets through the VST3 edit
controller (`setParamNormalized`) reaches the plugin at once. Our plugins are one VST3 component
(`DISTRHO_PLUGIN_WANT_DIRECT_ACCESS`), and DPF applied such a value only in its separate-controller
build, so a host that calls no `process()` (REAPER with its audio engine stopped, a script's
`TrackFX_SetParamNormalized`) saw, showed and saved the old value until audio ran. The ctest
`vst3params_<name>` (`test/vst3_param_test.cpp`) checks it for every plugin.
`transport-frame.patch`: the song position in samples (`TimePosition::frame`) comes from CLAP's
`song_pos_seconds` (else `song_pos_beats` at the tempo) and VST3's `project_time_in_samples`, never
from a free-running counter (CLAP `steady_time`, VST3 `continuous_time_in_samples`): REAPER's
`steady_time` does not start at the song position, so Spectral Edit's CLAP applied no edit. The
harness gives `steady_time` an unrelated start; ctests `steady_none_spectral_edit` (`--steady -1`)
and `beats_timeline_spectral_edit` (`--timeline beats`) check the other cases.
`vst3-reaper-take.patch`: in REAPER, a VST3 take FX's frame is the take's time (project position -
item position + start offset / playrate), read through REAPER's `IReaperHostApplication`. REAPER
hands a VST3 take FX the project position, while a JSFX take FX gets the take's time as
`play_position` and a CLAP as `song_pos_seconds`, so Spectral Edit's VST3 cut at the wrong place.
A track FX and other hosts keep the project position. The ctest `vst3take_spectral_edit`
(`vst3_param_test --take`) checks it against a stand-in of REAPER's interface.
`clap-reset.patch`: the CLAP `reset()` clears the plugin at once, by a deactivate and activate on the calling thread
(as DPF's VST3 `setProcessing(false/true)` does), instead of asking the host for a restart. REAPER
carried that restart out later, at a random point of a render, and the cleared delay line of a
latency plugin left a gap of digital silence as long as its latency (2047 samples in Spectral
Edit). The ctest `reset_<name>` (`test/reset_test.cpp`) checks it for every plugin.
`vst3-pitchbend.patch`: a VST3 host sends pitch bend as the parameter that `IMidiMapping` assigns
to it, normalised 0..1. DPF turned it back into the 14-bit value as `normalized * 16384` clamped to
16384, so full up (1.0, as REAPER sends it) gave an MSB of 128, which is no MIDI data byte, and Wind
and Violin bent down by the whole range instead of up. The clamp is now 16383; the center 0.5 stays
8192. The ctest `vst3bend_<name>` (`vst3_param_test --pitchbend`) checks it for every plugin with
MIDI input.
`render-mode.patch` (2026-12-24): `Plugin::isOfflineProcessing()` says whether the host renders
offline: VST3 `setupProcessing` with `kOffline`, or the CLAP `clap.render` extension (which the
patch adds, with its header) set to `CLAP_RENDER_OFFLINE`; false where the host never says (LV2).
Drum Kit and Sample Keys read a new kit or instrument inside `process()` when it is true, or when
their blocks come faster than real time (`common/NullRenderSpeed.hpp`; REAPER informs plugins only
with a preference). The ctests `changes_<name>` and `offline_<name>` check both ways.

Requirements: CMake 3.15+, a C++17 compiler, Git. Linux also needs `libgl1-mesa-dev libx11-dev
libxcursor-dev libxext-dev libxrandr-dev libdbus-1-dev`; Windows needs Visual Studio 2022 and Git
Bash. `.github/workflows/native.yml` builds all three OSes and uploads `NULL-JSFX-VST3-CLAP-<OS>`
(VST3 and CLAP) and `NULL-JSFX-JSFX` (plain and GFX JSFX), each with `INSTALL.txt`; a published
release gets them as zips.

DPF ([DISTRHO Plugin Framework](https://github.com/DISTRHO/DPF), ISC) is fetched at a pinned
commit, with the patches above. `third_party/dpf/null-jsfx.patch` makes the CLAP wrapper call
`clap_host_latency::changed()` only inside `activate()`, as the CLAP spec asks (a latency change
while active requests a restart), and flushes subnormal output samples to zero in every format;
both are checked by clap-validator. It also sets flush-to-zero and denormals-are-zero (SSE MXCSR,
or FZ in the AArch64 FPCR) for the duration of every `run()` and restores the host's mode after,
so decaying filter and feedback state on the silence after a signal costs no microcode assists
on a host that does not set them itself. The font is Noto Sans (SIL OFL 1.1, `common/fonts/`),
embedded at configure time as `NullFonts.h` from `common/fonts/embedded/`: a subset with the characters
the interfaces draw (Latin, Greek, common punctuation and symbols) and no hinting, about 130 KB a weight
instead of 620 KB, written by `tools/subset_fonts.py` (never by hand) and proved to draw every kept
character like the full font by `tests/font_subset_test.c` (CI, Linux); the GFX JSFX ask REAPER for "Noto Sans" with a
negative size so every OS uses the em size, and the JSFX package ships the fonts to install. On MSVC the Khronos GL headers in
`third_party/khronos` (MIT) fill in the GL 2.0 types Windows lacks.

-- Part B, the open REAPER confirmations of the Bible on main b1d0de5. CASE[3] picks: c48, c49, c38, c43.
-- Renders go to results\partb\<case>\, the MIDI and the values to the log.
local r = reaper; local M = dofile(ROOT .. "harness\\lib.lua"); local say = M.say
local W = CASE[3]; local OUT = ROOT .. "results\\partb\\" .. W
local SRC = ROOT .. "results\\src\\"

-- native names as REAPER lists them, by the JSFX's display name
local function forms(js)
  local desc; for l in io.lines(M.FX .. js .. ".jsfx") do desc = l:match("^desc:%s*(.-)%s*$"); if desc then break end end
  local disp = desc:gsub("^NULL ", ""); local o = { jsfx = "JS:null_jsfx/" .. js .. ".jsfx", gfx = "JS:null_jsfx/gfx/" .. js .. "_gfx.jsfx" }
  for line in io.lines(ROOT .. "results\\fxnames.txt") do
    local full = line:match("^([^\t]+)"); local pre, nm = full:match("^(%u+%d?i?): (.-) %(NULL JSFX%)")
    if pre and nm == disp then if pre:find("^CLAP") then o.clap = full:gsub(": ", ":", 1) elseif pre:find("^VST3") then o.vst3 = full:gsub(": ", ":", 1) end end
  end
  return o
end
local function newtrack(P, name, nch)
  local n = r.CountTracks(P); r.InsertTrackInProject(P, n, 0); local t = r.GetTrack(P, n)
  r.GetSetMediaTrackInfo_String(t, "P_NAME", name, true); if nch then r.SetMediaTrackInfo_Value(t, "I_NCHAN", nch) end
  return t
end
-- one track per form; set(fx) for the JSFX (sliders by name, real values), copied by name to the native forms
local function config(P, name, js, ev, setup, list)
  local F = forms(js); local defs = M.defs(M.FX .. js .. ".jsfx"); local jt, ji; local out = {}
  for _, f in ipairs(list or { "jsfx", "clap", "vst3" }) do
    local t = newtrack(P, name .. "-" .. f); if ev then M.midi(t, 0, ev.len, ev) end
    local i = r.TrackFX_AddByName(t, F[f], false, -1); if i < 0 then error("not added " .. tostring(F[f])) end
    if f == "jsfx" or f == "gfx" then
      if setup then setup(t, i, defs) end; if f == "jsfx" then jt, ji = t, i end
    else
      for _, e in ipairs(defs.list) do local v = M.js_get(jt, ji, e); if e.log then v = math.floor(v * 1e9 + 0.5) / 1e9 end; M.native_set(f, t, i, e, v) end
    end
    out[#out + 1] = t
  end
  local o = {}; for _, e in ipairs(defs.list) do local _, fv = r.TrackFX_GetFormattedParamValue(jt, ji, e.idx, ""); o[#o + 1] = e.name .. "=" .. fv end
  say(name, "| JSFX:", table.concat(o, ", "))
  return out
end
local function setjs(t, i, defs, name, v)
  local e = defs[name]; if not e then error("no slider " .. name) end
  if type(v) == "string" then local k; for j, s in ipairs(e.enum) do if s == v then k = j - 1 end end; if not k then error("no label " .. v) end; v = k end
  r.TrackFX_SetParam(t, i, e.idx, e.log and math.log(v) or v)
end
local function evlog(name, ev)
  for _, e in ipairs(ev) do local s = { "EV", name }; for _, x in ipairs(e) do s[#s + 1] = tostring(x) end; say(table.concat(s, " ")) end
end
local function render_all(P, tracks, dir, a, b) M.reset_all(P); M.render_tracks(P, tracks, dir, a, b); r.Audio_Init(); M.wait(0.5) end
local function cat(...) local o = {}; for _, t in ipairs { ... } do for _, x in ipairs(t) do o[#o + 1] = x end end; return o end

local CASES = {}

-- C48: every instrument, a sustained note bent full up and full down in steps, JSFX / CLAP / VST3
CASES.c48 = function(P)
  local ev = { len = 4, { "n", 0.30, 1.90, 69, 100 }, { "b", 0.90, 8191 }, { "b", 1.50, 0 }, { "n", 2.10, 3.70, 69, 100 }, { "b", 2.70, -8192 }, { "b", 3.30, 0 } }
  evlog("c48", ev)
  local tr = {}
  for _, js in ipairs { "bass", "choir", "fm", "keys", "mallets", "modal_piano", "music_box", "organ", "pluck", "sample_keys", "sampler", "string_ensemble", "synth", "violin", "wind", "granular", "kick", "percussion", "drum_kit", "drum_machine" } do
    for _, t in ipairs(config(P, js, js, ev)) do tr[#tr + 1] = t end
  end
  render_all(P, tr, OUT, 0, 4.5)
end

-- C49: Percussion fills mid-bar, Pluck Laiko Bouzouki chord, Wind Flute release and bend at range 12
local PL = { { "n", 0.50, 0.74, 62, 100 }, { "n", 0.75, 0.99, 64, 100 }, { "n", 1.00, 1.24, 65, 100 }, { "n", 1.25, 1.49, 67, 100 }, { "n", 1.50, 1.74, 69, 100 },
  { "n", 1.75, 1.99, 67, 100 }, { "n", 2.00, 2.24, 65, 100 }, { "n", 2.25, 2.49, 64, 100 },
  { "n", 2.5, 4.0, 50, 100 }, { "n", 2.5, 4.0, 57, 100 }, { "n", 2.5, 4.0, 62, 100 }, { "n", 2.5, 4.0, 65, 100 }, { "n", 4.5, 5.0, 74, 127 } }
CASES.c49 = function(P)
  local tr = {}
  local function add(x) for _, t in ipairs(x) do tr[#tr + 1] = t end end
  local keys = { len = 21, { "n", 5.0, 5.05, 33, 100 }, { "n", 11.0, 11.05, 34, 100 } }
  local none = { len = 21 }
  evlog("perc-keys", keys)
  local syr = function(t, i, d) setjs(t, i, d, "World Groove", "Syrtos") end
  add(config(P, "perc-keys", "percussion", keys, syr)); add(config(P, "perc-none", "percussion", none, syr))
  local pl = { len = 6 }; for _, e in ipairs(PL) do pl[#pl + 1] = e end; evlog("pluck", pl)
  add(config(P, "pluck-laiko", "pluck", pl, function(t, i) M.wait(M.PRESET_WAIT); if not r.TrackFX_SetPreset(t, i, "Laiko Bouzouki") then error("preset Laiko Bouzouki") end end))
  add(config(P, "pluck-default", "pluck", pl))
  -- Flute: seven D5 notes (release check), then at Bend Range 12: +full, 0, -full, 0 (A), and -full directly (B)
  local rel = { len = 8 }; for k = 0, 6 do rel[#rel + 1] = { "n", 0.5 + k, 1.1 + k, 74, 100 } end; evlog("wind-rel", rel)
  add(config(P, "wind-rel", "wind", rel))
  local bend = { len = 8, { "n", 0.5, 4.5, 74, 100 }, { "b", 1.0, 8191 }, { "b", 2.0, 0 }, { "b", 3.0, -8192 }, { "b", 4.0, 0 },
    { "n", 5.0, 7.0, 74, 100 }, { "b", 5.5, -8192 }, { "b", 6.5, 0 } }
  evlog("wind-b12", bend)
  add(config(P, "wind-b12", "wind", bend, function(t, i, d) setjs(t, i, d, "Bend Range", 12) end))
  render_all(P, tr, OUT, 0, 21)
end

-- C38: TrackFX_SetParamNormalized with the audio engine stopped. Tilt in all forms on the source; a value set (a) with
-- the device closed, (b) with the device open and the transport stopped; read back at once and rendered right away.
-- (c) a project saved with the value, opened again with the device closed and rendered.
CASES.c38 = function(P)
  local F = forms("tilt"); local tr = {}
  for _, f in ipairs { "jsfx", "gfx", "clap", "vst3" } do
    local t = newtrack(P, "tilt-" .. f); M.add_item(t, SRC .. "src.wav", 0, 8); r.TrackFX_AddByName(t, F[f], false, -1); tr[#tr + 1] = t
  end
  local function amount(t) for p = 0, r.TrackFX_GetNumParams(t, 0) - 1 do local _, n = r.TrackFX_GetParamName(t, 0, p, ""); if M.clean(n) == "Amount" then return p end end end
  local function show(tag)
    local o = {}; for _, t in ipairs(tr) do local p = amount(t); local _, n = r.GetSetMediaTrackInfo_String(t, "P_NAME", "", false)
      local _, fv = r.TrackFX_GetFormattedParamValue(t, 0, p, ""); o[#o + 1] = string.format("%s norm %.4f '%s'", n, r.TrackFX_GetParamNormalized(t, 0, p), fv) end
    say(tag, table.concat(o, " | "))
  end
  r.SetEditCurPos(0, false, false); r.OnPlayButton(); M.wait(0.5); r.OnStopButton(); M.wait(0.3)
  show("start")
  -- (a) device closed
  r.Audio_Quit(); M.wait(0.3)
  for _, t in ipairs(tr) do r.TrackFX_SetParamNormalized(t, 0, amount(t), 0.25) end
  show("a: set 0.25 with the device closed, read at once"); M.wait(1.0); show("a: 1 s later")
  M.render_tracks(P, tr, OUT .. "\\a-closed", 0, 8); show("a: after the render")
  r.Audio_Init(); M.wait(1.0)
  -- (b) device open, transport stopped
  for _, t in ipairs(tr) do r.TrackFX_SetParamNormalized(t, 0, amount(t), 0.75) end
  show("b: set 0.75 with the device open, stopped, read at once"); M.wait(1.0); show("b: 1 s later")
  M.render_tracks(P, tr, OUT .. "\\b-open-stopped", 0, 8); show("b: after the render")
  M.render_tracks(P, tr, OUT .. "\\b2-again", 0, 8)
  -- (c) saved, reopened with the device closed, rendered
  r.OnPlayButton(); M.wait(0.5); r.OnStopButton(); M.wait(0.3)
  r.Main_SaveProjectEx(P, OUT .. "\\c38.rpp", 0)
  r.Audio_Quit(); r.Main_openProject("noprompt:" .. OUT .. "\\c38.rpp"); M.wait(1.0)
  local Q = r.EnumProjects(-1); tr = {}; for i = 0, r.CountTracks(Q) - 1 do tr[#tr + 1] = r.GetTrack(Q, i) end
  show("c: reopened with the device closed")
  M.render_tracks(Q, tr, OUT .. "\\c-reopened", 0, 8)
  r.Audio_Init(); M.wait(0.5)
end

-- C43: the vocal-tuning actions on a synthetic sung item (results/src/vocal.wav, notes off pitch by known cents):
-- Transcribe (Pitch to MIDI, command 40436), then Tune with MIDI targets with the JSFX, and with the CLAP.
local function load_script(name) NULL_JSFX_TEST = true; local m = dofile(r.GetResourcePath() .. "\\Scripts\\null_jsfx\\" .. name); NULL_JSFX_TEST = nil; return m end
local function notes_of(t)
  local o = {}
  for k = 0, r.CountTrackMediaItems(t) - 1 do local it = r.GetTrackMediaItem(t, k); local tk = r.GetActiveTake(it)
    if tk and r.TakeIsMIDI(tk) and r.GetMediaItemInfo_Value(it, "B_MUTE") == 0 then
      local _, n = r.MIDI_CountEvts(tk)
      for j = 0, n - 1 do local _, _, mu, s, e, _, p, v = r.MIDI_GetNote(tk, j)
        o[#o + 1] = string.format("%.3f-%.3f:%d", r.MIDI_GetProjTimeFromPPQPos(tk, s), r.MIDI_GetProjTimeFromPPQPos(tk, e), p) end
    end
  end
  return o
end
local function describe(P)
  for i = 0, r.CountTracks(P) - 1 do local t = r.GetTrack(P, i); local _, n = r.GetSetMediaTrackInfo_String(t, "P_NAME", "", false)
    local fx = {}
    for k = 0, r.TrackFX_GetCount(t) - 1 do local _, fn = r.TrackFX_GetFXName(t, k, ""); local vals = {}
      for p = 0, r.TrackFX_GetNumParams(t, k) - 1 do local _, pn = r.TrackFX_GetParamName(t, k, p, "")
        if pn:find("^Target") or pn:find("^Scale") or pn:find("^Dromos") or pn:find("^Retune") or pn:find("^Mix") or pn:find("^No Note") then
          local _, fv = r.TrackFX_GetFormattedParamValue(t, k, p, ""); vals[#vals + 1] = pn .. "=" .. fv end end
      fx[#fx + 1] = fn .. " {" .. table.concat(vals, ", ") .. "}" end
    local sends = {}
    for s = 0, r.GetTrackNumSends(t, 0) - 1 do local d = r.GetTrackSendInfo_Value(t, 0, s, "P_DESTTRACK"); local _, dn = r.GetSetMediaTrackInfo_String(d, "P_NAME", "", false)
      sends[#sends + 1] = string.format("%s (audio %d, midi %d)", dn, r.GetTrackSendInfo_Value(t, 0, s, "I_SRCCHAN"), r.GetTrackSendInfo_Value(t, 0, s, "I_MIDIFLAGS")) end
    say(string.format("track %d '%s' mute %d mainsend %d items %d | fx: %s | sends: %s", i, n, r.GetMediaTrackInfo_Value(t, "B_MUTE"), r.GetMediaTrackInfo_Value(t, "B_MAINSEND"),
      r.CountTrackMediaItems(t), table.concat(fx, "; "), table.concat(sends, "; ")))
  end
end
CASES.c43 = function(P)
  local tune = load_script("null_jsfx_tune_with_midi_targets.lua"); local trans = load_script("null_jsfx_transcribe_vocal_to_midi.lua")
  for _, mode in ipairs { "jsfx", "clap" } do
    if mode == "clap" then P = M.newproj(48000) end
    local v = newtrack(P, "Vocal"); M.add_item(v, SRC .. "vocal.wav", 0, 6)
    if mode == "clap" then if r.TrackFX_AddByName(v, "CLAP:Pitch Correction (NULL JSFX)", false, -1) < 0 then error("CLAP Pitch Correction") end end
    r.GetSet_LoopTimeRange(true, false, 0, 6, false)
    r.SetOnlyTrackSelected(v)
    if mode == "jsfx" then
      local t0 = r.time_precise(); trans.run(); say("transcribe took", string.format("%.2f s", r.time_precise() - t0))
      local tt; for i = 0, r.CountTracks(P) - 1 do local t = r.GetTrack(P, i); local _, n = r.GetSetMediaTrackInfo_String(t, "P_NAME", "", false); if n == "Tuning targets (MIDI)" then tt = t end end
      say("targets after transcribe:", tt and table.concat(notes_of(tt), " ") or "NO TARGETS TRACK")
      describe(P)
    end
    r.SetOnlyTrackSelected(v)
    local t0 = r.time_precise(); tune.run(); say(mode, "tune took", string.format("%.2f s", r.time_precise() - t0))
    say(mode, "right after tune (transport stopped, engine", r.Audio_IsRunning(), "):"); describe(P)
    local tt, cp
    for i = 0, r.CountTracks(P) - 1 do local t = r.GetTrack(P, i); local _, n = r.GetSetMediaTrackInfo_String(t, "P_NAME", "", false)
      if n == "Tuning targets (MIDI)" then tt = t elseif n:find("NULL Pitch Correction") then cp = t end end
    if mode == "clap" then
      -- the targets track is new here: give it the sung notes (the true notes), as the user would draw them
      local it = r.GetTrackMediaItem(tt, 0); local tk = it and r.GetActiveTake(it)
      if tk then for l in io.lines(SRC .. "vocal-notes.txt") do local a, b, n = l:match("(%S+) (%S+) (%S+)")
        r.MIDI_InsertNote(tk, false, false, r.MIDI_GetPPQPosFromProjTime(tk, tonumber(a)), r.MIDI_GetPPQPosFromProjTime(tk, tonumber(b)), 0, tonumber(n), 100, true) end; r.MIDI_Sort(tk) end
    end
    say(mode, "targets:", table.concat(notes_of(tt), " "))
    r.SetMediaTrackInfo_Value(v, "B_MUTE", 0)
    M.render_tracks(P, { v, cp }, OUT .. "\\" .. mode, 0, 6.2)
    describe(P)
    r.Main_SaveProjectEx(P, OUT .. "\\c43-" .. mode .. ".rpp", 0)
  end
end

M.go(function()
  local P = M.newproj(48000); r.RecursiveCreateDirectory(OUT, 0)
  CASES[W](P)
  r.Main_SaveProjectEx(r.EnumProjects(-1), OUT .. "\\" .. W .. "-final.rpp", 0)
end)

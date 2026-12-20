-- NULL JSFX: tests of the vocal-tuning actions in DATA/Scripts/null_jsfx/ with a mock of the
-- REAPER API: "Tune with MIDI targets" (the JSFX and the CLAP, its DPF state), "Transcribe vocal
-- to target notes" (the cleanup and the target item) and "Tune audition" (plays a moved note).
-- Run: lua5.4 tests/scripts/tune_actions_test.lua (from the repository root)
local DIR = "DATA/Scripts/null_jsfx/"
local fails = 0
local function check(what, ok)
  if not ok then print("FAIL " .. what); fails = fails + 1 end
end
local function near(what, got, want, tol)
  if math.abs(got - want) > (tol or 1e-9) then
    print(("FAIL %s: %.9f, want %.9f"):format(what, got, want)); fails = fails + 1
  end
end

---------------------------------------------------------------------------------------------
-- a small project: tracks with items, FX, sends; enough of the API for the three actions

local P
local function dpf_state(pairs_)
  local t = { "__dpf_parameters_begin__" }
  for _, kv in ipairs(pairs_) do t[#t + 1] = kv[1]; t[#t + 1] = kv[2] end
  t[#t + 1] = "__dpf_parameters_end__"
  return table.concat(t, "\0") .. "\0\254\0"
end

-- Pitch Correction's parameters as REAPER names them (JSFX: the slider names with units)
local PC_JS = { "Key", "Scale", "Retune Speed (ms)", "Humanize (%)", "Transpose (semitones)", "Sensitivity (%)",
  "Mix (%)", "Target", "Vibrato Rate (Hz)", "Vibrato Depth (cents)", "Dromos", "No Note" }
local PC_DEF = { 0, 0, 20, 20, 0, 50, 100, 0, 5, 0, 0, 0 }
local PC_NAT = { "Key", "Scale", "Retune Speed", "Humanize", "Transpose", "Sensitivity", "Mix", "Target",
  "Vibrato Rate", "Vibrato Depth", "Dromos", "No Note" }

-- kind: nil (as 4.5), "old" (Pitch Correction before 4.5: no No Note) or "empty" (a name REAPER
-- knows but loads nothing for: only the Bypass, Wet and Delta that REAPER adds to every FX)
local function new_fx(name, kind)
  local fx = { name = name, p = {} }
  if kind == "empty" then
    fx.name = "JS: " .. name:gsub("^JS:", "")
  elseif name:find("Pitch Correction") then
    local names = name:find("^JS") and PC_JS or PC_NAT
    for i, n in ipairs(names) do
      if not (kind == "old" and n == "No Note") then fx.p[#fx.p + 1] = { name = n, v = PC_DEF[i], n = 0 } end
    end
  else
    fx.p[1] = { name = "Threshold", v = -40, n = 0 }
  end
  for _, n in ipairs({ "Bypass", "Wet", "Delta" }) do fx.p[#fx.p + 1] = { name = n, v = 0, n = 0 } end
  return fx
end
local MOD -- the module of the CLAP state code, for a CLAP the stand-in inserts

local function new_track(name)
  return { name = name, items = {}, fx = {}, sends = {}, mute = 0, mainsend = 1, recinput = 0 }
end

local function new_item(track, pos, len, midi)
  local it = { track = track, pos = pos, len = len, sel = false, mute = 0, take = { midi = midi or false, notes = {} } }
  it.take.item = it
  return it
end

local known_fx = {
  ["JS:null_jsfx/pitch_correction.jsfx"] = "JS: NULL Pitch Correction",
  ["CLAP:Pitch Correction (NULL JSFX)"] = "CLAP: Pitch Correction (NULL JSFX)",
  ["JS:NULL Pitch Correction"] = "JS: NULL Pitch Correction",
  ["JS:null_jsfx/pitch_to_midi.jsfx"] = "JS: NULL Pitch to MIDI",
}
local function index_of(t, x) for i, v in ipairs(t) do if v == x then return i end end end

local function fresh(tracks, loop_a, loop_b)
  P = { tracks = tracks, loop = { loop_a or 0, loop_b or 0 }, undo_open = 0, undo_name = nil, msgs = {},
        clap_state = {}, cmds = {}, play = 0, playpos = 0, cursor = 0, apply_notes = {} }
end

local function chunk_of(tr)
  local t = { "<TRACK", "NAME \"" .. tr.name .. "\"", "<FXCHAIN" }
  for _, fx in ipairs(tr.fx) do
    if fx.name:find("^CLAP") then
      t[#t + 1] = '<CLAP "' .. fx.name .. '" tech.nulljsfx.pitch-correction ""'
      t[#t + 1] = "CFG 4 0 0 \"\""
      t[#t + 1] = "<STATE"
      local enc = fx.mod.b64enc(fx.state)
      for i = 1, #enc, 128 do t[#t + 1] = enc:sub(i, i + 127) end
      t[#t + 1] = ">"
      t[#t + 1] = ">"
    else
      t[#t + 1] = "<JS " .. fx.name .. ' ""'
      t[#t + 1] = ">"
    end
  end
  t[#t + 1] = ">"
  t[#t + 1] = ">"
  return table.concat(t, "\n")
end

reaper = {
  CountTracks = function() return #P.tracks end,
  GetTrack = function(_, i) return P.tracks[i + 1] end,
  GetSelectedTrack = function(_, i)
    for _, t in ipairs(P.tracks) do if t.sel then if i == 0 then return t end; i = i - 1 end end
  end,
  SetOnlyTrackSelected = function(tr) for _, t in ipairs(P.tracks) do t.sel = (t == tr) end end,
  GetSetMediaTrackInfo_String = function(tr, k, v, set)
    assert(k == "P_NAME")
    if set then tr.name = v end
    return true, tr.name
  end,
  GetMediaTrackInfo_Value = function(tr, k)
    if k == "IP_TRACKNUMBER" then return index_of(P.tracks, tr) end
    if k == "B_MUTE" then return tr.mute end
  end,
  SetMediaTrackInfo_Value = function(tr, k, v)
    if k == "B_MUTE" then tr.mute = v elseif k == "B_MAINSEND" then tr.mainsend = v
    elseif k == "I_RECINPUT" then tr.recinput = v else error(k) end
  end,
  InsertTrackAtIndex = function(i) table.insert(P.tracks, i + 1, new_track("")) end,
  DeleteTrack = function(tr) table.remove(P.tracks, index_of(P.tracks, tr)) end,
  Main_OnCommand = function(cmd)
    P.cmds[#P.cmds + 1] = cmd
    if cmd == 40062 then -- duplicate the selected track (its items and FX), the copy selected
      local src = reaper.GetSelectedTrack(0, 0)
      local d = new_track(src.name)
      for _, it in ipairs(src.items) do d.items[#d.items + 1] = new_item(d, it.pos, it.len) end
      for _, fx in ipairs(src.fx) do
        local c = new_fx(fx.name); c.mod = fx.mod; c.state = fx.state; d.fx[#d.fx + 1] = c
        c.p = {}
        for i, q in ipairs(fx.p) do c.p[i] = { name = q.name, v = q.v, n = q.n } end
      end
      d.mute = src.mute
      table.insert(P.tracks, index_of(P.tracks, src) + 1, d)
      reaper.SetOnlyTrackSelected(d)
    elseif cmd == (P.apply_cmd or 40436) then -- apply FX (MIDI output): the notes Pitch to MIDI hears, in the active take
      for _, t in ipairs(P.tracks) do
        for _, it in ipairs(t.items) do
          if it.sel then
            it.take = { midi = true, item = it, notes = {} }
            for _, n in ipairs(P.apply_notes) do
              if n.s >= it.pos and n.s < it.pos + it.len then it.take.notes[#it.take.notes + 1] = n end
            end
          end
        end
      end
    end
  end,
  kbd_getTextFromCmd = function(cmd)
    -- REAPER 7.86's name, measured on Christos's PC 2026-12-20; a test can set an older name or id
    if cmd == (P.apply_cmd or 40436) then return P.apply_name or "Item: Apply track/take FX to items (MIDI output)" end
    if cmd == 40437 then return "Item: Apply track/take FX to items (mono output)" end
    return ""
  end,
  TrackFX_GetCount = function(tr) return #tr.fx end,
  TrackFX_GetFXName = function(tr, f) return true, tr.fx[f + 1].name end,
  TrackFX_AddByName = function(tr, name, _, pos)
    local n = known_fx[name]
    local kind = P.fx_kind and P.fx_kind[name]
    if not n or P.no_fx or kind == "unknown" then return -1 end
    assert(pos == -1000)
    local fx = new_fx(kind == "empty" and name or n, kind)
    if fx.name:find("^CLAP") then
      fx.mod = MOD
      fx.state = dpf_state({ { "key", "0" }, { "target", "0" }, { "no_note", "0" } })
    end
    table.insert(tr.fx, 1, fx)
    P.added = (P.added or 0) + 1
    return 0
  end,
  TrackFX_Delete = function(tr, f) table.remove(tr.fx, f + 1) end,
  TrackFX_CopyToTrack = function(src, i, dst, j, move)
    assert(src == dst and move)
    local fx = table.remove(src.fx, i + 1)
    table.insert(dst.fx, j + 1, fx)
  end,
  TrackFX_GetNumParams = function(tr, f) return #tr.fx[f + 1].p end,
  TrackFX_GetParamName = function(tr, f, p) return true, tr.fx[f + 1].p[p + 1].name end,
  TrackFX_SetParam = function(tr, f, p, v) tr.fx[f + 1].p[p + 1].v = v end,
  TrackFX_SetParamNormalized = function(tr, f, p, n)
    local fx = tr.fx[f + 1]
    if not fx.name:find("^CLAP") then fx.p[p + 1].n = n end -- a CLAP while stopped: nothing (C38)
  end,
  GetTrackStateChunk = function(tr) return true, chunk_of(tr) end,
  SetTrackStateChunk = function(tr, chunk)
    -- read back the CLAP's state, as REAPER loads it
    local body = chunk:match("<STATE\n(.-)\n>")
    for _, fx in ipairs(tr.fx) do
      if fx.name:find("^CLAP") then fx.state = fx.mod.b64dec(body) end
    end
    P.chunk_set = (P.chunk_set or 0) + 1
    P.last_chunk = chunk
  end,
  CreateTrackSend = function(src, dst)
    src.sends[#src.sends + 1] = { dst = dst, srcchan = 0, midiflags = 31 }
    return #src.sends - 1
  end,
  SetTrackSendInfo_Value = function(tr, cat, i, k, v)
    assert(cat == 0)
    if k == "I_SRCCHAN" then tr.sends[i + 1].srcchan = v elseif k == "I_MIDIFLAGS" then tr.sends[i + 1].midiflags = v end
  end,
  GetSet_LoopTimeRange = function() return P.loop[1], P.loop[2] end,
  CountTrackMediaItems = function(tr) return #tr.items end,
  GetTrackMediaItem = function(tr, i) return tr.items[i + 1] end,
  GetMediaItemInfo_Value = function(it, k)
    if k == "D_POSITION" then return it.pos elseif k == "D_LENGTH" then return it.len elseif k == "B_MUTE" then return it.mute end
  end,
  SetMediaItemInfo_Value = function(it, k, v) assert(k == "B_MUTE"); it.mute = v end,
  IsMediaItemSelected = function(it) return it.sel end,
  SetMediaItemSelected = function(it, v) it.sel = v end,
  SelectAllMediaItems = function(_, v) for _, t in ipairs(P.tracks) do for _, it in ipairs(t.items) do it.sel = v end end end,
  GetActiveTake = function(it) return it.take end,
  TakeIsMIDI = function(tk) return tk.midi end,
  GetItemStateChunk = function(it) return true, ("<ITEM\nPOSITION %.9f\nLENGTH %.9f\nIGUID {1}\n<SOURCE WAVE\n>\n>"):format(it.pos, it.len) end,
  AddMediaItemToTrack = function(tr) local it = new_item(tr, 0, 0); tr.items[#tr.items + 1] = it; return it end,
  SetItemStateChunk = function(it, chunk)
    assert(not chunk:find("GUID"), "a copied item keeps its GUID")
    it.pos = tonumber(chunk:match("POSITION ([%d%.]+)")); it.len = tonumber(chunk:match("LENGTH ([%d%.]+)"))
  end,
  SplitMediaItem = function(it, at)
    if at <= it.pos or at >= it.pos + it.len then return nil end
    local right = new_item(it.track, at, it.pos + it.len - at)
    it.len = at - it.pos
    table.insert(it.track.items, index_of(it.track.items, it) + 1, right)
    return right
  end,
  DeleteTrackMediaItem = function(tr, it) table.remove(tr.items, index_of(tr.items, it)) end,
  CreateNewMIDIItemInProj = function(tr, a, b)
    local it = new_item(tr, a, b - a, true); tr.items[#tr.items + 1] = it; return it
  end,
  -- 960 ticks per second, the item starting at tick 0
  MIDI_GetProjTimeFromPPQPos = function(tk, ppq) return tk.item.pos + ppq / 960 end,
  MIDI_GetPPQPosFromProjTime = function(tk, t) return (t - tk.item.pos) * 960 end,
  MIDI_GetNote = function(tk, i)
    local n = tk.notes[i + 1]
    if not n then return false end
    if n.ppq then return true, n.sel or false, false, n.sp, n.ep, 0, n.p, 100 end
    return true, false, false, (n.s - tk.item.pos) * 960, (n.e - tk.item.pos) * 960, 0, n.p, 100
  end,
  MIDI_InsertNote = function(tk, sel, mute, sp, ep, ch, p, vel)
    tk.notes[#tk.notes + 1] = { ppq = true, sp = sp, ep = ep, p = p, sel = sel }
  end,
  MIDI_Sort = function(tk) P.sorted = true end,
  Undo_BeginBlock2 = function() P.undo_open = P.undo_open + 1 end,
  Undo_EndBlock2 = function(_, name) P.undo_open = P.undo_open - 1; P.undo_name = name end,
  PreventUIRefresh = function() end,
  TrackList_AdjustWindows = function() end,
  UpdateArrange = function() end,
  ShowMessageBox = function(m) P.msgs[#P.msgs + 1] = m; return 1 end,
}

NULL_JSFX_TEST = true

---------------------------------------------------------------------------------------------
-- Tune with MIDI targets
local T = dofile(DIR .. "null_jsfx_tune_with_midi_targets.lua")
MOD = T

-- base64 round trip, the DPF state edit
for _, s in ipairs({ "", "a", "ab", "abc", "abcd", "\0\254\0", dpf_state({ { "key", "0" } }) }) do
  check("base64 round trip of " .. #s .. " bytes", T.b64dec(T.b64enc(s)) == s)
end
check("base64 of a known DPF state", T.b64enc("__dpf_parameters_begin__\0amount\00060\0__dpf_parameters_end__\0\254\0")
  == "X19kcGZfcGFyYW1ldGVyc19iZWdpbl9fAGFtb3VudAA2MABfX2RwZl9wYXJhbWV0ZXJzX2VuZF9fAP4A")
local old = dpf_state({ { "key", "2" }, { "scale", "1" }, { "retune", "40" }, { "mix", "50" }, { "target", "0" }, { "dromos", "3" } })
local new = T.dpf_set(old, { target = 1, scale = 0, dromos = 0, retune = 20, mix = 100, no_note = 1 })
check("dpf_set changes and appends", new == dpf_state({ { "key", "2" }, { "scale", "0" }, { "retune", "20" }, { "mix", "100" },
  { "target", "1" }, { "dromos", "0" }, { "no_note", "1" } }))
check("dpf_set refuses a state without parameters", T.dpf_set("__dpf_state_begin__\0", { target = 1 }) == nil)
check("form", T.form("JS: NULL Pitch Correction GFX") == "js" and T.form("CLAP: Pitch Correction (NULL JSFX)") == "clap"
  and T.form("VST3: Pitch Correction (NULL JSFX)") == "vst3" and T.form("VST: ReaTune (Cockos)") == nil)

-- 1. the JSFX is inserted; a targets track with an item over the time selection
do
  local voc = new_track("Lead Vox")
  voc.items = { new_item(voc, 4, 10) }
  voc.fx = { new_fx("JS: NULL Tilt") }
  local other = new_track("Drums")
  fresh({ other, voc }, 5, 9)
  voc.sel = true
  T.run()
  local dup, targ = P.tracks[3], P.tracks[4]
  check("duplicate named", dup.name == "Lead Vox (NULL Pitch Correction)")
  check("original muted, copy not", voc.mute == 1 and dup.mute == 0)
  check("Pitch Correction first", dup.fx[1].name == "JS: NULL Pitch Correction" and dup.fx[2].name == "JS: NULL Tilt")
  local p = dup.fx[1].p
  check("JSFX values", p[8].v == 1 and p[2].v == 0 and p[11].v == 0 and p[3].v == 20 and p[7].v == 100 and p[12].v == 1)
  check("Key, Humanize untouched", p[1].v == 0 and p[4].v == 20)
  check("targets track", targ.name == "Tuning targets (MIDI)" and targ.mainsend == 0)
  check("targets item over the time selection", #targ.items == 1 and targ.items[1].pos == 5 and targ.items[1].len == 4)
  check("MIDI-only send to the copy", #targ.sends == 1 and targ.sends[1].dst == dup and targ.sends[1].srcchan == -1
    and targ.sends[1].midiflags == 0)
  check("MIDI input", targ.recinput == 4096 | (63 << 5))
  check("one undo point", P.undo_open == 0 and P.undo_name == "NULL: Tune with MIDI targets")
  check("no message", #P.msgs == 0)
end

-- 2. a CLAP already on the vocal is moved first and its state written; an existing targets
--    track is used (no new item)
do
  local voc = new_track("Vox")
  voc.items = { new_item(voc, 0, 3) }
  local clap = new_fx("CLAP: Pitch Correction (NULL JSFX)")
  clap.mod = T
  clap.state = dpf_state({ { "key", "4" }, { "scale", "2" }, { "retune", "50" }, { "humanize", "20" }, { "transpose", "0" },
    { "sensitivity", "50" }, { "mix", "60" }, { "target", "0" }, { "vibrato_rate", "5" }, { "vibrato_depth", "0" }, { "dromos", "2" },
    { "no_note", "0" } })
  voc.fx = { new_fx("JS: NULL Tilt"), clap }
  local targ0 = new_track("Tuning targets (MIDI)")
  targ0.items = { new_item(targ0, 0, 3, true) }
  fresh({ voc, targ0 })
  voc.sel = true
  T.run()
  local dup = P.tracks[2]
  check("CLAP moved first", dup.fx[1].name:find("^CLAP") ~= nil)
  check("CLAP state written", P.chunk_set == 1 and dup.fx[1].state == dpf_state({ { "key", "4" }, { "scale", "0" }, { "retune", "20" },
    { "humanize", "20" }, { "transpose", "0" }, { "sensitivity", "50" }, { "mix", "100" }, { "target", "1" },
    { "vibrato_rate", "5" }, { "vibrato_depth", "0" }, { "dromos", "0" }, { "no_note", "1" } }))
  local lines_ok = true
  for l in P.last_chunk:match("<STATE\n(.-)\n>"):gmatch("[^\n]+") do if #l > 128 then lines_ok = false end end
  check("state lines of at most 128 characters", lines_ok)
  check("no new targets track", #P.tracks == 3 and P.tracks[3] == targ0 and #targ0.items == 1)
  check("send from the existing targets track", #targ0.sends == 1 and targ0.sends[1].dst == dup)
end

-- 3. refusals: no track, the tuned copy itself; Pitch Correction missing gives a message
do
  fresh({ new_track("A") })
  T.run()
  check("no track: message, no undo", #P.msgs == 1 and P.undo_name == nil)
  local c = new_track("A (NULL Pitch Correction)"); c.sel = true
  fresh({ c })
  T.run()
  check("tuned copy: message, nothing done", #P.msgs == 1 and #P.tracks == 1)
  local v = new_track("V"); v.sel = true
  fresh({ v })
  P.no_fx = true
  T.run()
  check("missing plugin: message", #P.msgs == 1 and P.msgs[1]:find("not found") ~= nil and P.undo_open == 0)
end

-- 4. a JS name REAPER knows but loads nothing for is removed and the next form tried; a form
--    without No Note (older than 4.5) is passed over for one that has it
do
  local v = new_track("V"); v.items = { new_item(v, 0, 2) }; v.sel = true
  fresh({ v })
  P.fx_kind = { ["JS:null_jsfx/pitch_correction.jsfx"] = "empty", ["JS:NULL Pitch Correction"] = "old" }
  T.run()
  local dup = P.tracks[2]
  check("empty and old forms passed over for the CLAP", #dup.fx == 1 and dup.fx[1].name:find("^CLAP") ~= nil)
  check("CLAP set up, no message", P.chunk_set == 1 and #P.msgs == 0)
end

-- 5. only an older Pitch Correction: it is used, and a message says it has no No Note
do
  local v = new_track("V"); v.items = { new_item(v, 0, 2) }; v.sel = true
  fresh({ v })
  P.fx_kind = { ["JS:null_jsfx/pitch_correction.jsfx"] = "old", ["JS:NULL Pitch Correction"] = "unknown",
    ["CLAP:Pitch Correction (NULL JSFX)"] = "unknown" }
  T.run()
  local dup = P.tracks[2]
  check("older form used", #dup.fx == 1 and dup.fx[1].name == "JS: NULL Pitch Correction" and dup.fx[1].p[8].v == 1)
  check("older form: message", #P.msgs == 1 and P.msgs[1]:find("No Note", 1, true) ~= nil)
  check("older form: targets still set up", P.tracks[3] and P.tracks[3].name == "Tuning targets (MIDI)" and P.undo_open == 0)
end

-- 6. an older Pitch Correction already on the vocal is kept, with the message
do
  local v = new_track("V"); v.items = { new_item(v, 0, 2) }; v.sel = true
  v.fx = { new_fx("JS: NULL Pitch Correction", "old") }
  fresh({ v })
  T.run()
  check("older form on the track kept", #P.tracks[2].fx == 1 and P.added == nil)
  check("older form on the track: message", #P.msgs == 1 and P.msgs[1]:find("No Note", 1, true) ~= nil)
end

---------------------------------------------------------------------------------------------
-- Transcribe vocal to target notes
local R = dofile(DIR .. "null_jsfx_transcribe_vocal_to_midi.lua")

do
  local c = R.clean({
    { s = 1.07, e = 1.57, p = 60 },  -- -> 1.00..1.50
    { s = 1.59, e = 1.99, p = 60 },  -- 20 ms after the last, same pitch: joined -> 1.00..1.92
    { s = 2.07, e = 2.12, p = 62 },  -- 50 ms long: dropped
    { s = 2.27, e = 3.07, p = 64 },  -- -> 2.20..3.00
    { s = 0.5, e = 0.9, p = 55 },    -- before the range: cut to 1.0 -> gone (end 0.83 < 1)
    { s = 3.0, e = 4.5, p = 65 },    -- cut at the end of the range -> 2.93..4.00
  }, 1, 4)
  check("clean count", #c == 3)
  if #c == 3 then
    near("joined start", c[1].s, 1.0); near("joined end", c[1].e, 1.92); check("joined pitch", c[1].p == 60)
    near("third start", c[2].s, 2.2); near("third end", c[2].e, 3.0)
    near("cut end", c[3].e, 4.0)
  end
  check("apply command by name (REAPER 7.86)", R.apply_command() == 40436)
  P.apply_name = "Item: Apply track/take FX to items as new take (MIDI output)"
  check("apply command by its older name", R.apply_command() == 40436)
  P.apply_name = "Apply track/take FX to items (MIDI output)"
  check("apply command without the section prefix", R.apply_command() == 40436)
  P.apply_name = "Item: Apply track/take FX to items (mono output)"
  check("a mono or stereo variant is not taken", R.apply_command() == nil)
  P.apply_name, P.apply_cmd = nil, 41999
  check("apply command searched by name elsewhere", R.apply_command() == 41999)
  P.apply_cmd = nil
end

do
  local voc = new_track("Vox")
  voc.items = { new_item(voc, 2, 6), new_item(voc, 10, 2) }
  voc.fx = { new_fx("JS: NULL Tilt") }
  local targ0 = new_track("Tuning targets (MIDI)")
  local oldt = new_item(targ0, 3, 2, true)
  targ0.items = { oldt }
  fresh({ voc, targ0 }, 3, 7)
  voc.sel = true
  P.apply_notes = { { s = 3.57, e = 4.07, p = 67 }, { s = 4.57, e = 5.57, p = 69 } }
  R.run()
  check("temporary track removed", #P.tracks == 2 and P.tracks[1] == voc and P.tracks[2] == targ0)
  check("vocal untouched", #voc.items == 2 and voc.items[1].pos == 2 and voc.items[1].len == 6 and voc.fx[1].name == "JS: NULL Tilt")
  check("old target item muted", oldt.mute == 1)
  local it = targ0.items[2]
  check("new target item over the range", it and it.pos == 3 and it.len == 4)
  if it then
    local n = it.take.notes
    check("two notes", #n == 2)
    if #n == 2 then
      near("note 1 start", n[1].sp, (3.5 - 3) * 960, 1e-6); near("note 1 end", n[1].ep, (4.0 - 3) * 960, 1e-6)
      check("note pitches", n[1].p == 67 and n[2].p == 69)
    end
  end
  check("undo with the count", P.undo_open == 0 and P.undo_name == "NULL: Transcribe vocal to target notes (2 notes)")
  check("message about the muted item", #P.msgs == 1 and P.msgs[1]:find("muted") ~= nil)
end

do
  -- no time selection: the selected items; a new targets track under the vocal
  local voc = new_track("Vox")
  local a, b = new_item(voc, 0, 2), new_item(voc, 5, 2)
  b.sel = true
  voc.items = { a, b }
  fresh({ voc })
  voc.sel = true
  P.apply_notes = { { s = 0.5, e = 1.5, p = 60 }, { s = 5.27, e = 6.07, p = 62 } }
  R.run()
  local targ = P.tracks[2]
  check("new targets track", #P.tracks == 2 and targ.name == "Tuning targets (MIDI)" and targ.mainsend == 0)
  check("item over the selected item", targ.items[1].pos == 5 and targ.items[1].len == 2)
  check("only the selected item's note", #targ.items[1].take.notes == 1 and targ.items[1].take.notes[1].p == 62)
end

do
  -- Pitch to MIDI's JS name known to REAPER but nothing loaded: removed, the next form tried,
  -- and with none left the "not found" message, the project as it was
  local voc = new_track("Vox")
  voc.items = { new_item(voc, 0, 2) }
  fresh({ voc })
  voc.sel = true
  P.fx_kind = { ["JS:null_jsfx/pitch_to_midi.jsfx"] = "empty" }
  R.run()
  check("empty Pitch to MIDI: tried and removed", P.added == 1)
  check("empty Pitch to MIDI: not found", #P.msgs == 1 and P.msgs[1]:find("not found") ~= nil)
  check("empty Pitch to MIDI: project as it was", #P.tracks == 1 and P.tracks[1] == voc and #P.cmds == 0)
end

---------------------------------------------------------------------------------------------
-- Tune audition: moving a note plays it, then stops and puts the cursor back
do
  local tk = { notes = { { ppq = true, sp = 0, ep = 480, p = 60, sel = true } }, item = { pos = 10 } }
  local deferred, now, hashn, toggles = nil, 0, 1, {}
  fresh({})
  P.cursor = 3
  reaper.time_precise = function() return now end
  reaper.MIDIEditor_GetActive = function() return "editor" end
  reaper.MIDIEditor_GetTake = function() return tk end
  reaper.ValidatePtr = function() return true end
  reaper.MIDI_GetHash = function() return true, tostring(hashn) end
  reaper.GetPlayState = function() return P.play end
  reaper.GetPlayPosition = function() return P.playpos end
  reaper.GetCursorPosition = function() return P.cursor end
  reaper.SetEditCurPos = function(t) P.cursor = t end
  reaper.OnPlayButton = function() P.play = 1; P.played = P.cursor end
  reaper.OnStopButton = function() P.play = 0 end
  reaper.get_action_context = function() return true, "", 32060, 777 end
  reaper.set_action_options = function() end
  reaper.SetToggleCommandState = function(_, c, v) toggles[c] = v end
  reaper.RefreshToolbar2 = function() end
  reaper.atexit = function() end
  reaper.defer = function(f) deferred = f end
  dofile(DIR .. "null_jsfx_tune_audition.lua")
  check("audition toggle on", toggles[777] == 1)
  tk.notes[1].p = 62; hashn = 2; now = 1
  deferred()
  check("not before the pause", P.play == 0)
  now = 1.2
  deferred()
  near("plays from just before the note", P.played or -1, 10 - 0.12)
  P.playpos = 10.7
  deferred()
  check("stops after the note and puts the cursor back", P.play == 0 and P.cursor == 3)
end

if fails > 0 then
  print(fails .. " check(s) failed")
  os.exit(1)
end
print("tune actions: all checks passed")

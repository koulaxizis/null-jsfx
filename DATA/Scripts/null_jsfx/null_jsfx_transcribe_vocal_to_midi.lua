-- NULL Pitch to MIDI: transcribe vocal to target notes
-- NULL JSFX v4.6 • https://nulljsfx.tech • MIT License
--
-- Turns the sung line of the selected track into MIDI target notes (beta), offline, for "Tune
-- with MIDI targets". Based on the workflow built with orOS Studio (orOS-20261215-tune-hub).
--
--   1. The audio items of the selected track inside the time selection (else the selected items
--      of the track, else all its items) are copied to a temporary track and cut to the range.
--   2. NULL Pitch to MIDI (the plain JSFX, else the GFX, the CLAP or the VST3, the first that
--      really loads, at its default settings: one note at a time, no pitch bend) runs over them through REAPER's own
--      "Item: Apply track/take FX to items (MIDI output)" (REAPER 7.86; older versions call it
--      "... as new take (MIDI output)"). The MIDI it makes is read from each copy's active take.
--   3. The notes are cleaned up: moved earlier by the time Pitch to MIDI needs to be sure of a
--      note (its Stability plus half its analysis window, about 70 ms), notes shorter than
--      80 ms dropped, and notes of the same pitch less than 50 ms apart joined.
--   4. They go into a new MIDI item on the track "Tuning targets (MIDI)" (made under the vocal,
--      with no master send, if there is none). Target items already there in the same range
--      are muted, not deleted. The temporary track is removed. One undo point.
--
-- Then run "Tune with MIDI targets" on the vocal track and correct the notes by ear.

local r = reaper
local TARGETS = "Tuning targets (MIDI)"
local TITLE = "NULL: Transcribe vocal to target notes"
local APPLY_NAME = "Apply track/take FX to items (MIDI output)"
-- the names REAPER has given command 40436, with or without the "Item: " section prefix
local APPLY_NAMES = {
  "Apply track/take FX to items (MIDI output)",              -- REAPER 7.86
  "Apply track/take FX to items as new take (MIDI output)",  -- older versions
}
local DETECT = 0.07    -- seconds Pitch to MIDI is late at its defaults (Stability 40 ms + window)
local SHORTEST = 0.08  -- notes shorter than this are dropped
local JOIN = 0.05      -- same-pitch notes closer than this are joined

local INSERT = {
  "JS:null_jsfx/pitch_to_midi.jsfx",
  "JS:null_jsfx/gfx/pitch_to_midi_gfx.jsfx",
  "JS:NULL Pitch to MIDI",
  "CLAP:Pitch to MIDI (NULL JSFX)",
  "VST3:Pitch to MIDI (NULL JSFX)",
}

local M = {}

-- the cleaned notes ({s, e, p} in project seconds), sorted, inside a..b
function M.clean(notes, a, b)
  local t = {}
  for _, n in ipairs(notes) do
    local s, e = math.max(a, n.s - DETECT), math.min(b, n.e - DETECT)
    if e > s then t[#t + 1] = { s = s, e = e, p = n.p } end
  end
  table.sort(t, function(x, y) return x.s < y.s end)
  local out = {}
  for _, n in ipairs(t) do
    local last = out[#out]
    if last and last.p == n.p and n.s - last.e < JOIN then
      last.e = math.max(last.e, n.e)
    else
      out[#out + 1] = n
    end
  end
  local keep = {}
  for _, n in ipairs(out) do
    if n.e - n.s >= SHORTEST then keep[#keep + 1] = n end
  end
  return keep
end

-- REAPER's "Apply track/take FX to items (MIDI output)" command, found by its exact name
-- (either name of APPLY_NAMES, so the mono, stereo and multichannel variants never match)
function M.apply_command()
  local function is(cmd)
    local t = r.kbd_getTextFromCmd(cmd, 0)
    if not t then return false end
    t = t:gsub("^Item: ", "")
    for _, name in ipairs(APPLY_NAMES) do
      if t == name then return true end
    end
    return false
  end
  if is(40436) then return 40436 end
  for cmd = 40000, 42999 do
    if is(cmd) then return cmd end
  end
end

local function track_name(tr)
  local _, name = r.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)
  return name
end

local function find_track(name)
  for i = 0, r.CountTracks(0) - 1 do
    local t = r.GetTrack(0, i)
    if track_name(t) == name then return t end
  end
end

local function item_span(it)
  local p = r.GetMediaItemInfo_Value(it, "D_POSITION")
  return p, p + r.GetMediaItemInfo_Value(it, "D_LENGTH")
end

-- the audio items to read and the range a..b
local function source(tr)
  local a, b = r.GetSet_LoopTimeRange(false, false, 0, 0, false)
  local all, sel = {}, {}
  for i = 0, r.CountTrackMediaItems(tr) - 1 do
    local it = r.GetTrackMediaItem(tr, i)
    local tk = r.GetActiveTake(it)
    if tk and not r.TakeIsMIDI(tk) then
      all[#all + 1] = it
      if r.IsMediaItemSelected(it) then sel[#sel + 1] = it end
    end
  end
  local items = {}
  if b > a then
    for _, it in ipairs(all) do
      local p, q = item_span(it)
      if q > a and p < b then items[#items + 1] = it end
    end
    return items, a, b
  end
  items = #sel > 0 and sel or all
  a, b = nil, nil
  for _, it in ipairs(items) do
    local p, q = item_span(it)
    a = a and math.min(a, p) or p
    b = b and math.max(b, q) or q
  end
  return items, a, b
end

-- a copy of the item on track t, cut to a..b (nil when nothing is left)
local function copy_to(it, t, a, b)
  local _, chunk = r.GetItemStateChunk(it, "", false)
  chunk = chunk:gsub("\n%s*I?GUID [^\n]*", "")
  local new = r.AddMediaItemToTrack(t)
  r.SetItemStateChunk(new, chunk, false)
  local p, q = item_span(new)
  if p < a then
    local right = r.SplitMediaItem(new, a)
    r.DeleteTrackMediaItem(t, new)
    new = right
  end
  if new and q > b then
    local right = r.SplitMediaItem(new, b)
    if right then r.DeleteTrackMediaItem(t, right) end
  end
  return new
end

-- REAPER adds Bypass, Wet and Delta to every FX's parameters; they say nothing of the plugin
local HOST_PARAMS = { Bypass = true, Wet = true, Delta = true }

-- the first form of INSERT that REAPER really loads (a name it knows but loads nothing for,
-- with no parameter of its own, is removed again and the next one tried)
local function add_pitch_to_midi(t)
  for _, name in ipairs(INSERT) do
    if r.TrackFX_AddByName(t, name, false, -1000) >= 0 then
      for p = 0, r.TrackFX_GetNumParams(t, 0) - 1 do
        local _, n = r.TrackFX_GetParamName(t, 0, p, "")
        if not HOST_PARAMS[n] then return true end
      end
      r.TrackFX_Delete(t, 0)
    end
  end
  return false
end

function M.run()
  local tr = r.GetSelectedTrack(0, 0)
  if not tr then
    r.ShowMessageBox("Select the vocal track first.", TITLE, 0)
    return
  end
  local items, a, b = source(tr)
  if #items == 0 or not a or b <= a then
    r.ShowMessageBox("The selected track has no audio items to read here.", TITLE, 0)
    return
  end
  local cmd = M.apply_command()
  if not cmd then
    r.ShowMessageBox("REAPER's \"" .. APPLY_NAME .. "\" action was not found.", TITLE, 0)
    return
  end
  local idx = math.floor(r.GetMediaTrackInfo_Value(tr, "IP_TRACKNUMBER")) - 1

  r.Undo_BeginBlock2(0)
  r.PreventUIRefresh(1)
  r.InsertTrackAtIndex(idx + 1, false)
  local tmp = r.GetTrack(0, idx + 1)
  r.GetSetMediaTrackInfo_String(tmp, "P_NAME", "NULL transcription (temporary)", true)
  local msg
  local notes = {}
  if not add_pitch_to_midi(tmp) then
    msg = "NULL Pitch to MIDI was not found. Install it with the NULL JSFX Hub or an installer, then run this again."
  else
    r.SelectAllMediaItems(0, false)
    local copies = {}
    for _, it in ipairs(items) do
      local c = copy_to(it, tmp, a, b)
      if c then
        copies[#copies + 1] = c
        r.SetMediaItemSelected(c, true)
      end
    end
    r.Main_OnCommand(cmd, 0)
    for _, c in ipairs(copies) do
      local tk = r.GetActiveTake(c)
      if tk and r.TakeIsMIDI(tk) then
        local i = 0
        while true do
          local ok, _, _, sp, ep, _, pitch = r.MIDI_GetNote(tk, i)
          if not ok then break end
          notes[#notes + 1] = { s = r.MIDI_GetProjTimeFromPPQPos(tk, sp), e = r.MIDI_GetProjTimeFromPPQPos(tk, ep), p = pitch }
          i = i + 1
        end
      end
    end
  end
  r.DeleteTrack(tmp)

  local clean = M.clean(notes, a, b)
  local count = #clean
  if not msg then
    local targ = find_track(TARGETS)
    if not targ then
      r.InsertTrackAtIndex(idx + 1, true)
      targ = r.GetTrack(0, idx + 1)
      r.GetSetMediaTrackInfo_String(targ, "P_NAME", TARGETS, true)
      r.SetMediaTrackInfo_Value(targ, "B_MAINSEND", 0)
    end
    local muted = 0
    for i = 0, r.CountTrackMediaItems(targ) - 1 do
      local it = r.GetTrackMediaItem(targ, i)
      local p, q = item_span(it)
      if q > a and p < b and r.GetMediaItemInfo_Value(it, "B_MUTE") == 0 then
        r.SetMediaItemInfo_Value(it, "B_MUTE", 1)
        muted = muted + 1
      end
    end
    local item = r.CreateNewMIDIItemInProj(targ, a, b, false)
    local tk = r.GetActiveTake(item)
    for _, n in ipairs(clean) do
      r.MIDI_InsertNote(tk, false, false, r.MIDI_GetPPQPosFromProjTime(tk, n.s), r.MIDI_GetPPQPosFromProjTime(tk, n.e), 0, n.p, 100, true)
    end
    r.MIDI_Sort(tk)
    if count == 0 then msg = "No notes were heard in this range (Pitch to MIDI's Threshold is -40 dB)." end
    if muted > 0 then
      msg = (msg and msg .. "\n" or "") .. muted .. " target item(s) already in this range were muted, not deleted."
    end
  end
  r.PreventUIRefresh(-1)
  r.TrackList_AdjustWindows(false)
  r.UpdateArrange()
  r.Undo_EndBlock2(0, TITLE .. " (" .. count .. " notes)", -1)
  if msg then r.ShowMessageBox(msg, TITLE, 0) end
end

if NULL_JSFX_TEST then return M end
M.run()

-- NULL Pitch Correction: tune with MIDI targets
-- NULL JSFX v4.5 • https://nulljsfx.tech • MIT License
--
-- Sets up note-by-note vocal tuning on the selected track (beta). Based on the workflow built
-- with orOS Studio (orOS-20261215-tune-hub).
--
--   1. The vocal track is duplicated as "<name> (NULL Pitch Correction)" and the original is
--      muted, so you can compare the two at any time.
--   2. NULL Pitch Correction goes first on the copy (the plain JSFX, else the GFX, the CLAP or
--      the VST3; one already there is kept and moved first). A name REAPER knows but loads
--      nothing for is skipped, and a form with a No Note parameter (4.5 and later) is preferred;
--      when only an older one is found it is used and a message says so. It gets Target MIDI,
--      Scale Chromatic, Dromos Off, Retune 20 ms, Mix 100 % and No Note Dry: only where a target note is held
--      is the voice tuned, to that note; everywhere else it passes dry.
--   3. A MIDI track "Tuning targets (MIDI)" sends its MIDI (no audio) to the copy and nothing
--      to the master. One that already exists (made by "Transcribe vocal to target notes")
--      is used as it is; otherwise a new one gets an empty MIDI item over the time selection,
--      or over the vocal's items.
--
-- Draw the notes the voice should sing in the targets item; with the "Tune audition" action on
-- you hear each note as you move it. One undo point.
--
-- REAPER does not hand a CLAP plugin new parameter values while its audio engine is stopped
-- (Bible C38), so for the CLAP the values are also written into its saved state.

local r = reaper
local TARGETS = "Tuning targets (MIDI)"
local SUFFIX = " (NULL Pitch Correction)"
local TITLE = "NULL: Tune with MIDI targets"

-- the forms to insert, in this order (the first one REAPER knows is used)
local INSERT = {
  "JS:null_jsfx/pitch_correction.jsfx",
  "JS:null_jsfx/gfx/pitch_correction_gfx.jsfx",
  "JS:NULL Pitch Correction",
  "CLAP:Pitch Correction (NULL JSFX)",
  "VST3:Pitch Correction (NULL JSFX)",
}

-- the values to set: parameter name (the JSFX slider name starts with it), the DPF symbol, the
-- value, and the native range (for a normalized value)
local VALUES = {
  { name = "Target", sym = "target", v = 1, lo = 0, hi = 1 },
  { name = "Scale", sym = "scale", v = 0, lo = 0, hi = 8 },
  { name = "Dromos", sym = "dromos", v = 0, lo = 0, hi = 9 },
  { name = "Retune Speed", sym = "retune", v = 20, lo = 0, hi = 400 },
  { name = "Mix", sym = "mix", v = 100, lo = 0, hi = 100 },
  { name = "No Note", sym = "no_note", v = 1, lo = 0, hi = 1 },
}

local M = {}

-- which form an FX is ("js", "clap", "vst3") when it is NULL Pitch Correction, else nil
function M.form(fxname)
  if not fxname:find("Pitch Correction", 1, true) or not fxname:find("NULL", 1, true) then return nil end
  if fxname:find("^CLAP") then return "clap" end
  if fxname:find("^VST") then return "vst3" end
  return "js"
end

----------------------------------------------------------------------------------------------
-- base64 and the DPF state (web/STATE_FORMATS.md section 3)

local B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"

function M.b64dec(s)
  s = s:gsub("[^%w%+/=]", "")
  local out, bits, n = {}, 0, 0
  for i = 1, #s do
    local c = s:sub(i, i)
    if c == "=" then break end
    bits = (bits << 6) | (B64:find(c, 1, true) - 1)
    n = n + 6
    if n >= 8 then
      n = n - 8
      out[#out + 1] = string.char((bits >> n) & 0xFF)
    end
  end
  return table.concat(out)
end

function M.b64enc(s)
  local out = {}
  for i = 1, #s, 3 do
    local a, b, c = s:byte(i, i + 2)
    local v = (a << 16) | ((b or 0) << 8) | (c or 0)
    for k = 0, 3 do
      if k <= 1 or (k == 2 and b) or (k == 3 and c) then
        local j = (v >> (18 - 6 * k)) & 63
        out[#out + 1] = B64:sub(j + 1, j + 1)
      else
        out[#out + 1] = "="
      end
    end
  end
  return table.concat(out)
end

-- the DPF state with the parameters of `set` (symbol -> number) changed; a symbol the state
-- lacks is added before the end of the parameters. Returns nil when it is not a DPF state.
function M.dpf_set(bytes, set)
  local parts, pos = {}, 1
  while true do
    local z = bytes:find("\0", pos, true)
    if not z then break end
    parts[#parts + 1] = bytes:sub(pos, z - 1)
    pos = z + 1
  end
  local tail = bytes:sub(pos)
  local b, e
  for i, p in ipairs(parts) do
    if p == "__dpf_parameters_begin__" then b = i end
    if p == "__dpf_parameters_end__" then e = i end
  end
  if not b or not e or e < b then return nil end
  local done = {}
  for i = b + 1, e - 2, 2 do
    local v = set[parts[i]]
    if v ~= nil then
      parts[i + 1] = string.format("%d", v)
      done[parts[i]] = true
    end
  end
  local extra = {}
  for _, x in ipairs(VALUES) do
    if set[x.sym] ~= nil and not done[x.sym] then
      extra[#extra + 1] = x.sym
      extra[#extra + 1] = string.format("%d", set[x.sym])
    end
  end
  for k = #extra, 1, -1 do table.insert(parts, e, extra[k]) end
  return table.concat(parts, "\0") .. "\0" .. tail
end

-- the track chunk with the state of the first NULL Pitch Correction CLAP changed; nil when
-- there is none or its state cannot be read
function M.chunk_set(chunk, set)
  local s = chunk:find('<CLAP "CLAP: Pitch Correction (NULL JSFX)"', 1, true)
  if not s then return nil end
  local a = chunk:find("<STATE\n", s, true)
  if not a then return nil end
  local body0 = a + #"<STATE\n"
  local z = chunk:find("\n%s*>", body0)
  if not z then return nil end
  local lines, indent = {}, chunk:sub(body0, z):match("^(%s*)") or ""
  for l in chunk:sub(body0, z):gmatch("[^\n]+") do lines[#lines + 1] = l:gsub("%s", "") end
  local bytes = M.dpf_set(M.b64dec(table.concat(lines)), set)
  if not bytes then return nil end
  local enc, out = M.b64enc(bytes), {}
  for i = 1, #enc, 128 do out[#out + 1] = indent .. enc:sub(i, i + 127) end
  return chunk:sub(1, body0 - 1) .. table.concat(out, "\n") .. chunk:sub(z)
end

----------------------------------------------------------------------------------------------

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

-- the time range to cover: the time selection, else the items of the track
local function range(tr)
  local a, b = r.GetSet_LoopTimeRange(false, false, 0, 0, false)
  if b > a then return a, b end
  a, b = nil, nil
  for i = 0, r.CountTrackMediaItems(tr) - 1 do
    local it = r.GetTrackMediaItem(tr, i)
    local p = r.GetMediaItemInfo_Value(it, "D_POSITION")
    local q = p + r.GetMediaItemInfo_Value(it, "D_LENGTH")
    a = a and math.min(a, p) or p
    b = b and math.max(b, q) or q
  end
  return a, b
end

-- REAPER adds Bypass, Wet and Delta to every FX's parameters; they say nothing of the plugin
local HOST_PARAMS = { Bypass = true, Wet = true, Delta = true }

-- whether the FX at index fx has a parameter called name (a JSFX may add a unit after a space)
local function has_param(tr, fx, name)
  for p = 0, r.TrackFX_GetNumParams(tr, fx) - 1 do
    local _, n = r.TrackFX_GetParamName(tr, fx, p, "")
    if n == name or n:sub(1, #name + 1) == name .. " " then return true end
  end
  return false
end

-- whether the FX at index fx has any parameter of its own (an FX REAPER could not load has none)
function M.loaded(tr, fx)
  for p = 0, r.TrackFX_GetNumParams(tr, fx) - 1 do
    local _, n = r.TrackFX_GetParamName(tr, fx, p, "")
    if not HOST_PARAMS[n] then return true end
  end
  return false
end

local function form_of(tr, name)
  local _, n = r.TrackFX_GetFXName(tr, 0, "")
  return M.form(n) or (name:find("^CLAP") and "clap" or name:find("^VST3") and "vst3" or "js")
end

-- NULL Pitch Correction on the track, first in its chain (found or inserted): its form, and
-- true when it has no No Note parameter (older than 4.5)
local function pitch_correction(tr)
  for fx = 0, r.TrackFX_GetCount(tr) - 1 do
    local _, n = r.TrackFX_GetFXName(tr, fx, "")
    local f = M.form(n)
    if f then
      if fx > 0 then r.TrackFX_CopyToTrack(tr, fx, tr, 0, true) end
      return f, not has_param(tr, 0, "No Note")
    end
  end
  local older
  for _, name in ipairs(INSERT) do
    if r.TrackFX_AddByName(tr, name, false, -1000) >= 0 then
      if M.loaded(tr, 0) and has_param(tr, 0, "No Note") then return form_of(tr, name), false end
      if M.loaded(tr, 0) then older = older or name end
      r.TrackFX_Delete(tr, 0) -- loaded nothing, or older than 4.5: try the next form
    end
  end
  if older and r.TrackFX_AddByName(tr, older, false, -1000) >= 0 then return form_of(tr, older), true end
end

local function set_values(tr, form)
  local set = {}
  for p = 0, r.TrackFX_GetNumParams(tr, 0) - 1 do
    local _, pname = r.TrackFX_GetParamName(tr, 0, p, "")
    for _, x in ipairs(VALUES) do
      if pname:sub(1, #x.name) == x.name and (pname == x.name or pname:sub(#x.name + 1, #x.name + 1) == " ") then
        if form == "js" then
          r.TrackFX_SetParam(tr, 0, p, x.v)
        else
          r.TrackFX_SetParamNormalized(tr, 0, p, (x.v - x.lo) / (x.hi - x.lo))
        end
      end
    end
  end
  if form == "clap" then
    for _, x in ipairs(VALUES) do set[x.sym] = x.v end
    local _, chunk = r.GetTrackStateChunk(tr, "", false)
    local new = M.chunk_set(chunk, set)
    if new then r.SetTrackStateChunk(tr, new, false) end
  end
end

function M.run()
  local tr = r.GetSelectedTrack(0, 0)
  if not tr then
    r.ShowMessageBox("Select the vocal track first.", TITLE, 0)
    return
  end
  local name = track_name(tr)
  if name:sub(-#SUFFIX) == SUFFIX then
    r.ShowMessageBox("This track is already the tuned copy. Select the original vocal track.", TITLE, 0)
    return
  end
  local idx = math.floor(r.GetMediaTrackInfo_Value(tr, "IP_TRACKNUMBER")) - 1
  if name == "" then name = "Track " .. (idx + 1) end

  r.Undo_BeginBlock2(0)
  r.PreventUIRefresh(1)
  r.SetOnlyTrackSelected(tr)
  r.Main_OnCommand(40062, 0) -- Track: Duplicate tracks
  local dup = r.GetTrack(0, idx + 1)
  r.GetSetMediaTrackInfo_String(dup, "P_NAME", name .. SUFFIX, true)
  r.SetMediaTrackInfo_Value(tr, "B_MUTE", 1)
  r.SetMediaTrackInfo_Value(dup, "B_MUTE", 0)

  local form, older = pitch_correction(dup)
  local msg
  if form then
    set_values(dup, form)
    if older then
      msg = "The NULL Pitch Correction used here has no No Note setting: it is older than 4.5 (an old CLAP or VST3, "
        .. "or an old copy of the JSFX in REAPER's Effects folder). Without it the voice is tuned everywhere, "
        .. "also where no target note is held. Update NULL JSFX with the Hub, remove old copies, and run this again."
    end
  else
    msg = "NULL Pitch Correction was not found. Install it with the NULL JSFX Hub or an installer, then run this again."
  end

  local targ = find_track(TARGETS)
  if not targ then
    r.InsertTrackAtIndex(idx + 2, true)
    targ = r.GetTrack(0, idx + 2)
    r.GetSetMediaTrackInfo_String(targ, "P_NAME", TARGETS, true)
    local a, b = range(tr)
    if a and b > a then r.CreateNewMIDIItemInProj(targ, a, b, false) end
  end
  r.SetMediaTrackInfo_Value(targ, "B_MAINSEND", 0)
  r.SetMediaTrackInfo_Value(targ, "I_RECINPUT", 4096 | (63 << 5)) -- all MIDI inputs, all channels
  local snd = r.CreateTrackSend(targ, dup)
  if snd >= 0 then
    r.SetTrackSendInfo_Value(targ, 0, snd, "I_SRCCHAN", -1) -- no audio
    r.SetTrackSendInfo_Value(targ, 0, snd, "I_MIDIFLAGS", 0) -- all MIDI channels
  end
  r.SetOnlyTrackSelected(targ)
  r.PreventUIRefresh(-1)
  r.TrackList_AdjustWindows(false)
  r.UpdateArrange()
  r.Undo_EndBlock2(0, TITLE, -1)
  if msg then r.ShowMessageBox(msg, TITLE, 0) end
end

if NULL_JSFX_TEST then return M end
M.run()

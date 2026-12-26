-- Shared helpers of the stable round (portable REAPER only; __startup.lua sets ROOT and CASE)
local r = reaper
local M = {}
M.ROOT = ROOT
M.FX = r.GetResourcePath() .. "\\Effects\\null_jsfx\\"
local L = io.open(ROOT .. "results\\logs\\" .. CASE[1] .. ".txt", "w")
function M.say(...) local t = { ... } for i = 1, #t do t[i] = tostring(t[i]) end L:write(table.concat(t, " "), "\n") L:flush() end
-- wait between TrackFX_AddByName and TrackFX_SetPreset: without it REAPER 7.86 crashed (heap corruption)
-- on preset loads into a running JSFX; with 0.5 s, 0 crashes in 10 runs (Bible II.1, C50)
M.PRESET_WAIT = 0.5
-- a file the case needs: when it is missing, the case ends with FAILED and DONE in its log (a Lua error at the top level
-- of a case would leave a ReaScript error dialog open on the screen)
function M.need(path, what) local f = io.open(path, "r"); if f then f:close(); return true end
  M.say("FAILED " .. (what or "missing") .. ": " .. path); M.say("DONE"); return false end
function M.wait(s) local t = r.time_precise() + s; while r.time_precise() < t do coroutine.yield() end end
function M.go(fn)
  local co = coroutine.create(fn)
  local function step() local ok, e = coroutine.resume(co); if not ok then M.say("FAILED " .. debug.traceback(co, e)); M.say("DONE") return end
    if coroutine.status(co) ~= "dead" then r.defer(step) else M.say("DONE") end end
  step()
end
function M.newproj(rate)
  r.Main_OnCommand(40859, 0); local P = r.EnumProjects(-1)
  r.GetSetProjectInfo(P, "PROJECT_SRATE", rate or 48000, true); r.GetSetProjectInfo(P, "PROJECT_SRATE_USE", 1, true)
  r.SetCurrentBPM(P, 120, false)
  return P
end
function M.add_item(track, file, pos, len)
  local it = r.AddMediaItemToTrack(track); local tk = r.AddTakeToMediaItem(it)
  r.SetMediaItemTake_Source(tk, r.PCM_Source_CreateFromFile(file))
  r.SetMediaItemInfo_Value(it, "D_POSITION", pos or 0); r.SetMediaItemInfo_Value(it, "D_LENGTH", len)
  for _, k in ipairs { "D_FADEINLEN", "D_FADEOUTLEN", "D_FADEINLEN_AUTO", "D_FADEOUTLEN_AUTO" } do r.SetMediaItemInfo_Value(it, k, 0) end
  r.SetMediaItemInfo_Value(it, "B_LOOPSRC", 0)
  return it, tk
end
-- ev = { {"n", t0, t1, pitch, vel}, {"b", t, -8192..8191}, {"c", t, cc, val}, {"p", t, pressure} } in seconds
function M.midi(t, a, b, ev)
  local it = r.CreateNewMIDIItemInProj(t, a, b, false); local tk = r.GetActiveTake(it)
  local q = function(s) return r.MIDI_GetPPQPosFromProjTime(tk, s) end
  for _, e in ipairs(ev) do
    if e[1] == "n" then r.MIDI_InsertNote(tk, false, false, q(e[2]), q(e[3]), 0, e[4], e[5], true)
    elseif e[1] == "b" then local v = e[3] + 8192; r.MIDI_InsertCC(tk, false, false, q(e[2]), 0xE0, 0, v & 127, v >> 7)
    elseif e[1] == "c" then r.MIDI_InsertCC(tk, false, false, q(e[2]), 0xB0, 0, e[3], e[4])
    elseif e[1] == "p" then r.MIDI_InsertCC(tk, false, false, q(e[2]), 0xD0, 0, e[3], 0) end
  end
  r.MIDI_Sort(tk); return it
end
-- the given tracks rendered as stems named after the track (multichannel tracks to multichannel files), 48 kHz float
function M.render_tracks(P, tracks, dir, a, b)
  local sel = {}; for _, t in ipairs(tracks) do sel[t] = true end
  for i = 0, r.CountTracks(P) - 1 do local t = r.GetTrack(P, i); r.SetTrackSelected(t, sel[t] == true) end
  for k, v in pairs { RENDER_SETTINGS = 3 | 4, RENDER_BOUNDSFLAG = 0, RENDER_STARTPOS = a, RENDER_ENDPOS = b, RENDER_SRATE = 48000, RENDER_CHANNELS = 2,
    RENDER_ADDTOPROJ = 0, RENDER_TAILFLAG = 0, RENDER_NORMALIZE = 0, RENDER_DITHER = 0 } do r.GetSetProjectInfo(P, k, v, true) end
  r.RecursiveCreateDirectory(dir, 0)
  -- an earlier file of the same name would stop the render at REAPER's overwrite question
  for _, t in ipairs(tracks) do local _, n = r.GetSetMediaTrackInfo_String(t, "P_NAME", "", false); os.remove(dir .. "\\" .. n .. ".wav") end
  r.GetSetProjectInfo_String(P, "RENDER_FILE", dir, true); r.GetSetProjectInfo_String(P, "RENDER_PATTERN", "$track", true)
  r.GetSetProjectInfo_String(P, "RENDER_FORMAT", "ZXZhdyAAAA==", true)
  r.Main_OnCommand(42230, 0)
  for _, t in ipairs(tracks) do
    local _, n = r.GetSetMediaTrackInfo_String(t, "P_NAME", "", false)
    if not r.file_exists(dir .. "\\" .. n .. ".wav") then error("no render " .. n) end
  end
end
-- a fresh start for every FX before the clean render: the VST3/CLAP are taken offline and back online with the audio
-- device OPEN (a CLAP brought back online while the device is closed, on a track of more than 2 channels, does not
-- process until it is toggled again: results/chprobe, case b), then the device is closed and the JSFX are toggled, so
-- that no block runs between their @init and the render (their noise generators run from @init, playing or not).
function M.reset_all(P)
  local function each(js)
    for i = 0, r.CountTracks(P) - 1 do local t = r.GetTrack(P, i)
      for k = 0, r.TrackFX_GetCount(t) - 1 do local _, n = r.TrackFX_GetFXName(t, k, "")
        if (n:find("^JS") ~= nil) == js then r.TrackFX_SetOffline(t, k, true); r.TrackFX_SetOffline(t, k, false) end end end
  end
  each(false); M.wait(0.3)
  r.Audio_Quit()
  each(true)
end

-- slider definitions of a JSFX file: name (no unit) -> { idx (0-based), min, max, log, enum }
local DEFS = {}
local function clean(n) return (n:gsub("%s*%(.-%)$", ""):gsub("^%-", ""):gsub("^%s+", ""):gsub("%s+$", "")) end
M.clean = clean
function M.defs(path)
  if DEFS[path] then return DEFS[path] end
  local d = { list = {} }
  for line in io.lines(path) do
    local n, def, lo, hi, rest, name = line:match("^slider(%d+):([^<]*)<([^,]+),([^,>]+)([^>]*)>(.*)$")
    if n then
      local e = { idx = tonumber(n) - 1, min = tonumber(lo), max = tonumber(hi), log = rest:find(":log") ~= nil, hidden = name:sub(1, 1) == "-" }
      local en = rest:match("{(.*)}")
      if en then e.enum = {}; for s in (en .. ","):gmatch("(.-),") do e.enum[#e.enum + 1] = s end end
      e.name = clean(name); d[e.name] = e; d.list[#d.list + 1] = e
    end
  end
  DEFS[path] = d
  return d
end
-- parameter index of a named parameter in an FX (cached)
local PIDX = {}
function M.pidx(t, i, name)
  local key = tostring(t) .. ":" .. i
  local m = PIDX[key]
  if not m then m = {}; for p = 0, r.TrackFX_GetNumParams(t, i) - 1 do local _, n = r.TrackFX_GetParamName(t, i, p, ""); n = clean(n); if m[n] == nil then m[n] = p end end; PIDX[key] = m end
  return m[name]
end
function M.forget(t, i) PIDX[tostring(t) .. ":" .. i] = nil end
-- real value of slider e of a JSFX (log sliders are reported as ln(value))
function M.js_get(t, i, e) local v = r.TrackFX_GetParam(t, i, e.idx); return e.log and math.exp(v) or v end
-- set a native parameter by the JSFX slider's real value
function M.native_set(form, t, i, e, v)
  local p = M.pidx(t, i, e.name); if not p then return false end
  if form == "clap" then return r.TrackFX_SetParam(t, i, p, v) end
  return r.TrackFX_SetParamNormalized(t, i, p, (e.max ~= e.min) and (v - e.min) / (e.max - e.min) or 0)
end
return M

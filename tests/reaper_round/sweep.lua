-- Part A, the forms sweep: CASE[3] = a plugin (file name without .jsfx). One project: for each setting (defaults, the
-- first two factory presets after Default) one track per form (JSFX, GFX, CLAP, VST3) with the same input. Effects get
-- results/src/src.wav (and side.wav on inputs 3/4 where they have them, and the MIDI item through a MIDI-only send
-- where they read MIDI); instruments get the MIDI item; MIDI effects get both, followed by the MIDI probe JSFX.
-- Four renders (0-11 s, stems, 48 kHz float): s1 clean (device closed, every FX offline/online first), s2 again,
-- s3 after Play 0-6 s and Stop, s4 after Play from 5 s, a seek to 1 s while playing, and Stop.
local r = reaper; local M = dofile(ROOT .. "harness\\lib.lua"); local say = M.say
local js = CASE[3]
local OUT = ROOT .. "results\\sweep\\" .. js
local SRC = ROOT .. "results\\src\\"
local RA, RB = 0, 11

-- the plugin's file
local path = M.FX .. js .. ".jsfx"
if not M.need(path, "no such plugin") or not M.need(ROOT .. "results\\fxnames.txt", "no fxnames.txt (probe.lua did not run)") then return end
local head, pins_in, pins_out, midiin, noinit, cat, desc = {}, 0, 0, false, false, "", ""
for line in io.lines(path) do
  if line:match("^desc:") then desc = line:match("^desc:%s*(.-)%s*$") end
  if line:match("^//category:") then cat = line:match("^//category:%s*(.-)%s*$") end
  if line:match("^in_pin:") and not line:match("^in_pin:none") then pins_in = pins_in + 1 end
  if line:match("^out_pin:") and not line:match("^out_pin:none") then pins_out = pins_out + 1 end
  if line:find("midirecv") then midiin = true end
  if line:find("ext_noinit%s*=%s*1") then noinit = true end
end
local kind = cat == "Instruments" and "inst" or cat == "MIDI" and "midi" or "fx"
local nch = math.max(2, pins_in, pins_out); if nch % 2 == 1 then nch = nch + 1 end
local disp = desc:gsub("^NULL ", "")

-- native names as REAPER lists them
local NAT = {}
for line in io.lines(ROOT .. "results\\fxnames.txt") do
  local full = line:match("^([^\t]+)")
  local pre, nm = full:match("^(%u+%d?i?): (.-) %(NULL JSFX%)")
  if pre and nm == disp then
    if pre:find("^CLAP") then NAT.clap = full:gsub(": ", ":", 1) elseif pre:find("^VST3") then NAT.vst3 = full:gsub(": ", ":", 1) end
  end
end
local FORMS = { { "jsfx", "JS:null_jsfx/" .. js .. ".jsfx" }, { "gfx", "JS:null_jsfx/gfx/" .. js .. "_gfx.jsfx" }, { "clap", NAT.clap }, { "vst3", NAT.vst3 } }

-- factory presets: the first two after Default
local PRE = {}
local ini = io.open(r.GetResourcePath() .. "\\presets\\js-null_jsfx_" .. js .. "_jsfx.ini")
if ini then for l in ini:lines() do local n = l:match("^Name=(.*)$"); if n and n ~= "Default" and #PRE < 2 then PRE[#PRE + 1] = n end end; ini:close() end
local SETS = { { "def" } }; for k, n in ipairs(PRE) do SETS[#SETS + 1] = { "p" .. k, n } end

-- the MIDI used by instruments, MIDI effects and effects that read MIDI (0-8 s, 120 bpm)
local EV = {
  { "n", 0.10, 0.20, 36, 100 }, { "n", 0.35, 0.45, 38, 100 }, { "n", 0.60, 0.70, 42, 100 }, { "n", 0.85, 0.95, 46, 100 },
  { "n", 1.00, 1.45, 60, 100 }, { "n", 1.50, 1.95, 64, 64 }, { "n", 2.00, 2.45, 67, 127 }, { "n", 2.50, 2.95, 72, 30 },
  { "c", 0.00, 11, 100 }, { "c", 0.00, 1, 0 }, { "c", 0.00, 74, 64 },
  { "n", 3.00, 4.40, 48, 90 }, { "n", 3.00, 4.40, 52, 90 }, { "n", 3.00, 4.40, 55, 90 }, { "n", 3.00, 4.40, 59, 90 },
  { "c", 3.50, 74, 20 }, { "c", 4.00, 74, 120 }, { "c", 3.20, 1, 90 }, { "c", 4.20, 11, 60 },
  { "n", 4.60, 6.40, 69, 100 }, { "b", 5.00, 8191 }, { "b", 5.40, 0 }, { "b", 5.80, -8192 }, { "b", 6.20, 0 },
  { "c", 6.45, 64, 127 }, { "n", 6.50, 6.70, 62, 80 }, { "n", 6.80, 7.00, 65, 80 }, { "n", 7.10, 7.30, 69, 80 },
  { "c", 7.60, 64, 0 }, { "c", 7.90, 1, 0 }, { "c", 7.90, 11, 100 }, { "c", 7.90, 74, 64 },
}

M.go(function()
  local P = M.newproj(48000)
  r.RecursiveCreateDirectory(OUT, 0)
  say("plugin", js, "|", desc, "|", cat, "| kind", kind, "| pins", pins_in, pins_out, "| nch", nch, "| midi", midiin, "| ext_noinit", noinit)
  say("native", NAT.clap, "|", NAT.vst3, "| presets", table.concat(PRE, " / "))
  local function newtrack(name)
    local n = r.CountTracks(P); r.InsertTrackInProject(P, n, 0); local t = r.GetTrack(P, n)
    r.GetSetMediaTrackInfo_String(t, "P_NAME", name, true); return t
  end
  -- source tracks (not rendered, no master send)
  local side, mid
  if pins_in >= 4 then side = newtrack("src-side"); M.add_item(side, SRC .. "side.wav", 0, 8); r.SetMediaTrackInfo_Value(side, "B_MAINSEND", 0) end
  if kind ~= "inst" and (midiin or kind == "midi") then mid = newtrack("src-midi"); M.midi(mid, 0, 8, EV); r.SetMediaTrackInfo_Value(mid, "B_MAINSEND", 0) end
  local defs = M.defs(path)
  local tracks, rows = {}, {}
  for _, s in ipairs(SETS) do
    local jt, ji
    for _, f in ipairs(FORMS) do
      local name = s[1] .. "-" .. f[1]
      if not f[2] then say("MISSING form", name); goto next end
      local t = newtrack(name)
      r.SetMediaTrackInfo_Value(t, "I_NCHAN", nch)
      if kind == "inst" then M.midi(t, 0, 8, EV) else M.add_item(t, SRC .. "src.wav", 0, 8) end
      if side then local k = r.CreateTrackSend(side, t); r.SetTrackSendInfo_Value(side, 0, k, "I_DSTCHAN", 2); r.SetTrackSendInfo_Value(side, 0, k, "I_MIDIFLAGS", 31) end
      if mid then local k = r.CreateTrackSend(mid, t); r.SetTrackSendInfo_Value(mid, 0, k, "I_SRCCHAN", -1) end
      if CASE[4] == "trace" then say("trace add", name) end
      local i = r.TrackFX_AddByName(t, f[2], false, -1)
      if CASE[4] == "trace" then say("trace added", name, i) end
      if i < 0 then say("NOT ADDED", name, f[2]); r.DeleteTrack(t); goto next end
      if kind == "midi" and r.TrackFX_AddByName(t, "JS:probe/midi_probe.jsfx", false, -1) < 0 then error("probe not added") end
      if s[2] then
        if f[1] == "jsfx" or f[1] == "gfx" then
          -- REAPER 7.86 can crash when a preset loads into a JSFX right after its insert, while the
          -- audio thread already runs it (Bible II.1, C50): wait M.PRESET_WAIT (0.5 s) first
          M.wait(M.PRESET_WAIT)
          if not r.TrackFX_SetPreset(t, i, s[2]) then say("PRESET FAILED", name, s[2]) end
        else
          local miss = {}
          for _, e in ipairs(defs.list) do
            local v = M.js_get(jt, ji, e); if e.log then v = math.floor(v * 1e9 + 0.5) / 1e9 end
            if not M.native_set(f[1], t, i, e, v) then miss[#miss + 1] = e.name end
          end
          if #miss > 0 then say("not in", name .. ":", table.concat(miss, ", ")) end
        end
      end
      if CASE[4] == "trace" then say("trace set", name) end
      if f[1] == "jsfx" then jt, ji = t, i end
      tracks[#tracks + 1] = t; rows[#rows + 1] = { t = t, i = i, name = name }
      ::next::
    end
  end
  -- the values each form ended up with (first setting that differs is easy to spot)
  for _, x in ipairs(rows) do
    if x.name:find("^p") or x.name:find("^def%-jsfx") then
      local o = {}
      for _, e in ipairs(defs.list) do
        local p = (x.name:find("jsfx$") or x.name:find("gfx$")) and e.idx or M.pidx(x.t, x.i, e.name)
        if p then local _, fv = r.TrackFX_GetFormattedParamValue(x.t, x.i, p, ""); o[#o + 1] = e.name .. "=" .. fv end
      end
      say("values", x.name, "|", table.concat(o, "; "))
    end
  end
  r.Main_SaveProjectEx(P, OUT .. "\\" .. js .. ".rpp", 8)
  -- a short playback first, so that every form has received its values (REAPER hands a CLAP the values set while
  -- stopped only at its first processed block, C38), then s1 clean
  r.SetEditCurPos(0, false, false); r.OnPlayButton(); M.wait(0.5); r.OnStopButton(); M.wait(0.3)
  M.reset_all(P); M.render_tracks(P, tracks, OUT .. "\\s1", RA, RB); r.Audio_Init(); M.wait(1.0)
  local pd = {}; for _, x in ipairs(rows) do local _, v = r.TrackFX_GetNamedConfigParm(x.t, x.i, "pdc"); pd[#pd + 1] = x.name .. "=" .. tostring(v) end
  say("pdc", table.concat(pd, " "))
  -- s2 again
  M.render_tracks(P, tracks, OUT .. "\\s2", RA, RB)
  -- s3 Play 0-6 s, Stop
  r.SetEditCurPos(0, false, false); r.OnPlayButton(); M.wait(6.0)
  say("s3 played to", string.format("%.3f", r.GetPlayPosition()), "state", r.GetPlayState()); r.OnStopButton(); M.wait(0.5)
  M.render_tracks(P, tracks, OUT .. "\\s3", RA, RB)
  -- s4 Play from 5 s, seek to 1 s while playing, Stop
  r.SetEditCurPos(5, false, false); r.OnPlayButton(); M.wait(1.0)
  local before = r.GetPlayPosition(); r.SetEditCurPos(1, false, true); M.wait(1.0)
  say("s4 at", string.format("%.3f", before), "seeked, now", string.format("%.3f", r.GetPlayPosition())); r.OnStopButton(); M.wait(0.5)
  M.render_tracks(P, tracks, OUT .. "\\s4", RA, RB)
  local f = io.open(OUT .. "\\meta.txt", "w")
  f:write("kind=", kind, "\nnch=", nch, "\nnoinit=", tostring(noinit), "\nmidiin=", tostring(midiin), "\npresets=", table.concat(PRE, "|"), "\npdc=", table.concat(pd, " "), "\n"); f:close()
end)

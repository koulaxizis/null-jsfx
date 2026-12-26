-- Weekly round, UI screenshots: for each plugin of results\shots-list.txt, the GFX JSFX and the CLAP (the native UI,
-- which the VST3 shares) on a track of their own, the FX window opened floating; then results\shots\request.txt names
-- the shot and this script waits for shots.ps1 to capture the window and write results\shots\<name>.done (at most
-- 15 s), closes the window and goes on. A window that does not open is logged as "NO WINDOW". Run by shots.ps1.
local r = reaper; local M = dofile(ROOT .. "harness\\lib.lua"); local say = M.say
local OUT = ROOT .. "results\\shots\\"
if not M.need(ROOT .. "results\\fxnames.txt", "no fxnames.txt (probe.lua did not run)") or not M.need(ROOT .. "results\\shots-list.txt") then return end
r.RecursiveCreateDirectory(OUT, 0)

-- native names as REAPER lists them (probe.lua's results\fxnames.txt)
local CLAP = {}
for line in io.lines(ROOT .. "results\\fxnames.txt") do
  local full = line:match("^([^\t]+)")
  local pre, nm = full:match("^(%u+%d?i?): (.-) %(NULL JSFX%)")
  if pre and pre:find("^CLAP") then CLAP[nm] = full:gsub(": ", ":", 1) end
end
local LIST = {}
for raw in io.lines(ROOT .. "results\\shots-list.txt") do local js = raw:match("^%s*(.-)%s*$"); if js ~= "" then LIST[#LIST + 1] = js end end

local function exists(p) local f = io.open(p, "r"); if f then f:close(); return true end; return false end
local function write(p, s) local f = io.open(p, "w"); f:write(s); f:close() end

M.go(function()
  local P = M.newproj(48000)
  for _, js in ipairs(LIST) do
    local desc
    for l in io.lines(M.FX .. js .. ".jsfx") do desc = l:match("^desc:%s*(.-)%s*$"); if desc then break end end
    local disp = (desc or js):gsub("^NULL ", "")
    for _, f in ipairs { { "gfx", "JS:null_jsfx/gfx/" .. js .. "_gfx.jsfx" }, { "clap", CLAP[disp] } } do
      local name = js .. "-" .. f[1]
      if not f[2] then say("MISSING form", name); goto next end
      local n = r.CountTracks(P); r.InsertTrackInProject(P, n, 0); local t = r.GetTrack(P, n)
      r.GetSetMediaTrackInfo_String(t, "P_NAME", "shot~" .. name, true)
      local i = r.TrackFX_AddByName(t, f[2], false, -1)
      if i < 0 then say("NOT ADDED", name); r.DeleteTrack(t); goto next end
      M.wait(M.PRESET_WAIT)
      r.TrackFX_Show(t, i, 3); M.wait(1.5)
      if not r.TrackFX_GetFloatingWindow(t, i) then say("NO WINDOW", name)
      else
        os.remove(OUT .. name .. ".done"); write(OUT .. "request.txt", name)
        local t0 = r.time_precise()
        while not exists(OUT .. name .. ".done") and r.time_precise() - t0 < 15 do M.wait(0.2) end
        if exists(OUT .. name .. ".done") then say("shot", name) else say("NO SHOT", name) end
        os.remove(OUT .. "request.txt")
      end
      r.TrackFX_Show(t, i, 2); M.wait(0.2)
      r.DeleteTrack(t)
      ::next::
    end
  end
end)

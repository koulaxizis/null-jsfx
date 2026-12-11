-- NULL Spectral Edit: follow items
-- NULL JSFX v4.2.2 • https://nulljsfx.tech • MIT License
--
-- Spectral Edit keeps its edits in seconds of the item's source file. As a take FX it learns
-- where the item is from three hidden parameters, the item's anchor: Item Position (s), Start
-- Offset (s) and Playrate. This action runs in the background and keeps the anchor of every
-- Spectral Edit take FX (the JSFX, the GFX JSFX, the VST3 and the CLAP) in step with its item,
-- so the edits stay on the sound when the item is moved, trimmed from the left or played at
-- another rate. Run it once to start it (its toolbar button lights up), again to stop it.
-- Track FX are not touched: there the edits follow the project time (Time Base = Project).
--
-- Install: Actions > Show action list > New action > Load ReaScript..., pick this file. To
-- start it with REAPER, add it to the SWS startup action or to Scripts/__startup.lua.

local r = reaper
local SCAN_EVERY = 0.25 -- seconds between two passes over the project

-- the anchor parameters by name, with the ranges every form gives them (the JSFX sliders and
-- the native parameters are the same), and the item's value for each
local ANCHOR = {
  { name = "Item Position", lo = -86400, hi = 86400, get = function(item, take)
      return r.GetMediaItemInfo_Value(item, "D_POSITION") end },
  { name = "Start Offset", lo = 0, hi = 86400, get = function(item, take)
      return r.GetMediaItemTakeInfo_Value(take, "D_STARTOFFS") end },
  { name = "Playrate", lo = 0.01, hi = 100, get = function(item, take)
      return r.GetMediaItemTakeInfo_Value(take, "D_PLAYRATE") end },
}

local function is_spectral_edit(take, fx)
  local _, name = r.TakeFX_GetFXName(take, fx, "")
  return name:find("Spectral Edit", 1, true) ~= nil
end

-- the index of each anchor parameter of this FX (nil when one is missing)
local function anchor_params(take, fx)
  local idx = {}
  for p = 0, r.TakeFX_GetNumParams(take, fx) - 1 do
    local _, pname = r.TakeFX_GetParamName(take, fx, p, "")
    for k, a in ipairs(ANCHOR) do
      if not idx[k] and pname:find(a.name, 1, true) then idx[k] = p end
    end
  end
  for k = 1, #ANCHOR do
    if not idx[k] then return nil end
  end
  return idx
end

-- sets the parameters that differ, normalized: the JSFX slider and the native parameter have
-- the same range, so one value fits every form
local function follow(item, take, fx, idx)
  for k, a in ipairs(ANCHOR) do
    local want = math.max(a.lo, math.min(a.hi, a.get(item, take)))
    local n = (want - a.lo) / (a.hi - a.lo)
    -- a JSFX reports its slider in seconds, a VST3 or CLAP normalized (0..1)
    local have, lo, hi = r.TakeFX_GetParam(take, fx, idx[k])
    local same
    if lo == a.lo and hi == a.hi then
      same = math.abs(have - want) < 0.000001
    else
      same = math.abs(r.TakeFX_GetParamNormalized(take, fx, idx[k]) - n) < 0.5e-9
    end
    if not same then r.TakeFX_SetParamNormalized(take, fx, idx[k], n) end
  end
end

local function pass()
  for i = 0, r.CountMediaItems(0) - 1 do
    local item = r.GetMediaItem(0, i)
    for t = 0, r.CountTakes(item) - 1 do
      local take = r.GetTake(item, t)
      if take then
        for fx = 0, r.TakeFX_GetCount(take) - 1 do
          if is_spectral_edit(take, fx) then
            local idx = anchor_params(take, fx)
            if idx then follow(item, take, fx, idx) end
          end
        end
      end
    end
  end
end

local _, _, section, command = r.get_action_context()
local last = -1

local function loop()
  local now = r.time_precise()
  if now - last >= SCAN_EVERY then
    last = now
    pass()
  end
  r.defer(loop)
end

local function stop()
  r.SetToggleCommandState(section, command, 0)
  r.RefreshToolbar2(section, command)
end

r.SetToggleCommandState(section, command, 1)
r.RefreshToolbar2(section, command)
r.atexit(stop)
loop()

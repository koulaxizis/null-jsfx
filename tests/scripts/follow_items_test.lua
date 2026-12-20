-- NULL JSFX: test of DATA/Scripts/null_jsfx/null_jsfx_spectral_edit_follow_items.lua with a mock
-- of the REAPER API: one item with a Spectral Edit JSFX (parameters in seconds) and one with the
-- CLAP (normalized parameters) get their playrate; another FX on the same take is not touched.
-- Run: lua5.4 tests/scripts/follow_items_test.lua (from the repository root)
local SCRIPT = "DATA/Scripts/null_jsfx/null_jsfx_spectral_edit_follow_items.lua"

local function fx(name, native)
  local p = {
    { name = "Amount (%)", lo = 0, hi = 200, v = 100 },
    { name = "Edits", lo = 0, hi = 1, v = 1 },
    { name = "Time Base", lo = 0, hi = 1, v = 0 },
    { name = "Playrate", lo = 0.01, hi = 100, v = 1 },
    { name = "Solo Edit", lo = 0, hi = 256, v = 0 },
  }
  return { name = name, native = native, p = p, sets = 0 }
end
local items = {
  { pos = 12.5, takes = { { offs = 3.25, rate = 1.5, fx = { fx("JS: NULL Spectral Edit GFX", false), fx("JS: NULL Tilt", false) } } } },
  { pos = 40, takes = { { offs = 0, rate = 0.5, fx = { fx("CLAP: Spectral Edit (NULL JSFX)", true) } } } },
}
local deferred, toggles, options, exits = nil, {}, {}, {}
reaper = {
  time_precise = function() return 0 end,
  CountMediaItems = function() return #items end,
  GetMediaItem = function(_, i) return items[i + 1] end,
  CountTakes = function(it) return #it.takes end,
  GetTake = function(it, t) return it.takes[t + 1] end,
  GetMediaItemInfo_Value = function(it, k) assert(k == "D_POSITION"); return it.pos end,
  GetMediaItemTakeInfo_Value = function(tk, k) return k == "D_STARTOFFS" and tk.offs or tk.rate end,
  TakeFX_GetCount = function(tk) return #tk.fx end,
  TakeFX_GetFXName = function(tk, f) return true, tk.fx[f + 1].name end,
  TakeFX_GetNumParams = function(tk, f) return #tk.fx[f + 1].p end,
  TakeFX_GetParamName = function(tk, f, p) return true, tk.fx[f + 1].p[p + 1].name end,
  TakeFX_GetParam = function(tk, f, p)
    local x, q = tk.fx[f + 1], tk.fx[f + 1].p[p + 1]
    if x.native then return (q.v - q.lo) / (q.hi - q.lo), 0, 1 end
    return q.v, q.lo, q.hi
  end,
  TakeFX_GetParamNormalized = function(tk, f, p)
    local q = tk.fx[f + 1].p[p + 1]
    return (q.v - q.lo) / (q.hi - q.lo)
  end,
  TakeFX_SetParamNormalized = function(tk, f, p, n)
    local x, q = tk.fx[f + 1], tk.fx[f + 1].p[p + 1]
    q.v = q.lo + n * (q.hi - q.lo)
    x.sets = x.sets + 1
  end,
  get_action_context = function() return true, "", 0, 4242 end,
  SetToggleCommandState = function(s, c, v) toggles[c] = v end,
  RefreshToolbar2 = function() end,
  atexit = function(f) exits[#exits + 1] = f end,
  set_action_options = function(f) options[#options + 1] = f end,
  defer = function(f) deferred = f end,
}
dofile(SCRIPT)
local fails = 0
local function near(what, got, want)
  if math.abs(got - want) > 1e-6 then
    print(("FAIL %s: %.9f, want %.9f"):format(what, got, want)); fails = fails + 1
  end
end
local a, t, c = items[1].takes[1].fx[1].p, items[1].takes[1].fx[2], items[2].takes[1].fx[1].p
near("JSFX playrate", a[4].v, 1.5); near("CLAP playrate", c[4].v, 0.5)
if a[5].v ~= 0 or c[5].v ~= 0 then print("FAIL Solo Edit was changed"); fails = fails + 1 end
if t.sets ~= 0 then print("FAIL another FX was changed"); fails = fails + 1 end
if toggles[4242] ~= 1 then print("FAIL the toggle is not on"); fails = fails + 1 end
-- a second run of the action stops it at once (REAPER does not ask whether to terminate it):
-- flag 1 at start with the toggle on (4), toggle off (8) when it ends
if options[1] ~= (1 | 4) then print("FAIL set_action_options at start: " .. tostring(options[1]) .. ", want 5"); fails = fails + 1 end
if #exits ~= 1 then print("FAIL no atexit handler"); fails = fails + 1 else
  exits[1]()
  if options[2] ~= 8 or toggles[4242] ~= 0 then print("FAIL the toggle is not off after the stop"); fails = fails + 1 end
  toggles[4242] = 1
end
-- a second pass with nothing changed sets nothing; moving the item sets nothing either (REAPER's
-- play_position follows it); a new playrate is set
local s1 = items[1].takes[1].fx[1].sets
reaper.time_precise = function() return 1 end
deferred()
if items[1].takes[1].fx[1].sets ~= s1 then print("FAIL a pass without changes set parameters"); fails = fails + 1 end
items[1].pos = 13
reaper.time_precise = function() return 2 end
deferred()
if items[1].takes[1].fx[1].sets ~= s1 then print("FAIL a move set parameters"); fails = fails + 1 end
items[1].takes[1].rate = 2
reaper.time_precise = function() return 3 end
deferred()
near("JSFX playrate after a change", a[4].v, 2)
if items[1].takes[1].fx[1].sets ~= s1 + 1 then print("FAIL a new rate set more than Playrate"); fails = fails + 1 end
if fails > 0 then os.exit(1) end
print("ok   follow items: JSFX and CLAP playrates follow their takes")

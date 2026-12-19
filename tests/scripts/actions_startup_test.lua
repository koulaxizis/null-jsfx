-- Checks installer/actions_startup.lua, the block the installers and the Hub put in REAPER's
-- Scripts/__startup.lua (Bible B41), under a stand-in of the REAPER API: every NULL action in
-- Scripts/null_jsfx goes in the action list (Tune audition in the MIDI editor too), other files
-- there do not, an action whose file is gone comes out again, and the changes are committed once.
--   lua5.4 tests/scripts/actions_startup_test.lua
local here = arg[0]:match("^(.*)/[^/]*$") or "."
local block = here .. "/../../installer/actions_startup.lua"

local failed = 0
local function check(ok, what)
  if ok then print("ok   " .. what) else print("FAIL " .. what); failed = failed + 1 end
end

-- a stand-in REAPER: files in Scripts/null_jsfx, the action list, and the persistent ExtState
local function start(files, state)
  local calls, list = {}, {}
  reaper = {
    GetResourcePath = function() return "/R" end,
    EnumerateFiles = function(dir, i) return dir == "/R/Scripts/null_jsfx" and files[i + 1] or nil end,
    file_exists = function(p)
      for _, f in ipairs(files) do if "/R/Scripts/null_jsfx/" .. f == p then return true end end
      return false
    end,
    AddRemoveReaScript = function(add, section, path, commit)
      calls[#calls + 1] = { add, section, path, commit }
      list[section .. " " .. path] = add or nil
      return add and 1 or 0
    end,
    GetExtState = function(sec, key) return state[sec .. "/" .. key] or "" end,
    SetExtState = function(sec, key, value, persist)
      assert(persist, "the list must outlive REAPER")
      state[sec .. "/" .. key] = value
    end,
  }
  dofile(block)
  return calls, list
end

local function commits(calls)
  local n = 0
  for _, c in ipairs(calls) do if c[4] then n = n + 1 end end
  return n
end

local state = {}
local files = { "null_jsfx_spectral_edit_follow_items.lua", "null_jsfx_tune_audition.lua", "readme.txt",
  "null_jsfx_tune_with_midi_targets.lua", "other.lua" }
local calls, list = start(files, state)
check(list["0 /R/Scripts/null_jsfx/null_jsfx_spectral_edit_follow_items.lua"], "Follow items in the Main section")
check(list["0 /R/Scripts/null_jsfx/null_jsfx_tune_with_midi_targets.lua"], "Tune with MIDI targets in the Main section")
check(list["0 /R/Scripts/null_jsfx/null_jsfx_tune_audition.lua"] and list["32060 /R/Scripts/null_jsfx/null_jsfx_tune_audition.lua"],
  "Tune audition in the Main section and the MIDI editor")
check(not list["0 /R/Scripts/null_jsfx/other.lua"] and not list["0 /R/Scripts/null_jsfx/readme.txt"], "other files are left out")
check(commits(calls) == 1 and calls[#calls][4], "one commit, at the end")
check(state["NULL JSFX/actions"] == "null_jsfx_spectral_edit_follow_items.lua|null_jsfx_tune_audition.lua|null_jsfx_tune_with_midi_targets.lua",
  "the actions are noted for the next start")

-- the next start: Tune audition's file is gone (Pitch Correction removed)
files = { "null_jsfx_spectral_edit_follow_items.lua" }
calls, list = start(files, state)
local gone = {}
for _, c in ipairs(calls) do if not c[1] then gone[#gone + 1] = c[2] .. " " .. c[3]:match("[^/]*$") end end
table.sort(gone)
check(table.concat(gone, ",") == "0 null_jsfx_tune_audition.lua,0 null_jsfx_tune_with_midi_targets.lua,32060 null_jsfx_tune_audition.lua",
  "the actions whose file is gone come out of the list, in both sections (" .. table.concat(gone, ",") .. ")")
check(state["NULL JSFX/actions"] == "null_jsfx_spectral_edit_follow_items.lua", "the note follows")

-- no actions at all: nothing is added, nothing committed, and the old note is cleared
files = {}
calls = start(files, state)
local adds = 0
for _, c in ipairs(calls) do if c[1] then adds = adds + 1 end end
check(adds == 0, "no action, nothing added")
check(state["NULL JSFX/actions"] == "", "the note is cleared")
calls = start(files, state)
check(#calls == 0, "and the start after that does nothing")

-- the block has no ' (the Linux and macOS installer hold it in single quotes)
local text = io.open(block):read("a")
check(not text:find("'", 1, true), "no single quote in the block")
check(text:match("^%-%- BEGIN NULL JSFX Actions") and text:match("\n%-%- END NULL JSFX Actions\n$"), "BEGIN and END lines")

if failed > 0 then print(failed .. " check(s) failed"); os.exit(1) end
print("actions startup: all checks passed")

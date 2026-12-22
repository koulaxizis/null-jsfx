-- stable round harness: runs only in stable-round\portable; writes where it started, then the case
local r = reaper; local p = r.GetResourcePath()
if not p:find("stable%-round\\portable$") then return end
local f = io.open(p .. "\\started.txt", "w"); f:write(p .. " " .. r.GetAppVersion()); f:close()
ROOT = p:gsub("portable$", "")
local c = io.open(ROOT .. "case.txt"):read("*a"); CASE = {}
for s in (c .. "|"):gmatch("(.-)|") do CASE[#CASE + 1] = s end
dofile(ROOT .. "harness\\" .. CASE[2])

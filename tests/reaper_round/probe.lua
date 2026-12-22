-- first start: lists the NULL JSFX FX names REAPER sees in every form, writes them to results\fxnames.txt
local r = reaper
local L = io.open(ROOT .. "results\\logs\\" .. CASE[1] .. ".txt", "w")
local o = io.open(ROOT .. "results\\fxnames.txt", "w")
local i, n = 0, 0
while true do
  local ok, name, ident = r.EnumInstalledFX(i); if not ok then break end
  if name:find("NULL") or ident:find("null_jsfx") then o:write(name, "\t", ident, "\n"); n = n + 1 end
  i = i + 1
end
o:close()
L:write(r.GetResourcePath(), " ", r.GetAppVersion(), " fx total ", i, " null ", n, "\n")
local _, s = r.GetAudioDeviceInfo("SRATE", ""); local _, b = r.GetAudioDeviceInfo("BSIZE", ""); L:write("device ", s, " ", b, "\n")
L:write("DONE\n"); L:close()

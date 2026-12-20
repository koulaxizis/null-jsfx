-- BEGIN NULL JSFX Actions: puts the REAPER actions of the NULL JSFX plugins (Scripts/null_jsfx) in the action list
-- (the NULL JSFX installers and Hub add these lines while such an action is installed, and take them out after)
do
  local dir, sections = reaper.GetResourcePath() .. "/Scripts/null_jsfx/", { null_jsfx_tune_audition = { 0, 32060 } }
  local had, now, last = reaper.GetExtState("NULL JSFX", "actions"), {}, nil
  local i, f = 0, reaper.EnumerateFiles(reaper.GetResourcePath() .. "/Scripts/null_jsfx", 0)
  while f do
    local stem = f:match("^(null_jsfx_[%w_]+)%.lua$")
    if stem then
      for _, s in ipairs(sections[stem] or { 0 }) do reaper.AddRemoveReaScript(true, s, dir .. f, false); last = { s, dir .. f } end
      now[#now + 1] = f
    end
    i = i + 1; f = reaper.EnumerateFiles(reaper.GetResourcePath() .. "/Scripts/null_jsfx", i)
  end
  for g in had:gmatch("[^|]+") do
    if not reaper.file_exists(dir .. g) then
      for _, s in ipairs(sections[g:sub(1, -5)] or { 0 }) do reaper.AddRemoveReaScript(false, s, dir .. g, true) end
    end
  end
  if last then reaper.AddRemoveReaScript(true, last[1], last[2], true) end
  reaper.SetExtState("NULL JSFX", "actions", table.concat(now, "|"), true)
end
-- END NULL JSFX Actions

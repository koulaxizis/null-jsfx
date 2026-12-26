# Part A driver: runs sweep.lua and analyse.py for each plugin in the list file (one name per line), one fresh portable
# REAPER per plugin; skips plugins already in results\sweep.csv. sweep_all.ps1 <list file> [-keep] [-cloud <dir>] [-until <time>]
# -cloud: the weekly round's cloud renders (weekly\compare_cloud.py runs before analyse.py deletes the passing renders);
# -until: starts no new plugin after that time (the weekly round's time limit; the rest waits for the next round).
param($list, [switch]$keep, $cloud = "", $until = "")
$h = $PSScriptRoot; $d = Split-Path $h; $csv = "$d\results\sweep.csv"; $prog = "$d\results\sweep-progress.txt"
# sweep.lua needs the FX names that probe.lua writes: without them nothing starts
if (-not (Test-Path "$d\results\fxnames.txt")) { "ABORT no results\fxnames.txt: run probe.lua first (run.ps1 probe probe.lua)" | Tee-Object -FilePath $prog -Append; exit 1 }
foreach ($p in Get-Content $list) {
  $p = $p.Trim(); if (-not $p) { continue }
  if ($until -and (Get-Date) -gt [datetime]$until) { "STOPPED at the time limit before $p" | Add-Content $prog; break }
  if ((Test-Path $csv) -and (Select-String -Path $csv -Pattern "^$p," -Quiet)) { continue }
  $t0 = Get-Date
  $ok = $false
  foreach ($try in 1..3) {
    $o = & "$h\run.ps1" "sw-$p" sweep.lua $p -max 400 2>&1 | Out-String
    if ($o -match "(?m)^DONE") {
      $sc = python -I "$h\silent_check.py" "$d\results" $p 2>&1 | Out-String
      if ($LASTEXITCODE -eq 0) { $ok = $true; break }
      "$p RERUN (try $try): $($sc.Trim())" | Add-Content $prog; continue
    }
    "$p RUN PROBLEM (try $try): $($o -replace "`r?`n", ' | ')" | Add-Content $prog
  }
  if (-not $ok) { continue }
  if ($o -match "FAILED") { "$p LUA FAILED: $($o -replace "`r?`n", ' | ')" | Add-Content $prog; continue }
  if ($cloud) { python -I "$h\weekly\compare_cloud.py" "$d\results" $cloud $p 2>&1 | Out-Null }
  $a = if ($keep) { python -I "$h\analyse.py" "$d\results" $p --keep 2>&1 | Out-String } else { python -I "$h\analyse.py" "$d\results" $p 2>&1 | Out-String }
  "$p $([int]((Get-Date) - $t0).TotalSeconds) s | $(($a -split "`n")[0].Trim())" | Add-Content $prog
}
"END $list $(Get-Date -Format s)" | Add-Content $prog

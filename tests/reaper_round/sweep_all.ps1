# Part A driver: runs sweep.lua and analyse.py for each plugin in the list file (one name per line), one fresh portable
# REAPER per plugin; skips plugins already in results\sweep.csv. sweep_all.ps1 <list file> [-keep]
param($list, [switch]$keep)
$h = $PSScriptRoot; $d = Split-Path $h; $csv = "$d\results\sweep.csv"; $prog = "$d\results\sweep-progress.txt"
foreach ($p in Get-Content $list) {
  $p = $p.Trim(); if (-not $p) { continue }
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
  $a = if ($keep) { python -I "$h\analyse.py" "$d\results" $p --keep 2>&1 | Out-String } else { python -I "$h\analyse.py" "$d\results" $p 2>&1 | Out-String }
  "$p $([int]((Get-Date) - $t0).TotalSeconds) s | $(($a -split "`n")[0].Trim())" | Add-Content $prog
}
"END $list $(Get-Date -Format s)" | Add-Content $prog

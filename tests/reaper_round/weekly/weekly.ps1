# The weekly REAPER round on Christos's PC (README.md, "Weekly round"). Started by bootstrap.ps1, which the scheduled
# task "NULL JSFX weekly REAPER round" runs (install_task.cmd), with the pack of this week's reaper-weekly workflow run:
# the harness, the cloud renders, plugins.tsv and changed.txt.
#   1. waits (up to 3 h) while the user's own REAPER is open or the render queue renders; never touches it, and checks %APPDATA%\REAPER after
#   2. downloads the newest main build that still has its artifacts (VST3 and CLAP workflow: the JSFX package and the
#      Windows VST3/CLAP) and the Sounds of the latest release, with the gh CLI
#   3. builds stable-round\template from the installed REAPER (without reaper-install.ini) and the packages
#   4. Part A (sweep_all.ps1) on every plugin, those changed this week first, then the ones measured longest ago, until
#      the time limit; each against its cloud render (compare_cloud.py); Part B (weekly\partb.txt) if time is left
#   5. a screenshot of every GFX and CLAP window (shots.ps1), compared with last week's (compare_shots.py)
#   6. reports\<date>\SUMMARY.md and status.json (weekly_summary.py), reports\latest.txt; runs\<date>\ keeps the results;
#      reports and runs older than 28 days are deleted (Christos, 2026-12-24)
# Everything stays under $Base (C:\Users\<user>\Dev\Claude-Audio\weekly), never in Documents (Proton Drive).
# weekly.ps1 -Pack <pack dir> [-Base <dir>] [-Hours 6] [-ShotMinutes 60] [-Reaper <installed REAPER folder>]
param($Pack, $Base = "$env:USERPROFILE\Dev\Claude-Audio\weekly", $Hours = 6, $ShotMinutes = 60, $Repo = "koulaxizis/null-jsfx",
  $Reaper = "C:\Program Files\REAPER (x64)")
$ErrorActionPreference = "Continue"
$t0 = Get-Date; $date = Get-Date -Format yyyy-MM-dd
$R = "$Base\stable-round"; $T = "$R\template"; $H = "$R\harness"; $res = "$R\results"
$rep = "$Base\reports\$date"; $runs = "$Base\runs"; $dl = "$Base\download"
$run = [ordered]@{ date = $date; sha = ""; reaper = ""; minutes = 0; planned = @(); not_reached = @(); appdata_ok = $false; skipped = $false; error = "" }
New-Item -ItemType Directory -Force $Base, $runs, "$Base\reports" | Out-Null
$wlog = "$Base\weekly-log.txt"; $verdict = ""
function Say($s) { "$(Get-Date -Format s) $s" | Add-Content $wlog }
function Need($ok, $msg) { if (-not $ok) { throw $msg } }
# PowerShell names are case-insensitive: "& gh" inside a function named Gh would call the function itself (call depth
# overflow), so GhRun calls the gh executable (and is not named Gh) by its path
$GhExe = (Get-Command gh -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source
function GhRun { & $GhExe @args; if ($LASTEXITCODE -ne 0) { throw "gh $($args -join ' ') failed (exit $LASTEXITCODE)" } }
# /MIR makes $b a copy of $a; -merge adds $a to $b (REAPER's own Scripts and Data stay)
function Copy-Tree($a, $b, [switch]$merge) { $m = if ($merge) { "/E" } else { "/MIR" }; robocopy $a $b $m /NFL /NDL /NJH /NJS /NP | Out-Null; if ($LASTEXITCODE -ge 8) { throw "robocopy $a -> $b failed ($LASTEXITCODE)" } }
function UserReaper { Get-Process reaper -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path -notlike "$R\*" } }
# the shared render queue (Dev\Claude-3D\logs\queue\worker.lock, PID inside, stale after 6 h) or a Blender render
function RenderBusy { $l = "$env:USERPROFILE\Dev\Claude-3D\logs\queue\worker.lock"
  (Get-Process blender -ErrorAction SilentlyContinue) -or ((Test-Path $l) -and (Get-Item $l).LastWriteTime -gt (Get-Date).AddHours(-6)) }
function Snapshot { $d = "$env:APPDATA\REAPER"; if (-not (Test-Path $d)) { return "none" }
  (Get-ChildItem $d -Recurse -File -Force -ErrorAction SilentlyContinue | ForEach-Object { "$($_.FullName)|$($_.Length)|$($_.LastWriteTimeUtc.Ticks)" } | Sort-Object) -join "`n" }

Say "start, pack $Pack"
$snap = $null
try {
  # 0. a pause (weekly\pause.txt of the pack, or a pause.txt in $Base): nothing runs, a SKIPPED report says why
  $today = Get-Date -Format yyyy-MM-dd
  foreach ($l in (Get-Content "$Pack\harness\weekly\pause.txt", "$Base\pause.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -match '^\d{4}-\d\d-\d\d\s+\d{4}-\d\d-\d\d' })) {
    $a, $b = -split $l
    if ($today -ge $a -and $today -le $b) { $run.skipped = $true; throw "paused from $a to $b (weekly\pause.txt)" }
  }
  # 1. the user's REAPER
  for ($k = 0; ((UserReaper) -or (RenderBusy)) -and $k -lt 36; $k++) { if ($k -eq 0) { Say "your REAPER is open or a render runs: waiting" }; Start-Sleep 300 }
  if (UserReaper) { $run.skipped = $true; throw "the user's REAPER stayed open for 3 hours: round skipped" }
  if (RenderBusy) { $run.skipped = $true; throw "a render of the render queue ran for 3 hours: round skipped" }
  $snap = Snapshot
  Need (Test-Path "$Pack\harness\run.ps1") "the pack has no harness"
  Need $GhExe "the gh CLI is not installed (install_task.cmd installs it)"
  Need (Get-Command python -ErrorAction SilentlyContinue) "python is not on PATH"
  $prog = $Reaper; Need (Test-Path "$prog\reaper.exe") "no REAPER in $prog"

  # 2. builds
  $nat = $null
  $list = GhRun run list -R $Repo -w native.yml -b main -s success -L 20 --json "databaseId,headSha,createdAt" | ConvertFrom-Json
  foreach ($x in $list) {
    $arts = GhRun api "repos/$Repo/actions/runs/$($x.databaseId)/artifacts" --jq '.artifacts[] | select(.expired == false) | .name'
    if (($arts -contains "NULL-JSFX-JSFX") -and ($arts -contains "NULL-JSFX-VST3-CLAP-Windows")) { $nat = $x; break }
  }
  Need $nat "no main build of the last 20 with its artifacts left"
  $psha = (Get-Content "$Pack\sha.txt" -Raw).Trim()
  $run.sha = $nat.headSha.Substring(0, 7) + $(if ($psha -and -not $nat.headSha.StartsWith($psha.Substring(0, [Math]::Min(7, $psha.Length)))) { " (cloud renders and harness: $($psha.Substring(0, 7)))" } else { "" })
  Say "builds of $($nat.headSha) (run $($nat.databaseId), $($nat.createdAt))"
  if (Test-Path $dl) { Remove-Item -Recurse -Force $dl }
  GhRun run download $nat.databaseId -R $Repo -n NULL-JSFX-JSFX -D "$dl\jsfx"
  GhRun run download $nat.databaseId -R $Repo -n NULL-JSFX-VST3-CLAP-Windows -D "$dl\native"
  GhRun release download -R $Repo -p NULL-JSFX-Sounds.zip -D $dl
  Expand-Archive "$dl\NULL-JSFX-Sounds.zip" "$dl\sounds" -Force

  # 3. the round folder; the last results that were not moved (an aborted run) go to runs\
  if (Test-Path $res) { Move-Item $res "$runs\leftover-$(Get-Date -Format yyyyMMdd-HHmmss)" }
  Copy-Tree $prog $T; Remove-Item "$T\reaper-install.ini" -ErrorAction SilentlyContinue
  Copy-Tree "$Pack\harness" $H
  [IO.File]::WriteAllText("$T\reaper.ini", [IO.File]::ReadAllText("$H\seed\reaper.ini").Replace("<ROUND>", $R))
  Copy-Tree "$H\seed\Scripts" "$T\Scripts" -merge; Copy-Tree "$H\seed\Effects\probe" "$T\Effects\probe"
  Copy-Tree "$dl\jsfx\null_jsfx" "$T\Effects\null_jsfx"; Copy-Tree "$dl\jsfx\presets" "$T\presets"
  if (Test-Path "$dl\jsfx\Scripts\null_jsfx") { Copy-Tree "$dl\jsfx\Scripts\null_jsfx" "$T\Scripts\null_jsfx" }
  Copy-Tree "$dl\sounds\NULL-JSFX-Sounds\Data" "$T\Data" -merge
  Copy-Tree "$dl\native\VST3" "$R\plugins\VST3"; Copy-Tree "$dl\native\CLAP" "$R\plugins\CLAP"
  New-Item -ItemType Directory -Force "$res\logs" | Out-Null

  # 4. Part A and B
  # the probe, up to 3 tries: a fresh portable REAPER first scans every plugin, and the later tries keep that portable
  for ($k = 1; $k -le 3 -and -not (Test-Path "$res\fxnames.txt"); $k++) {
    $o = if ($k -eq 1) { & "$H\run.ps1" probe probe.lua -start 300 | Out-String } else { & "$H\run.ps1" probe probe.lua -start 300 -keep | Out-String }
    if (-not (Test-Path "$res\fxnames.txt")) { Say "probe try $k`: no fxnames.txt: $($o -replace "`r?`n", ' | ')" }
  }
  Need (Test-Path "$res\fxnames.txt") "the probe did not run in 3 tries: $($o -replace "`r?`n", ' | ')"
  # the probe's plugin scan goes into the template, so the cases after it start without scanning again
  Get-ChildItem "$R\portable" -File -Filter "reaper-*.ini" -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^reaper-(vstplugins|clap)' } | Copy-Item -Destination $T -Force
  $pl = Get-Content "$res\logs\probe.txt" -TotalCount 1; if ($pl -match ' (\d+\.\d+\S*) fx total') { $run.reaper = $Matches[1] }
  python -I "$H\make_src.py" "$res\src" | Out-Null; python -I "$H\make_vocal.py" "$res\src" | Out-Null
  Need (Test-Path "$res\src\src.wav") "make_src.py wrote no input"
  $all = Get-Content "$Pack\plugins.tsv" | ForEach-Object { ($_ -split "`t")[0] } | Where-Object { $_ }
  $chg = @(Get-Content "$Pack\changed.txt" -ErrorAction SilentlyContinue | ForEach-Object { $_.Trim() } | Where-Object { $all -contains $_ })
  $lm = @{}; if (Test-Path "$Base\last-measured.tsv") { Get-Content "$Base\last-measured.tsv" | ForEach-Object { $f = $_ -split "`t"; if ($f.Count -ge 2) { $lm[$f[0]] = $f[1] } } }
  $rest = $all | Where-Object { $chg -notcontains $_ } | Sort-Object @{ Expression = { if ($lm.ContainsKey($_)) { $lm[$_] } else { "" } } }, @{ Expression = { $_ } }
  $order = @($chg) + @($rest); $run.planned = $order
  $order | Set-Content "$res\weekly-list.txt"
  $until = (Get-Date).AddHours($Hours)
  Say "Part A: $($order.Count) plugins ($($chg.Count) changed), until $($until.ToString('s'))"
  & "$H\sweep_all.ps1" "$res\weekly-list.txt" -cloud "$Pack\cloud" -until $until.ToString("s")
  $csv = if (Test-Path "$res\sweep.csv") { Import-Csv "$res\sweep.csv" } else { @() }
  $done = @($csv | ForEach-Object { $_.plugin } | Sort-Object -Unique)
  $prg = if (Test-Path "$res\sweep-progress.txt") { Get-Content "$res\sweep-progress.txt" } else { @() }
  $tried = @($prg | ForEach-Object { ($_ -split ' ')[0] })
  $run.not_reached = @($order | Where-Object { ($done -notcontains $_) -and ($tried -notcontains $_) })
  foreach ($p in $done) { $lm[$p] = $date }
  $lm.GetEnumerator() | Sort-Object Name | ForEach-Object { "$($_.Name)`t$($_.Value)" } | Set-Content "$Base\last-measured.tsv"
  if ((Get-Date) -lt $until.AddHours(1) -and (Test-Path "$H\weekly\partb.txt")) {
    foreach ($c in (Get-Content "$H\weekly\partb.txt" | Where-Object { $_ -match '^\w' })) {
      $c = $c.Trim(); & "$H\run.ps1" "pb-$c" partb.lua $c -max 600 | Out-Null
      "== $c" | Add-Content "$res\partb-summary.txt"; python -I "$H\partb_analyse.py" $res $c 2>&1 | Out-String | Add-Content "$res\partb-summary.txt"
    }
  }

  # 5. screenshots of every window, compared with the last run that has them
  $all | Set-Content "$res\shots-list.txt"
  & "$H\weekly\shots.ps1" $R -max ($ShotMinutes * 60)
  $prev = Get-ChildItem $runs -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^\d{4}-\d\d-\d\d$' -and $_.Name -ne $date -and (Test-Path "$($_.FullName)\shots") } | Sort-Object Name | Select-Object -Last 1
  python -I "$H\weekly\compare_shots.py" "$res\shots" $(if ($prev) { "$($prev.FullName)\shots" }) | Out-Null
} catch {
  $run.error = $_.Exception.Message; Say "ERROR $($run.error)"
} finally {
  if ($snap -ne $null) { $run.appdata_ok = ((Snapshot) -eq $snap) }
  $run.minutes = [int]((Get-Date) - $t0).TotalMinutes
  New-Item -ItemType Directory -Force $rep, $res | Out-Null
  $run | ConvertTo-Json -Depth 4 | Set-Content "$res\run.json" -Encoding UTF8
  $last = Get-ChildItem "$Base\reports" -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne $date } | Sort-Object Name | Select-Object -Last 1
  $sw = "$H\weekly\weekly_summary.py"; if (-not (Test-Path $sw)) { $sw = "$Pack\harness\weekly\weekly_summary.py" }
  $sum = @(python -I $sw "$res\run.json" $res $Pack $rep $(if ($last) { $last.FullName }) 2>&1 | ForEach-Object { "$_" })
  $sum | Add-Content $wlog
  $verdict = "$($sum | ForEach-Object { $_.Trim() } | Where-Object { $_ -match '^(PASS|FAIL|INCOMPLETE|SKIPPED)$' } | Select-Object -Last 1)"
  foreach ($f in "shots\changed.png", "shots\compare.csv", "sweep.csv", "cloud.csv", "sweep-progress.txt", "run.json") { if (Test-Path "$res\$f") { Copy-Item "$res\$f" $rep } }
  Set-Content "$Base\reports\latest.txt" $date
  if (Test-Path "$runs\$date") { Remove-Item -Recurse -Force "$runs\$date" }
  Move-Item $res "$runs\$date" -ErrorAction SilentlyContinue
  $old = (Get-Date).AddDays(-28)
  foreach ($d in (Get-ChildItem $runs, "$Base\reports" -Directory -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -lt $old })) { Remove-Item -Recurse -Force $d.FullName }
  if (Test-Path "$Pack\harness\weekly\bootstrap.ps1") { Copy-Item "$Pack\harness\weekly\bootstrap.ps1" "$Base\bootstrap.ps1" -Force }
  Say "end: $($run.minutes) min, $(if ($verdict) { $verdict } elseif ($run.error) { 'error' } else { 'ok' })"
}
# the task's Last Result: 0 for PASS and SKIPPED, 1 for FAIL and INCOMPLETE (also when the summary could not be written)
if ($verdict -eq "PASS" -or $verdict -eq "SKIPPED" -or (-not $verdict -and $run.skipped)) { exit 0 }
exit 1

# What the scheduled task "NULL JSFX weekly REAPER round" runs (install_task.cmd puts this file in the weekly folder;
# each run copies the newest one there again). It downloads the pack of the newest successful reaper-weekly workflow
# run (the harness, the cloud renders, plugins.tsv, changed.txt) and starts the weekly.ps1 inside it, so the PC always
# runs the round of the current main. One run at a time (running.txt). If the pack cannot be had, it writes the
# report itself, so the Monday routine still learns why. A pause (weekly/pause.txt of main, or a pause.txt in the
# weekly folder) is checked first, before anything is downloaded: a SKIPPED report, nothing else.
# Exit code (the task's Last Result): 0 for PASS and SKIPPED, 1 for FAIL and INCOMPLETE.
# bootstrap.ps1 [-Base <dir>] [-PauseUrl <url of pause.txt, "" for none>]
param($Base = "$env:USERPROFILE\Dev\Claude-Audio\weekly", $Repo = "koulaxizis/null-jsfx",
  $PauseUrl = "https://raw.githubusercontent.com/koulaxizis/null-jsfx/main/tests/reaper_round/weekly/pause.txt")
$ErrorActionPreference = "Continue"
New-Item -ItemType Directory -Force $Base | Out-Null
$lock = "$Base\running.txt"
if (Test-Path $lock) {
  $old = (Get-Content $lock -Raw).Trim()
  if ($old -and (Get-Process -Id ([int]$old) -ErrorAction SilentlyContinue)) { "$(Get-Date -Format s) a round is running already ($old)" | Add-Content "$Base\weekly-log.txt"; exit 0 }
}
Set-Content $lock $PID
$rc = 1
function Report($verdict, $msg) {
  $d = Get-Date -Format yyyy-MM-dd; $rep = "$Base\reports\$d"; New-Item -ItemType Directory -Force $rep | Out-Null
  [ordered]@{ date = $d; verdict = $verdict; error = $msg } | ConvertTo-Json | Set-Content "$rep\status.json" -Encoding UTF8
  "# Weekly REAPER round $d`: $verdict`n`n$msg" | Set-Content "$rep\SUMMARY.md" -Encoding UTF8
  Set-Content "$Base\reports\latest.txt" $d
  "$(Get-Date -Format s) $verdict $msg" | Add-Content "$Base\weekly-log.txt"
}
try {
  $pack = "$Base\pack"; $err = ""; $pause = ""
  # the pause first: pause.txt of main (if it can be read) and a local pause.txt
  $lines = @(Get-Content "$Base\pause.txt" -ErrorAction SilentlyContinue)
  if ($PauseUrl) { try { $lines += (Invoke-WebRequest -UseBasicParsing -TimeoutSec 60 $PauseUrl).Content -split "`r?`n" } catch { } }
  $today = Get-Date -Format yyyy-MM-dd
  foreach ($l in ($lines | Where-Object { $_ -match '^\d{4}-\d\d-\d\d\s+\d{4}-\d\d-\d\d' })) {
    $a, $b = -split $l
    if ($today -ge $a -and $today -le $b) { $pause = "paused from $a to $b (weekly\pause.txt)" }
  }
  $gh = (Get-Command gh -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source
  if ($pause) { Report "SKIPPED" $pause; $rc = 0 }
  elseif (-not $gh) { $err = "the gh CLI is not installed (run install_task.cmd again)" }
  else {
    $id = & $gh run list -R $Repo -w reaper-weekly.yml -b main -s success -L 1 --json databaseId --jq '.[0].databaseId'
    if ($LASTEXITCODE -ne 0 -or -not $id) { $err = "no successful reaper-weekly run found (gh exit $LASTEXITCODE; is gh signed in? gh auth status)" }
    else {
      if (Test-Path $pack) { Remove-Item -Recurse -Force $pack }
      & $gh run download $id -R $Repo -n NULL-JSFX-REAPER-Weekly -D $pack
      if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$pack\harness\weekly\weekly.ps1")) { $err = "the pack of run $id could not be downloaded" }
    }
  }
  if ($pause) { }
  elseif ($err) { Report "INCOMPLETE" $err }
  else {
    & "$pack\harness\weekly\weekly.ps1" -Pack $pack -Base $Base
    $rc = if ($LASTEXITCODE -eq 0) { 0 } else { 1 }
  }
} finally {
  Remove-Item $lock -ErrorAction SilentlyContinue
}
exit $rc

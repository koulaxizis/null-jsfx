# What the scheduled task "NULL JSFX weekly REAPER round" runs (install_task.cmd puts this file in the weekly folder;
# each run copies the newest one there again). It downloads the pack of the newest successful reaper-weekly workflow
# run (the harness, the cloud renders, plugins.tsv, changed.txt) and starts the weekly.ps1 inside it, so the PC always
# runs the round of the current main. One run at a time (running.txt). If the pack cannot be had, it writes the
# report itself, so the Monday routine still learns why.
# bootstrap.ps1 [-Base <dir>]
param($Base = "$env:USERPROFILE\Dev\Claude-Audio\weekly", $Repo = "koulaxizis/null-jsfx")
$ErrorActionPreference = "Continue"
New-Item -ItemType Directory -Force $Base | Out-Null
$lock = "$Base\running.txt"
if (Test-Path $lock) {
  $old = (Get-Content $lock -Raw).Trim()
  if ($old -and (Get-Process -Id ([int]$old) -ErrorAction SilentlyContinue)) { "$(Get-Date -Format s) a round is running already ($old)" | Add-Content "$Base\weekly-log.txt"; exit 0 }
}
Set-Content $lock $PID
try {
  $pack = "$Base\pack"; $err = ""
  if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { $err = "the gh CLI is not installed (run install_task.cmd again)" }
  else {
    $id = & gh run list -R $Repo -w reaper-weekly.yml -b main -s success -L 1 --json databaseId --jq '.[0].databaseId'
    if ($LASTEXITCODE -ne 0 -or -not $id) { $err = "no successful reaper-weekly run found (gh exit $LASTEXITCODE; is gh signed in? gh auth status)" }
    else {
      if (Test-Path $pack) { Remove-Item -Recurse -Force $pack }
      & gh run download $id -R $Repo -n NULL-JSFX-REAPER-Weekly -D $pack
      if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$pack\harness\weekly\weekly.ps1")) { $err = "the pack of run $id could not be downloaded" }
    }
  }
  if ($err) {
    $d = Get-Date -Format yyyy-MM-dd; $rep = "$Base\reports\$d"; New-Item -ItemType Directory -Force $rep | Out-Null
    [ordered]@{ date = $d; verdict = "INCOMPLETE"; error = $err } | ConvertTo-Json | Set-Content "$rep\status.json" -Encoding UTF8
    "# Weekly REAPER round $d`: INCOMPLETE`n`n$err" | Set-Content "$rep\SUMMARY.md" -Encoding UTF8
    Set-Content "$Base\reports\latest.txt" $d
    "$(Get-Date -Format s) ERROR $err" | Add-Content "$Base\weekly-log.txt"
  } else {
    & "$pack\harness\weekly\weekly.ps1" -Pack $pack -Base $Base
  }
} finally {
  Remove-Item $lock -ErrorAction SilentlyContinue
}

@echo off
rem NULL JSFX weekly REAPER round: one-time setup on Christos's PC (README.md, "Weekly round"). Double-click it.
rem 1. installs the GitHub CLI (gh) with winget if it is missing and asks you to sign in once (browser);
rem 2. puts bootstrap.ps1 of main into %USERPROFILE%\Dev\Claude-Audio\weekly;
rem 3. registers the task "NULL JSFX weekly REAPER round": Mondays 02:00, run as soon as possible when missed, may wake
rem    the PC, only while you are signed in to Windows (the screenshots need your desktop), at most 12 hours.
rem Running it again updates the task. To remove it: Task Scheduler, task "NULL JSFX weekly REAPER round", Delete.
rem Nothing in your REAPER, %APPDATA%\REAPER or Documents is touched.
powershell -NoProfile -ExecutionPolicy Bypass -Command "$s = (Get-Content -LiteralPath '%~f0' -Raw) -split '#==POWERSHELL==#'; Invoke-Expression $s[2]"
echo.
pause
exit /b
#==POWERSHELL==#
$ErrorActionPreference = "Continue"
$Base = "$env:USERPROFILE\Dev\Claude-Audio\weekly"; $Name = "NULL JSFX weekly REAPER round"
$raw = "https://raw.githubusercontent.com/koulaxizis/null-jsfx/main/tests/reaper_round/weekly/bootstrap.ps1"
Write-Host "NULL JSFX weekly REAPER round: setup" -ForegroundColor White
if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
  Write-Host "1/3 Installing the GitHub CLI (winget)..."
  winget install --id GitHub.cli -e --accept-source-agreements --accept-package-agreements
  $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" + [Environment]::GetEnvironmentVariable("Path", "User")
  if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { Write-Host "The GitHub CLI did not install. Install it from https://cli.github.com and run this file again." -ForegroundColor Red; return }
} else { Write-Host "1/3 GitHub CLI: found" }
& gh auth status *> $null
if ($LASTEXITCODE -ne 0) {
  Write-Host "    Sign in to GitHub once (a browser window opens; the sign-in stays in Windows' credential store)."
  & gh auth login --hostname github.com --git-protocol https --web
  & gh auth status *> $null
  if ($LASTEXITCODE -ne 0) { Write-Host "Not signed in: run this file again." -ForegroundColor Red; return }
}
Write-Host "2/3 Weekly folder: $Base"
New-Item -ItemType Directory -Force $Base | Out-Null
Invoke-WebRequest -UseBasicParsing $raw -OutFile "$Base\bootstrap.ps1"
if (-not (Test-Path "$Base\bootstrap.ps1")) { Write-Host "bootstrap.ps1 could not be downloaded." -ForegroundColor Red; return }
Write-Host "3/3 Task: $Name (Mondays 02:00)"
$a = New-ScheduledTaskAction -Execute "powershell.exe" -Argument "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$Base\bootstrap.ps1`""
$t = New-ScheduledTaskTrigger -Weekly -DaysOfWeek Monday -At "02:00"
$st = New-ScheduledTaskSettingsSet -StartWhenAvailable -WakeToRun -ExecutionTimeLimit (New-TimeSpan -Hours 12) -MultipleInstances IgnoreNew -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries
Register-ScheduledTask -TaskName $Name -Action $a -Trigger $t -Settings $st -Force -Description "NULL JSFX: the suite in a portable REAPER every week (tests/reaper_round/weekly). Results in $Base\reports." | Out-Null
if (-not (Get-ScheduledTask -TaskName $Name -ErrorAction SilentlyContinue)) { Write-Host "The task was not registered (see the message above)." -ForegroundColor Red; return }
Write-Host "Done. Results: $Base\reports\<date>\SUMMARY.md" -ForegroundColor Green
$ans = Read-Host "Start a round now, as a trial? It runs for some hours; your REAPER must be closed (y/N)"
if ($ans -match '^[yY]') { Start-ScheduledTask -TaskName $Name; Write-Host "Started. Progress: $Base\weekly-log.txt" }

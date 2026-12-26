# Runs one harness Lua case in the portable REAPER of stable-round (through its own __startup.lua), then ends only that process.
# run.ps1 <name> <script.lua> [args] [-devrate 44100] [-keep] [-max 120] [-start 180]
# -start: seconds REAPER may take to start (a fresh portable REAPER first scans every VST3 and CLAP; 60 s was too short)
param($name, $script, $arg = "", $devrate = 0, $bs = 0, [switch]$keep, $max = 120, $start = 180)
$h = $PSScriptRoot; $d = Split-Path $h; $pd = "$d\portable"; $lg = "$d\results\logs\$name.txt"; $own = "$pd\started.txt"
New-Item -ItemType Directory -Force "$d\results\logs" | Out-Null
if (Test-Path $lg) { Remove-Item $lg }
if (-not $keep) { robocopy "$d\template" $pd /MIR /NFL /NDL /NJH /NJS /NP | Out-Null }
if (Test-Path $own) { Remove-Item $own }
if (Test-Path "$pd\reaper-install.ini") { "ABORT: reaper-install.ini present"; exit 1 }
if (-not (Test-Path "$pd\reaper.ini")) { "ABORT: no portable reaper.ini"; exit 1 }
if ($devrate) { $ini = [IO.File]::ReadAllText("$pd\reaper.ini") -replace "(?m)^dummy_srate=.*\r?\n", ""
  [IO.File]::WriteAllText("$pd\reaper.ini", ($ini -replace "\[audioconfig\]", "[audioconfig]`r`ndummy_srate=$devrate")) }
if ($bs) { $ini = [IO.File]::ReadAllText("$pd\reaper.ini") -replace "(?m)^(dummy_bs|dummy_blocksize|renderbsnew)=.*\r?\n", ""
  [IO.File]::WriteAllText("$pd\reaper.ini", (($ini -replace "\[audioconfig\]", "[audioconfig]`r`ndummy_blocksize=$bs") -replace "\[REAPER\]", "[REAPER]`r`nrenderbsnew=$bs")) }
[IO.File]::WriteAllText("$d\case.txt", "$name|$script|$arg")
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Text; using System.Drawing; using System.Collections.Generic; using System.Runtime.InteropServices;
public class W { delegate bool E(IntPtr h, IntPtr l); [DllImport("user32.dll")] static extern bool EnumWindows(E e, IntPtr l); [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr p, E e, IntPtr l);
[DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n); [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
public static List<string> L(uint pid) { var r = new List<string>(); EnumWindows((h,l)=>{ uint q; GetWindowThreadProcessId(h, out q); if (q==pid && IsWindowVisible(h)) { var s=new StringBuilder(300); GetWindowText(h,s,300); r.Add("WIN "+s); if (!s.ToString().Contains("REAPER v")) { EnumChildWindows(h,(c,m)=>{ var t=new StringBuilder(1000); GetWindowText(c,t,1000); if(t.Length>0) r.Add("   "+t); return true; }, IntPtr.Zero); } } return true; }, IntPtr.Zero); return r; } }
"@
$t0 = Get-Date
$p = Start-Process -FilePath "$pd\reaper.exe" -ArgumentList '-cfgfile',"`"$pd\reaper.ini`"",'-newinst','-nosplash','-new' -PassThru
for ($k = 0; $k -lt $start * 2 -and -not (Test-Path $own); $k++) { Start-Sleep -Milliseconds 500 }
if (-not (Test-Path $own)) { [W]::L($p.Id); if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }; "ABORT $name : did not start on the portable settings"; exit 1 }
"$name started: $(Get-Content $own)"
for ($i = 0; $i -lt $max * 2; $i++) { Start-Sleep -Milliseconds 500; if ((Test-Path $lg) -and (Select-String -Path $lg -Pattern '^DONE' -Quiet)) { break }; if ($p.HasExited) { break } }
# REAPER may still be writing large renders after DONE (Drum Kit, 8 channels, lost half its s4 files in round 3):
# wait until the .wav files written in this case stop growing (2 equal sizes 1 s apart, at most 30 s)
$prev = -1; for ($j = 0; $j -lt 30; $j++) { Start-Sleep 1; $sz = (Get-ChildItem "$d\results" -Recurse -File -Filter *.wav -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $t0 } | Measure-Object Length -Sum).Sum; if ($sz -eq $prev) { break }; $prev = $sz }
"$name waited $($i/2) s, exited by itself: $($p.HasExited)"
if (-not $p.HasExited) { $w = [W]::L($p.Id); $w; $w | Out-File "$d\results\logs\$name.windows.txt"; Stop-Process -Id $p.Id -Force; $p.WaitForExit() }
if (Test-Path $lg) { Get-Content $lg }

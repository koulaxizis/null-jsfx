# Weekly round, UI screenshots: runs shots.lua in the portable REAPER (through run.ps1) and captures each FX window it
# opens (PrintWindow with PW_RENDERFULLCONTENT, so the window need not be in front) into results\shots\<name>.png.
# A capture of a single colour (a locked screen gives black windows) is saved as <name>.blank.png and marked blank.
# shots.ps1 <round folder> [-max 3600]
param($round, $max = 3600)
$h = "$round\harness"; $pd = "$round\portable"; $out = "$round\results\shots"
New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Text; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public class Shot {
  delegate bool E(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(E e, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  // the FX window: a visible top-level window of the process whose title holds the tag, else the one that is not the main window
  public static IntPtr Find(uint pid, string tag) {
    IntPtr best = IntPtr.Zero, any = IntPtr.Zero;
    EnumWindows((h, l) => { uint q; GetWindowThreadProcessId(h, out q);
      if (q == pid && IsWindowVisible(h)) { var s = new StringBuilder(500); GetWindowText(h, s, 500); var t = s.ToString();
        if (t.Contains(tag)) best = h; else if (t.Length > 0 && !t.Contains("REAPER v") && any == IntPtr.Zero) any = h; }
      return true; }, IntPtr.Zero);
    return best != IntPtr.Zero ? best : any;
  }
  public static string Title(IntPtr h) { var s = new StringBuilder(500); GetWindowText(h, s, 500); return s.ToString(); }
  // returns "ok", "blank" or "fail"
  public static string Save(IntPtr h, string path) {
    RECT r; if (!GetWindowRect(h, out r) || r.R - r.L < 8 || r.B - r.T < 8) return "fail";
    using (var b = new Bitmap(r.R - r.L, r.B - r.T)) {
      using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); bool ok = PrintWindow(h, dc, 2); g.ReleaseHdc(dc); if (!ok) return "fail"; }
      var c0 = b.GetPixel(0, 0); bool one = true;
      for (int y = 0; y < b.Height && one; y += 7) for (int x = 0; x < b.Width; x += 7) if (b.GetPixel(x, y) != c0) { one = false; break; }
      b.Save(one ? path.Replace(".png", ".blank.png") : path, ImageFormat.Png);
      return one ? "blank" : "ok";
    }
  }
}
"@
$log = "$round\results\logs\shots-ps.txt"; New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
$p = Start-Process powershell -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$h\run.ps1`"", 'shots', 'weekly\shots.lua', '-max', $max -PassThru -WindowStyle Hidden `
  -RedirectStandardOutput "$round\results\logs\shots-run.txt"
$csv = "$out\shots.csv"; "name,status,title" | Set-Content $csv
while (-not $p.HasExited) {
  Start-Sleep -Milliseconds 250
  if (-not (Test-Path "$out\request.txt")) { continue }
  $name = (Get-Content "$out\request.txt" -Raw).Trim(); if (-not $name -or (Test-Path "$out\$name.done")) { continue }
  $rp = Get-Process reaper -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$pd\*" } | Select-Object -First 1
  $st = "fail"; $title = ""
  if ($rp) { Start-Sleep -Milliseconds 500; $w = [Shot]::Find([uint32]$rp.Id, "shot~$name")
    if ($w -ne [IntPtr]::Zero) { $title = [Shot]::Title($w); try { $st = [Shot]::Save($w, "$out\$name.png") } catch { $st = "fail" } } }
  "$name,$st,`"$($title -replace '"', "'")`"" | Add-Content $csv
  "$(Get-Date -Format s) $name $st $title" | Add-Content $log
  Set-Content "$out\$name.done" $st
}
"shots done, exit $($p.ExitCode)" | Add-Content $log

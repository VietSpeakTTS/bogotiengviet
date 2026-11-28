# Captures a window (by class name) to PNG using PrintWindow(PW_RENDERFULLCONTENT). Test tooling only.
param([string]$Class = 'BoGoTiengViet.Main.v1', [string]$Out = "$env:TEMP\bgtv_snap.png", [int]$Page = -1, [int]$ClickX = -1, [int]$ClickY = -1)
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
  public struct RECT { public int L, T, R, B; }
}
'@
[W]::SetThreadDpiAwarenessContext([IntPtr](-4)) | Out-Null
$h = [W]::FindWindow($Class, [NullString]::Value)
if ($h -eq [IntPtr]::Zero) { throw "window not found" }
if ($ClickX -ge 0) {
  $lp = [IntPtr](($ClickY -shl 16) -bor $ClickX)
  [W]::SendMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null
  [W]::SendMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null
  Start-Sleep -Milliseconds 400
}
$r = New-Object W+RECT; [W]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.R - $r.L; $hh = $r.B - $r.T
$bmp = New-Object System.Drawing.Bitmap $w, $hh
$g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
[W]::PrintWindow($h, $dc, 2) | Out-Null
$g.ReleaseHdc($dc); $g.Dispose(); $bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
"saved $Out ($w x $hh, dpi $([W]::GetDpiForWindow($h)))"

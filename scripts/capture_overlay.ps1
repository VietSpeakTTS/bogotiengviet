# Shows the real teacher bar in Notepad (TIP, typed "o") and captures it from the screen.
param([string]$Out = "$env:TEMP\bgtv_overlay.png", [string]$Keys = 'o')
$root = Split-Path -Parent $PSScriptRoot
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class OV { [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c); public struct R { public int L,T,Rr,B; } }
'@
[OV]::SetThreadDpiAwarenessContext([IntPtr](-4)) | Out-Null
Start-Process (Join-Path $root 'build\x64-Release\src\platform\windows\bgtv_tsf_e2e.exe') -ArgumentList "C:\Windows\System32\notepad.exe --demo $Keys" -WindowStyle Hidden
$h = [IntPtr]::Zero
for ($i = 0; $i -lt 50; $i++) { Start-Sleep -Milliseconds 200; $h = [OV]::FindWindow('BoGoTiengViet.TeacherBar.v2', [NullString]::Value); if ($h -ne [IntPtr]::Zero -and [OV]::IsWindowVisible($h)) { break } }
Start-Sleep -Milliseconds 400
$r = New-Object OV+R; [OV]::GetWindowRect($h, [ref]$r) | Out-Null
$wa = [System.Windows.Forms.Screen]::PrimaryScreen
"overlay visible=$([OV]::IsWindowVisible($h)) size=$($r.Rr-$r.L)x$($r.B-$r.T) at $($r.L),$($r.T)"
$x = [Math]::Max(0, $r.L - 20); $y = [Math]::Max(0, $r.T - 20)
$bmp = New-Object System.Drawing.Bitmap (($r.Rr - $r.L) + 40), (($r.B - $r.T) + 80)
$g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($x, $y, 0, 0, $bmp.Size); $bmp.Save($Out); $g.Dispose(); $bmp.Dispose()
"captured $Out"

# Test helper: scrolls the Tập gõ page to the bottom and clicks a preset segment (0..3).
param([int]$Index = 3)
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class CP { [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t);
[DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
[DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); public struct R { public int L,T,Rr,B; } }
'@
[CP]::SetThreadDpiAwarenessContext([IntPtr](-4)) | Out-Null
$h = [CP]::FindWindow('BoGoTiengViet.Main.v1', [NullString]::Value)
$s = [CP]::GetDpiForWindow($h) / 96.0
function Send-Click([int]$x, [int]$y) { $lp = [IntPtr](($y -shl 16) -bor $x); [CP]::SendMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null; [CP]::SendMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null }
Send-Click ([int]((2.5) * 1300 / 6)) ([int](72 * $s))          # tab "Tập gõ"
$r = New-Object CP+R; [CP]::GetWindowRect($h, [ref]$r) | Out-Null
$lp = [IntPtr]((($r.T + 400) -shl 16) -bor ($r.L + 400))
for ($i = 0; $i -lt 30; $i++) { [CP]::SendMessage($h, 0x020A, [IntPtr](-120 -shl 16), $lp) | Out-Null }
Start-Sleep -Milliseconds 300
Send-Click ([int]((24 + $Index * 156 + 78) * $s)) ([int](220 * $s))  # preset row (bottom-scrolled layout)
Start-Sleep -Milliseconds 800
$j = Get-Content "$env:LOCALAPPDATA\BoGoTiengViet\runtime\snapshot.json" -Raw | ConvertFrom-Json
"snapshot glyph_size=$($j.teacher_style.glyph_size)"

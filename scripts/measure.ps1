# Measures the installed EXE: Home open time (cold-ish first + warm runs), private bytes in tray and
# with Home open, CPU while idle in tray. Writes docs\evidence\perf.txt. Test tooling only.
$root = Split-Path -Parent $PSScriptRoot
$exe = 'C:\Program Files\BoGoTiengViet\enkey.exe'
$out = Join-Path $root 'docs\evidence\perf.txt'
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class PW { [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); }
'@
function Stop-App { $h = [PW]::FindWindow('BoGoTiengViet.Main.v1', [NullString]::Value); if ($h -ne [IntPtr]::Zero) { [PW]::PostMessage($h, 0x0111, [IntPtr]0xBEEF, [IntPtr]::Zero) | Out-Null }; for ($i = 0; $i -lt 50 -and (Get-Process enkey -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 100 } }
Stop-App
$times = @()
for ($run = 1; $run -le 10; $run++) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    Start-Process $exe | Out-Null
    while ($sw.ElapsedMilliseconds -lt 10000) { $h = [PW]::FindWindow('BoGoTiengViet.Main.v1', [NullString]::Value); if ($h -ne [IntPtr]::Zero -and [PW]::IsWindowVisible($h)) { break }; Start-Sleep -Milliseconds 5 }
    $times += $sw.ElapsedMilliseconds
    Start-Sleep -Milliseconds 600
    Stop-App
}
$sorted = $times | Sort-Object
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
$lines = @("Machine: $($cpu.Name.Trim()), $($cpu.NumberOfLogicalProcessors) logical CPUs, RAM $([math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory/1GB,1)) GB, Windows build $((Get-CimInstance Win32_OperatingSystem).BuildNumber)",
           "Home open (process start -> main window visible), 10 runs, ms: $($times -join ', ')",
           "  first(cold-ish)=$($times[0]) median=$($sorted[4]) p95~max=$($sorted[9])")
Start-Process $exe -ArgumentList '--background' | Out-Null
Start-Sleep 5
$p = Get-Process enkey
$lines += "Tray (Home closed): private bytes $([math]::Round($p.PrivateMemorySize64/1MB,1)) MiB, working set $([math]::Round($p.WorkingSet64/1MB,1)) MiB"
$c0 = $p.TotalProcessorTime.TotalMilliseconds; Start-Sleep 60; $p.Refresh(); $c1 = $p.TotalProcessorTime.TotalMilliseconds
$lines += "CPU idle in tray over 60 s: $([math]::Round(($c1 - $c0) / 60000 / $cpu.NumberOfLogicalProcessors * 100, 4)) % of total CPU ($([math]::Round($c1-$c0,1)) ms CPU time)"
$b = [PW]::FindWindow('BoGoTiengViet.Broker.v1', [NullString]::Value); [PW]::PostMessage($b, 0x8003, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
Start-Sleep 3; $p.Refresh()
$lines += "Home open: private bytes $([math]::Round($p.PrivateMemorySize64/1MB,1)) MiB, working set $([math]::Round($p.WorkingSet64/1MB,1)) MiB"
Set-Content $out $lines -Encoding utf8
$lines

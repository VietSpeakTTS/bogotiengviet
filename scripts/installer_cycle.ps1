# Elevated installer cycle test (one UAC prompt): install -> verify -> uninstall (keep data) ->
# verify full cleanup of the product's own keys -> reinstall -> verify data kept, no reseed.
param([switch]$Elevated)
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'docs\evidence\installer_cycle.txt'
if (-not $Elevated) {
    Remove-Item $out -ErrorAction SilentlyContinue
    Start-Process pwsh -Verb RunAs -Wait -WindowStyle Hidden -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Elevated"
    Get-Content $out
    return
}
$clsid = '{4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}'
$setup = Join-Path $root 'dist\EnKey-Setup-CPP-1.0.0-x64.exe'
$db = Join-Path $env:LOCALAPPDATA 'BoGoTiengViet\data\bogotiengviet.db'
function Write-CycleLog([string]$m) { Add-Content -Path $out -Value $m }
function State([string]$tag) {
    Write-CycleLog ("[$tag] COM x64={0} COM x86={1} CTF x64={2} CTF x86={3} PF={4} PF86={5}" -f `
        (Test-Path "Registry::HKLM\SOFTWARE\Classes\CLSID\$clsid"), (Test-Path "Registry::HKLM\SOFTWARE\WOW6432Node\Classes\CLSID\$clsid"),
        (Test-Path "Registry::HKLM\SOFTWARE\Microsoft\CTF\TIP\$clsid"), (Test-Path "Registry::HKLM\SOFTWARE\WOW6432Node\Microsoft\CTF\TIP\$clsid"),
        (Test-Path 'C:\Program Files\BoGoTiengViet'), (Test-Path 'C:\Program Files (x86)\BoGoTiengViet'))
}
Write-CycleLog "OS build: $((Get-CimInstance Win32_OperatingSystem).BuildNumber)  Setup SHA256: $((Get-FileHash $setup -Algorithm SHA256).Hash.ToLower())"
Write-CycleLog "other TIPs before: $((Get-ChildItem 'Registry::HKLM\SOFTWARE\Microsoft\CTF\TIP').Count)"
$p = Start-Process $setup -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /TASKS="addkbd"' -Wait -PassThru
Write-CycleLog "install #1 exit=$($p.ExitCode)"; State 'after install #1'
Write-CycleLog ("  x64 InprocServer32 = " + (Get-ItemProperty "Registry::HKLM\SOFTWARE\Classes\CLSID\$clsid\InprocServer32").'(default)')
Write-CycleLog ("  x86 InprocServer32 = " + (Get-ItemProperty "Registry::HKLM\SOFTWARE\WOW6432Node\Classes\CLSID\$clsid\InprocServer32").'(default)')
foreach ($k in "HKLM\SOFTWARE\Classes\CLSID\$clsid\InprocServer32", "HKLM\SOFTWARE\WOW6432Node\Classes\CLSID\$clsid\InprocServer32") {
    $dll = (Get-ItemProperty "Registry::$k").'(default)'
    if ($dll -and (Test-Path $dll)) { Write-CycleLog ("  TIP SHA256 = " + (Get-FileHash $dll -Algorithm SHA256).Hash.ToLower() + "  $dll") }
}
Write-CycleLog "  enkey.exe running after install: $([bool](Get-Process enkey -ErrorAction SilentlyContinue))"
$p = Start-Process 'C:\Program Files\BoGoTiengViet\unins000.exe' -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait -PassThru
Start-Sleep 2
Write-CycleLog "uninstall exit=$($p.ExitCode)"; State 'after uninstall'
Write-CycleLog "  user DB kept after uninstall: $(Test-Path $db)"
Write-CycleLog "  other TIPs after uninstall: $((Get-ChildItem 'Registry::HKLM\SOFTWARE\Microsoft\CTF\TIP').Count) (ours removed => before-1 expected)"
$p = Start-Process $setup -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /TASKS="addkbd"' -Wait -PassThru
Write-CycleLog "install #2 exit=$($p.ExitCode)"; State 'after install #2'
Write-CycleLog "  user DB still present: $(Test-Path $db)"

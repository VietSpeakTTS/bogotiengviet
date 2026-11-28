# Development registration: stages the x64/x86 TIP + helpers into stage\<tag>\ and registers
# them machine-wide with ONE elevation prompt. Use -Unregister to remove the product's TIP.
param([switch]$Unregister, [switch]$Elevated, [string]$Tag = '', [ValidateSet('cpp','rust')] [string]$Source = 'cpp')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$log = Join-Path $root 'stage\register-log.txt'
if (-not $Elevated) {
    if (-not $Tag) { $Tag = 'dev-' + (Get-Date -Format 'yyyyMMdd-HHmmss') }
    if (-not $Unregister) {
        foreach ($a in 'x64','x86') {
            $d = Join-Path $root "stage\$Tag\$a"; New-Item -ItemType Directory -Force $d | Out-Null
            $src = if ($Source -eq 'rust') { Join-Path $root ("rust\target\" + $(if ($a -eq 'x64') { 'x86_64' } else { 'i686' }) + "-pc-windows-msvc\release") }
                   else { Join-Path $root "build\$a-Release\src\platform\windows" }
            Copy-Item (Join-Path $src 'bgtv_tsf.dll') $d
            Copy-Item (Join-Path $src 'bgtv_register.exe') $d
        }
    }
    Remove-Item $log -ErrorAction SilentlyContinue
    $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Elevated -Tag $Tag" + $(if ($Unregister) { ' -Unregister' } else { '' })
    $p = Start-Process pwsh -Verb RunAs -ArgumentList $argList -Wait -PassThru -WindowStyle Hidden
    Get-Content $log
    exit $p.ExitCode
}
# ---- elevated part ----
$rc = 0
foreach ($a in 'x64','x86') {
    if ($Unregister) {
        $helper = Get-ChildItem (Join-Path $root 'stage') -Recurse -Filter bgtv_register.exe | Where-Object { $_.Directory.Name -eq $a } | Select-Object -Last 1
        $out = & $helper.FullName --unregister --scope machine; $code = $LASTEXITCODE
    } else {
        $d = Join-Path $root "stage\$Tag\$a"
        $out = & (Join-Path $d 'bgtv_register.exe') --register --scope machine --module (Join-Path $d 'bgtv_tsf.dll'); $code = $LASTEXITCODE
        $v = & (Join-Path $d 'bgtv_register.exe') --verify --scope machine
        $out = "$out | $v"
    }
    Add-Content $log "$a : exit=$code $out"
    if ($code -ne 0) { $rc = $code }
}
exit $rc

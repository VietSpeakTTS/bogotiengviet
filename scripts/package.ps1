# Release packaging: build x64 + x86, run tests, stage verified artifacts, compile Inno Setup,
# write SHA256SUMS. Fails on any build/test/bitness error. Usage: pwsh scripts\package.ps1 [-Tip rust|cpp]
# -Tip cpp (default): C++ TSF TIP. -Tip rust: TIP from the Rust workspace (rust\) - broken in cmd.exe, do not ship.
param([ValidateSet('rust','cpp')] [string]$Tip = 'cpp')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ($Tip -eq 'rust') {
    $cargo = (Get-Command cargo -ErrorAction SilentlyContinue).Source
    if (-not $cargo) { $cargo = Join-Path $env:USERPROFILE '.cargo\bin\cargo.exe' }
    Push-Location (Join-Path $root 'rust')
    try {
        & $cargo test --release --workspace | Select-Object -Last 3
        if ($LASTEXITCODE) { throw 'rust tests failed' }
        foreach ($t in 'x86_64-pc-windows-msvc', 'i686-pc-windows-msvc') {
            & $cargo build --release --target $t -p bgtv-tsf -p bgtv-register
            if ($LASTEXITCODE) { throw "rust build failed ($t)" }
        }
    } finally { Pop-Location }
}
& (Join-Path $PSScriptRoot 'build.ps1') -Arch x64 -Config Release -Test
& (Join-Path $PSScriptRoot 'build.ps1') -Arch x86 -Config Release -Target bgtv_tsf, bgtv_register, bgtv_golden
& (Join-Path $root 'build\x86-Release\bgtv_golden.exe') (Join-Path $root 'tests\golden_cases.json') (Join-Path $root 'tests\advanced_cases.json') | Select-Object -Last 5
if ($LASTEXITCODE) { throw 'x86 golden tests failed' }

# Product identity: single source resources\app_info.h
$info = @{}
foreach ($l in [IO.File]::ReadAllLines((Join-Path $root 'resources\app_info.h'), [Text.Encoding]::UTF8)) {
    if ($l -match '^#define (APPINFO_\w+) "(.*)"\s*$') { $info[$Matches[1]] = $Matches[2] }
}
$exe = $info['APPINFO_EXE_NAME']
if (-not $exe) { throw 'APPINFO_EXE_NAME missing in resources\app_info.h' }

$stage = Join-Path $root 'stage\package'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force "$stage\x64", "$stage\x86", "$stage\docs" | Out-Null
Copy-Item (Join-Path $root "build\x64-Release\src\platform\windows\app\$exe") $stage
foreach ($a in 'x64', 'x86') {
    $src = if ($Tip -eq 'rust') { Join-Path $root ('rust\target\' + $(if ($a -eq 'x64') { 'x86_64' } else { 'i686' }) + '-pc-windows-msvc\release') }
           else { Join-Path $root "build\$a-Release\src\platform\windows" }
    Copy-Item (Join-Path $src 'bgtv_tsf.dll') "$stage\$a"
    Copy-Item (Join-Path $src 'bgtv_register.exe') "$stage\$a"
}
Write-Host "TIP source: $Tip"
Copy-Item (Join-Path $root 'docs\USER_GUIDE.md'), (Join-Path $root 'docs\THIRD_PARTY_NOTICES.md') "$stage\docs"

# PE machine check before packaging (0x8664 = x64, 0x014C = x86).
Add-Type -TypeDefinition 'public static class PEM { public static ushort M(string p){ var b=System.IO.File.ReadAllBytes(p); int o=System.BitConverter.ToInt32(b,0x3C); return System.BitConverter.ToUInt16(b,o+4);} }' -ErrorAction SilentlyContinue
$expect = @{ "$stage\$exe" = 0x8664; "$stage\x64\bgtv_tsf.dll" = 0x8664; "$stage\x64\bgtv_register.exe" = 0x8664;
             "$stage\x86\bgtv_tsf.dll" = 0x014C; "$stage\x86\bgtv_register.exe" = 0x014C }
foreach ($k in $expect.Keys) { $m = [PEM]::M($k); if ($m -ne $expect[$k]) { throw "wrong machine 0x$('{0:X}' -f $m) for $k" } }
"PE machine types verified."

# Inno Setup needs UTF-8 with BOM for the Vietnamese strings.
$iss = Join-Path $root 'installer\bogotiengviet.iss'
$bytes = [IO.File]::ReadAllBytes($iss)
if (-not ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)) {
    [IO.File]::WriteAllText($iss, [Text.Encoding]::UTF8.GetString($bytes), [Text.UTF8Encoding]::new($true))
}
$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 (ISCC.exe) not found' }
$build = Get-Date -Format "yyMMddHHmm"
$setupBase = "$($info['APPINFO_SETUP_BASENAME'])-" + $(if ($Tip -eq 'cpp') { 'CPP' } else { 'Rust' })
$defs = @("/DBuild=$build", "/DAppName=$($info['APPINFO_PRODUCT_NAME'])", "/DBrandName=$($info['APPINFO_BRAND_NAME'])",
          "/DPublisher=$($info['APPINFO_TECH_PROVIDER'])", "/DAppVer=$($info['APPINFO_VERSION'])", "/DDescription=$($info['APPINFO_DESCRIPTION'])",
          "/DCopyright=$($info['APPINFO_COPYRIGHT_FULL'])", "/DExeName=$exe", "/DWebsite=$($info['APPINFO_WEBSITE_URL'])", "/DSetupBase=$setupBase")
& $iscc /Q @defs $iss
if ($LASTEXITCODE) { throw "ISCC failed ($LASTEXITCODE)" }
$dist = Join-Path $root 'dist'
$files = @(Get-ChildItem $dist -Filter "$setupBase-*.exe") + @(Get-ChildItem $stage -Recurse -File -Include *.exe, *.dll)
$lines = foreach ($f in $files) { "{0}  {1}" -f (Get-FileHash $f.FullName -Algorithm SHA256).Hash.ToLower(), $f.FullName.Substring($root.Length + 1) }
Set-Content -Path (Join-Path $dist 'SHA256SUMS.txt') -Value $lines -Encoding utf8
Get-ChildItem $dist | Select-Object Name, Length

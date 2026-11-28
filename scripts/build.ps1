# Build helper: enters the MSVC developer environment for one architecture and builds with
# CMake + Ninja into build/<arch>-<config>. Never mixes architectures in one build directory.
param(
    [ValidateSet('x64','x86')] [string]$Arch = 'x64',
    [ValidateSet('Release','Debug')] [string]$Config = 'Release',
    [string[]]$Target = @(),
    [switch]$Test,
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -all -prerelease -products * -property installationPath |
    Where-Object { Test-Path (Join-Path $_ 'VC\Auxiliary\Build\vcvarsall.bat') } | Select-Object -Last 1
if (-not $vs -or -not (Test-Path (Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'))) { throw 'Visual Studio with C++ tools not found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'
$hostArch = if ($Arch -eq 'x64') { 'x64' } else { 'x64_x86' }
# Import the developer environment into this PowerShell process.
$envDump = cmd /c "`"$vcvars`" $hostArch >nul && set"
foreach ($line in $envDump) { if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] } }
$cmakeDir = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake'
$env:PATH = "$cmakeDir\CMake\bin;$cmakeDir\Ninja;$env:PATH"
$build = Join-Path $root "build\$Arch-$Config"
if ($Clean -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }
$appFlag = if ($Arch -eq 'x64') { 'ON' } else { 'OFF' }
cmake -S $root -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config" "-DBGTV_BUILD_APP=$appFlag" -DCMAKE_CXX_SCAN_FOR_MODULES=OFF | Out-Host
if ($LASTEXITCODE) { throw "cmake configure failed ($LASTEXITCODE)" }
$bargs = @('--build', $build)
if ($Target.Count) { $bargs += '--target'; $bargs += $Target }
cmake @bargs | Out-Host
if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
if ($Test) {
    ctest --test-dir $build --output-on-failure | Out-Host
    if ($LASTEXITCODE) { throw "tests failed ($LASTEXITCODE)" }
}

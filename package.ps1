# Builds the release and packs it into build/package/SMF2-emulator.zip: one
# folder, SMF2-emulator/, with the launcher, the player, the editor, the
# Visual C++ runtime they need, the game files (SMF2/) and an empty levels/.
# What goes in is set in CMakeLists.txt (the install() rules).
#
# usage: powershell -ExecutionPolicy Bypass -File package.ps1 [-SkipTests]
#
# Uses the cmake that comes with Visual Studio (it knows the Visual Studio 18
# 2026 generator CMakePresets.json asks for), else the one on PATH.
param([switch]$SkipTests)

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

function Find-CMake {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -prerelease -products * -property installationPath | Select-Object -First 1
        if ($vs) {
            $bundled = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
            if (Test-Path $bundled) { return $bundled }
        }
    }
    $onPath = Get-Command cmake -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    throw 'cmake not found: install Visual Studio with its CMake tools, or put cmake on PATH'
}

# Runs a program and stops the script if it fails.
function Invoke-Step([string]$What, [string]$Exe, [string[]]$Arguments) {
    Write-Host "== $What" -ForegroundColor Cyan
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)" }
}

$cmake = Find-CMake
$cpack = Join-Path (Split-Path $cmake) 'cpack.exe'

Invoke-Step 'Configure' $cmake @('--preset', 'msvc')
Invoke-Step 'Build (Release)' $cmake @('--build', '--preset', 'release')
if (-not $SkipTests) {
    Invoke-Step 'Tests' (Join-Path $PSScriptRoot 'build\Release\smf2_tests.exe') @()
}

$zip = Join-Path $PSScriptRoot 'build\package\SMF2-emulator.zip'
if (Test-Path $zip) { Remove-Item $zip }
Invoke-Step 'Package' $cpack @('--config', 'build\CPackConfig.cmake', '-C', 'Release')

$size = (Get-Item $zip).Length / 1MB
Write-Host ("== Done: {0} ({1:N0} MB)" -f $zip, $size) -ForegroundColor Green

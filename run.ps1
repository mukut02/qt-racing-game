<#
.SYNOPSIS
  Build (incrementally) and launch Apex Velocity on Windows.

.PARAMETER QtPrefix
  Qt 6 install prefix, e.g. C:\Qt\6.8.0\mingw_64. If omitted, the QT_PREFIX
  environment variable is used, then qtpaths/qmake on PATH, then the newest
  C:\Qt\6.*\mingw_64 or msvc*_64 folder.

.PARAMETER BuildDir
  Build directory (default: build).

.PARAMETER Config
  CMake build type (default: Release).

.EXAMPLE
  ./run.ps1 -QtPrefix C:\Qt\6.8.0\mingw_64
#>
[CmdletBinding()]
param(
    [string]$QtPrefix = $env:QT_PREFIX,
    [string]$BuildDir = "build",
    [ValidateSet("Release", "Debug", "RelWithDebInfo", "MinSizeRel")]
    [string]$Config = "Release",
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$GameArgs
)

$ErrorActionPreference = "Stop"
Set-Location (Split-Path -Parent $MyInvocation.MyCommand.Definition)

function Find-QtPrefix {
    # 1. qtpaths / qmake on PATH
    foreach ($tool in @("qtpaths6", "qtpaths", "qmake6", "qmake")) {
        $cmd = Get-Command $tool -ErrorAction SilentlyContinue
        if (-not $cmd) { continue }
        $out = if ($tool -like "qtpaths*") { & $cmd.Source --query QT_INSTALL_PREFIX 2>$null }
               else { & $cmd.Source -query QT_INSTALL_PREFIX 2>$null }
        if ($out -and (Test-Path $out)) { return $out }
    }
    # 2. newest C:\Qt\6.*\mingw_64 or msvc*_64
    $candidates = Get-ChildItem "C:\Qt" -Directory -Filter "6.*" -ErrorAction SilentlyContinue |
        Sort-Object { try { [version]$_.Name } catch { [version]"0.0" } } -Descending
    foreach ($ver in $candidates) {
        $kit = Get-ChildItem $ver.FullName -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -like "mingw*_64" -or $_.Name -like "msvc*_64" } |
            Select-Object -First 1
        if ($kit) { return $kit.FullName }
    }
    return $null
}

if (-not $QtPrefix) { $QtPrefix = Find-QtPrefix }
if (-not $QtPrefix -or -not (Test-Path $QtPrefix)) {
    Write-Error ("Qt 6 was not found. Install it from https://www.qt.io (MinGW 64-bit + Qt Multimedia), " +
                 "then run:  ./run.ps1 -QtPrefix C:\Qt\6.x.y\mingw_64   (or set the QT_PREFIX environment variable).")
    exit 1
}
Write-Host "Using Qt at $QtPrefix"

# CMake and Ninja: PATH first, then the Qt installer's Tools folder.
$toolDirs = @()
foreach ($t in @("CMake_64\bin", "Ninja")) {
    $d = Join-Path "C:\Qt\Tools" $t
    if (Test-Path $d) { $toolDirs += $d }
}
$isMingw = $QtPrefix -like "*mingw*"
if ($isMingw) {
    # Use the compiler that matches the Qt kit, e.g. C:\Qt\Tools\mingw1310_64.
    $mingw = Get-ChildItem "C:\Qt\Tools" -Directory -Filter "mingw*_64" -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1
    if ($mingw) { $toolDirs += (Join-Path $mingw.FullName "bin") }
}
if ($toolDirs.Count -gt 0) { $env:PATH = (($toolDirs -join ";") + ";" + $env:PATH) }

foreach ($need in @("cmake", "ninja")) {
    if (-not (Get-Command $need -ErrorAction SilentlyContinue)) {
        Write-Error "$need was not found on PATH or under C:\Qt\Tools. Install it with the Qt Online Installer (Developer and Designer Tools)."
        exit 1
    }
}

# Configure when needed, then always build. `cmake --build` is incremental and cheap.
if (-not (Test-Path (Join-Path $BuildDir "CMakeCache.txt"))) {
    Write-Host "Configuring ($Config)..."
    cmake -S . -B $BuildDir -G Ninja "-DCMAKE_BUILD_TYPE=$Config" "-DCMAKE_PREFIX_PATH=$QtPrefix"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
Write-Host "Building Apex Velocity..."
cmake --build $BuildDir --target ApexVelocity
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Launching Apex Velocity..."
$exe = Join-Path $BuildDir "ApexVelocity.exe"
# Make Qt DLLs findable when running from the build folder.
$env:PATH = "$(Join-Path $QtPrefix 'bin');$env:PATH"
& $exe @GameArgs

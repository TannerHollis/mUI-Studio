# SPDX-License-Identifier: GPL-3.0-only
<#
.SYNOPSIS
    Makes the release files of the Windows program from a build that used a static Qt.
.DESCRIPTION
    Studio is one file, mui-studio.exe. The script checks that it needs only DLLs of Windows (packaging\check_binary.py), checks
    it for private data (packaging\scan_private.py), copies it under its release name, and writes its SHA-256 and the build
    record of Qt. Build first with a static Qt as README.md says: build.bat with QT_DIR set to the static Qt.
.EXAMPLE
    $env:QT_DIR = "D:\qt\6.9.0-static"; .\build.bat; .\packaging\package-windows.ps1
#>
param(
    [string]$BuildDir = "out\studio",
    [string]$QtDir = $env:QT_DIR,
    [string]$OutDir = "out\package"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$cmake = Get-Content CMakeLists.txt -Raw
if ($cmake -notmatch 'project\(mui_studio VERSION (\d+\.\d+\.\d+)') { throw "Can't read the version from CMakeLists.txt" }
$version = $Matches[1]
$name = "mUI-Studio-$version-windows-x64"

$exe = Join-Path $BuildDir "mui-studio.exe"
if (-not (Test-Path $exe)) { throw "$exe isn't there. Build first (build.bat)." }
$python = (Get-Command py -ErrorAction SilentlyContinue), (Get-Command python -ErrorAction SilentlyContinue) | Where-Object { $_ } | Select-Object -First 1
if (-not $python) { throw "Python isn't there. The checks need it." }
[string[]]$pyArgs = if ($python.Name -like "py.exe") { @("-3") } else { @() }

# 1. It must need only Windows. 2. It must hold no private data.
& $python.Source @pyArgs -I packaging\check_binary.py $exe
if ($LASTEXITCODE) { throw "$exe needs more than Windows. Is Qt static? ($QtDir)" }
& $python.Source @pyArgs -I packaging\scan_private.py $exe
if ($LASTEXITCODE) { throw "$exe holds private data. See above." }

$out = New-Item -ItemType Directory -Force $OutDir
$asset = Join-Path $out.FullName "$name.exe"
Copy-Item $exe $asset -Force
$hash = (Get-FileHash $asset -Algorithm SHA256).Hash.ToLower()
# One line that ends in LF: sha256sum on Linux, which checks it before a release, does not accept CRLF.
[IO.File]::WriteAllText("$asset.sha256", "$hash *$name.exe`n")

# The record of how Qt was built, which is a release file too.
$info = if ($QtDir) { Join-Path $QtDir "BUILD-INFO.txt" }
if ($info -and (Test-Path $info)) { Copy-Item $info (Join-Path $out.FullName "qt-static-build-windows.txt") -Force }
else { Write-Warning "No BUILD-INFO.txt in ${QtDir}: build Qt with packaging\build-qt-static.ps1" }

Write-Host "Program: $asset ($([Math]::Round((Get-Item $asset).Length / 1MB, 1)) MB)"
Write-Host "SHA-256: $hash"

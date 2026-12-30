# SPDX-License-Identifier: GPL-3.0-only
<#
.SYNOPSIS
    Builds a small static Qt 6.9.0 (qtbase and qtsvg) for Windows with the Visual Studio compiler.
.DESCRIPTION
    Studio's single .exe links this Qt. The script checks the two source archives against
    packaging\qt-source.sha256, builds in release mode with the static runtime (/MT), and installs into -Prefix.
    It writes BUILD-INFO.txt into the prefix, with the exact configure options.
.EXAMPLE
    .\packaging\build-qt-static.ps1 -Sources D:\qt\src -Prefix D:\qt\6.9.0-static -Work D:\qt\work -Jobs 12
#>
param(
    [Parameter(Mandatory)] [string]$Sources,   # the folder with the two .tar.xz files
    [Parameter(Mandatory)] [string]$Prefix,    # where Qt is installed
    [string]$Work = (Join-Path $Prefix "..\work"),
    [int]$Jobs = [Math]::Max(1, [Environment]::ProcessorCount / 2)
)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$version = "6.9.0"

# The archives must match the pinned SHA-256 values.
foreach ($line in Get-Content (Join-Path $here "qt-source.sha256")) {
    if ($line -notmatch '^([0-9a-f]{64})\s+(\S+)$') { continue }
    $file = Join-Path $Sources $Matches[2]
    if (-not (Test-Path $file)) { throw "Missing $file" }
    $got = (Get-FileHash $file -Algorithm SHA256).Hash.ToLower()
    if ($got -ne $Matches[1]) { throw "$($Matches[2]): SHA-256 is $got, expected $($Matches[1])" }
    Write-Host "checked $($Matches[2])"
}

# The Visual Studio environment.
$pf86 = if (${env:ProgramFiles(x86)}) { ${env:ProgramFiles(x86)} } else { "C:\Program Files (x86)" }
$vswhere = Join-Path $pf86 "Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -property installationPath
if (-not $vs) { throw "Visual Studio not found" }
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
}
$env:PATH = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;$env:PATH"

New-Item -ItemType Directory -Force $Work, $Prefix | Out-Null
$Work = (Resolve-Path $Work).Path
$Prefix = (Resolve-Path $Prefix).Path
foreach ($m in "qtbase", "qtsvg") {
    $dir = Join-Path $Work "$m-everywhere-src-$version"
    if (-not (Test-Path $dir)) {
        Write-Host "extracting $m"
        # CMake unpacks .xz itself. The tar.exe of Windows Server 2022 hangs on it.
        $archive = (Resolve-Path (Join-Path $Sources "$m-everywhere-src-$version.tar.xz")).Path
        Push-Location $Work
        try { cmake -E tar xf $archive } finally { Pop-Location }
        if ($LASTEXITCODE) { throw "Unpacking $archive failed" }
    }
}

# qtbase: small, static, no OpenGL, no network, no SQL, no printing, no tests or examples.
$options = @("-static", "-static-runtime", "-release", "-opensource", "-confirm-license",
    "-nomake", "examples", "-nomake", "tests", "-no-opengl", "-no-feature-sql", "-no-feature-network",
    "-no-feature-printsupport", "-no-feature-concurrent", "-no-feature-dbus", "-no-feature-zstd",
    "-qt-zlib", "-qt-libpng", "-qt-libjpeg", "-qt-harfbuzz", "-qt-pcre", "-qt-freetype", "-no-icu",
    "-prefix", $Prefix, "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded")
$baseSrc = Join-Path $Work "qtbase-everywhere-src-$version"
$baseBuild = Join-Path $Work "build-qtbase"
New-Item -ItemType Directory -Force $baseBuild | Out-Null
Push-Location $baseBuild
try {
    & "$baseSrc\configure.bat" @options -- "-DCMAKE_BUILD_PARALLEL_LEVEL=$Jobs"
    if ($LASTEXITCODE) { throw "qtbase configure failed" }
    cmake --build . --parallel $Jobs
    if ($LASTEXITCODE) { throw "qtbase build failed" }
    cmake --install .
    if ($LASTEXITCODE) { throw "qtbase install failed" }
} finally { Pop-Location }

# qtsvg
$svgSrc = Join-Path $Work "qtsvg-everywhere-src-$version"
$svgBuild = Join-Path $Work "build-qtsvg"
New-Item -ItemType Directory -Force $svgBuild | Out-Null
Push-Location $svgBuild
try {
    & "$Prefix\bin\qt-configure-module.bat" $svgSrc -- "-DCMAKE_BUILD_PARALLEL_LEVEL=$Jobs"
    if ($LASTEXITCODE) { throw "qtsvg configure failed" }
    cmake --build . --parallel $Jobs
    if ($LASTEXITCODE) { throw "qtsvg build failed" }
    cmake --install .
    if ($LASTEXITCODE) { throw "qtsvg install failed" }
} finally { Pop-Location }

@("Qt $version, static, built by packaging\build-qt-static.ps1", "configure.bat $($options -join ' ')",
  "qtsvg: qt-configure-module.bat with the defaults") | Set-Content (Join-Path $Prefix "BUILD-INFO.txt")
Write-Host "QT_STATIC_OK $Prefix"

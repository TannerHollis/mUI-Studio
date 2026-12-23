# SPDX-License-Identifier: GPL-3.0-only
<#
.SYNOPSIS
  Packs a built mUI Studio into a portable zip for Windows x64.

.DESCRIPTION
  Run it after a Release build (build.bat, or cmake --build out\studio). It makes
  out\package\mUI-Studio-<version>-windows-x64.zip and a .sha256 file next to it.
  The same script runs on a developer's computer and on GitHub Actions.

  The zip holds mui-studio.exe, mui_bake.exe, the Qt files that windeployqt copies, the Visual C++
  runtime, the thermostat example with its font and image, and the license texts. It leaves out
  the tests, the test plugins, and the build tools.

.PARAMETER BuildDir
  The CMake build folder. The default is out\studio.
.PARAMETER QtDir
  The Qt kit, such as C:\Qt\6.9.0\msvc2022_64. The default is the QT_DIR variable, or the folder
  that windeployqt is in.
.PARAMETER OutDir
  Where the package goes. The default is out\package.
#>
param(
    [string]$BuildDir = "out\studio",
    [string]$QtDir = $env:QT_DIR,
    [string]$OutDir = "out\package"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# The version comes from CMakeLists.txt, the one place that has it.
$cmake = Get-Content CMakeLists.txt -Raw
if ($cmake -notmatch 'project\(mui_studio VERSION (\d+\.\d+\.\d+)') { throw "No version in CMakeLists.txt" }
$version = $Matches[1]
if ($cmake -notmatch 'GIT_TAG (v\d+\.\d+\.\d+)') { throw "No library tag in CMakeLists.txt" }
$libraryTag = $Matches[1]
$name = "mUI-Studio-$version-windows-x64"

# The files that the build made.
$build = (Resolve-Path $BuildDir).Path
foreach ($f in "mui-studio.exe", "mui_bake.exe", "studio_canvas565.dll") {
    if (-not (Test-Path (Join-Path $build $f))) { throw "$f isn't in $build. Build the Release configuration first." }
}
foreach ($f in "examples\thermostat.muiproj", "examples\resources\Ubuntu-Regular.ttf", "examples\resources\test_image.png") {
    if (-not (Test-Path $f)) { throw "$f is missing. The CMake configure step copies the example's font and image." }
}

# Qt's deploy tool.
$windeployqt = $null
if ($QtDir) { $windeployqt = Join-Path $QtDir "bin\windeployqt.exe" }
if (-not $windeployqt -or -not (Test-Path $windeployqt)) {
    $cmd = Get-Command windeployqt -ErrorAction SilentlyContinue
    if (-not $cmd) { throw "windeployqt wasn't found. Set QT_DIR to your Qt kit." }
    $windeployqt = $cmd.Source
}

# The Visual C++ runtime that the compiler's own Redist folder has.
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "vswhere.exe wasn't found." }
$vs = & $vswhere -latest -products * -property installationPath
if (-not $vs) { throw "Visual Studio wasn't found." }
$redistVersion = (Get-Content (Join-Path $vs "VC\Auxiliary\Build\Microsoft.VCRedistVersion.default.txt") -Raw).Trim()
$crt = Get-ChildItem (Join-Path $vs "VC\Redist\MSVC\$redistVersion\x64") -Directory -Filter "Microsoft.VC*.CRT" | Select-Object -First 1
if (-not $crt) { throw "The Visual C++ runtime wasn't found for $redistVersion." }

# A new folder.
$out = New-Item -ItemType Directory -Force $OutDir
$stage = Join-Path $out.FullName $name
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory $stage | Out-Null

Copy-Item (Join-Path $build "mui-studio.exe"), (Join-Path $build "mui_bake.exe"), (Join-Path $build "studio_canvas565.dll") $stage

# Qt's DLLs and plugins. Only what mui-studio.exe needs.
& $windeployqt --release --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-system-dxc-compiler `
    --no-opengl-sw --skip-plugin-types generic,networkinformation,tls (Join-Path $stage "mui-studio.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed." }

# The runtime that the Qt DLLs and the program import, copied app-local, unmodified.
foreach ($f in "vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll") {
    Copy-Item (Join-Path $crt.FullName $f) $stage
}

# The example, with its font and image, in the layout that the project names.
New-Item -ItemType Directory (Join-Path $stage "examples\resources") | Out-Null
Copy-Item examples\thermostat.muiproj (Join-Path $stage "examples")
Copy-Item examples\resources\Ubuntu-Regular.ttf, examples\resources\test_image.png (Join-Path $stage "examples\resources")

# The texts.
$pack = Join-Path $root "packaging"
Copy-Item (Join-Path $pack "licenses") (Join-Path $stage "licenses") -Recurse
Copy-Item LICENSE (Join-Path $stage "LICENSE.txt")
foreach ($f in "README.txt", "SOURCE.txt", "THIRD-PARTY-NOTICES.txt") {
    $text = Get-Content (Join-Path $pack "windows\$f") -Raw
    $text = $text.Replace("@VERSION@", $version).Replace("@LIBRARY_TAG@", $libraryTag).Replace("@REDIST@", $redistVersion)
    # Windows Notepad shows these best with Windows line endings.
    $text = ($text -replace "`r`n", "`n").Replace("`n", "`r`n")
    [IO.File]::WriteAllText((Join-Path $stage $f), $text, (New-Object Text.UTF8Encoding($false)))
}

# The zip, with one top folder. The entries are written one by one, so that every name has forward
# slashes, as the zip format wants. (Windows PowerShell 5.1 writes backslashes if you let it pack a folder.)
$zip = Join-Path $out.FullName "$name.zip"
if (Test-Path $zip) { Remove-Item $zip }
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$base = $out.FullName.TrimEnd("\") + "\"
$stream = [IO.File]::Open($zip, [IO.FileMode]::CreateNew)
try {
    $archive = New-Object IO.Compression.ZipArchive($stream, [IO.Compression.ZipArchiveMode]::Create)
    try {
        $files = Get-ChildItem $stage -Recurse -File | Sort-Object FullName
        foreach ($f in $files) {
            $entry = $f.FullName.Substring($base.Length).Replace("\", "/")
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $f.FullName, $entry, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $archive.Dispose() }
} finally { $stream.Dispose() }

# Check the names that the zip has.
$check = [IO.Compression.ZipFile]::OpenRead($zip)
try {
    $bad = @($check.Entries | Where-Object { $_.FullName.Contains("\") -or -not $_.FullName.StartsWith("$name/") })
    if ($bad.Count -gt 0) { throw "The zip has $($bad.Count) bad entry names, such as $($bad[0].FullName)" }
    Write-Host "Entries: $($check.Entries.Count), all with forward slashes"
} finally { $check.Dispose() }

# The checksum, in the format that sha256sum -c reads.
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
[IO.File]::WriteAllText("$zip.sha256", "$hash *$name.zip`n", (New-Object Text.UTF8Encoding($false)))

$size = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "Package: $zip ($size MB)"
Write-Host "SHA-256: $hash"
Write-Host "Folder:  $stage"

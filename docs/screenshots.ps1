# SPDX-License-Identifier: GPL-3.0-only
# Regenerates the pictures in docs/images from the built program.
#
#   powershell -File docs\screenshots.ps1
#
# Run build.bat first. The pictures come from the real window on your desktop,
# so close other mUI Studio windows, and keep the desktop at 100% scaling for pictures
# of the same size.
$root = Resolve-Path (Join-Path $PSScriptRoot "..")
$exe = Join-Path $root "out\studio\mui-studio.exe"
$out = Join-Path $PSScriptRoot "images"
$project = Join-Path $root "examples\thermostat.muiproj"
if (-not (Test-Path $exe)) { throw "Build Studio first: build.bat" }
Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue      # a real platform, so that text has fonts

function Grab($name, $arguments) {
    & $exe @arguments --grab (Join-Path $out $name) | Out-Null
    "{0}: {1} bytes" -f $name, (Get-Item (Join-Path $out $name)).Length
}
Grab "window-dark.png"   @("--default-layout", "--size", "1440x900", "--project", $project, "--theme", "dark", "--select", "target")
Grab "window-light.png"  @("--default-layout", "--size", "1440x900", "--project", $project, "--theme", "light", "--select", "ok")
Grab "target-tab.png"    @("--default-layout", "--size", "1440x900", "--project", $project, "--theme", "dark", "--grab-pane", "targetDialog")
Grab "script-editor.png" @("--default-layout", "--size", "1440x900", "--project", $project, "--theme", "dark", "--script")

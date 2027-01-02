# Tests the plugin against the real code of your Blur.exe, without starting the game.
#
#   .\tests\run.ps1 -Game "[game folder]"
#
# Makes a folder that looks like the game's, build\rig, with the plugin and the ASI loader of the zip that everybody gets,
# and runs blur_rig.exe in it. Blur.exe is only read. The pictures it takes are in build\rig\pictures.

param(
    [Parameter(Mandatory)][string]$Game,
    [string]$Configuration = "Release"
)
$ErrorActionPreference = "Stop"

$project = Split-Path $PSScriptRoot
$build = Join-Path $project "build"
$rig = Join-Path $build "rig"
$plugins = Join-Path $rig "scripts"
$scripts = Join-Path $plugins "BlurScriptHook"

if (Test-Path $rig) { Remove-Item $rig -Recurse -Force }
New-Item $scripts, (Join-Path $rig "pictures") -ItemType Directory | Out-Null

Copy-Item (Join-Path $build "tests\$Configuration\blur_rig.exe") $rig
Copy-Item (Join-Path $build "src\$Configuration\BlurScriptHook.asi") $plugins
foreach ($other in "BlurTriggers", "BlurAddOns", "BlurCef") {
    Copy-Item (Join-Path $build "tests\$Configuration\$other.asi") $plugins  # imitations
}
Copy-Item (Join-Path $project "dist\winmm.dll") $rig
'{ "remote": { "enabled": true, "pipe": "BlurScriptHookTest" }, "safety": { "seconds_per_frame": 1 } }' | Set-Content (Join-Path $plugins "BlurScriptHook.json") -Encoding Ascii

Copy-Item (Join-Path $PSScriptRoot "scripts\*") $scripts -Recurse
foreach ($script in Get-ChildItem (Join-Path $project "scripts\BlurScriptHook") -Filter *.lua) {
    Copy-Item $script.FullName (Join-Path $scripts $script.Name.TrimStart("_"))  # all of them switched on
}
$examples = New-Item (Join-Path $rig "examples") -ItemType Directory
Copy-Item (Join-Path $project "natives\*.lua") $examples  # what the reference shows; each one becomes a script for a moment

$words = (Join-Path $Game "Blur.exe"), (Join-Path $PSScriptRoot "rig\tuning_initialisers.txt"), (Join-Path $rig "pictures")
function Start-Rig {
    # The variables that somebody saved the last time. Each run changes this file
    "{`n    `"Game.SlowDownTimeScale`": 0.25,`n    `"Nobody.Knows`": 1`n}" | Set-Content (Join-Path $scripts "tuning.json") -Encoding Ascii
    & .\blur_rig.exe @words
}

Push-Location $rig
try {
    Start-Rig
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    "`nThe same with a BlurAddOns from before 0.17"
    Copy-Item (Join-Path $build "tests\old\$Configuration\BlurAddOns.asi") $plugins -Force
    Start-Rig
    exit $LASTEXITCODE
}
finally {
    Pop-Location
}

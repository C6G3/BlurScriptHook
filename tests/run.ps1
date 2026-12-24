# Tests the plugin against the real code of your Blur.exe, without starting the game.
#
#   .\tests\run.ps1 -Game "F:\Games\BLUR"
#
# Makes a folder that looks like the game's, build\rig, and runs blur_rig.exe in it. Blur.exe is
# read; dinput8.dll (the ASI loader) and its settings are copied. Nothing in your game folder
# changes. The pictures it takes are in build\rig\pictures.

param(
    [string]$Game = "F:\Games\BLUR",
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
Copy-Item (Join-Path $Game "dinput8.dll") $rig
$loaderSettings = Join-Path $Game "scripts\global.ini"
if (Test-Path $loaderSettings) { Copy-Item $loaderSettings $plugins }
"[Remote]`r`nEnabled=1`r`nPipe=BlurScriptHookTest`r`n[Safety]`r`nSecondsPerFrame=1" | Set-Content (Join-Path $plugins "BlurScriptHook.ini") -Encoding Ascii

foreach ($folder in "addons", "scripts\addons") {  # two packs that show whether the folders are found
    New-Item (Join-Path $rig $folder) -ItemType Directory | Out-Null
    "not a pack" | Set-Content (Join-Path $rig "$folder\test.bin") -Encoding Ascii
}

Copy-Item (Join-Path $PSScriptRoot "addon_cars_test.lua"), (Join-Path $project "src\lua\addon_cars.lua") $rig
Copy-Item (Join-Path $PSScriptRoot "scripts\*.lua") $scripts
foreach ($script in Get-ChildItem (Join-Path $project "scripts\BlurScriptHook") -Filter *.lua) {
    Copy-Item $script.FullName (Join-Path $scripts $script.Name.TrimStart("_"))  # all of them switched on
}

Push-Location $rig
try {
    & .\blur_rig.exe (Join-Path $Game "Blur.exe") (Join-Path $PSScriptRoot "rig\tuning_initialisers.txt") (Join-Path $rig "pictures")
    exit $LASTEXITCODE
}
finally {
    Pop-Location
}

# Puts the ASI loader into a folder, with the name winmm.dll. It is what loads the plugin into the game.
#
#   .\tools\get_loader.ps1 -Folder dist
#
# This is the 32-bit loader out of an official release of Ultimate ASI Loader. The checksum makes sure of that. Only its name is
# another one: there it is called dinput8.dll, and it works with every name that a game asks for. Other mods for Blur use the names
# dinput8.dll and d3d9.dll. Blur always loads winmm.dll, too, because its binkw32.dll needs it.
# Blur is a 32-bit game: the one from Ultimate-ASI-Loader_x64.zip does nothing there.

param([Parameter(Mandatory)][string]$Folder)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue" # the download takes much longer with a progress bar

$version = "v7.8.0" # the one the plugin was tried with in the game
$checksum = "37D41CA93702B92F88235AD88A941FF01A65E8B538EF0D6D0673A42BF4AFD8D6"

$cache = Join-Path (Split-Path $PSScriptRoot) "build\loader"
$zip = Join-Path $cache "Ultimate-ASI-Loader-$version.zip"
if (-not (Test-Path $zip)) {
    New-Item $cache -ItemType Directory -Force | Out-Null
    Invoke-WebRequest "https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/$version/Ultimate-ASI-Loader.zip" -OutFile $zip -UseBasicParsing
}
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $checksum) {
    Remove-Item $zip
    throw "The download of the ASI loader is not the file it should be."
}
$release = Join-Path $cache "release"
Expand-Archive $zip $release -Force
$loader = Join-Path $release "dinput8.dll"
if (-not (Test-Path $loader)) { throw "There is no dinput8.dll in $zip." }
New-Item $Folder -ItemType Directory -Force | Out-Null
Copy-Item $loader (Join-Path $Folder "winmm.dll") -Force

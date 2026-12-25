# Puts the ASI loader (dinput8.dll) into a folder. It is what loads the plugin into the game.
#
#   .\tools\get_loader.ps1 -Folder dist
#
# This is the 32-bit loader out of an official release of Ultimate ASI Loader, unchanged. The checksum makes sure of that.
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
Expand-Archive $zip $Folder -Force
if (-not (Test-Path (Join-Path $Folder "dinput8.dll"))) { throw "There is no dinput8.dll in $zip." }

# Copies the plugin into your Blur folder, or takes it out again.
#
#   .\install.ps1                          into F:\Games\BLUR
#   .\install.ps1 -Game "D:\Games\Blur"    into another folder
#   .\install.ps1 -NewScripts              also replaces the scripts that come with the plugin
#   .\install.ps1 -Remove                  takes it out; the folder with scripts stays
#
# Only the folders "scripts" and "addons" (for add-on cars) next to Blur.exe are touched. Your
# settings, and scripts that are there already, stay as they are.

param(
    [string]$Game = "F:\Games\BLUR",
    [switch]$NewScripts,
    [switch]$Remove
)
$ErrorActionPreference = "Stop"

function Stop-With([string]$Message) {
    Write-Host $Message -ForegroundColor Red
    exit 1
}

# 32 or 64, for an .exe, .dll or .asi file. A 32-bit game can't load a 64-bit plugin.
function Get-Bits([string]$File) {
    $bytes = [IO.File]::ReadAllBytes($File)
    $header = [BitConverter]::ToInt32($bytes, 0x3C)
    if ([BitConverter]::ToUInt16($bytes, $header + 4) -eq 0x14C) { 32 } else { 64 }
}

if (-not (Test-Path (Join-Path $Game "Blur.exe"))) {
    Stop-With "There is no Blur.exe in $Game. Give the right folder with -Game."
}
if (Get-Process -Name Blur -ErrorAction SilentlyContinue) {
    Stop-With "Blur is running. Close it first."
}
$scripts = Join-Path $Game "scripts"
$own = Join-Path $scripts "BlurScriptHook"

if ($Remove) {
    foreach ($name in "BlurScriptHook.asi", "BlurScriptHook.ini", "BlurScriptHook.log") {
        $file = Join-Path $scripts $name
        if (Test-Path $file) {
            Remove-Item $file
            Write-Host "removed  $file"
        }
    }
    if (Test-Path $own) { Write-Host "kept     $own (scripts and tuning.ini; delete it if you don't need it)" }
    exit 0
}

$source = Join-Path $PSScriptRoot "dist\scripts"
if (-not (Test-Path (Join-Path $source "BlurScriptHook.asi"))) {
    Stop-With "There is nothing to install yet. Run .\build.ps1 first."
}
$loader = Join-Path $Game "dinput8.dll"
if (-not (Test-Path $loader)) {
    Stop-With "Blur needs an ASI loader to load plugins. Get dinput8.dll (the Win32 one) from https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases and put it next to Blur.exe."
}
if ((Get-Bits $loader) -ne 32) {
    Stop-With "$loader is 64-bit, but Blur is a 32-bit game. Get the Win32 one."
}

New-Item $own, (Join-Path $Game "addons") -ItemType Directory -Force | Out-Null
Copy-Item (Join-Path $source "BlurScriptHook.asi") $scripts -Force
Write-Host "copied   $(Join-Path $scripts 'BlurScriptHook.asi')"

$settings = Join-Path $scripts "BlurScriptHook.ini"
if (Test-Path $settings) {
    Write-Host "kept     $settings"
}
else {
    Copy-Item (Join-Path $source "BlurScriptHook.ini") $settings
    Write-Host "copied   $settings"
}

foreach ($script in Get-ChildItem (Join-Path $source "BlurScriptHook") -Filter *.lua) {
    $name = $script.Name.TrimStart("_")
    # A script is switched on or off by the _ in front of its name, so look for both.
    $there = @($name, "_$name") | ForEach-Object { Join-Path $own $_ } | Where-Object { Test-Path $_ }
    if ($there -and $NewScripts) {
        Copy-Item $script.FullName @($there)[0] -Force  # stays switched on or off as it was
        Write-Host "replaced $there"
    }
    elseif ($there) {
        Write-Host "kept     $there"
    }
    else {
        Copy-Item $script.FullName $own
        Write-Host "copied   $(Join-Path $own $script.Name)"
    }
}

foreach ($plugin in Get-ChildItem $scripts -Filter *.asi) {
    if ((Get-Bits $plugin.FullName) -ne 32) {
        Write-Host "note     $($plugin.FullName) is 64-bit. Blur can't load it; you can delete it."
    }
}
Write-Host "`nStart Blur. A short message in the top left corner says that it works; F8 opens the console."

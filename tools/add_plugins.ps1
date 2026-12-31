# Adds the other plugins to the folder with this one, so that one download has them all.
#
#   .\tools\add_plugins.ps1 -Folder dist                  gets their newest releases from GitHub (with gh, GitHub's own program)
#   .\tools\add_plugins.ps1 -Folder dist -Zips ..\zips    takes the files BlurAddOns-....zip and so on out of this folder instead
#
# Each of these zips is laid out like the folder of the game. Publish the other plugins first: this takes what is online.

param([Parameter(Mandatory)][string]$Folder, [string]$Zips)
$ErrorActionPreference = "Stop"

$repositories = [ordered]@{
    BlurAddOns         = "C6G3/BlurAddOns"
    BlurTriggers       = "C6G3/BlurTriggers"
    BlurCef            = "C6G3/BlurCEF"
    BlurAdvancedCamera = "C6G3/BlurAdvancedCamera"
}
$Folder = (Resolve-Path $Folder).Path
$work = Join-Path ([IO.Path]::GetTempPath()) "blur-plugins-$PID"
try {
    foreach ($name in $repositories.Keys) {
        $place = $Zips
        if (-not $place) {
            $place = Join-Path $work "zips"
            gh release download --repo $repositories[$name] --pattern "$name-*.zip" --dir $place
            if ($LASTEXITCODE -ne 0) { throw "The newest release of $name can't be downloaded." }
        }
        $zip = Get-ChildItem $place -Filter "$name-*.zip" | Sort-Object LastWriteTime | Select-Object -Last 1
        if (-not $zip) { throw "There is no zip of $name in $place." }
        $files = Join-Path $work $name
        Expand-Archive $zip.FullName $files
        if (Test-Path (Join-Path $files "dinput8.dll")) {
            throw "$($zip.Name) is from before the loader was called winmm.dll. Publish the new version of $name first."
        }
        foreach ($wanted in "winmm.dll", "scripts\$name.asi") {
            if (-not (Test-Path (Join-Path $files $wanted))) { throw "$($zip.Name) has no $wanted." }
        }
        Remove-Item (Join-Path $files "winmm.dll") # it is here already
        Copy-Item (Join-Path $files "*") $Folder -Recurse -Force
        Write-Host "added    $($zip.Name)"
    }
}
finally {
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}

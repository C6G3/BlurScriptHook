# Builds the plugin and puts everything the game needs into the folder dist: the plugin, and the ASI loader that loads it.
#
#   .\build.ps1                                 only build
#   .\build.ps1 -Test -Game "[game folder]"     also test it against the code of your Blur.exe, without starting the game
#
# Needs Visual Studio 2022 with "Desktop development with C++".

param(
    [switch]$Test,
    [string]$Game
)
$ErrorActionPreference = "Stop"
if ($Test -and -not $Game) { throw "The tests need your Blur.exe: give the folder of the game with -Game." }
$project = $PSScriptRoot

function Find-CMake {
    $onPath = Get-Command cmake -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $found = & $vswhere -latest -products * -find "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
        if ($found) { return @($found)[0] }
    }
    throw "CMake was not found. Add 'C++ CMake tools for Windows' in the Visual Studio Installer."
}

$cmake = Find-CMake
Push-Location $project
try {
    & $cmake --preset release
    if ($LASTEXITCODE -ne 0) { throw "CMake could not prepare the build." }
    & $cmake --build --preset release
    if ($LASTEXITCODE -ne 0) { throw "The build failed." }
}
finally {
    Pop-Location
}

$dist = Join-Path $project "dist"
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item $dist -ItemType Directory | Out-Null
Copy-Item (Join-Path $project "scripts") $dist -Recurse
Copy-Item (Join-Path $project "build\src\Release\BlurScriptHook.asi") (Join-Path $dist "scripts")
& (Join-Path $project "tools\get_loader.ps1") -Folder $dist
Write-Host "`nReady: $dist"

if ($Test) {
    & (Join-Path $project "tests\run.ps1") -Game $Game
    exit $LASTEXITCODE
}

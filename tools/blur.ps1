# Sends one line to the console of the running game and shows the answer.
#
#   .\tools\blur.ps1 "Amax.GetNumVehicles()"
#   .\tools\blur.ps1 "set Vehicle.Gravity -4"
#   .\tools\blur.ps1 -File something.lua         runs a whole file once
#
# Off by default: write "remote": { "enabled": true } in scripts\BlurScriptHook.json and start the game again.

param(
    [string]$Line,
    [string]$File,
    [string]$Pipe = "BlurScriptHook"
)
$ErrorActionPreference = "Stop"
if ($File) { $Line = [IO.File]::ReadAllText((Resolve-Path $File)) }
if (-not $Line) { throw "Nothing to send. Give a line, or a file with -File." }

$stream = New-Object IO.Pipes.NamedPipeClientStream(".", $Pipe, [IO.Pipes.PipeDirection]::InOut)
try {
    try {
        $stream.Connect(2000)
    }
    catch {
        Write-Host 'No answer. Is the game running, and does BlurScriptHook.json have "remote": { "enabled": true }?'
        exit 1
    }
    $stream.ReadMode = [IO.Pipes.PipeTransmissionMode]::Message
    $bytes = [Text.Encoding]::UTF8.GetBytes($Line)
    $stream.Write($bytes, 0, $bytes.Length)

    $answer = New-Object IO.MemoryStream
    $buffer = New-Object byte[] 65536
    do {
        $count = $stream.Read($buffer, 0, $buffer.Length)
        $answer.Write($buffer, 0, $count)
    } until ($stream.IsMessageComplete)
    [Text.Encoding]::UTF8.GetString($answer.ToArray()).TrimEnd()
}
finally {
    $stream.Dispose()
}

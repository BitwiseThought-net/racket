<#
.SYNOPSIS
    Racket: runs the built standalone game (Packaged\Windows\Racket.exe). Does not use the Unreal Editor.

.PARAMETER Build   Build first if the game has not been built yet.
.PARAMETER Smoke   Headless start-up test: launches, initialises, quits (used by CI).
.PARAMETER Screensaver  Run it exactly as the screensaver would (fullscreen; any key or mouse movement exits).
.PARAMETER Tests   Build and run the unit tests only.
.PARAMETER GameArgs  Extra arguments for the game (replaces the default windowed 900x1000), e.g. -fullscreen

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\run.ps1
#>
[CmdletBinding()]
param(
    [switch]$Build,
    [switch]$Smoke,
    [switch]$Tests,
    [switch]$Screensaver,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$GameArgs
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'scripts\common.ps1')

if ($Tests) {
    & (Join-Path $PSScriptRoot 'build.ps1') -SkipPrereqs -SkipGame
    exit $LASTEXITCODE
}

$game = Find-PackagedGame
if (-not $game) {
    if (-not $Build) { throw 'Racket has not been built yet. Run .\build.ps1 first (or .\run.ps1 -Build).' }
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
    $game = Find-PackagedGame
    if (-not $game) { throw 'Build finished but the game was not found.' }
}

if ($Smoke) {
    Write-Step 'Smoke test: headless start-up and quit'
    $p = Start-Process -FilePath $game -ArgumentList '-nullrhi', '-nosound', '-unattended', '-stdout', '-ExecCmds=quit' -PassThru
    if (-not $p.WaitForExit(180000)) { $p.Kill(); throw 'Smoke test timed out after 180 s.' }
    if ($p.ExitCode -ne 0) { throw "Smoke test failed (exit code $($p.ExitCode))." }
    Write-Host 'Smoke test passed.'
    exit 0
}

if ($Screensaver) {
    $scr = Find-Screensaver
    if (-not $scr) { throw 'Racket.scr was not found. Run .\build.ps1 first.' }
    Write-Step 'Starting the screensaver (move the mouse or press a key to exit)'
    & $scr /s
    exit $LASTEXITCODE
}

if (-not $GameArgs -or $GameArgs.Count -eq 0) { $GameArgs = @('-windowed', '-ResX=1400', '-ResY=1000') }
Write-Step 'Starting Racket'
& $game @GameArgs
exit $LASTEXITCODE

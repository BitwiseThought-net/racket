<#
.SYNOPSIS
    Racket: installs (or removes) Racket as your Windows screensaver. No administrator rights needed.

.PARAMETER Minutes    Idle time before it starts (default 5).
.PARAMETER Uninstall  Remove it as the screensaver (turns the screensaver off).
.PARAMETER Test       Run the screensaver right now, as Windows would.

.EXAMPLE
    .\install-screensaver.bat              # use Racket as the screensaver after 5 idle minutes
    .\install-screensaver.bat -Minutes 10
    .\install-screensaver.bat -Uninstall
#>
[CmdletBinding()]
param(
    [ValidateRange(1, 999)][int]$Minutes = 5,
    [switch]$Uninstall,
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'scripts\common.ps1')

$desktop = 'HKCU:\Control Panel\Desktop'

function Update-Desktop {
    # Tell Windows to re-read the per-user screensaver settings now.
    & rundll32.exe user32.dll,UpdatePerUserSystemParameters 1, True
}

if ($Uninstall) {
    Remove-ItemProperty -Path $desktop -Name 'SCRNSAVE.EXE' -ErrorAction SilentlyContinue
    Set-ItemProperty -Path $desktop -Name 'ScreenSaveActive' -Value '0'
    Update-Desktop
    Write-Host 'Racket is no longer your screensaver (the screensaver is turned off).'
    exit 0
}

$scr = Find-Screensaver
if (-not $scr) {
    if (Find-PackagedGame) {
        # Built earlier, before the screensaver existed: just build the launcher.
        Build-Screensaver (Find-PackagedGame)
        $scr = Find-Screensaver
    }
    if (-not $scr) { throw 'Racket.scr was not found. Run .\build.ps1 first.' }
}

if ($Test) {
    Write-Step 'Starting the screensaver (move the mouse or press a key to exit)'
    & $scr /s
    exit $LASTEXITCODE
}

Set-ItemProperty -Path $desktop -Name 'SCRNSAVE.EXE' -Value $scr
Set-ItemProperty -Path $desktop -Name 'ScreenSaveActive' -Value '1'
Set-ItemProperty -Path $desktop -Name 'ScreenSaveTimeOut' -Value ([string]($Minutes * 60))
Set-ItemProperty -Path $desktop -Name 'ScreenSaverIsSecure' -Value '0'
Update-Desktop

Write-Host "Racket is now your screensaver; it starts after $Minutes idle minute(s)."
Write-Host "  File:      $scr"
Write-Host '  Settings:  Windows Settings > Personalization > Lock screen > Screen saver settings'
Write-Host '             (the "Settings..." button there opens Racket in a window, where the sensitivity'
Write-Host '             and mic mute can be changed; they are saved and used by the screensaver)'
Write-Host '  Test now:  .\install-screensaver.bat -Test'
Write-Host '  Remove:    .\install-screensaver.bat -Uninstall'

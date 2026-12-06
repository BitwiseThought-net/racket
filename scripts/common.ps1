# Shared helpers for build.ps1 and run.ps1 (Windows). Dot-sourced, not executed.

# These land in the caller's scope (this file is dot-sourced), so build.ps1 / run.ps1 and the
# functions below can all read them.
$Root = Split-Path -Parent $PSScriptRoot
$ProjectName = 'Racket'
$UProject = Join-Path $Root "$ProjectName.uproject"
$PackagedDir = Join-Path $Root 'Packaged'

function Write-Step([string]$Message) { Write-Host "`n==> $Message" -ForegroundColor Cyan }

function Test-UeRoot([string]$Path) {
    return ($Path -and (Test-Path (Join-Path $Path 'Engine\Build\BatchFiles\RunUAT.bat')))
}

# Returns the Unreal Engine root (the folder containing Engine\), or $null.
function Find-UeRoot([string]$Hint) {
    $candidates = @($Hint, $env:UE_ROOT)
    foreach ($base in @("$env:ProgramFiles\Epic Games", "${env:ProgramFiles(x86)}\Epic Games", 'C:\Epic Games', 'D:\Epic Games')) {
        if (Test-Path $base) {
            $candidates += (Get-ChildItem $base -Directory -Filter 'UE_5.*' -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending | ForEach-Object { $_.FullName })
        }
    }
    foreach ($c in $candidates) { if (Test-UeRoot $c) { return $c } }
    return $null
}

# Returns the engine version as a [version] (e.g. 5.5), or $null.
function Get-UeVersion([string]$UeRoot) {
    $file = Join-Path $UeRoot 'Engine\Build\Build.version'
    if (-not (Test-Path $file)) { return $null }
    $json = Get-Content $file -Raw | ConvertFrom-Json
    return [version]"$($json.MajorVersion).$($json.MinorVersion)"
}

# Returns the packaged game executable, or $null if the game has not been built.
function Find-PackagedGame {
    $exe = Join-Path $PackagedDir "Windows\$ProjectName.exe"
    if (Test-Path $exe) { return $exe }
    if (Test-Path $PackagedDir) {
        $found = Get-ChildItem $PackagedDir -Recurse -Depth 3 -Filter "$ProjectName.exe" -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    return $null
}

# Returns the screensaver launcher (Racket.scr) next to the packaged game, or $null.
function Find-Screensaver {
    $game = Find-PackagedGame
    if (-not $game) { return $null }
    $scr = Join-Path (Split-Path -Parent $game) "$ProjectName.scr"
    if (Test-Path $scr) { return $scr }
    return $null
}

# Compiles the tiny screensaver launcher (Racket.scr) next to the packaged game. Uses the C# compiler that
# ships with every Windows (.NET Framework 4), so nothing extra needs installing.
function Build-Screensaver([string]$Game) {
    $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
    if (-not (Test-Path $csc)) { $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe' }
    if (-not (Test-Path $csc)) {
        Write-Warning 'The .NET Framework C# compiler was not found, so Racket.scr (the screensaver) was not built.'
        return
    }
    $src = Join-Path $Root 'screensaver\windows\RacketScr.cs'
    $out = Join-Path (Split-Path -Parent $Game) "$ProjectName.scr"
    & $csc /nologo /target:winexe /optimize+ /platform:anycpu "/out:$out" $src
    if ($LASTEXITCODE -ne 0) { throw 'Compiling the screensaver launcher failed.' }
    Write-Step "Screensaver built: $out"
}

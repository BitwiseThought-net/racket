<#
.SYNOPSIS
    Racket: build script for Windows 10/11.

.DESCRIPTION
    Installs prerequisites (Git, CMake, Visual Studio 2022 Build Tools with the C++ workload) through
    winget, builds and runs the unit tests, then packages the standalone game with Unreal Engine.

    Output: Packaged\Windows\Racket.exe   (run it with .\run.ps1)

    Unreal Engine itself cannot be installed by a script: Epic only distributes it through the Epic
    Games Launcher, behind an Epic account. This script installs the Launcher if needed; install
    Unreal Engine 5.3 or newer from its Library tab, then re-run. Or pass -UeRoot / set UE_ROOT.

.PARAMETER SkipPrereqs   Skip the winget installs.
.PARAMETER SkipTests     Skip the unit tests.
.PARAMETER SkipGame      Only prerequisites + unit tests (no Unreal Engine needed).
.PARAMETER UeRoot        Folder containing Engine\ (overrides auto-detection).
.PARAMETER Config        Development (default) or Shipping.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\build.ps1
#>
[CmdletBinding()]
param(
    [switch]$SkipPrereqs,
    [switch]$SkipTests,
    [switch]$SkipGame,
    [string]$UeRoot,
    [ValidateSet('Development', 'Shipping')][string]$Config = 'Development'
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'scripts\common.ps1')

function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    return ([Security.Principal.WindowsPrincipal]$id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

# winget installs update the machine PATH; pick that up without restarting the shell.
function Update-SessionPath {
    $machine = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $user = [Environment]::GetEnvironmentVariable('Path', 'User')
    $env:Path = "$machine;$user"
}

function Install-WingetPackage([string]$Id, [string]$Command) {
    if (Get-Command $Command -ErrorAction SilentlyContinue) {
        Write-Host "$Command is already installed."
        return
    }
    Write-Host "Installing $Id ..."
    winget install --id $Id -e --silent --accept-package-agreements --accept-source-agreements
    if ($LASTEXITCODE -ne 0) { throw "winget failed to install $Id (exit code $LASTEXITCODE)." }
    Update-SessionPath
}

function Test-VsToolchain {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { return $false }
    $path = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    return [bool]$path
}

function Install-Prereqs {
    Write-Step 'Installing prerequisites'
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Write-Warning 'winget was not found. Install Git, CMake and Visual Studio 2022 (Desktop/Game development with C++) by hand, then re-run with -SkipPrereqs.'
        return
    }
    Install-WingetPackage -Id 'Git.Git' -Command 'git'
    Install-WingetPackage -Id 'Kitware.CMake' -Command 'cmake'

    if (Test-VsToolchain) {
        Write-Host 'A Visual Studio C++ toolchain is already installed.'
    } else {
        if (-not (Test-Admin)) {
            throw 'Installing the Visual Studio C++ build tools needs administrator rights. Re-run from an elevated PowerShell (Run as administrator).'
        }
        Write-Host 'Installing Visual Studio 2022 Build Tools (C++ workload). This is a large download ...'
        $components = '--wait --quiet --norestart --includeRecommended ' +
            '--add Microsoft.VisualStudio.Workload.VCTools ' +
            '--add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 ' +
            '--add Microsoft.VisualStudio.Component.Windows11SDK.22621 ' +
            '--add Microsoft.NetCore.Component.SDK'
        winget install --id Microsoft.VisualStudio.2022.BuildTools -e --silent --accept-package-agreements --accept-source-agreements --override $components
        # 3010 = success, reboot required.
        if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne 3010) { throw "Visual Studio Build Tools install failed (exit code $LASTEXITCODE)." }
        Update-SessionPath
    }

    if (-not (Find-UeRoot $UeRoot)) {
        $launcher = Join-Path ${env:ProgramFiles(x86)} 'Epic Games\Launcher'
        if (-not (Test-Path $launcher)) {
            Write-Host 'Installing the Epic Games Launcher (needed to get Unreal Engine) ...'
            winget install --id EpicGames.EpicGamesLauncher -e --silent --accept-package-agreements --accept-source-agreements
            if ($LASTEXITCODE -ne 0) { Write-Warning 'Could not install the Epic Games Launcher automatically; get it from https://store.epicgames.com/download' }
        }
    }
}

function Invoke-UnitTests {
    Write-Step 'Building and running the unit tests'
    $build = Join-Path $Root 'build\tests'
    cmake -S (Join-Path $Root 'Tests') -B $build -A x64
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
    cmake --build $build --config Release
    if ($LASTEXITCODE -ne 0) { throw 'Unit test build failed.' }
    & (Join-Path $build 'bin\racket_tests.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Unit tests failed.' }
}

function Build-Game {
    $ue = Find-UeRoot $UeRoot
    if (-not $ue) {
        $message = @'

Unreal Engine was not found, so the standalone game could not be packaged.
The engine is the only thing missing.

Epic distributes Unreal Engine only through the Epic Games Launcher (Epic account required):
  1. Open the Epic Games Launcher > Unreal Engine > Library > Install Engine (5.3 or newer).
  2. Re-run .\build.ps1   (or point at an existing install:  .\build.ps1 -UeRoot "C:\Path\To\UE_5.5")

'@
        Write-Host $message -ForegroundColor Yellow
        exit 2
    }
    $ver = Get-UeVersion $ue
    if ($ver -and $ver -lt [version]'5.3') {
        throw "Unreal Engine $ver found at $ue, but Racket needs 5.3 or newer (microphone capture API)."
    }

    Write-Step "Packaging the standalone game with Unreal Engine $ver ($ue), configuration: $Config"
    $runUat = Join-Path $ue 'Engine\Build\BatchFiles\RunUAT.bat'
    & $runUat BuildCookRun "-project=$UProject" -noP4 -utf8output `
        -platform=Win64 "-clientconfig=$Config" `
        -build -cook -stage -pak -archive "-archivedirectory=$PackagedDir"
    if ($LASTEXITCODE -ne 0) { throw "RunUAT failed (exit code $LASTEXITCODE)." }

    $game = Find-PackagedGame
    if (-not $game) { throw "Packaging finished but Racket.exe was not found under $PackagedDir." }
    Write-Step "Built: $game"
    Write-Host 'Run it with: .\run.ps1'
}

if (-not $SkipPrereqs) { Install-Prereqs }
if (-not $SkipTests) { Invoke-UnitTests }
if ($SkipGame) { Write-Step 'Done (game packaging skipped).'; exit 0 }
Build-Game

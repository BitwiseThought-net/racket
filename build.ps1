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

# Visual Studio components Unreal needs. The .NET Framework SDK is what UnrealBuildTool's
# "Could not find NetFxSDK install dir" RulesError is about; it is NOT part of the C++ workload.
$RequiredVsComponents = @(
    'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
    'Microsoft.Net.Component.4.8.SDK',
    'Microsoft.Net.Component.4.8.TargetingPack'
)
# Any Windows 10/11 SDK >= 10.0.18362 works, so this is only added when none is installed at all.
$WindowsSdkComponent = 'Microsoft.VisualStudio.Component.Windows11SDK.22621'

function Get-Vswhere {
    $path = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $path) { return $path }
    return $null
}

# Install path of the newest Visual Studio 2022 (any edition, including Build Tools), or $null.
function Get-VsInstallPath {
    $vswhere = Get-Vswhere
    if (-not $vswhere) { return $null }
    $path = & $vswhere -latest -products * -version '[17.0,18.0)' -property installationPath
    if ($path) { return ($path | Select-Object -First 1) }
    return $null
}

function Test-WindowsSdk {
    $include = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include'
    if (-not (Test-Path $include)) { return $false }
    foreach ($dir in (Get-ChildItem $include -Directory -ErrorAction SilentlyContinue)) {
        if ($dir.Name -match '^10\.0\.(\d+)\.' -and [int]$Matches[1] -ge 18362) { return $true }
    }
    return $false
}

# UnrealBuildTool needs the .NET Framework SDK (4.6+).
function Test-NetFxSdk {
    $base = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\NETFXSDK'
    if (-not (Test-Path $base)) { return $false }
    return [bool](Get-ChildItem $base -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^4\.(6|7|8)' })
}

# Which required components the newest VS 2022 does not have.
function Get-MissingVsComponents {
    $vswhere = Get-Vswhere
    $missing = @()
    foreach ($c in $RequiredVsComponents) {
        $found = & $vswhere -latest -products * -version '[17.0,18.0)' -requires $c -property installationPath
        if (-not $found) { $missing += $c }
    }
    if (-not (Test-WindowsSdk)) { $missing += $WindowsSdkComponent }
    return $missing
}

# Runs a program and waits for it. If we are not already elevated, Windows shows its normal permission
# (UAC) prompt for just this program; the rest of the build keeps running in this window.
function Invoke-Elevated([string]$FilePath, [string[]]$ArgumentList) {
    $params = @{ FilePath = $FilePath; ArgumentList = $ArgumentList; Wait = $true; PassThru = $true }
    if (-not (Test-Admin)) { $params['Verb'] = 'RunAs' }
    return Start-Process @params
}

function Test-VsInstallerRunning {
    foreach ($proc in (Get-Process -ErrorAction SilentlyContinue)) {
        if ($proc.ProcessName -in @('vs_installer', 'vs_installershell', 'vs_installerservice', 'vs_buildtools', 'vs_bootstrapper')) { return $true }
        if ($proc.ProcessName -eq 'setup') {
            try { if ($proc.Path -like '*Microsoft Visual Studio*Installer*') { return $true } } catch { }
        }
    }
    return $false
}

# The Visual Studio installer can hand its work to a child process and exit early, so rather than
# trusting the exit code alone, wait until the components actually show up (or the installer stops).
function Wait-ForVsComponents([int]$TimeoutMinutes = 60) {
    $deadline = (Get-Date).AddMinutes($TimeoutMinutes)
    $idleChecks = 0
    while ((Get-Date) -lt $deadline) {
        if (@(Get-MissingVsComponents).Count -eq 0) { return $true }
        if (Test-VsInstallerRunning) { $idleChecks = 0 } else { $idleChecks++ }
        if ($idleChecks -ge 3) { break }
        Start-Sleep -Seconds 10
    }
    return (@(Get-MissingVsComponents).Count -eq 0)
}

# Adds components to an existing Visual Studio install. First choice is the Visual Studio Installer
# that is already on the machine; if that does not work, the matching Microsoft bootstrapper is downloaded
# (and its Microsoft signature verified) and used instead.
function Install-VsComponents([string]$InstallPath, [string[]]$Components) {
    Write-Host "Adding to Visual Studio: $($Components -join ', ') (this can take several minutes; Windows may ask for permission) ..."
    $addArgs = @()
    foreach ($c in $Components) { $addArgs += @('--add', $c) }

    $setup = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\setup.exe'
    if (Test-Path $setup) {
        # NOTE: `setup.exe modify` has no --wait option (only the bootstrapper does); Start-Process -Wait plus
        # Wait-ForVsComponents below take care of waiting.
        $proc = Invoke-Elevated $setup (@('modify', '--installPath', "`"$InstallPath`"", '--quiet', '--norestart') + $addArgs)
        Write-Host "Visual Studio Installer exit code: $($proc.ExitCode)"
        if ($proc.ExitCode -in 0, 3010 -and (Wait-ForVsComponents)) { return }
        Write-Warning 'The Visual Studio Installer did not add the components; trying the Microsoft bootstrapper instead.'
    }

    $productId = & (Get-Vswhere) -latest -products * -version '[17.0,18.0)' -property productId | Select-Object -First 1
    $names = @{
        'Microsoft.VisualStudio.Product.BuildTools'    = 'vs_BuildTools.exe'
        'Microsoft.VisualStudio.Product.Community'     = 'vs_Community.exe'
        'Microsoft.VisualStudio.Product.Professional'  = 'vs_Professional.exe'
        'Microsoft.VisualStudio.Product.Enterprise'    = 'vs_Enterprise.exe'
    }
    $exeName = $names[[string]$productId]
    if (-not $exeName) { throw "Could not add the Visual Studio components automatically (unrecognised Visual Studio edition '$productId')." }

    $exe = Join-Path $env:TEMP $exeName
    Invoke-WebRequest -Uri "https://aka.ms/vs/17/release/$exeName" -OutFile $exe -UseBasicParsing
    $sig = Get-AuthenticodeSignature $exe
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'Microsoft Corporation') {
        Remove-Item $exe -Force -ErrorAction SilentlyContinue
        throw 'The downloaded Visual Studio bootstrapper is not validly signed by Microsoft; refusing to run it.'
    }
    $proc = Invoke-Elevated $exe (@('--installPath', "`"$InstallPath`"", '--quiet', '--norestart', '--wait') + $addArgs)
    Write-Host "Visual Studio bootstrapper exit code: $($proc.ExitCode)"
    if (-not ($proc.ExitCode -in 0, 3010 -and (Wait-ForVsComponents))) {
        throw "Adding the Visual Studio components failed (installer exit code $($proc.ExitCode)). Logs: $env:TEMP\dd_*.log"
    }
}

function Install-Prereqs {
    Write-Step 'Installing prerequisites'
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Write-Warning 'winget was not found. Prerequisites could not be installed automatically. Update Windows (App Installer / winget), then re-run build.bat.'
        return
    }
    Install-WingetPackage -Id 'Git.Git' -Command 'git'
    Install-WingetPackage -Id 'Kitware.CMake' -Command 'cmake'

    $vsPath = Get-VsInstallPath
    if (-not $vsPath) {
        Write-Host 'Installing Visual Studio 2022 Build Tools (C++ and .NET Framework SDK). This is a large download ...'
        $override = '--wait --quiet --norestart --includeRecommended --add Microsoft.VisualStudio.Workload.VCTools --add ' + $WindowsSdkComponent + ' ' +
            (($RequiredVsComponents | ForEach-Object { "--add $_" }) -join ' ')
        winget install --id Microsoft.VisualStudio.2022.BuildTools -e --silent --accept-package-agreements --accept-source-agreements --override $override
        # 3010 = success, reboot required.
        if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne 3010) { throw "Visual Studio Build Tools install failed (exit code $LASTEXITCODE)." }
        Update-SessionPath
    } else {
        $missing = @(Get-MissingVsComponents)
        if ($missing.Count -eq 0) {
            Write-Host "Visual Studio 2022 at $vsPath has all required components."
        } else {
            Install-VsComponents -InstallPath $vsPath -Components $missing
        }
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

    if (-not (Test-NetFxSdk)) {
        throw ("The .NET Framework SDK (4.6 or newer) was not found, so UnrealBuildTool would fail with " +
               "'Could not find NetFxSDK install dir'. Run .\build.ps1 without -SkipPrereqs and it will install it.")
    }

    Write-Step "Packaging the standalone game with Unreal Engine $ver ($ue), configuration: $Config"
    $runUat = Join-Path $ue 'Engine\Build\BatchFiles\RunUAT.bat'
    & $runUat BuildCookRun "-project=$UProject" -noP4 -utf8output `
        -platform=Win64 "-clientconfig=$Config" `
        -build -cook -stage -pak -archive "-archivedirectory=$PackagedDir"
    if ($LASTEXITCODE -ne 0) { throw "RunUAT failed (exit code $LASTEXITCODE)." }

    $game = Find-PackagedGame
    if (-not $game) { throw "Packaging finished but Racket.exe was not found under $PackagedDir." }
    # Ship the settings file next to the game (never overwrite one the user has already edited).
    $cfg = Join-Path (Split-Path -Parent $game) 'config.json'
    if (-not (Test-Path $cfg)) { Copy-Item (Join-Path $Root 'config.json') $cfg }
    Write-Step "Built: $game"
    Write-Host "Settings file: $cfg  (edit THIS copy; a rebuild never overwrites it, and the template in the project root is not read by the game)"
    Build-Screensaver $game
    Write-Host 'Run it with: .\run.ps1'
    Write-Host 'Use it as your screensaver with: .\install-screensaver.bat'
}

if (-not $SkipPrereqs) { Install-Prereqs }
if (-not $SkipTests) { Invoke-UnitTests }
if ($SkipGame) { Write-Step 'Done (game packaging skipped).'; exit 0 }
Build-Game

. (Join-Path $PSScriptRoot 'common.ps1')
trap { Write-Host "`nunexpected error: $_" -ForegroundColor Red; Exit-Script 1 }
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

$TorchIndex = 'https://download.pytorch.org/whl/cpu'
$MsysInstallerUrl = 'https://github.com/msys2/msys2-installer/releases/latest/download/msys2-x86_64-latest.exe'
$PythonInstallerUrl = 'https://www.python.org/ftp/python/3.12.10/python-3.12.10-amd64.exe'
$LongPathLimit = 60

function Install-WithWinget([string]$Id, [string[]]$Extra) {
    if (-not (Test-Command 'winget')) { return $false }
    Say "installing $Id with winget"
    $code = Invoke-Native 'winget' (@('install', '--id', $Id, '-e', '--silent', '--accept-source-agreements', '--accept-package-agreements') + $Extra)
    return ($code -eq 0)
}

function Save-Download([string]$Url, [string]$Name) {
    $target = Join-Path $env:TEMP $Name
    Say "downloading $Url"
    try {
        Invoke-WebRequest -Uri $Url -OutFile $target -UseBasicParsing
    } catch {
        Fail "could not download $Url. Check your internet connection."
    }
    return $target
}

function Install-IntoVenv {
    if ((Invoke-Native $VenvPython @('-m', 'pip', 'install', '--upgrade', 'pip')) -ne 0) { return $false }
    if ((Invoke-Native $VenvPython @('-m', 'pip', 'install', 'numpy>=1.24')) -ne 0) { return $false }
    if ($null -ne (Get-NativeOutput $VenvPython @('-c', 'import torch'))) { return $true }
    return ((Invoke-Native $VenvPython @('-m', 'pip', 'install', 'torch', '--index-url', $TorchIndex)) -eq 0)
}

if (Test-SmartAppControlOn) {
    Fail "Smart App Control is on. It blocks the compiler (MSYS2) and any game you compile yourself, so building from source cannot work. Nothing was installed.`n`n  To play, use the prebuilt FuryOfTheSmall-Setup.exe instead.`n  To build from source, turn it off: Start > Windows Security > App & browser control > Smart App Control settings > Off, then run install.bat again."
}

if (-not [Environment]::Is64BitOperatingSystem) { Fail 'the game needs 64-bit Windows.' }
if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { Warn 'ARM Windows detected. The build runs through x64 emulation and may be slow or fail.' }
if ($Root -match '[^\x00-\x7F]') { Warn "the folder path contains non-English characters ($Root). If the build fails, move the project to a simple path such as C:\Games\cgame." }
if ($Root -like '*OneDrive*') { Warn 'the project is inside OneDrive. Syncing the python environment is slow and can break it. A folder such as C:\Games\cgame is safer.' }
if (-not (Test-Path -LiteralPath 'checkpoints\latest.pt')) { Fail 'checkpoints\latest.pt is missing; the AI cannot play without it.' }
if (-not (Test-Path -LiteralPath 'checkpoints\flex_constants.json')) { Warn 'checkpoints\flex_constants.json is missing, the AI will use default formation constants.' }

$Record = Read-Record
$Msys = Find-Msys
$VenvReady = Test-Venv
$Python = $null
if (-not $VenvReady -and -not (Test-Path -LiteralPath $VenvPython)) { $Python = Find-Python }
$NeedsLongPaths = (-not $VenvReady) -and $Root.Length -gt $LongPathLimit -and -not (Test-LongPaths)

Write-Host "`nThis will install:" -ForegroundColor Yellow
if (-not $Msys) { Write-Host '  - MSYS2, the compiler environment (into C:\msys64)' }
Write-Host '  - MSYS2 updates, plus make, gcc, pkgconf, SDL2, SDL2_ttf, SDL2_image and SDL2_mixer'
if (-not $VenvReady) {
    if (-not (Test-Path -LiteralPath $VenvPython) -and -not $Python) { Write-Host '  - Python 3.12 (64-bit, for the current user only)' }
    Write-Host '  - numpy and PyTorch (CPU) into the .venv folder of this project, about 200 MB'
}
if ($NeedsLongPaths) { Write-Host '  - turn on Windows long path support (asks for administrator permission)' }
Write-Host '  - then compile game.exe in this folder'

$kept = @()
if ($Msys -and -not $Record['msys_installed']) { $kept += "  - MSYS2 at $Msys" }
if ($Python) { $kept += "  - Python $($Python.Version) at $($Python.Path)" }
if ($kept.Count -gt 0) {
    Write-Host "`nAlready on this computer, used as is and never removed by uninstall.bat:" -ForegroundColor Yellow
    $kept | ForEach-Object { Write-Host $_ }
}

if (-not (Confirm-Choice 'Continue?' $true)) {
    Write-Host "`nCancelled. Nothing was installed."
    Exit-Script 0
}

if ($NeedsLongPaths) {
    Say "the project folder path is long ($($Root.Length) characters); turning on Windows long path support so PyTorch can be installed"
    if (-not (Set-LongPathsElevated 1)) {
        Fail "long path support is still off. Either accept the administrator prompt, or move the project to a short folder such as C:\Games\cgame and run install.bat again. Nothing was installed."
    }
    $Record['long_paths_enabled'] = $true
    Save-Record $Record
}

if (-not $Msys) {
    $Record['msys_installed'] = $true
    Save-Record $Record
    if (-not (Install-WithWinget 'MSYS2.MSYS2' @()) -or -not (Find-Msys)) {
        $installer = Save-Download $MsysInstallerUrl 'msys2-x86_64-latest.exe'
        Say 'installing MSYS2 to C:\msys64'
        $process = Start-Process -FilePath $installer -ArgumentList @('in', '--confirm-command', '--accept-messages', '--root', 'C:/msys64') -Wait -PassThru
        if ($process.ExitCode -ne 0) { Fail "the MSYS2 installer failed with code $($process.ExitCode)." }
    }
    $Msys = Find-Msys
    if (-not $Msys) { Fail 'MSYS2 was not found after installing it. Install it from https://www.msys2.org to C:\msys64, or set MSYS2_ROOT to its folder, and run this script again.' }
    $Record['msys_root'] = $Msys
    Save-Record $Record
}
Say "using MSYS2 at $Msys"

if (Test-Path -LiteralPath (Join-Path $Msys 'var\lib\pacman\db.lck')) {
    Fail "another MSYS2 package install is running, or one crashed. Close every MSYS2 window; if none are open, delete $Msys\var\lib\pacman\db.lck and run this script again."
}

Say 'updating MSYS2 (this can take a few minutes the first time)'
Invoke-Msys $Msys 'bash install/pacman_quiet.sh -Syu' | Out-Null
if ((Invoke-Msys $Msys 'bash install/pacman_quiet.sh -Syu') -ne 0) { Fail 'updating MSYS2 failed. Open "MSYS2 UCRT64" from the Start menu, run: pacman -Syu  and then run this script again.' }

if ($VenvReady) {
    Say 'python environment in .venv already has torch and numpy, leaving it untouched'
} else {
    if (-not (Test-Path -LiteralPath $VenvPython)) {
        if (-not $Python) {
            if (Get-UninstallEntry 'Python 3.12.* (64-bit)') {
                Fail 'Python 3.12 is installed on this computer but could not be started. Repair it in Settings > Apps > Installed apps, then run install.bat again.'
            }
            $Record['python_installed'] = $true
            Save-Record $Record
            if (-not (Install-WithWinget 'Python.Python.3.12' @('--scope', 'user')) -or -not (Find-Python)) {
                $installer = Save-Download $PythonInstallerUrl 'python-3.12-amd64.exe'
                Say 'installing Python 3.12 for the current user'
                $process = Start-Process -FilePath $installer -ArgumentList @('/quiet', 'InstallAllUsers=0', 'PrependPath=1', 'Include_launcher=1', 'Include_test=0') -Wait -PassThru
                if ($process.ExitCode -ne 0) { Fail "the Python installer failed with code $($process.ExitCode)." }
            }
            $entry = Get-UninstallEntry 'Python 3.12.* (64-bit)'
            if ($entry) {
                $Record['python_entry'] = $entry.DisplayName
                Save-Record $Record
            }
            $Python = Find-Python
            if (-not $Python) { Fail 'Python 3.10 to 3.13 (64-bit) was not found after installing it. Install Python 3.12 from https://www.python.org and run this script again.' }
        }
        Say "creating python environment with Python $($Python.Version) at $($Python.Path)"
        if (Test-Path -LiteralPath '.venv') { Remove-Item -LiteralPath '.venv' -Recurse -Force }
        $Record['venv_created'] = $true
        Save-Record $Record
        if ((Invoke-Native $Python.Path @('-m', 'venv', '.venv')) -ne 0) { Fail 'could not create the python environment in .venv.' }
    } else {
        Say 'completing the existing python environment in .venv'
    }
    Say 'installing numpy and PyTorch (CPU), about 200 MB'
    if (-not (Install-IntoVenv)) { Fail 'could not install numpy and torch into .venv. Check your internet connection, or delete the .venv folder and run this script again.' }
    if (-not (Test-Venv)) { Fail 'the python environment in .venv cannot import torch and numpy.' }
}

$before = Get-MsysInstalledPackages $Msys
Say 'installing compiler and SDL2, then compiling the game'
$buildCode = Invoke-Msys $Msys 'bash install/build_msys.sh'
$after = Get-MsysInstalledPackages $Msys
if (-not $Record['msys_installed'] -and $before.Count -gt 0 -and $after.Count -gt 0) {
    $added = @($MsysPackages | Where-Object { ($after -contains $_) -and -not ($before -contains $_) })
    $Record['msys_packages'] = @(@($Record['msys_packages']) + $added | Select-Object -Unique)
    Save-Record $Record
}
if ($buildCode -ne 0) { Fail 'compiling the game failed. Read the messages above.' }
if (-not (Test-Path -LiteralPath 'game.exe')) { Fail 'compilation finished but game.exe was not produced.' }

Say 'done. Start the game by double-clicking game.exe in this folder. To remove it and everything this installed, double-click install\uninstall.bat.'
Exit-Script 0

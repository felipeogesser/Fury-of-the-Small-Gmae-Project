$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
Set-StrictMode -Version 2
$Root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $Root
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

$VenvPython = Join-Path $Root '.venv\Scripts\python.exe'
$TorchIndex = 'https://download.pytorch.org/whl/cpu'
$MsysInstallerUrl = 'https://github.com/msys2/msys2-installer/releases/latest/download/msys2-x86_64-latest.exe'
$PythonInstallerUrl = 'https://www.python.org/ftp/python/3.12.10/python-3.12.10-amd64.exe'
$LongPathLimit = 60
$PythonVersions = @('3.12', '3.13', '3.11', '3.10')

function Say([string]$Message) { Write-Host "`n==> $Message" -ForegroundColor Yellow }
function Warn([string]$Message) { Write-Host "`nwarning: $Message" -ForegroundColor DarkYellow }
function Fail([string]$Message) { Write-Host "`nerror: $Message" -ForegroundColor Red; exit 1 }

function Test-Command([string]$Name) { return [bool](Get-Command $Name -ErrorAction SilentlyContinue) }

function Get-NativeOutput([string]$Exe, [string[]]$Arguments) {
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $output = & $Exe @Arguments 2>$null
        if ($LASTEXITCODE -ne 0) { return $null }
        return (($output | Out-String).Trim())
    } catch {
        return $null
    } finally {
        $ErrorActionPreference = $previous
    }
}

function Invoke-Native([string]$Exe, [string[]]$Arguments) {
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $Exe @Arguments | Out-Host
        return $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previous
    }
}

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

if (-not [Environment]::Is64BitOperatingSystem) { Fail 'the game needs 64-bit Windows.' }
if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { Warn 'ARM Windows detected. The build runs through x64 emulation and may be slow or fail.' }

if ($Root -match '[^\x00-\x7F]') { Warn "the folder path contains non-English characters ($Root). If the build fails, move the project to a simple path such as C:\Games\cgame." }
if ($Root -like "*OneDrive*") { Warn 'the project is inside OneDrive. Syncing the python environment is slow and can break it. A folder such as C:\Games\cgame is safer.' }

function Test-Venv {
    if (-not (Test-Path -LiteralPath $VenvPython)) { return $false }
    return ($null -ne (Get-NativeOutput $VenvPython @('-c', 'import torch, numpy')))
}

function Test-LongPaths {
    $value = Get-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' -Name 'LongPathsEnabled' -ErrorAction SilentlyContinue
    return ($null -ne $value -and $value.LongPathsEnabled -eq 1)
}

function Confirm-LongPaths {
    if ($Root.Length -le $LongPathLimit -or (Test-LongPaths)) { return }
    Say "the project folder path is long ($($Root.Length) characters) and Windows long path support is off. PyTorch cannot be installed like this. Asking for administrator permission to turn long path support on."
    $command = "Set-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' -Name 'LongPathsEnabled' -Value 1 -Type DWord"
    try {
        Start-Process -FilePath 'powershell.exe' -Verb RunAs -Wait -ArgumentList @('-NoProfile', '-Command', $command) | Out-Null
    } catch {
        Warn 'administrator permission was refused.'
    }
    if (-not (Test-LongPaths)) {
        Fail "long path support is still off. Either accept the administrator prompt, or move the project to a short folder such as C:\Games\cgame (current folder: $Root) and run install.bat again. Nothing was installed."
    }
    Say 'long path support is on'
}

if (-not (Test-Path -LiteralPath 'checkpoints\latest.pt')) { Fail 'checkpoints\latest.pt is missing; the AI cannot play without it.' }
if (-not (Test-Path -LiteralPath 'checkpoints\flex_constants.json')) { Warn 'checkpoints\flex_constants.json is missing, the AI will use default formation constants.' }

function Find-Msys {
    $candidates = @()
    if ($env:MSYS2_ROOT) { $candidates += $env:MSYS2_ROOT }
    $candidates += 'C:\msys64'
    foreach ($root in $candidates) {
        if (Test-Path -LiteralPath (Join-Path $root 'usr\bin\bash.exe')) { return $root }
    }
    return $null
}

function Find-Python {
    $check = 'import sys, struct; assert struct.calcsize(''P'') == 8; assert ''WindowsApps'' not in sys.executable; print(sys.executable)'
    $launchers = @()
    if (Test-Command 'py') { $launchers += (Get-Command 'py').Source }
    foreach ($path in @((Join-Path $env:LOCALAPPDATA 'Programs\Python\Launcher\py.exe'), (Join-Path $env:WINDIR 'py.exe'))) {
        if (Test-Path -LiteralPath $path) { $launchers += $path }
    }
    foreach ($launcher in $launchers) {
        foreach ($version in $PythonVersions) {
            $exe = Get-NativeOutput $launcher @("-$version", '-c', $check)
            if ($exe) { return $exe }
        }
    }
    foreach ($version in $PythonVersions) {
        $folder = 'Python' + $version.Replace('.', '')
        foreach ($root in @((Join-Path $env:LOCALAPPDATA 'Programs\Python'), $env:ProgramFiles)) {
            $path = Join-Path (Join-Path $root $folder) 'python.exe'
            if ((Test-Path -LiteralPath $path) -and (Get-NativeOutput $path @('-c', $check))) { return $path }
        }
    }
    return $null
}

function Confirm-Plan {
    $plan = @()
    if (-not (Find-Msys)) { $plan += '  - MSYS2, the compiler environment (into C:\msys64)' }
    $plan += '  - MSYS2 updates, plus make, gcc, pkgconf, SDL2, SDL2_ttf, SDL2_image and SDL2_mixer'
    if (-not (Test-Venv)) {
        if (-not (Test-Path -LiteralPath $VenvPython) -and -not (Find-Python)) { $plan += '  - Python 3.12 (64-bit, for the current user only)' }
        $plan += '  - numpy and PyTorch (CPU) into the .venv folder of this project, about 200 MB'
    }
    $plan += '  - then compile game.exe in this folder'
    Write-Host "`nThis will install:" -ForegroundColor Yellow
    $plan | ForEach-Object { Write-Host $_ }
    Write-Host "`nThe installers below print their own 'Proceed? [Y/n]' lines. Those are answered automatically with the choice you make here."
    $answer = Read-Host "`nContinue? [Y/n]"
    if ($answer -and $answer.Trim().ToLower() -notin @('y', 'yes', 's', 'sim')) {
        Write-Host "`nCancelled. Nothing was installed."
        exit 0
    }
}

Confirm-Plan

if (-not (Test-Venv)) { Confirm-LongPaths }

$Msys = Find-Msys
if (-not $Msys) {
    if (-not (Install-WithWinget 'MSYS2.MSYS2' @()) -or -not (Find-Msys)) {
        $installer = Save-Download $MsysInstallerUrl 'msys2-x86_64-latest.exe'
        Say 'installing MSYS2 to C:\msys64'
        $process = Start-Process -FilePath $installer -ArgumentList @('in', '--confirm-command', '--accept-messages', '--root', 'C:/msys64') -Wait -PassThru
        if ($process.ExitCode -ne 0) { Fail "the MSYS2 installer failed with code $($process.ExitCode)." }
    }
    $Msys = Find-Msys
    if (-not $Msys) { Fail 'MSYS2 was not found after installing it. Install it from https://www.msys2.org to C:\msys64, or set MSYS2_ROOT to its folder, and run this script again.' }
}
Say "using MSYS2 at $Msys"

$Bash = Join-Path $Msys 'usr\bin\bash.exe'
function Invoke-Msys([string]$Command) {
    $env:MSYSTEM = 'UCRT64'
    $env:CHERE_INVOKING = '1'
    return (Invoke-Native $Bash @('-lc', $Command))
}

if (Test-Path -LiteralPath (Join-Path $Msys 'var\lib\pacman\db.lck')) {
    Fail "another MSYS2 package install is running, or one crashed. Close every MSYS2 window; if none are open, delete $Msys\var\lib\pacman\db.lck and run this script again."
}

Say 'updating MSYS2 (this can take a few minutes the first time)'
Invoke-Msys 'pacman -Syu --noconfirm' | Out-Null
if ((Invoke-Msys 'pacman -Syu --noconfirm') -ne 0) { Fail 'updating MSYS2 failed. Open "MSYS2 UCRT64" from the Start menu, run: pacman -Syu  and then run this script again.' }

function Install-IntoVenv {
    if ((Invoke-Native $VenvPython @('-m', 'pip', 'install', '--upgrade', 'pip')) -ne 0) { return $false }
    if ((Invoke-Native $VenvPython @('-m', 'pip', 'install', 'numpy>=1.24')) -ne 0) { return $false }
    if ($null -ne (Get-NativeOutput $VenvPython @('-c', 'import torch'))) { return $true }
    return ((Invoke-Native $VenvPython @('-m', 'pip', 'install', 'torch', '--index-url', $TorchIndex)) -eq 0)
}

if (Test-Venv) {
    Say 'python environment in .venv already has torch and numpy, leaving it untouched'
} else {
    if (-not (Test-Path -LiteralPath $VenvPython)) {
        $python = Find-Python
        if (-not $python) {
            if (-not (Install-WithWinget 'Python.Python.3.12' @('--scope', 'user')) -or -not (Find-Python)) {
                $installer = Save-Download $PythonInstallerUrl 'python-3.12-amd64.exe'
                Say 'installing Python 3.12 for the current user'
                $process = Start-Process -FilePath $installer -ArgumentList @('/quiet', 'InstallAllUsers=0', 'PrependPath=1', 'Include_launcher=1', 'Include_test=0') -Wait -PassThru
                if ($process.ExitCode -ne 0) { Fail "the Python installer failed with code $($process.ExitCode)." }
            }
            $python = Find-Python
            if (-not $python) { Fail 'Python 3.10 to 3.13 (64-bit) was not found after installing it. Install Python 3.12 from https://www.python.org and run this script again.' }
        }
        Say "creating python environment with $python"
        if (Test-Path -LiteralPath '.venv') { Remove-Item -LiteralPath '.venv' -Recurse -Force }
        if ((Invoke-Native $python @('-m', 'venv', '.venv')) -ne 0) { Fail 'could not create the python environment in .venv.' }
    } else {
        Say 'completing the existing python environment in .venv'
    }
    Say 'installing numpy and PyTorch (CPU), about 200 MB'
    if (-not (Install-IntoVenv)) { Fail 'could not install numpy and torch into .venv. Check your internet connection, or delete the .venv folder and run this script again.' }
    if (-not (Test-Venv)) { Fail 'the python environment in .venv cannot import torch and numpy.' }
}


Say 'installing compiler and SDL2, then compiling the game'
if ((Invoke-Msys 'bash install/build_msys.sh') -ne 0) { Fail 'compiling the game failed. Read the messages above.' }
if (-not (Test-Path -LiteralPath 'game.exe')) { Fail 'compilation finished but game.exe was not produced.' }

Say 'done. Start the game by double-clicking game.exe in this folder.'
exit 0

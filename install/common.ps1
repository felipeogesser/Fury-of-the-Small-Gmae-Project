$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
Set-StrictMode -Version 2

$Root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $Root

$VenvPython = Join-Path $Root '.venv\Scripts\python.exe'
$RecordPath = Join-Path $PSScriptRoot 'install-record.json'
$MsysPackages = @(Get-Content -LiteralPath (Join-Path $PSScriptRoot 'msys_packages.txt') | Where-Object { $_.Trim() } | ForEach-Object { $_.Trim() })
$FileSystemKey = 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem'
$PythonVersions = @('3.12', '3.13', '3.11', '3.10')
$PythonCheck = 'import sys, struct, platform; assert struct.calcsize(''P'') == 8; assert (3, 10) <= sys.version_info[:2] <= (3, 13); assert ''WindowsApps'' not in sys.executable; print(sys.executable + ''|'' + platform.python_version())'
$UninstallKeys = @(
    'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*',
    'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*',
    'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*'
)

function Say([string]$Message) { Write-Host "`n==> $Message" -ForegroundColor Yellow }
function Warn([string]$Message) { Write-Host "`nwarning: $Message" -ForegroundColor DarkYellow }
function Test-LaunchedFromExplorer {
    try {
        $shell = Get-CimInstance Win32_Process -Filter "ProcessId=$PID"
        $batch = Get-CimInstance Win32_Process -Filter "ProcessId=$($shell.ParentProcessId)"
        $launcher = Get-CimInstance Win32_Process -Filter "ProcessId=$($batch.ParentProcessId)"
        return ($null -ne $launcher -and $launcher.Name -ieq 'explorer.exe')
    } catch {
        return $true
    }
}

$PauseAtExit = Test-LaunchedFromExplorer

function Exit-Script([int]$Code) {
    if ($PauseAtExit) { [void](Read-Host "`nPress Enter to close this window") }
    exit $Code
}

function Fail([string]$Message) { Write-Host "`nerror: $Message" -ForegroundColor Red; Exit-Script 1 }

function Test-Command([string]$Name) { return [bool](Get-Command $Name -ErrorAction SilentlyContinue) }

function Confirm-Choice([string]$Question, [bool]$DefaultYes) {
    $suffix = '[y/N]'
    if ($DefaultYes) { $suffix = '[Y/n]' }
    $answer = Read-Host "`n$Question $suffix"
    if (-not $answer) { return $DefaultYes }
    return ($answer.Trim().ToLower() -in @('y', 'yes', 's', 'sim'))
}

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

function Read-Record {
    $record = @{
        msys_installed = $false
        msys_root = ''
        msys_packages = @()
        python_installed = $false
        python_entry = ''
        venv_created = $false
        long_paths_enabled = $false
    }
    if (Test-Path -LiteralPath $RecordPath) {
        $saved = Get-Content -LiteralPath $RecordPath -Raw | ConvertFrom-Json
        foreach ($property in $saved.PSObject.Properties) { $record[$property.Name] = $property.Value }
    }
    $record['msys_packages'] = @($record['msys_packages'] | Where-Object { $_ })
    return $record
}

function Save-Record([hashtable]$Record) {
    $Record | ConvertTo-Json | Set-Content -LiteralPath $RecordPath -Encoding UTF8
}

function Find-Msys {
    $candidates = @()
    if ($env:MSYS2_ROOT) { $candidates += $env:MSYS2_ROOT }
    $candidates += 'C:\msys64'
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath (Join-Path $candidate 'usr\bin\bash.exe')) { return $candidate }
    }
    return $null
}

function Invoke-Msys([string]$MsysRoot, [string]$Command) {
    $env:MSYSTEM = 'UCRT64'
    $env:CHERE_INVOKING = '1'
    return (Invoke-Native (Join-Path $MsysRoot 'usr\bin\bash.exe') @('-lc', $Command))
}

function Get-MsysInstalledPackages([string]$MsysRoot) {
    $env:MSYSTEM = 'UCRT64'
    $env:CHERE_INVOKING = '1'
    $output = Get-NativeOutput (Join-Path $MsysRoot 'usr\bin\bash.exe') @('-lc', 'pacman -Qq')
    if ($null -eq $output) { return @() }
    return @($output -split "`r?`n" | ForEach-Object { $_.Trim() } | Where-Object { $_ })
}

function Test-MsysRunning([string]$MsysRoot) {
    $prefix = (Join-Path $MsysRoot '')
    $running = @(Get-Process -ErrorAction SilentlyContinue | Where-Object {
        $path = $null
        try { $path = $_.Path } catch { $path = $null }
        $path -and $path.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)
    })
    return ($running.Count -gt 0)
}

function Test-PythonCandidate([string]$Exe, [string[]]$Prefix) {
    $output = Get-NativeOutput $Exe ($Prefix + @('-c', $PythonCheck))
    if (-not $output) { return $null }
    $parts = (($output -split "`r?`n")[-1]).Split('|')
    if ($parts.Count -ne 2) { return $null }
    return [pscustomobject]@{ Path = $parts[0]; Version = $parts[1] }
}

function Find-Python {
    $launchers = @(Get-Command 'py' -CommandType Application -All -ErrorAction SilentlyContinue | ForEach-Object { $_.Source })
    foreach ($path in @((Join-Path $env:LOCALAPPDATA 'Programs\Python\Launcher\py.exe'), (Join-Path $env:WINDIR 'py.exe'))) {
        if (Test-Path -LiteralPath $path) { $launchers += $path }
    }
    foreach ($launcher in @($launchers | Select-Object -Unique)) {
        foreach ($version in $PythonVersions) {
            $found = Test-PythonCandidate $launcher @("-$version")
            if ($found) { return $found }
        }
    }

    $direct = @(Get-Command 'python', 'python3' -CommandType Application -All -ErrorAction SilentlyContinue | ForEach-Object { $_.Source } | Where-Object { $_ -notlike '*\WindowsApps\*' })
    foreach ($version in $PythonVersions) {
        $folder = 'Python' + $version.Replace('.', '')
        foreach ($base in @((Join-Path $env:LOCALAPPDATA 'Programs\Python'), $env:ProgramFiles)) {
            $path = Join-Path (Join-Path $base $folder) 'python.exe'
            if (Test-Path -LiteralPath $path) { $direct += $path }
        }
    }
    foreach ($exe in @($direct | Select-Object -Unique)) {
        $found = Test-PythonCandidate $exe @()
        if ($found) { return $found }
    }
    return $null
}

function Get-UninstallEntry([string]$NamePattern) {
    foreach ($key in $UninstallKeys) {
        $entries = @(Get-ItemProperty -Path $key -ErrorAction SilentlyContinue | Where-Object {
            $_.PSObject.Properties['DisplayName'] -and $_.DisplayName -like $NamePattern
        })
        if ($entries.Count -gt 0) { return $entries[0] }
    }
    return $null
}

function Test-SmartAppControlOn {
    $value = Get-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -Name 'VerifiedAndReputablePolicyState' -ErrorAction SilentlyContinue
    return ($null -ne $value -and $value.VerifiedAndReputablePolicyState -eq 1)
}

function Test-Venv {
    if (-not (Test-Path -LiteralPath $VenvPython)) { return $false }
    return ($null -ne (Get-NativeOutput $VenvPython @('-c', 'import torch, numpy')))
}

function Test-LongPaths {
    $value = Get-ItemProperty -Path $FileSystemKey -Name 'LongPathsEnabled' -ErrorAction SilentlyContinue
    return ($null -ne $value -and $value.LongPathsEnabled -eq 1)
}

function Set-LongPathsElevated([int]$Value) {
    $command = "Set-ItemProperty -Path '$FileSystemKey' -Name 'LongPathsEnabled' -Value $Value -Type DWord"
    try {
        Start-Process -FilePath 'powershell.exe' -Verb RunAs -Wait -ArgumentList "-NoProfile -Command `"$command`"" | Out-Null
    } catch {
        Warn 'administrator permission was refused.'
    }
    return ((Test-LongPaths) -eq ($Value -eq 1))
}

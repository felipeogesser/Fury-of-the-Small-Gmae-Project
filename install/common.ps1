$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
Set-StrictMode -Version 2

$Root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $Root

$Deps = Join-Path $Root 'deps'
$LongPathMarker = Join-Path $Deps 'long-paths-enabled-by-installer'
$SavesPath = Join-Path ([Environment]::GetFolderPath('ApplicationData', 'DoNotVerify')) 'cgame\cgame'
$CommonVersion = 3
$FileSystemKey = 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem'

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

function Say([string]$Message) { Write-Host "`n==> $Message" -ForegroundColor Yellow }
function Warn([string]$Message) { Write-Host "`nwarning: $Message" -ForegroundColor DarkYellow }
function Fail([string]$Message) { Write-Host "`nerror: $Message" -ForegroundColor Red; Exit-Script 1 }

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

function Test-SmartAppControlOn {
    $value = Get-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -Name 'VerifiedAndReputablePolicyState' -ErrorAction SilentlyContinue
    return ($null -ne $value -and $value.VerifiedAndReputablePolicyState -eq 1)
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

function Test-GameRunning {
    $gameExe = Join-Path $Root 'game.exe'
    $running = @(Get-Process -Name 'game' -ErrorAction SilentlyContinue | Where-Object {
        $path = $null
        try { $path = $_.Path } catch { $path = $null }
        $path -and ($path -eq $gameExe)
    })
    return ($running.Count -gt 0)
}

function Remove-Tree([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return $true }
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & cmd.exe /d /c rd /s /q "\\?\$Path" 2>$null | Out-Null
    } finally {
        $ErrorActionPreference = $previous
    }
    return (-not (Test-Path -LiteralPath $Path))
}

function Remove-BuiltFiles {
    $failed = @()
    $built = @(Get-ChildItem -LiteralPath $Root -File | Where-Object { $_.Name -in @('game.exe', 'game_debug.exe') -or $_.Extension -in @('.dll', '.o', '.d') })
    $built += @(Get-ChildItem -LiteralPath (Join-Path $Root 'windows') -File -Filter '*.o' -ErrorAction SilentlyContinue)
    $built += @(Get-ChildItem -LiteralPath (Join-Path $Root 'src') -File -Recurse -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in @('.o', '.d') })
    foreach ($file in $built) {
        try { Remove-Item -LiteralPath $file.FullName -Force } catch { $failed += $file.Name }
    }
    return $failed
}

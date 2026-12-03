. (Join-Path $PSScriptRoot 'common.ps1')
trap { Write-Host "`nunexpected error: $_" -ForegroundColor Red; Exit-Script 1 }

$SavesPath = Join-Path $env:APPDATA 'cgame\cgame'
$Record = Read-Record
$HasRecord = Test-Path -LiteralPath $RecordPath

$gameExe = Join-Path $Root 'game.exe'
$runningGame = @(Get-Process -Name 'game' -ErrorAction SilentlyContinue | Where-Object {
    $path = $null
    try { $path = $_.Path } catch { $path = $null }
    $path -and ($path -eq $gameExe)
})
if ($runningGame.Count -gt 0) { Fail 'the game is running. Close it and run uninstall.bat again.' }

$msysRoot = $Record['msys_root']
if (-not $msysRoot) { $msysRoot = Find-Msys }
$removeMsys = [bool]$Record['msys_installed'] -and $msysRoot -and (Test-Path -LiteralPath $msysRoot)
$msysPackages = @()
if (-not $removeMsys -and $msysRoot -and $Record['msys_packages'].Count -gt 0) {
    $installedNow = Get-MsysInstalledPackages $msysRoot
    $msysPackages = @($Record['msys_packages'] | Where-Object { $installedNow -contains $_ })
}
$pythonEntry = $null
if ($Record['python_installed'] -and $Record['python_entry']) { $pythonEntry = Get-UninstallEntry $Record['python_entry'] }
$removeVenv = [bool]$Record['venv_created'] -and (Test-Path -LiteralPath '.venv')

Write-Host "`nThis will remove:" -ForegroundColor Yellow
Write-Host '  - game.exe, its DLLs and the compiled files in this folder'
if ($removeVenv) { Write-Host '  - the .venv folder (numpy and PyTorch for the game)' }
if ($pythonEntry) { Write-Host "  - $($pythonEntry.DisplayName), installed by install.bat" }
if ($removeMsys) { Write-Host "  - MSYS2 at $msysRoot, installed by install.bat" }
if ($msysPackages.Count -gt 0) { Write-Host "  - MSYS2 packages added by install.bat: $($msysPackages -join ', ')" }
if ($Record['long_paths_enabled'] -and (Test-LongPaths)) { Write-Host '  - turn Windows long path support back off (asks for administrator permission)' }

$kept = @()
if (-not $Record['python_installed']) { $kept += '  - Python: it was already on this computer before install.bat' }
if ($msysRoot -and -not $Record['msys_installed']) { $kept += "  - MSYS2 at ${msysRoot}: it was already on this computer before install.bat" }
if ((Test-Path -LiteralPath '.venv') -and -not $Record['venv_created']) { $kept += '  - the .venv folder: it existed before install.bat' }
if ($kept.Count -gt 0) {
    Write-Host "`nKept, because install.bat did not install them:" -ForegroundColor Yellow
    $kept | ForEach-Object { Write-Host $_ }
}
if (-not $HasRecord) { Warn 'no install record was found, so only the files built in this folder will be removed.' }

if (-not (Confirm-Choice 'Continue?' $true)) {
    Write-Host "`nCancelled. Nothing was removed."
    Exit-Script 0
}
$removeSaves = (Test-Path -LiteralPath $SavesPath) -and (Confirm-Choice "Also delete your saved games and settings in $SavesPath?" $false)

$problems = @()

if ($removeVenv) {
    Say 'removing .venv'
    try { Remove-Item -LiteralPath '.venv' -Recurse -Force } catch { $problems += "could not delete the .venv folder: $($_.Exception.Message)" }
    if (-not (Test-Path -LiteralPath '.venv')) {
        $Record['venv_created'] = $false
        Save-Record $Record
    }
}

if ($pythonEntry) {
    Say "removing $($pythonEntry.DisplayName)"
    $command = $null
    if ($pythonEntry.PSObject.Properties['QuietUninstallString'] -and $pythonEntry.QuietUninstallString) {
        $command = $pythonEntry.QuietUninstallString
    } elseif ($pythonEntry.PSObject.Properties['UninstallString'] -and $pythonEntry.UninstallString) {
        $command = "$($pythonEntry.UninstallString) /quiet"
    }
    if ($command) {
        Start-Process -FilePath 'cmd.exe' -ArgumentList "/c `"$command`"" -Wait -WindowStyle Hidden | Out-Null
    }
    if (Get-UninstallEntry $Record['python_entry']) {
        $problems += "$($pythonEntry.DisplayName) is still installed. Remove it in Settings > Apps > Installed apps."
    } else {
        $Record['python_installed'] = $false
        $Record['python_entry'] = ''
        Save-Record $Record
    }
}

if ($msysPackages.Count -gt 0) {
    Say 'removing the MSYS2 packages added by install.bat'
    $leftover = @()
    foreach ($package in $msysPackages) {
        if ((Invoke-Msys $msysRoot "bash install/pacman_quiet.sh -Rs $package") -ne 0) { $leftover += $package }
    }
    $Record['msys_packages'] = $leftover
    Save-Record $Record
    if ($leftover.Count -gt 0) { $problems += "kept MSYS2 packages that other software needs: $($leftover -join ', ')" }
}

if ($removeMsys) {
    if (Test-MsysRunning $msysRoot) {
        $problems += 'MSYS2 was not removed because an MSYS2 window or program is open. Close it and run uninstall.bat again.'
    } else {
        Say "removing MSYS2 at $msysRoot"
        $uninstaller = Join-Path $msysRoot 'uninstall.exe'
        if (Test-Path -LiteralPath $uninstaller) {
            Start-Process -FilePath $uninstaller -ArgumentList @('pr', '--confirm-command') -Wait | Out-Null
        }
        if (Test-Path -LiteralPath (Join-Path $msysRoot 'usr\bin\bash.exe')) {
            $problems += "MSYS2 is still in $msysRoot. Remove it in Settings > Apps > Installed apps."
        } else {
            $Record['msys_installed'] = $false
            $Record['msys_root'] = ''
            Save-Record $Record
        }
    }
}

if ($Record['long_paths_enabled'] -and (Test-LongPaths)) {
    Say 'turning Windows long path support back off'
    if (Set-LongPathsElevated 0) {
        $Record['long_paths_enabled'] = $false
        Save-Record $Record
    } else {
        $problems += 'Windows long path support is still on. It is harmless to leave it on.'
    }
}

Say 'removing the built game files'
$built = @(Get-ChildItem -LiteralPath $Root -File | Where-Object { $_.Name -eq 'game.exe' -or $_.Name -eq 'game_debug.exe' -or $_.Extension -in @('.dll', '.o', '.d') })
$built += @(Get-Item -LiteralPath (Join-Path $Root 'windows\game_res.o') -ErrorAction SilentlyContinue)
foreach ($file in $built) {
    try { Remove-Item -LiteralPath $file.FullName -Force } catch { $problems += "could not delete $($file.Name): $($_.Exception.Message)" }
}

if ($removeSaves) {
    Say 'removing saved games and settings'
    try { Remove-Item -LiteralPath $SavesPath -Recurse -Force } catch { $problems += "could not delete ${SavesPath}: $($_.Exception.Message)" }
}

if ($problems.Count -gt 0) {
    Write-Host "`nFinished, but some things need your attention:" -ForegroundColor DarkYellow
    $problems | ForEach-Object { Write-Host "  - $_" }
    Write-Host "`nRun uninstall.bat again after fixing them; it remembers what is left."
    Exit-Script 1
}

Remove-Item -LiteralPath $RecordPath -Force -ErrorAction SilentlyContinue
Say "done. Everything install.bat added is gone. You can now delete the folder $Root."
Exit-Script 0

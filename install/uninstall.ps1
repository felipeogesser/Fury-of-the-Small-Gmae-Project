try {
    . (Join-Path $PSScriptRoot 'common.ps1')
    if ($CommonVersion -ne 3) { throw 'the files in the install folder come from different versions of the game' }
} catch {
    Write-Host "`nerror: could not load install\common.ps1: $($_.Exception.Message)`nDownload the whole project again and use the install folder from that download." -ForegroundColor Red
    [void](Read-Host "`nPress Enter to close this window")
    exit 1
}
trap { Write-Host "`nunexpected error: $_" -ForegroundColor Red; Exit-Script 1 }

if (Test-GameRunning) { Fail 'the game is running. Close it and run uninstall.bat again.' }

$hasDeps = Test-Path -LiteralPath $Deps
$revertLongPaths = (Test-Path -LiteralPath $LongPathMarker) -and (Test-LongPaths)
$depsGB = 0
if ($hasDeps) {
    $bytes = [long]0
    Get-ChildItem -LiteralPath $Deps -Recurse -File -Force -ErrorAction SilentlyContinue | ForEach-Object { $bytes += $_.Length }
    $depsGB = [Math]::Round($bytes / 1GB, 1)
}

Write-Host "`nThis will remove:" -ForegroundColor Yellow
if ($hasDeps) { Write-Host "  - the deps folder ($depsGB GB): the portable Python, PyTorch, compiler and SDL2 used by the game" }
Write-Host '  - game.exe, its DLLs and the compiled files in this folder'
if ($revertLongPaths) { Write-Host '  - turn Windows long path support back off, since install.bat turned it on (asks for administrator permission)' }
Write-Host "`nNothing else on the computer was installed by install.bat, so nothing else is touched."

if (-not (Confirm-Choice 'Continue?' $true)) {
    Write-Host "`nCancelled. Nothing was removed."
    Exit-Script 0
}
$removeSaves = (Test-Path -LiteralPath $SavesPath) -and (Confirm-Choice "Also delete your saved games and settings in ${SavesPath}?" $false)

$problems = @()

if ($hasDeps) {
    Say 'removing the deps folder'
    if (-not (Remove-Tree $Deps)) { $problems += "could not delete $Deps completely. Close any program using it and run uninstall.bat again." }
}

Say 'removing the built game files'
$failed = @(Remove-BuiltFiles)
if ($failed.Count -gt 0) { $problems += "could not delete: $($failed -join ', ')" }

if ($revertLongPaths) {
    if (Test-Path -LiteralPath $Deps) {
        $problems += 'Windows long path support was left on because the deps folder could not be deleted yet.'
    } else {
        Say 'turning Windows long path support back off'
        if (-not (Set-LongPathsElevated 0)) {
            $problems += 'Windows long path support is still on. It is harmless to leave it on, or run uninstall.bat again and accept the administrator prompt.'
            [void](New-Item -ItemType Directory -Path $Deps -Force)
            Set-Content -LiteralPath $LongPathMarker -Value 'ok'
        }
    }
}

if ($removeSaves) {
    Say 'removing saved games and settings'
    if (-not (Remove-Tree $SavesPath)) { $problems += "could not delete $SavesPath" }
}

if ($problems.Count -gt 0) {
    Write-Host "`nFinished, but some things need your attention:" -ForegroundColor DarkYellow
    $problems | ForEach-Object { Write-Host "  - $_" }
    Exit-Script 1
}

Say "done. Everything install.bat added is gone. You can now delete the folder $Root."
Exit-Script 0

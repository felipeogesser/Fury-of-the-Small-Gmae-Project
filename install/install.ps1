try {
    . (Join-Path $PSScriptRoot 'common.ps1')
    if ($CommonVersion -ne 3) { throw 'the files in the install folder come from different versions of the game' }
} catch {
    Write-Host "`nerror: could not load install\common.ps1: $($_.Exception.Message)`nDownload the whole project again and use the install folder from that download." -ForegroundColor Red
    [void](Read-Host "`nPress Enter to close this window")
    exit 1
}
trap { Write-Host "`nunexpected error: $_" -ForegroundColor Red; Exit-Script 1 }
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

$TorchIndex = 'https://download.pytorch.org/whl/cpu'
$LongPathLimit = 85
$RequiredFreeGB = 4
$Tar = Join-Path $env:SystemRoot 'System32\tar.exe'
$Curl = Join-Path $env:SystemRoot 'System32\curl.exe'
$Robocopy = Join-Path $env:SystemRoot 'System32\robocopy.exe'
$Downloads = Join-Path $Deps 'downloads'
$Scratch = Join-Path $Deps 't'
$Python = Join-Path $Deps 'python\python.exe'
$GccBin = Join-Path $Deps 'gcc\bin'
$SdlFlags = '-Ideps/sdl/include -Ideps/sdl/include/SDL2 -Dmain=SDL_main -Ldeps/sdl/lib -lSDL2_ttf -lSDL2_image -lSDL2_mixer -lmingw32 -lSDL2main -lSDL2 -mwindows'

$Components = @(
    [pscustomobject]@{
        Name = 'python'; Label = 'Python 3.12 (portable)'; Folder = 'python'; Inner = 'python'; Merge = $false
        Archives = @(
            [pscustomobject]@{ File = 'cpython-3.12.16-windows.tar.gz'; Sha256 = '67d952ecde2c1e0b8d1ccc2912944e44399a7b6d67e5d23184d63c8ae6e8f4fa'; MB = 48
                Url = 'https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.12.16%2B20261201-x86_64-pc-windows-msvc-install_only.tar.gz' }
        )
    },
    [pscustomobject]@{
        Name = 'gcc'; Label = 'GCC 16.2 compiler (WinLibs, portable)'; Folder = 'gcc'; Inner = 'mingw64'; Merge = $false
        Archives = @(
            [pscustomobject]@{ File = 'winlibs-gcc-16.2.0-ucrt-r3.zip'; Sha256 = '3c69305081e4a647144339a936244fcf7d3d9e558319e1ad7be2cd2886d4b6a1'; MB = 264
                Url = 'https://github.com/brechtsanders/winlibs_mingw/releases/download/16.2.0posix-23.1.3-14.0.0-ucrt-r3/winlibs-x86_64-posix-seh-gcc-16.2.0-mingw-w64ucrt-14.0.0-r3.zip' }
        )
    },
    [pscustomobject]@{
        Name = 'sdl'; Label = 'SDL2, SDL2_ttf, SDL2_image, SDL2_mixer'; Folder = 'sdl'; Inner = 'x86_64-w64-mingw32'; Merge = $true
        Archives = @(
            [pscustomobject]@{ File = 'SDL2-devel-2.32.10-mingw.zip'; Sha256 = 'f15cff5fca62ec9381a016ef1d42a95c638cd72d2f226ba5781c76fe43dbd1ac'; MB = 14
                Url = 'https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-mingw.zip' },
            [pscustomobject]@{ File = 'SDL2_ttf-devel-2.24.0-mingw.zip'; Sha256 = 'd8eb57fca09f3cde022e009d55b6abdba3dbd545bd71390d13fcbe2f11909cb7'; MB = 5
                Url = 'https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.24.0/SDL2_ttf-devel-2.24.0-mingw.zip' },
            [pscustomobject]@{ File = 'SDL2_image-devel-2.8.12-mingw.zip'; Sha256 = '16e3ff8a6cefcdd43e814d8578c388e8faecff1758f29e1a4df2d23c12e417bb'; MB = 1
                Url = 'https://github.com/libsdl-org/SDL_image/releases/download/release-2.8.12/SDL2_image-devel-2.8.12-mingw.zip' },
            [pscustomobject]@{ File = 'SDL2_mixer-devel-2.8.2-mingw.zip'; Sha256 = 'b09f5541f328fd49b420c866b2a4e79b653b4fa4e9d7270674eb10d21730c7b8'; MB = 1
                Url = 'https://github.com/libsdl-org/SDL_mixer/releases/download/release-2.8.2/SDL2_mixer-devel-2.8.2-mingw.zip' }
        )
    }
)

function Get-DoneMarker([string]$Name) { return (Join-Path $Deps ".$Name.done") }

function Test-ComponentReady($Component) { return (Test-Path -LiteralPath (Get-DoneMarker $Component.Name)) }

function Test-PackagesReady {
    if (-not (Test-Path -LiteralPath (Get-DoneMarker 'packages'))) { return $false }
    return ($null -ne (Get-NativeOutput $Python @('-E', '-s', '-c', 'import torch, numpy')))
}

function Test-Hash([string]$Path, [string]$Expected) {
    if (-not (Test-Path -LiteralPath $Path)) { return $false }
    return ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -eq $Expected.ToUpperInvariant())
}

function Save-Archive($Archive) {
    $target = Join-Path $Downloads $Archive.File
    if (Test-Hash $target $Archive.Sha256) { return $target }
    for ($attempt = 1; $attempt -le 2; $attempt++) {
        if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Force }
        Say "downloading $($Archive.File) ($($Archive.MB) MB)"
        if (Test-Path -LiteralPath $Curl) {
            [void](Invoke-Native $Curl @('-fL', '--retry', '3', '--retry-delay', '2', '-o', $target, $Archive.Url))
        } else {
            try { Invoke-WebRequest -Uri $Archive.Url -OutFile $target -UseBasicParsing } catch { Warn "download failed: $($_.Exception.Message)" }
        }
        if (Test-Hash $target $Archive.Sha256) { return $target }
        Warn "$($Archive.File) is incomplete or damaged"
    }
    if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Force }
    Fail "could not download $($Archive.File) correctly. Check your internet connection and run install.bat again; finished parts are kept."
}

function Install-Component($Component) {
    if (Test-ComponentReady $Component) { return }
    $files = @()
    foreach ($archive in $Component.Archives) { $files += Save-Archive $archive }

    Say "unpacking $($Component.Label)"
    $destination = Join-Path $Deps $Component.Folder
    if (-not (Remove-Tree $Scratch) -or -not (Remove-Tree $destination)) { Fail "could not clear old files in $Deps. Close any program using them and run install.bat again." }
    [void](New-Item -ItemType Directory -Path $Scratch)
    foreach ($file in $files) {
        if ((Invoke-Native $Tar @('-xf', $file, '-C', $Scratch)) -ne 0) { Fail "could not unpack $file." }
    }

    if ($Component.Merge) {
        [void](New-Item -ItemType Directory -Path $destination)
        foreach ($inner in @(Get-ChildItem -LiteralPath $Scratch -Directory | ForEach-Object { Join-Path $_.FullName $Component.Inner } | Where-Object { Test-Path -LiteralPath $_ })) {
            $code = Invoke-Native $Robocopy @($inner, $destination, '/E', '/NFL', '/NDL', '/NJH', '/NJS', '/NP')
            if ($code -ge 8) { Fail "could not copy files into $destination." }
        }
    } else {
        $inner = Join-Path $Scratch $Component.Inner
        if (-not (Test-Path -LiteralPath $inner)) { Fail "the $($Component.Label) archive does not contain the expected folder $($Component.Inner)." }
        Move-Item -LiteralPath $inner -Destination $destination
    }
    [void](Remove-Tree $Scratch)
    foreach ($file in $files) { Remove-Item -LiteralPath $file -Force -ErrorAction SilentlyContinue }
    Set-Content -LiteralPath (Get-DoneMarker $Component.Name) -Value 'ok'
}

function Install-PythonPackages {
    if (Test-PackagesReady) { return }
    Say 'installing numpy and PyTorch (CPU) into the portable Python, about 200 MB'
    $base = @('-E', '-s', '-m', 'pip', 'install', '--disable-pip-version-check', '--no-warn-script-location', '--no-cache-dir')
    if ((Invoke-Native $Python ($base + @('msvc-runtime', 'numpy>=1.24'))) -ne 0) { Fail 'could not install numpy. Check your internet connection and run install.bat again.' }
    if ((Invoke-Native $Python ($base + @('torch', '--index-url', $TorchIndex))) -ne 0) { Fail 'could not install PyTorch. Check your internet connection and run install.bat again.' }
    if ($null -eq (Get-NativeOutput $Python @('-E', '-s', '-c', 'import torch, numpy'))) {
        Invoke-Native $Python @('-E', '-s', '-c', 'import torch, numpy') | Out-Null
        Fail 'PyTorch was installed but cannot be loaded. The message above says why.'
    }
    Set-Content -LiteralPath (Get-DoneMarker 'packages') -Value 'ok'
}

function Get-DllImports([string]$Path) {
    $output = Get-NativeOutput (Join-Path $GccBin 'objdump.exe') @('-p', $Path)
    if ($null -eq $output) { return @() }
    return @($output -split "`r?`n" | ForEach-Object { if ($_ -match 'DLL Name:\s*(\S+)') { $Matches[1] } })
}

function Copy-GameDlls {
    $sources = @((Join-Path $Deps 'sdl\bin'), $GccBin)
    $pending = New-Object System.Collections.Queue
    $pending.Enqueue((Join-Path $Root 'game.exe'))
    $copied = @{}
    while ($pending.Count -gt 0) {
        foreach ($name in (Get-DllImports $pending.Dequeue())) {
            if ($copied.ContainsKey($name.ToLowerInvariant())) { continue }
            foreach ($folder in $sources) {
                $candidate = Join-Path $folder $name
                if (Test-Path -LiteralPath $candidate) {
                    Copy-Item -LiteralPath $candidate -Destination $Root -Force
                    $copied[$name.ToLowerInvariant()] = $true
                    $pending.Enqueue($candidate)
                    break
                }
            }
        }
    }
    foreach ($required in @('SDL2.dll', 'SDL2_ttf.dll', 'SDL2_image.dll', 'SDL2_mixer.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $Root $required))) { Fail "$required was not copied next to game.exe." }
    }
}

function Invoke-Build {
    $failed = @(Remove-BuiltFiles)
    if ($failed.Count -gt 0) { Fail "could not delete old build files ($($failed -join ', ')). Close the game and run install.bat again." }
    $savedPath = $env:PATH
    $env:PATH = "$GccBin;$env:SystemRoot\System32;$env:SystemRoot"
    try {
        $jobs = [Math]::Max(1, [int]$env:NUMBER_OF_PROCESSORS)
        $code = Invoke-Native (Join-Path $GccBin 'mingw32-make.exe') @('release', 'OS=Windows_NT', "-j$jobs", "SDLFLAGS=$SdlFlags")
    } finally {
        $env:PATH = $savedPath
    }
    if ($code -ne 0 -or -not (Test-Path -LiteralPath 'game.exe')) { Fail 'compiling the game failed. Read the messages above.' }
    Copy-GameDlls
}

foreach ($name in @('PYTHONHOME', 'PYTHONPATH', 'PIP_TARGET', 'PIP_PREFIX', 'PIP_USER', 'PIP_REQUIRE_VIRTUALENV', 'PIP_INDEX_URL', 'PIP_CONFIG_FILE')) {
    Remove-Item -LiteralPath "Env:$name" -ErrorAction SilentlyContinue
}
$env:PIP_CONFIG_FILE = 'nul'

if (Test-SmartAppControlOn) {
    Fail "Smart App Control is on. It blocks the compiler and any game you compile yourself, so building from source cannot work. Nothing was installed.`n`n  To play, use the prebuilt FuryOfTheSmall-Setup.exe instead.`n  To build from source, turn it off: Start > Windows Security > App & browser control > Smart App Control settings > Off, then run install.bat again."
}
if (-not [Environment]::Is64BitOperatingSystem) { Fail 'the game needs 64-bit Windows.' }
if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { Warn 'ARM Windows detected. The compiler and Python run through x64 emulation and may be slow.' }
if (-not (Test-Path -LiteralPath $Tar) -or -not (Test-Path -LiteralPath $Robocopy)) { Fail 'this Windows is too old: tar.exe is missing. Windows 10 version 1803 or newer is needed.' }
if ($Root -like '*OneDrive*') { Warn 'the project is inside OneDrive, which will try to sync about 2 GB of tools. A folder such as C:\Games\cgame is better.' }
if (-not (Test-Path -LiteralPath 'checkpoints\latest.pt')) { Fail 'checkpoints\latest.pt is missing; the AI cannot play without it.' }
if (-not (Test-Path -LiteralPath 'checkpoints\flex_constants.json')) { Warn 'checkpoints\flex_constants.json is missing, the AI will use default formation constants.' }
if (Test-GameRunning) { Fail 'the game is running. Close it and run install.bat again.' }

$missing = @($Components | Where-Object { -not (Test-ComponentReady $_) })
$needsPackages = -not (Test-PackagesReady)
$needsWork = $missing.Count -gt 0 -or $needsPackages
$needsLongPaths = $needsWork -and $Root.Length -gt $LongPathLimit -and -not (Test-LongPaths)

$freeGB = $null
try { $freeGB = [Math]::Round((New-Object System.IO.DriveInfo ([System.IO.Path]::GetPathRoot($Root))).AvailableFreeSpace / 1GB, 1) } catch { $freeGB = $null }
if ($needsWork -and $null -ne $freeGB -and $freeGB -lt $RequiredFreeGB) {
    Fail "only $freeGB GB free on this drive. The installer needs about $RequiredFreeGB GB while it works (about 2 GB stay used afterwards)."
}

Write-Host "`nEverything goes into the deps folder inside this project:" -ForegroundColor Yellow
Write-Host "  $Deps"
foreach ($component in $missing) {
    $mb = ($component.Archives | Measure-Object -Property MB -Sum).Sum
    Write-Host "  - $($component.Label), $mb MB download"
}
if ($needsPackages) { Write-Host '  - numpy and PyTorch (CPU) for the game AI, about 200 MB download' }
Write-Host '  - then compile game.exe in this folder'
Write-Host "`nNothing is installed on the rest of the computer: no Python, no compiler, no registry or PATH changes."
Write-Host 'Any Python you already have is not used and not touched.'
if ($needsLongPaths) { Write-Host "`nThe one exception: the folder path is long ($($Root.Length) characters), so Windows long path support must be turned on (asks for administrator permission). uninstall.bat turns it back off." -ForegroundColor Yellow }

if (-not (Confirm-Choice 'Continue?' $true)) {
    Write-Host "`nCancelled. Nothing was installed."
    Exit-Script 0
}

if (-not (Test-Path -LiteralPath $Downloads)) { [void](New-Item -ItemType Directory -Path $Downloads -Force) }

if ($needsLongPaths) {
    Say 'turning on Windows long path support'
    if (-not (Set-LongPathsElevated 1)) {
        Fail 'long path support is still off. Either accept the administrator prompt, or move the project to a short folder such as C:\Games\cgame and run install.bat again.'
    }
    Set-Content -LiteralPath $LongPathMarker -Value 'ok'
}

foreach ($component in $Components) { Install-Component $component }
Install-PythonPackages
if (Test-Path -LiteralPath $Downloads) { [void](Remove-Tree $Downloads) }

Say 'compiling the game'
Invoke-Build

Say 'done. Start the game by double-clicking game.exe in this folder. To remove it and everything this installed, double-click install\uninstall.bat.'
Exit-Script 0

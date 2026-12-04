#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "$(readlink -f "$0")")/common.sh"

BUILD="$WORK/windows"
SOURCE="$BUILD/src"
STAGE="$BUILD/FuryOfTheSmall"
SYSROOT="$BUILD/sysroot"
TOOLS="$BUILD/tools"
INNO_IMAGE="fury-of-the-small-inno:1"

for tool in docker curl tar unzip python3; do
    command -v "$tool" >/dev/null 2>&1 || fail "$tool is needed to build the Windows installer"
done

LLVM_MINGW="$(fetch llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64.tar.xz \
    https://github.com/mstorsjo/llvm-mingw/releases/download/20261202/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64.tar.xz \
    a6e2251b0e80035795726afe6b8f5be7c095826ff28434188ce18c4b82f0802b)"
PYTHON_ARCHIVE="$(fetch cpython-3.12.16-windows.tar.gz \
    'https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.12.16%2B20261201-x86_64-pc-windows-msvc-install_only.tar.gz' \
    67d952ecde2c1e0b8d1ccc2912944e44399a7b6d67e5d23184d63c8ae6e8f4fa)"
INNO_SETUP="$(fetch innosetup-6.7.4.exe \
    https://github.com/jrsoftware/issrc/releases/download/is-6_7_4/innosetup-6.7.4.exe \
    a549929319f9120716677c685535ca4671e4b937b5fdc87e2585f32d8eb30e8c)"
SDL_ARCHIVES=(
    "$(fetch SDL2-devel-2.32.10-mingw.zip https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-mingw.zip f15cff5fca62ec9381a016ef1d42a95c638cd72d2f226ba5781c76fe43dbd1ac)"
    "$(fetch SDL2_ttf-devel-2.24.0-mingw.zip https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.24.0/SDL2_ttf-devel-2.24.0-mingw.zip d8eb57fca09f3cde022e009d55b6abdba3dbd545bd71390d13fcbe2f11909cb7)"
    "$(fetch SDL2_image-devel-2.8.12-mingw.zip https://github.com/libsdl-org/SDL_image/releases/download/release-2.8.12/SDL2_image-devel-2.8.12-mingw.zip 16e3ff8a6cefcdd43e814d8578c388e8faecff1758f29e1a4df2d23c12e417bb)"
    "$(fetch SDL2_mixer-devel-2.8.2-mingw.zip https://github.com/libsdl-org/SDL_mixer/releases/download/release-2.8.2/SDL2_mixer-devel-2.8.2-mingw.zip b09f5541f328fd49b420c866b2a4e79b653b4fa4e9d7270674eb10d21730c7b8)"
)

COMPILER="$TOOLS/llvm-mingw"
if [ ! -x "$COMPILER/bin/x86_64-w64-mingw32-gcc" ]; then
    say "unpacking the Windows cross compiler"
    rm -rf "$COMPILER" && mkdir -p "$COMPILER"
    tar -xJf "$LLVM_MINGW" -C "$COMPILER" --strip-components=1
fi

say "preparing SDL2 for Windows"
rm -rf "$SYSROOT" "$BUILD/sdl" && mkdir -p "$SYSROOT" "$BUILD/sdl"
for archive in "${SDL_ARCHIVES[@]}"; do unzip -q -o "$archive" -d "$BUILD/sdl"; done
for folder in "$BUILD"/sdl/*/x86_64-w64-mingw32; do cp -r "$folder"/. "$SYSROOT"/; done

say "compiling game.exe"
copy_source "$SOURCE"
mkdir -p "$TOOLS/shim"
ln -sf "$COMPILER/bin/x86_64-w64-mingw32-windres" "$TOOLS/shim/windres"
SDLFLAGS="-I$SYSROOT/include -I$SYSROOT/include/SDL2 -Dmain=SDL_main -L$SYSROOT/lib -lSDL2_ttf -lSDL2_image -lSDL2_mixer -lmingw32 -lSDL2main -lSDL2 -mwindows -Wno-unused-command-line-argument"
PATH="$COMPILER/bin:$TOOLS/shim:$PATH" make -C "$SOURCE" release OS=Windows_NT CC=x86_64-w64-mingw32-gcc "SDLFLAGS=$SDLFLAGS" -j"$(nproc)" >&2
[ -f "$SOURCE/game.exe" ] || fail "game.exe was not produced"

say "staging the game"
rm -rf "$STAGE" && mkdir -p "$STAGE/deps"
cp "$SOURCE/game.exe" "$STAGE/"
cp "$SYSROOT"/bin/SDL2*.dll "$COMPILER/x86_64-w64-mingw32/bin/libwinpthread-1.dll" "$STAGE/"
stage_game_data "$SOURCE" "$STAGE"
missing="$("$COMPILER/bin/llvm-objdump" -p "$STAGE/game.exe" | awk '/DLL Name/ {print $3}' |
    grep -viE '^(kernel32|shell32|user32|gdi32|advapi32|api-ms-win-.*)\.dll$' |
    while read -r dll; do [ -f "$STAGE/$dll" ] || echo "$dll"; done)"
[ -z "$missing" ] || fail "game.exe needs DLLs that are not staged: $missing"

say "adding the portable Python with numpy and PyTorch"
tar -xzf "$PYTHON_ARCHIVE" -C "$STAGE/deps"
[ -f "$STAGE/deps/python/python.exe" ] || fail "the portable Python archive did not contain python/python.exe"
SITE="$STAGE/deps/python/Lib/site-packages"
PIP_WINDOWS=(python3 -m pip install --quiet --disable-pip-version-check --no-cache-dir --upgrade
    --target "$SITE" --platform win_amd64 --python-version 3.12 --implementation cp --only-binary=:all:)
"${PIP_WINDOWS[@]}" "numpy>=1.24" >&2
"${PIP_WINDOWS[@]}" torch --index-url "$TORCH_INDEX" --extra-index-url https://pypi.org/simple >&2
[ -d "$SITE/torch" ] && [ -d "$SITE/numpy" ] || fail "numpy or torch did not install"
RUNTIME="$(mktemp -d)"
python3 -m pip download --quiet --disable-pip-version-check --no-deps --platform win_amd64 --python-version 3.12 \
    --implementation cp --only-binary=:all: -d "$RUNTIME" msvc-runtime >&2
unzip -q -o "$RUNTIME"/msvc_runtime-*.whl -d "$RUNTIME/wheel"
cp "$RUNTIME"/wheel/msvc_runtime-*.data/data/*.dll "$STAGE/deps/python/"
rm -rf "$RUNTIME"
[ -f "$STAGE/deps/python/msvcp140.dll" ] || fail "the Visual C++ runtime DLLs were not placed next to python.exe"
find "$STAGE/deps/python" -name '__pycache__' -type d -prune -exec rm -rf {} +
rm -rf "$SITE/bin"

say "preparing the Inno Setup container (Wine with 32-bit support)"
docker build -q -t "$INNO_IMAGE" -f "$ROOT/packaging/inno.Dockerfile" "$ROOT/packaging" >&2

say "building the installer (compressing about 800 MB, this takes a few minutes)"
rm -f "$DIST/FuryOfTheSmall-Setup.exe"
docker run --rm -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -e VERSION="$VERSION" \
    -v "$STAGE":/stage:ro -v "$DIST":/dist -v "$ROOT":/repo:ro -v "$INNO_SETUP":/innosetup.exe:ro \
    "$INNO_IMAGE" bash -euo pipefail -c '
    xvfb-run -a wine /innosetup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- "/DIR=C:\\InnoSetup6" >/dev/null 2>&1 || true
    [ -f /wine/drive_c/InnoSetup6/ISCC.exe ] || { echo "Inno Setup did not install" >&2; exit 1; }
    xvfb-run -a wine "C:\\InnoSetup6\\ISCC.exe" /Q "/DSourceDir=Z:\\stage" "/DOutputDir=Z:\\dist" "/DAppVersion=$VERSION" "Z:\\repo\\packaging\\installer.iss"
    chown "$HOST_UID:$HOST_GID" /dist/FuryOfTheSmall-Setup.exe
' >&2
[ -f "$DIST/FuryOfTheSmall-Setup.exe" ] || fail "Inno Setup did not produce the installer"

say "done: $DIST/FuryOfTheSmall-Setup.exe ($(du -h "$DIST/FuryOfTheSmall-Setup.exe" | cut -f1))"

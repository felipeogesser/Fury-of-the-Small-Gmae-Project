#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")/.."

ARCH_NAME="$(uname -m)"
APPDIR="build/AppDir"
OUTPUT="dist/FuryOfTheSmall-$ARCH_NAME.AppImage"
VENV=".venv-package"
PYTHON="$VENV/bin/python"
TORCH_INDEX="https://download.pytorch.org/whl/cpu"
APPIMAGETOOL="build/tools/appimagetool-$ARCH_NAME.AppImage"
APPIMAGETOOL_URL="https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH_NAME.AppImage"
SYSTEM_EXACT='^(ld-linux[^/]*|libc|libm|libmvec|libdl|librt|libpthread|libresolv|libgcc_s|libstdc\+\+|libasound|libdbus-1|libsystemd|libudev|libcap|libgcrypt|libgpg-error|libz|liblzma|libzstd|liblz4|libffi|libselinux|libmount|libblkid|libuuid|libdrm|libgbm|libjack|libEGL|libOpenGL|libdecor-0)\.so'
SYSTEM_PREFIX='^(libX|libxcb|libxkbcommon|libwayland|libGL|libpulse|libpipewire|libpcre)'

for file in checkpoints/latest.pt checkpoints/flex_constants.json tutorial.csv tutorial.json inventory.json packaging/icon.png; do
    [ -f "$file" ] || { echo "error: $file is missing" >&2; exit 1; }
done

if [ ! -x "$PYTHON" ]; then
    python3 -m venv "$VENV"
    "$PYTHON" -m pip install --upgrade pip
    "$PYTHON" -m pip install "numpy>=1.24" pyinstaller
    "$PYTHON" -m pip install torch --index-url "$TORCH_INDEX"
fi

if [ ! -x "$APPIMAGETOOL" ]; then
    mkdir -p "$(dirname "$APPIMAGETOOL")"
    curl -fL -o "$APPIMAGETOOL" "$APPIMAGETOOL_URL"
    chmod +x "$APPIMAGETOOL"
fi

rm -rf "$APPDIR" build/agent "$OUTPUT"
mkdir -p "$APPDIR/checkpoints" "$APPDIR/lib" dist

make clean
make release -j"$(nproc)" ARCH="-mtune=generic" "EXTRA_LDFLAGS=-Wl,--disable-new-dtags,-rpath,'\$\$ORIGIN/lib'"
readelf -d game | grep -q 'RPATH.*\$ORIGIN/lib' || { echo "error: game was linked without the bundled library path" >&2; exit 1; }
cp game "$APPDIR/"
make clean

ldd "$APPDIR/game" | awk '$3 ~ /^\// {print $3}' | while read -r library; do
    name="$(basename "$library")"
    if printf '%s\n' "$name" | grep -Eq "$SYSTEM_EXACT|$SYSTEM_PREFIX"; then continue; fi
    cp -L "$library" "$APPDIR/lib/"
done

"$PYTHON" -m PyInstaller --noconfirm --clean --onedir \
    --name agent --paths "$PWD/python" \
    --distpath build/agent/dist --workpath build/agent/work --specpath build/agent \
    python/agent.py
mv build/agent/dist/agent "$APPDIR/ai"

cp -r assets "$APPDIR/"
rm -f "$APPDIR/assets/sounds/SwordBattle_BW.54354.wav" "$APPDIR/assets/sounds/u_l5xum8z250-losing-horn-313723.mp3"
cp checkpoints/latest.pt checkpoints/flex_constants.json "$APPDIR/checkpoints/"
cp tutorial.csv tutorial.json inventory.json "$APPDIR/"

cp packaging/icon.png "$APPDIR/fury-of-the-small.png"
ln -s fury-of-the-small.png "$APPDIR/.DirIcon"
ln -s game "$APPDIR/AppRun"
cat > "$APPDIR/fury-of-the-small.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Fury of the Small
Exec=game
Icon=fury-of-the-small
Categories=Game;StrategyGame;
Terminal=false
EOF

ARCH="$ARCH_NAME" "$APPIMAGETOOL" --appimage-extract-and-run --no-appstream "$APPDIR" "$OUTPUT"
chmod +x "$OUTPUT"

echo "packaged $OUTPUT"
echo "runs on distributions with glibc $(ldd --version | head -1 | grep -oE '[0-9]+\.[0-9]+$') or newer"

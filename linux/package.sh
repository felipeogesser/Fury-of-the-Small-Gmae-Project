#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")/.."

NAME="FuryOfTheSmall"
STAGE="dist/$NAME"
ARCHIVE="dist/$NAME-linux-$(uname -m).tar.gz"
VENV=".venv-package"
PYTHON="$VENV/bin/python"
TORCH_INDEX="https://download.pytorch.org/whl/cpu"
SYSTEM_EXACT='^(ld-linux[^/]*|libc|libm|libmvec|libdl|librt|libpthread|libresolv|libgcc_s|libstdc\+\+|libasound|libdbus-1|libsystemd|libudev|libcap|libgcrypt|libgpg-error|libz|liblzma|libzstd|liblz4|libffi|libselinux|libmount|libblkid|libuuid|libdrm|libgbm|libjack|libEGL|libOpenGL|libdecor-0)\.so'
SYSTEM_PREFIX='^(libX|libxcb|libxkbcommon|libwayland|libGL|libpulse|libpipewire|libpcre)'

for file in checkpoints/latest.pt checkpoints/flex_constants.json tutorial.csv tutorial.json inventory.json; do
    [ -f "$file" ] || { echo "error: $file is missing" >&2; exit 1; }
done

if [ ! -x "$PYTHON" ]; then
    python3 -m venv "$VENV"
    "$PYTHON" -m pip install --upgrade pip
    "$PYTHON" -m pip install "numpy>=1.24" pyinstaller
    "$PYTHON" -m pip install torch --index-url "$TORCH_INDEX"
fi

rm -rf "$STAGE" build/agent "$ARCHIVE"
mkdir -p "$STAGE/checkpoints" "$STAGE/lib"

make clean
make release -j"$(nproc)" ARCH="-mtune=generic" "EXTRA_LDFLAGS=-Wl,--disable-new-dtags,-rpath,'\$\$ORIGIN/lib'"
readelf -d game | grep -q 'RPATH.*\$ORIGIN/lib' || { echo "error: game was linked without the bundled library path" >&2; exit 1; }
cp game "$STAGE/"
make clean

ldd "$STAGE/game" | awk '$3 ~ /^\// {print $3}' | while read -r library; do
    name="$(basename "$library")"
    if printf '%s\n' "$name" | grep -Eq "$SYSTEM_EXACT|$SYSTEM_PREFIX"; then continue; fi
    cp -L "$library" "$STAGE/lib/"
done

"$PYTHON" -m PyInstaller --noconfirm --clean --onedir \
    --name agent --paths "$PWD/python" \
    --distpath build/agent/dist --workpath build/agent/work --specpath build/agent \
    python/agent.py
mv build/agent/dist/agent "$STAGE/ai"

cp -r assets "$STAGE/"
rm -f "$STAGE/assets/sounds/SwordBattle_BW.54354.wav" "$STAGE/assets/sounds/u_l5xum8z250-losing-horn-313723.mp3"
cp checkpoints/latest.pt checkpoints/flex_constants.json "$STAGE/checkpoints/"
cp tutorial.csv tutorial.json inventory.json "$STAGE/"

tar -C dist -czf "$ARCHIVE" "$NAME"

echo "packaged $ARCHIVE"
echo "needs glibc $(ldd --version | head -1 | grep -oE '[0-9]+\.[0-9]+$') or newer on the player's machine"

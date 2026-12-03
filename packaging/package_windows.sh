#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

STAGE="build/FuryOfTheSmall"
VENV=".venv-package"
PYTHON="$VENV/Scripts/python.exe"
TORCH_INDEX="https://download.pytorch.org/whl/cpu"
VERSION="$(git describe --tags --always 2>/dev/null || echo 1.0.0)"

if [ "${MSYSTEM:-}" != "UCRT64" ]; then
    echo "error: run this from the MSYS2 UCRT64 terminal" >&2
    exit 1
fi

for file in checkpoints/latest.pt checkpoints/flex_constants.json tutorial.csv tutorial.json inventory.json windows/icon.ico; do
    [ -f "$file" ] || { echo "error: $file is missing" >&2; exit 1; }
done

find_iscc() {
    local candidate
    for candidate in \
        "${LOCALAPPDATA:-}/Programs/Inno Setup 6/ISCC.exe" \
        "${PROGRAMFILES:-}/Inno Setup 6/ISCC.exe" \
        "${PROGRAMFILES:-} (x86)/Inno Setup 6/ISCC.exe" \
        "/c/Program Files (x86)/Inno Setup 6/ISCC.exe" \
        "/c/Program Files/Inno Setup 6/ISCC.exe"; do
        candidate="$(cygpath -u "$candidate" 2>/dev/null || echo "$candidate")"
        [ -f "$candidate" ] && { echo "$candidate"; return 0; }
    done
    return 1
}

ISCC="$(find_iscc || true)"
if [ -z "$ISCC" ]; then
    winget.exe install --id JRSoftware.InnoSetup -e --silent --accept-source-agreements --accept-package-agreements || true
    ISCC="$(find_iscc || true)"
    [ -n "$ISCC" ] || { echo "error: Inno Setup 6 not found. Install it from https://jrsoftware.org/isdl.php" >&2; exit 1; }
fi

if [ ! -x "$PYTHON" ]; then
    py -3.12 -m venv "$VENV"
    "$PYTHON" -m pip install --upgrade pip
    "$PYTHON" -m pip install "numpy>=1.24" pyinstaller
    "$PYTHON" -m pip install torch --index-url "$TORCH_INDEX"
fi

rm -rf "$STAGE" build/agent dist/FuryOfTheSmall-Setup.exe
mkdir -p "$STAGE/checkpoints" dist

make clean
make release -j"$(nproc)"

"$PYTHON" -m PyInstaller --noconfirm --clean --onedir --noconsole \
    --name agent --paths "$(cygpath -w "$PWD/python")" \
    --distpath build/agent/dist --workpath build/agent/work --specpath build/agent \
    python/agent.py
mv build/agent/dist/agent "$STAGE/ai"

cp game.exe "$STAGE/"
ldd game.exe | awk '/\/ucrt64\// {print $3}' | sort -u | xargs -r cp -t "$STAGE/"

cp -r assets "$STAGE/"
rm -f "$STAGE/assets/sounds/SwordBattle_BW.54354.wav" "$STAGE/assets/sounds/u_l5xum8z250-losing-horn-313723.mp3"
cp checkpoints/latest.pt checkpoints/flex_constants.json "$STAGE/checkpoints/"
cp tutorial.csv tutorial.json inventory.json "$STAGE/"

MSYS2_ARG_CONV_EXCL='*' "$ISCC" /Q \
    "/DSourceDir=$(cygpath -w "$PWD/$STAGE")" \
    "/DOutputDir=$(cygpath -w "$PWD/dist")" \
    "/DAppVersion=$VERSION" \
    "$(cygpath -w "$PWD/packaging/installer.iss")"

echo "packaged dist/FuryOfTheSmall-Setup.exe"

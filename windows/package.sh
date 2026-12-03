#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

NAME="FuryOfTheSmall"
STAGE="dist/$NAME"
ARCHIVE="dist/$NAME-windows-x64.zip"
VENV=".venv-package"
PYTHON="$VENV/Scripts/python.exe"
TORCH_INDEX="https://download.pytorch.org/whl/cpu"

if [ "${MSYSTEM:-}" != "UCRT64" ]; then
    echo "error: run this from the MSYS2 UCRT64 terminal" >&2
    exit 1
fi

for file in checkpoints/latest.pt checkpoints/flex_constants.json tutorial.csv tutorial.json inventory.json; do
    [ -f "$file" ] || { echo "error: $file is missing" >&2; exit 1; }
done

if [ ! -x "$PYTHON" ]; then
    py -3.12 -m venv "$VENV"
    "$PYTHON" -m pip install --upgrade pip
    "$PYTHON" -m pip install "numpy>=1.24" pyinstaller
    "$PYTHON" -m pip install torch --index-url "$TORCH_INDEX"
fi

rm -rf "$STAGE" build/agent "$ARCHIVE"
mkdir -p "$STAGE/checkpoints"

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

(cd dist && powershell.exe -NoProfile -Command "Compress-Archive -Path '$NAME' -DestinationPath '$(basename "$ARCHIVE")'")

echo "packaged $ARCHIVE"

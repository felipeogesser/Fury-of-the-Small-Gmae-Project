#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

NAME="FuryOfTheSmall"
STAGE="dist/$NAME"
PYTHON="${AGENT_PYTHON:-.venv/Scripts/python.exe}"

rm -rf "$STAGE" build/agent
mkdir -p "$STAGE"

make release

"$PYTHON" -m PyInstaller --noconfirm --clean --onedir --noconsole \
    --name agent --paths "$(cygpath -w "$PWD/python")" \
    --distpath build/agent/dist --workpath build/agent/work --specpath build/agent \
    python/agent.py
mv build/agent/dist/agent "$STAGE/ai"

cp game.exe "$STAGE/"
ldd game.exe | awk '/ucrt64/ {print $3}' | sort -u | xargs -r cp -t "$STAGE/"

cp -r assets "$STAGE/"
rm -f "$STAGE/assets/sounds/SwordBattle_BW.54354.wav" "$STAGE/assets/sounds/u_l5xum8z250-losing-horn-313723.mp3"
mkdir -p "$STAGE/checkpoints"
cp checkpoints/latest.pt "$STAGE/checkpoints/"
cp tutorial.csv tutorial.json inventory.json "$STAGE/"

rm -f "dist/$NAME.zip"
(cd dist && powershell.exe -NoProfile -Command "Compress-Archive -Path '$NAME' -DestinationPath '$NAME.zip'")

echo "packaged dist/$NAME.zip"

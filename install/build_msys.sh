#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

PACKAGES="$(tr -d '\r' < install/msys_packages.txt)"

if [ "${MSYSTEM:-}" != "UCRT64" ]; then
    echo "error: this script must run in the MSYS2 UCRT64 environment" >&2
    exit 1
fi

bash install/pacman_quiet.sh -S --needed $PACKAGES

pkg-config --exists sdl2 SDL2_ttf SDL2_image SDL2_mixer || { echo "error: SDL2 packages not found by pkg-config" >&2; exit 1; }

make release -j"$(nproc)"

ldd game.exe | awk '/\/ucrt64\// {print $3}' | sort -u | xargs -r cp -u -t .

#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "$(readlink -f "$0")")/common.sh"

BUILD="$WORK/linux"
SOURCE="$BUILD/src"
APPDIR="$BUILD/AppDir"
IMAGE="ubuntu:22.04"
OUTPUT="$DIST/FuryOfTheSmall-x86_64.AppImage"

for tool in docker curl tar; do
    command -v "$tool" >/dev/null 2>&1 || fail "$tool is needed to build the Linux AppImage"
done

PYTHON_ARCHIVE="$(fetch cpython-3.12.16-linux.tar.gz \
    'https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.12.16%2B20261201-x86_64-unknown-linux-gnu-install_only.tar.gz' \
    ed82eead6b80ced86c75b6c7ecaa204e2dc4cb5b780eea0475f68414595afe55)"
APPIMAGETOOL="$(fetch appimagetool-1.9.1-x86_64.AppImage \
    https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
    ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0)"
MIXER_SOURCE="$(fetch SDL2_mixer-2.8.2.tar.gz \
    https://github.com/libsdl-org/SDL_mixer/releases/download/release-2.8.2/SDL2_mixer-2.8.2.tar.gz \
    938dff531d00ace2296557a6599abe6f34599e2f34f0a4a08a397e2ccac8b8f7)"
chmod +x "$APPIMAGETOOL"

say "compiling the game inside $IMAGE, so it runs on distributions from 2022 onwards"
copy_source "$SOURCE"
rm -rf "$BUILD/lib"
docker run --rm -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -v "$BUILD":/work -v "$MIXER_SOURCE":/mixer.tar.gz:ro -w /work/src "$IMAGE" bash -euo pipefail -c '
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends build-essential pkg-config cmake libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev >/dev/null
    mkdir -p /tmp/mixer && tar -xzf /mixer.tar.gz -C /tmp/mixer --strip-components=1
    cmake -S /tmp/mixer -B /tmp/mixer/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/mixer -DCMAKE_INSTALL_LIBDIR=lib \
        -DSDL2MIXER_SAMPLES=OFF -DSDL2MIXER_OPUS=OFF -DSDL2MIXER_MOD=OFF -DSDL2MIXER_MIDI=OFF -DSDL2MIXER_WAVPACK=OFF -DSDL2MIXER_GME=OFF \
        -DSDL2MIXER_MP3=ON -DSDL2MIXER_MP3_MINIMP3=ON -DSDL2MIXER_VORBIS=STB -DSDL2MIXER_FLAC=ON -DSDL2MIXER_FLAC_DRFLAC=ON -DSDL2MIXER_FLAC_LIBFLAC=OFF >/dev/null
    cmake --build /tmp/mixer/build -j"$(nproc)" >/dev/null
    cmake --install /tmp/mixer/build >/dev/null
    cp /opt/mixer/include/SDL2/SDL_mixer.h /usr/include/SDL2/
    export PKG_CONFIG_PATH=/opt/mixer/lib/pkgconfig
    pkg-config --modversion SDL2_mixer
    make release -j"$(nproc)" ARCH="-mtune=generic" "EXTRA_LDFLAGS=-Wl,--disable-new-dtags,-rpath,'"'"'\$\$ORIGIN/lib'"'"'"
    mkdir -p /work/lib
    exact="^(ld-linux[^/]*|libc|libm|libmvec|libdl|librt|libpthread|libresolv|libgcc_s|libstdc\+\+|libasound|libdbus-1|libsystemd|libudev|libcap|libgcrypt|libgpg-error|libz|liblzma|libzstd|liblz4|libffi|libselinux|libmount|libblkid|libuuid|libdrm|libgbm|libjack|libEGL|libOpenGL|libdecor-0)\.so"
    prefix="^(libX|libxcb|libxkbcommon|libwayland|libGL|libpulse|libpipewire|libpcre2)"
    LD_LIBRARY_PATH=/opt/mixer/lib ldd game | awk "\$3 ~ /^\// {print \$3}" | while read -r library; do
        basename "$library" | grep -Eq "$exact|$prefix" || cp -L "$library" /work/lib/
    done
    chown -R "$HOST_UID:$HOST_GID" /work/src /work/lib
' >&2
[ -x "$SOURCE/game" ] || fail "the game was not compiled"
[ -f "$BUILD/lib/libSDL2_mixer-2.0.so.0" ] || fail "the bundled SDL2_mixer is missing"
readelf -d "$SOURCE/game" | grep -q 'RPATH.*\$ORIGIN/lib' || fail "the game was linked without the bundled library path"

say "assembling the AppImage folder"
rm -rf "$APPDIR" && mkdir -p "$APPDIR/ai"
cp "$SOURCE/game" "$APPDIR/"
cp -r "$BUILD/lib" "$APPDIR/lib"
stage_game_data "$SOURCE" "$APPDIR"

say "adding the portable Python with numpy and PyTorch"
tar -xzf "$PYTHON_ARCHIVE" -C "$APPDIR/ai"
"$APPDIR/ai/python/bin/python3" -m pip install --quiet --disable-pip-version-check --no-cache-dir --no-warn-script-location "numpy>=1.24" >&2
"$APPDIR/ai/python/bin/python3" -m pip install --quiet --disable-pip-version-check --no-cache-dir --no-warn-script-location torch --index-url "$TORCH_INDEX" --extra-index-url https://pypi.org/simple >&2
"$APPDIR/ai/python/bin/python3" -E -s -c "import torch, numpy" || fail "the bundled Python cannot import torch and numpy"
find "$APPDIR/ai/python" -name '__pycache__' -type d -prune -exec rm -rf {} +
"$APPDIR/ai/python/bin/python3" -E -s -m compileall -q "$APPDIR/ai/python/lib" "$APPDIR/python" >/dev/null || true

cat > "$APPDIR/ai/agent" <<'EOF'
#!/bin/sh
here="$(dirname "$(readlink -f "$0")")"
exec "$here/python/bin/python3" -E -s -B "$here/../python/agent.py" "$@"
EOF
chmod +x "$APPDIR/ai/agent"

cp "$ROOT/packaging/icon.png" "$APPDIR/fury-of-the-small.png"
ln -s fury-of-the-small.png "$APPDIR/.DirIcon"
ln -s game "$APPDIR/AppRun"
cat > "$APPDIR/fury-of-the-small.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Fury of the Small
Exec=game
Icon=fury-of-the-small
Categories=Game;StrategyGame;
Terminal=false
EOF

say "packing the AppImage"
rm -f "$OUTPUT"
ARCH=x86_64 "$APPIMAGETOOL" --appimage-extract-and-run --no-appstream "$APPDIR" "$OUTPUT" >&2
chmod +x "$OUTPUT"

say "done: $OUTPUT ($(du -h "$OUTPUT" | cut -f1))"

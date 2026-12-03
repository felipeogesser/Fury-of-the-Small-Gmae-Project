#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")/.."

VENV=".venv"
TORCH_INDEX="https://download.pytorch.org/whl/cpu"
PYTHON_CANDIDATES="python3.12 python3.13 python3.11 python3.10 python3.14 python3"
PKG_CONFIG_MODULES="sdl2 SDL2_ttf SDL2_image SDL2_mixer"
ASSUME_YES=false

for argument in "$@"; do
    case "$argument" in
        -y|--yes) ASSUME_YES=true ;;
        *) printf 'usage: %s [-y|--yes]\n' "$0" >&2; exit 2 ;;
    esac
done

say() { printf '\n\033[1;33m==> %s\033[0m\n' "$*"; }
fail() { printf '\n\033[1;31merror: %s\033[0m\n' "$*" >&2; exit 1; }

if [ "$(uname -s)" != "Linux" ]; then
    fail "this script is for Linux. On Windows run install\\install.bat instead."
fi

if [ "$(id -u)" -eq 0 ] && [ -n "${SUDO_USER:-}" ]; then
    fail "do not run this script with sudo. Run ./install.sh as your normal user; it asks for your password only when it needs to install packages."
fi

SUDO=""
if [ "$(id -u)" -ne 0 ]; then
    if command -v sudo >/dev/null 2>&1; then
        SUDO="sudo"
    elif command -v doas >/dev/null 2>&1; then
        SUDO="doas"
    fi
fi

have_build_tools() {
    command -v gcc >/dev/null 2>&1 &&
    command -v make >/dev/null 2>&1 &&
    command -v pkg-config >/dev/null 2>&1 &&
    pkg-config --exists $PKG_CONFIG_MODULES
}

have_python_venv() {
    for candidate in $PYTHON_CANDIDATES; do
        command -v "$candidate" >/dev/null 2>&1 || continue
        "$candidate" -c "import venv, ensurepip" >/dev/null 2>&1 && return 0
    done
    return 1
}

install_system_packages() {
    local manager packages
    if command -v apt-get >/dev/null 2>&1; then
        manager="apt-get"
        packages="build-essential pkg-config libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev libsdl2-mixer-dev python3 python3-venv python3-pip"
    elif command -v dnf >/dev/null 2>&1; then
        manager="dnf"
        packages="gcc make pkgconf-pkg-config SDL2-devel SDL2_ttf-devel SDL2_image-devel SDL2_mixer-devel python3 python3-pip"
    elif command -v pacman >/dev/null 2>&1; then
        manager="pacman"
        packages="base-devel pkgconf sdl2 sdl2_ttf sdl2_image sdl2_mixer python python-pip"
    elif command -v zypper >/dev/null 2>&1; then
        manager="zypper"
        packages="gcc make pkg-config libSDL2-devel libSDL2_ttf-devel libSDL2_image-devel libSDL2_mixer-devel python3 python3-pip"
    else
        fail "unknown package manager. Install gcc, make, pkg-config, the SDL2, SDL2_ttf, SDL2_image and SDL2_mixer development packages and python3 with venv, then run this script again."
    fi

    if [ "$(id -u)" -ne 0 ] && [ -z "$SUDO" ]; then
        fail "missing packages and no sudo or doas available. Ask an administrator to install: $packages"
    fi

    say "installing system packages with $manager (you may be asked for your password)"
    case "$manager" in
        apt-get)
            $SUDO apt-get update
            $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y $packages
            ;;
        dnf)
            $SUDO dnf install -y $packages
            ;;
        pacman)
            $SUDO pacman -Sy --needed --noconfirm $packages
            ;;
        zypper)
            $SUDO zypper --non-interactive install $packages
            ;;
    esac
}

[ -f checkpoints/latest.pt ] || fail "checkpoints/latest.pt is missing; the AI cannot play without it."
[ -f checkpoints/flex_constants.json ] || say "warning: checkpoints/flex_constants.json is missing, the AI will use default formation constants"

venv_ready() {
    [ -x "$VENV/bin/python" ] && "$VENV/bin/python" -c "import torch, numpy" >/dev/null 2>&1
}

install_into_venv() {
    "$VENV/bin/python" -m pip install --upgrade pip &&
    "$VENV/bin/python" -m pip install "numpy>=1.24" &&
    { "$VENV/bin/python" -c "import torch" >/dev/null 2>&1 ||
      "$VENV/bin/python" -m pip install torch --index-url "$TORCH_INDEX"; }
}

confirm_plan() {
    local plan=()
    if ! have_build_tools || ! have_python_venv; then
        plan+=("  - system packages: gcc, make, pkg-config, SDL2, SDL2_ttf, SDL2_image, SDL2_mixer, python3 with venv (needs your password)")
    fi
    if ! venv_ready; then
        plan+=("  - numpy and PyTorch (CPU) into the $VENV folder of this project, about 200 MB")
    fi
    plan+=("  - then compile ./game in this folder")
    printf '\n\033[1;33mThis will install:\033[0m\n'
    printf '%s\n' "${plan[@]}"
    if [ "$ASSUME_YES" = true ]; then return; fi
    if [ ! -t 0 ]; then
        fail "no terminal to ask for confirmation. Run ./install/install.sh --yes to install without asking."
    fi
    printf '\nThe package manager may print its own "Proceed? [Y/n]" line. It is answered automatically with the choice you make here.\n'
    local answer
    read -r -p $'\nContinue? [Y/n] ' answer
    case "${answer,,}" in
        ""|y|yes|s|sim) ;;
        *) printf '\nCancelled. Nothing was installed.\n'; exit 0 ;;
    esac
}

confirm_plan

if have_build_tools && have_python_venv; then
    say "build tools, SDL2 and python are already installed"
else
    install_system_packages
    have_build_tools || fail "SDL2 libraries are still missing after installing packages. Check that pkg-config finds: $PKG_CONFIG_MODULES"
    have_python_venv || fail "python with venv support is still missing after installing packages."
fi

if venv_ready; then
    say "python environment in $VENV already has torch and numpy, leaving it untouched"
elif [ -x "$VENV/bin/python" ]; then
    say "completing the existing python environment in $VENV"
    install_into_venv || fail "could not install numpy and torch into $VENV. Check your internet connection, or delete $VENV and run this script again."
else
    installed=false
    for candidate in $PYTHON_CANDIDATES; do
        command -v "$candidate" >/dev/null 2>&1 || continue
        "$candidate" -c "import sys; sys.exit(0 if (3, 10) <= sys.version_info[:2] <= (3, 14) else 1)" >/dev/null 2>&1 || continue
        "$candidate" -c "import venv, ensurepip" >/dev/null 2>&1 || continue
        say "creating python environment with $($candidate --version 2>&1)"
        rm -rf "$VENV"
        "$candidate" -m venv "$VENV" || continue
        if install_into_venv; then
            installed=true
            break
        fi
        say "torch could not be installed for $($candidate --version 2>&1), trying another python"
    done
    if [ "$installed" != true ]; then
        rm -rf "$VENV"
        fail "could not set up python with torch. PyTorch needs python 3.10 to 3.14 and an internet connection."
    fi
fi

venv_ready || fail "the python environment in $VENV cannot import torch and numpy."


say "compiling the game"
make release -j"$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"
[ -x game ] || fail "compilation finished but ./game was not produced."

if grep -qi microsoft /proc/version 2>/dev/null && [ -z "${WAYLAND_DISPLAY:-}${DISPLAY:-}" ]; then
    say "warning: WSL without a display detected; the game needs WSLg (Windows 11) to open a window"
fi

say "done. Start the game with: ./game"

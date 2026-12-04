#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "$(readlink -f "$0")")/common.sh"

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

venv_ready() {
    [ -x "$VENV/bin/python" ] && "$VENV/bin/python" -c "import torch, numpy" >/dev/null 2>&1
}

install_into_venv() {
    "$VENV/bin/python" -m pip install --upgrade pip &&
    "$VENV/bin/python" -m pip install "numpy>=1.24" &&
    { "$VENV/bin/python" -c "import torch" >/dev/null 2>&1 ||
      "$VENV/bin/python" -m pip install torch --index-url "$TORCH_INDEX"; }
}

install_system_packages() {
    [ -n "$MANAGER" ] || fail "unknown package manager. Install gcc, make, pkg-config, the SDL2, SDL2_ttf, SDL2_image and SDL2_mixer development packages and python3 with venv, then run this script again."
    local missing
    missing="$(missing_subset $PACKAGES)"
    [ -n "$missing" ] || return 0
    if [ "$(id -u)" -ne 0 ] && [ -z "$SUDO" ]; then
        fail "missing packages and no sudo or doas available. Ask an administrator to install: $missing"
    fi

    say "installing system packages with $MANAGER: $missing (you may be asked for your password)"
    case "$MANAGER" in
        apt-get)
            $SUDO apt-get update
            $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y $missing
            ;;
        dnf)
            $SUDO dnf install -y $missing
            ;;
        pacman)
            $SUDO pacman -Sy --needed --noconfirm $missing 2>&1 | quiet_prompts
            ;;
        zypper)
            $SUDO zypper --non-interactive install $missing
            ;;
    esac
    record_add_packages $(installed_subset $missing)
}

[ -f checkpoints/latest.pt ] || fail "checkpoints/latest.pt is missing; the AI cannot play without it."
[ -f checkpoints/flex_constants.json ] || warn "checkpoints/flex_constants.json is missing, the AI will use default formation constants"

NEEDS_PACKAGES=false
if ! have_build_tools || ! have_python_venv; then NEEDS_PACKAGES=true; fi

printf '\n\033[1;33mThis will install:\033[0m\n'
if [ "$NEEDS_PACKAGES" = true ]; then
    if [ -n "$MANAGER" ]; then
        printf '  - system packages with %s: %s (needs your password)\n' "$MANAGER" "$(missing_subset $PACKAGES)"
    else
        printf '  - gcc, make, pkg-config, SDL2 development packages, python3 with venv\n'
    fi
fi
venv_ready || printf '  - numpy and PyTorch (CPU) into the %s folder of this project, about 200 MB\n' "$VENV"
printf '  - then compile ./game in this folder\n'
if [ -d "$VENV" ] && [ "$(record_get venv_created)" != 1 ]; then
    printf '\n\033[1;33mAlready here, used as is and never removed by uninstall.sh:\033[0m\n  - the %s folder\n' "$VENV"
fi

if [ "$ASSUME_YES" != true ]; then
    [ -t 0 ] || fail "no terminal to ask for confirmation. Run bash install/install.sh --yes to install without asking."
    read -r -p $'\nContinue? [Y/n] ' answer
    case "${answer,,}" in
        ""|y|yes|s|sim) ;;
        *) printf '\nCancelled. Nothing was installed.\n'; exit 0 ;;
    esac
fi

if [ "$NEEDS_PACKAGES" = true ]; then
    install_system_packages
    have_build_tools || fail "SDL2 libraries are still missing after installing packages. Check that pkg-config finds: $PKG_CONFIG_MODULES"
    have_python_venv || fail "python with venv support is still missing after installing packages."
else
    say "build tools, SDL2 and python are already installed"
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
        record_set venv_created 1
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
    warn "WSL without a display detected; the game needs WSLg (Windows 11) to open a window"
fi

say "done. Start the game with: $PWD/game"
printf '    To remove it: bash %s/install/uninstall.sh\n' "$PWD"

INSTALL_DIR="$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")"
cd "$INSTALL_DIR/.."

RECORD="$INSTALL_DIR/install-record"
VENV=".venv"

say() { printf '\n\033[1;33m==> %s\033[0m\n' "$*"; }
warn() { printf '\n\033[0;33mwarning: %s\033[0m\n' "$*"; }
fail() { printf '\n\033[1;31merror: %s\033[0m\n' "$*" >&2; exit 1; }

if [ "$(uname -s)" != "Linux" ]; then
    fail "this script is for Linux. On Windows use the .bat files in the install folder instead."
fi

if [ "$(id -u)" -eq 0 ] && [ -n "${SUDO_USER:-}" ]; then
    fail "do not run this script with sudo. Run it as your normal user; it asks for your password only when it needs to change system packages."
fi

SUDO=""
if [ "$(id -u)" -ne 0 ]; then
    if command -v sudo >/dev/null 2>&1; then
        SUDO="sudo"
    elif command -v doas >/dev/null 2>&1; then
        SUDO="doas"
    fi
fi

MANAGER=""
PACKAGES=""
if command -v apt-get >/dev/null 2>&1; then
    MANAGER="apt-get"
    PACKAGES="build-essential pkg-config libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev libsdl2-mixer-dev python3 python3-venv python3-pip"
elif command -v dnf >/dev/null 2>&1; then
    MANAGER="dnf"
    PACKAGES="gcc make pkgconf-pkg-config SDL2-devel SDL2_ttf-devel SDL2_image-devel SDL2_mixer-devel python3 python3-pip"
elif command -v pacman >/dev/null 2>&1; then
    MANAGER="pacman"
    PACKAGES="base-devel pkgconf sdl2 sdl2_ttf sdl2_image sdl2_mixer python python-pip"
elif command -v zypper >/dev/null 2>&1; then
    MANAGER="zypper"
    PACKAGES="gcc make pkg-config libSDL2-devel libSDL2_ttf-devel libSDL2_image-devel libSDL2_mixer-devel python3 python3-pip"
fi

package_installed() {
    case "$MANAGER" in
        apt-get) dpkg-query -W -f='${Status}' "$1" 2>/dev/null | grep -q "install ok installed" ;;
        dnf|zypper) rpm -q "$1" >/dev/null 2>&1 ;;
        pacman) pacman -Q "$1" >/dev/null 2>&1 ;;
        *) return 1 ;;
    esac
}

installed_subset() {
    local package result=""
    for package in "$@"; do
        package_installed "$package" && result="$result $package"
    done
    echo "${result# }"
}

missing_subset() {
    local package result=""
    for package in "$@"; do
        package_installed "$package" || result="$result $package"
    done
    echo "${result# }"
}

record_get() {
    [ -f "$RECORD" ] || return 0
    grep -E "^$1=" "$RECORD" | tail -1 | cut -d= -f2-
}

record_set() {
    local temporary="$RECORD.tmp"
    { [ -f "$RECORD" ] && grep -vE "^$1=" "$RECORD"; printf '%s=%s\n' "$1" "$2"; } > "$temporary" || true
    mv "$temporary" "$RECORD"
}

record_add_packages() {
    local merged
    merged="$(printf '%s\n' $(record_get packages) "$@" | awk 'NF && !seen[$0]++' | tr '\n' ' ')"
    record_set packages "${merged% }"
    record_set manager "$MANAGER"
}

quiet_prompts() {
    { grep -v --line-buffered -E '\[[Yy]/[Nn]\]' || true; }
}

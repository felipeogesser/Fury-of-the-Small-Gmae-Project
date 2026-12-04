#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "$(readlink -f "$0")")/common.sh"

SAVES="${XDG_DATA_HOME:-$HOME/.local/share}/cgame/cgame"
ASSUME_YES=false

for argument in "$@"; do
    case "$argument" in
        -y|--yes) ASSUME_YES=true ;;
        *) printf 'usage: %s [-y|--yes]\n' "$0" >&2; exit 2 ;;
    esac
done

ask() {
    local question="$1" default="$2" answer
    if [ "$ASSUME_YES" = true ]; then [ "$default" = yes ]; return; fi
    [ -t 0 ] || fail "no terminal to ask for confirmation. Run bash install/uninstall.sh --yes to uninstall without asking."
    if [ "$default" = yes ]; then read -r -p $'\n'"$question [Y/n] " answer; else read -r -p $'\n'"$question [y/N] " answer; fi
    case "${answer,,}" in
        "") [ "$default" = yes ] ;;
        y|yes|s|sim) return 0 ;;
        *) return 1 ;;
    esac
}

if pgrep -x game >/dev/null 2>&1 && [ "$(readlink -f /proc/"$(pgrep -x game | head -1)"/exe 2>/dev/null)" = "$PWD/game" ]; then
    fail "the game is running. Close it and run bash install/uninstall.sh again."
fi

RECORDED_MANAGER="$(record_get manager)"
PACKAGES_TO_REMOVE=""
PACKAGES_NEEDED_ELSEWHERE=""
if [ -n "$(record_get packages)" ] && [ "$RECORDED_MANAGER" = "$MANAGER" ]; then
    still_installed="$(installed_subset $(record_get packages))"
    PACKAGES_TO_REMOVE="$(removable_subset $still_installed)"
    for package in $still_installed; do
        case " $PACKAGES_TO_REMOVE " in *" $package "*) ;; *) PACKAGES_NEEDED_ELSEWHERE="$PACKAGES_NEEDED_ELSEWHERE $package" ;; esac
    done
    PACKAGES_NEEDED_ELSEWHERE="${PACKAGES_NEEDED_ELSEWHERE# }"
    if [ -n "$PACKAGES_TO_REMOVE" ] && ! removal_stays_inside $PACKAGES_TO_REMOVE; then
        PACKAGES_NEEDED_ELSEWHERE="$(echo $PACKAGES_NEEDED_ELSEWHERE $PACKAGES_TO_REMOVE)"
        PACKAGES_TO_REMOVE=""
    fi
fi
REMOVE_VENV=false
if [ "$(record_get venv_created)" = 1 ] && [ -d "$VENV" ]; then REMOVE_VENV=true; fi

printf '\n\033[1;33mThis will remove:\033[0m\n'
printf '  - ./game and the compiled files in this folder\n'
[ "$REMOVE_VENV" = true ] && printf '  - the %s folder (numpy and PyTorch for the game)\n' "$VENV"
[ -n "$PACKAGES_TO_REMOVE" ] && printf '  - system packages added by install.sh: %s (needs your password)\n' "$PACKAGES_TO_REMOVE"

printf '\n\033[1;33mKept:\033[0m\n'
printf '  - every system package that was already installed before install.sh\n'
[ -n "$PACKAGES_NEEDED_ELSEWHERE" ] && printf '  - %s: installed by install.sh, but other software on this computer now needs them\n' "$PACKAGES_NEEDED_ELSEWHERE"
if [ -d "$VENV" ] && [ "$REMOVE_VENV" != true ]; then printf '  - the %s folder: it existed before install.sh\n' "$VENV"; fi
[ -f "$RECORD" ] || warn "no install record was found, so only the files built in this folder will be removed."

if ! ask "Continue?" yes; then
    printf '\nCancelled. Nothing was removed.\n'
    exit 0
fi
REMOVE_SAVES=false
if [ -d "$SAVES" ] && [ "$ASSUME_YES" != true ] && ask "Also delete your saved games and settings in $SAVES?" no; then REMOVE_SAVES=true; fi

problems=()

say "removing the built game files"
rm -f game game_debug ./*.o ./*.d windows/*.o
find src -type f \( -name '*.o' -o -name '*.d' \) -delete 2>/dev/null || true

if [ "$REMOVE_VENV" = true ]; then
    say "removing $VENV"
    rm -rf "$VENV"
    record_set venv_created 0
fi

if [ -n "$PACKAGES_TO_REMOVE" ]; then
    say "removing system packages added by install.sh: $PACKAGES_TO_REMOVE"
    set +e
    case "$MANAGER" in
        apt-get) $SUDO env DEBIAN_FRONTEND=noninteractive apt-get remove -y $PACKAGES_TO_REMOVE ;;
        dnf) $SUDO dnf remove -y $PACKAGES_TO_REMOVE ;;
        pacman) $SUDO pacman -Rs --noconfirm $PACKAGES_TO_REMOVE 2>&1 | quiet_prompts ;;
        zypper) $SUDO zypper --non-interactive remove --clean-deps $PACKAGES_TO_REMOVE ;;
    esac
    set -e
    left="$(installed_subset $PACKAGES_TO_REMOVE)"
    [ -z "$left" ] || problems+=("removing these packages failed: $left")
fi
if [ -f "$RECORD" ] && [ -n "$(record_get packages)" ]; then
    record_set packages "$(installed_subset $(record_get packages))"
fi

if [ "$REMOVE_SAVES" = true ]; then
    say "removing saved games and settings"
    rm -rf "$SAVES"
fi

if [ "${#problems[@]}" -gt 0 ]; then
    printf '\n\033[0;33mFinished, but some things need your attention:\033[0m\n'
    printf '  - %s\n' "${problems[@]}"
    printf '\nRun bash install/uninstall.sh again after fixing them; it remembers what is left.\n'
    exit 1
fi

if [ -n "$(record_get packages)" ]; then
    say "done. Kept $(record_get packages) because other software on this computer needs them. Run bash install/uninstall.sh again later to remove them once nothing needs them anymore."
    exit 0
fi
rm -f "$RECORD"
say "done. Everything install.sh added is gone. You can now delete the folder $PWD."

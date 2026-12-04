ROOT="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/.." && pwd)"
WORK="${RELEASE_WORK:-$ROOT/build/release}"
CACHE="$WORK/cache"
DIST="$ROOT/dist"
VERSION="$(git -C "$ROOT" describe --tags --always 2>/dev/null || echo 1.0.0)"
TORCH_INDEX="https://download.pytorch.org/whl/cpu"
mkdir -p "$CACHE" "$DIST"

say() { printf '\n\033[1;33m==> %s\033[0m\n' "$*" >&2; }
fail() { printf '\n\033[1;31merror: %s\033[0m\n' "$*" >&2; exit 1; }

fetch() {
    local file="$1" url="$2" sha="$3"
    local target="$CACHE/$file"
    if [ -f "$target" ] && printf '%s  %s\n' "$sha" "$target" | sha256sum -c --status; then
        printf '%s\n' "$target"
        return
    fi
    say "downloading $file"
    curl -fL --retry 3 -o "$target.part" "$url" >&2 || fail "could not download $url"
    printf '%s  %s\n' "$sha" "$target.part" | sha256sum -c --status || { rm -f "$target.part"; fail "$file does not match its checksum"; }
    mv "$target.part" "$target"
    printf '%s\n' "$target"
}

copy_source() {
    local destination="$1"
    rm -rf "$destination"
    mkdir -p "$destination"
    (cd "$ROOT" && git ls-files -z --cached --others --exclude-standard |
        while IFS= read -r -d '' file; do [ -f "$file" ] && printf '%s\0' "$file"; done |
        xargs -0 cp --parents -t "$destination")
}

stage_game_data() {
    local source="$1" destination="$2"
    for file in checkpoints/latest.pt checkpoints/flex_constants.json tutorial.csv tutorial.json inventory.json LICENSE; do
        [ -f "$source/$file" ] || fail "$file is missing"
    done
    mkdir -p "$destination/checkpoints" "$destination/python"
    cp -r "$source/assets" "$destination/"
    rm -f "$destination/assets/sounds/SwordBattle_BW.54354.wav" "$destination/assets/sounds/u_l5xum8z250-losing-horn-313723.mp3"
    cp "$source/checkpoints/latest.pt" "$source/checkpoints/flex_constants.json" "$destination/checkpoints/"
    cp "$source/tutorial.csv" "$source/tutorial.json" "$source/inventory.json" "$source/LICENSE" "$destination/"
    cp "$source"/python/*.py "$destination/python/"
}

#!/usr/bin/env bash
set -o pipefail
pacman "$@" --noconfirm 2>&1 | { grep -v --line-buffered -E '\[[Yy]/[Nn]\]' || true; }

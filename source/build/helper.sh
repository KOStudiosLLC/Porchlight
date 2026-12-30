#!/bin/bash
# build.sh <new load.bin>: this boot helper from its source beside this script, in devkitPro's image named in build/build.sh (IMAGE= names another). The same bytes as load.bin.
set -euo pipefail; h=$(cd "$(dirname "$0")" && pwd); [ $# = 1 ] && [ ! -e "$1" ] || { echo "usage: build.sh <new load.bin>" >&2; exit 1; }
w=$(mktemp -d "${TMPDIR:-/tmp}/helper.XXXXXX"); cp -R "$h/universal" "$w/"
docker run --rm --platform linux/amd64 --network none -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$w:/work" -w /work "${IMAGE:?}" make -C universal/bootloader_menu LOADBIN=/work/load.bin
cp "$w/load.bin" "$1"; cmp "$1" "$h/load.bin" && echo "the same as load.bin"

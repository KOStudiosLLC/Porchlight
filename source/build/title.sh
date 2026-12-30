#!/bin/bash
# Build the title program from this package, using the same helper as the startup program.
set -euo pipefail
die() { echo "title: $*" >&2; exit 1; }
[ "$#" = 3 ] && [ ! -e "$3" ] || die 'expected source, compiled startup helper and a fresh output path'
src=$1
helper=$2
out=$3
mkdir "$out"
cp -R "$src" "$out/tree"
mkdir -p "$out/tree/title/data"
cp "$helper" "$out/tree/title/data/menuhelper.bin"
docker run --rm --platform linux/amd64 --network none --cpus "${CPUS:-2}" --memory 2g -u "$(id -u):$(id -g)" -e HOME=/tmp -e SOURCE_DATE_EPOCH=1798312507 -v "$(cd "$out/tree" && pwd):/work" -w /work "${IMAGE:?}" make -C title -j1 PROJECT=/work > "$out/build.log" 2>&1 || { tail -20 "$out/build.log" >&2; die 'compilation failed'; }
test -s "$out/tree/title/title.nds" || die 'no title program'
cp "$out/tree/title/title.nds" "$out/main.srldr"

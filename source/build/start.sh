#!/bin/bash
# start.sh <menu tree> <start folder> <boot helper load.bin> <new output folder>: BOOT.NDS, the start that opens the menu itself, with its scene. Called by build.sh.
# The scene (the menu tree's start-picture/porch: the lamp, its string, the moth; start/way.c: the way to the moon) is a program of its own; it goes packed into the starter (booter/ of the menu tree).
# The starter was made and tried on TWiLight Menu++'s own shared code (start/universal: their commit d3078436b, 15 August 2026, without the two cipher tables), not on the menu's. IMAGE: the devkitARM image.
set -euo pipefail
die() { echo "start.sh: $*" >&2; exit 1; }
[ $# = 4 ] && [ ! -e "$4" ] || die "usage: start.sh <menu tree> <start folder> <boot helper> <new output folder>"
m=$(cd "$1" && pwd); s=$(cd "$2" && pwd); h=$(cd "$(dirname "$3")" && pwd)/$(basename "$3"); mkdir -p "$4"; o=$(cd "$4" && pwd); PY=${PY:-python3}
in_image() { docker run --rm --platform linux/amd64 --network none --cpus "${CPUS:-4}" --memory 3g -u "$(id -u):$(id -g)" -e HOME=/tmp -e START_PICTURE=1 -e START_HAND=1 -e START_PEN=1 -v "$1:/work" -w /work "${IMAGE:?}" sh -ec "export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM; export PATH=\$DEVKITPRO/tools/bin:\$DEVKITARM/bin:\$PATH; $2" >> "$o/build.log" 2>&1 || { tail -20 "$o/build.log" >&2; die "$3 (log $o/build.log)"; }; }

cp -R "$s/scene" "$o/scene"
p=$m/romsel_dsimenutheme/arm9/start-picture/porch
cp "$p"/{porchClick,mothSounds}.h "$o/scene/"
cmp "$p/porchData.h" "$o/scene/porchData.h" || die "the menu and startup screens differ"
in_image "$o/scene" 'sh in.sh' "the scene"
${CC_HOST:-cc} -O2 -Wno-empty-body -o "$o/lz" "$s/lz.c"

w=$o/tree; mkdir -p "$w"; cp -R "$m/booter" "$s/universal" "$w/"; cp "$m/patch_ndsheader_dsiware.py" "$w/"; mkdir -p "$w/booter/arm9/include" "$w/booter/data" "$w/title/arm9/source/graphics"; cp "$m"/title/arm9/source/graphics/{gif,lzw}.[ch]pp "$w/title/arm9/source/graphics/"
cp "$s"/include/*.h "$w/booter/arm9/include/"
"$PY" -B "$s/helper.py" "$h" "$w/booter/data/menuhelper.bin" >> "$o/build.log"; "$o/lz" "$o/scene/blob.bin" "$w/booter/data/startporch.bin" >> "$o/build.log"
cp "$s/startair.bin" "$w/booter/data/"                                                 # the porch's sound (README.md, the sounds)
"$PY" -B - "$w/booter/data/startporch.bin" "$w/booter/data/startair.bin" > "$w/booter/arm9/include/porchPacked.h" <<'P'
import sys
print('// made by starter.sh')
for name, path in ('PACKED', sys.argv[1]), ('AIR_FILE', sys.argv[2]):
    d = open(path, 'rb').read(); c = 0; assert len(d) % 4 == 0
    for i in range(0, len(d), 4): c = ((c << 5 | c >> 27) + int.from_bytes(d[i:i + 4], 'little')) & 0xFFFFFFFF
    print('#define PORCH_%s_BYTES %du\n#define PORCH_%s_SUM 0x%08Xu' % (name, len(d), name, c))
P
in_image "$w" 'make -C booter' "the starter"; [ -s "$w/booter/booter.nds" ] || die "no booter.nds"; cp "$w/booter/booter.nds" "$o/BOOT.NDS"

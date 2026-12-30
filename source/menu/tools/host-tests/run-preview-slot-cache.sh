#!/bin/sh
# Lazy preview still-frame slots. Compiles the production helper
# (previewSlotCache.h, the allocator gamePreview.cpp calls) with ASan and
# UBSan and checks video slot 0 against stills 0/1/2, release, each
# allocation failure and the measured peak. Also refuses a return of the
# old contiguous three-frame allocation in gamePreview.cpp.
# Fails loud: non-zero if the build fails, a check fails, or the contiguous
# allocation is back.
#
#   tools/host-tests/run-preview-slot-cache.sh
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT="$ROOT/tools/host-tests/preview-slot-cache-out"
mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9/source"
CPP="$SRC/gamePreview.cpp"

if grep -F 'PREVIEW_PIXELS * GAMEPREVIEW_MAX_FRAMES' "$CPP" >/dev/null; then
	echo "FAIL: gamePreview.cpp still allocates all three still slots in one block"
	exit 1
fi
if grep -n 'cache +' "$CPP" >/dev/null; then
	echo "FAIL: gamePreview.cpp still derives slot pointers from a contiguous cache"
	exit 1
fi
for need in 'previewSlots.ensureVideo' 'previewSlots.ensureStill' 'previewSlots.keepAcrossRelease' 'previewSlots.markReady' 'previewSlots.ready' 'previewSlotCache.h'; do
	if ! grep -F "$need" "$CPP" >/dev/null; then
		echo "FAIL: gamePreview.cpp does not call production helper ($need)"
		exit 1
	fi
done

FLAGS="-std=c++17 -Wall -Wextra -Werror -I $SRC"
clang++ $FLAGS -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	-o "$OUT/preview_slot_cache_test" \
	"$ROOT/tools/host-tests/preview_slot_cache_test.cpp"
"$OUT/preview_slot_cache_test"
echo "PASS run-preview-slot-cache"

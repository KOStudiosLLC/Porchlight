#!/bin/sh
# The put-back proof for the piece in hand (case_putback_test.cpp), built with
# the address and undefined-behaviour sanitisers. Fails loud: exit non-zero if
# it does not build or if any drive or check fails.
#
#   tools/host-tests/run-case-putback.sh [<output-directory>]
#
# Writes only the test binary, into the output directory (default: a new
# temporary directory).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/case-putback.XXXXXX")}
mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"
one() {   # one <name> <flags>
    clang++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
        -Wall -Wextra -Werror -Wno-unused-parameter $2 \
        -I "$SRC/source" -I "$SRC/include" \
        -o "$OUT/case_putback_$1" "$ROOT/tools/host-tests/case_putback_test.cpp"
    "$OUT/case_putback_$1" > "$OUT/$1.log" 2>&1
}
# The hard edges with the strict numbers: nothing of the piece itself may move. The smooth edges of 24 December, as the menu is built,
# with what kit j12n (509912254) has and a tenth: 114 dots seating, 93 landing, 82 on the clips.
one hard -DSTAGE_SMOOTH_EDGES=0 & a=$!
one smooth "-DSWAP_DOTS=126 -DLAND_DOTS=103 -DCLIP_DOTS=91" & b=$!
bad=0; wait $a || bad=1; wait $b || bad=1
echo "== hard edges"; cat "$OUT/hard.log"; echo "== smooth edges"; cat "$OUT/smooth.log"; [ $bad = 0 ]

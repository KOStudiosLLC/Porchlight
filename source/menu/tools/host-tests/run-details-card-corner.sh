#!/bin/sh
# The Game Card's shell corner on the top screen (details_card_corner_test.cpp), built with the
# address and undefined-behaviour sanitisers against this tree's own gameCaseItem.h and
# gameCaseInteriorRaster.h. Fails loud: exit non-zero if it does not build or any check fails.
#
#   tools/host-tests/run-details-card-corner.sh [<output-directory>]
#
# Needs nothing outside the tree. Writes only the test binary, into the output directory (default:
# a new temporary directory).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/details-card-corner.XXXXXX")}
mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"
clang++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Wall -Wextra -Werror -Wno-unused-parameter \
    -I "$SRC/source" -I "$SRC/include" -I "$ROOT/tools/host-tests" \
    -o "$OUT/details_card_corner_test" "$ROOT/tools/host-tests/details_card_corner_test.cpp"
"$OUT/details_card_corner_test" "$SRC/source/gameCaseInteriorRaster.h"

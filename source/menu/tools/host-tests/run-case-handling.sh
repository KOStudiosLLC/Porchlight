#!/bin/sh
# One handling model for everything the player turns and zooms in Details
# (case_handling_test.cpp), built with the address and undefined-behaviour
# sanitisers. Fails loud: exit non-zero if it does not build or if any object
# drifts from the model.
#
#   tools/host-tests/run-case-handling.sh [<output-directory>]
#
# Writes only the test binary, into the output directory (default: a new
# temporary directory).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/case-handling.XXXXXX")}
mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"
clang++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unknown-attributes \
    -I "$SRC/source" -I "$SRC/include" \
    -o "$OUT/case_handling_test" "$ROOT/tools/host-tests/case_handling_test.cpp"
"$OUT/case_handling_test" "$SRC/source/gameCase.cpp"

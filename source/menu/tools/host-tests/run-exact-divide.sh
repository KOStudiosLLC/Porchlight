#!/bin/sh
# The renderer's exact division (gameCaseRaster.h: divide, Divisor) is C++'s
# own 64-bit division for every input: exact_divide_test.cpp checks it against
# / over hand-picked edges, quotient boundaries, shared divisors and 20 million
# random divisions, under the address and undefined-behaviour sanitisers; then
# a deliberate mutant (the quotient estimate taken without its correction
# step) must make it FAIL.
# Fails loud: exit non-zero if it does not build, if any quotient differs, or
# if the mutant passes.
#
#   tools/host-tests/run-exact-divide.sh [<output-directory>]
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/exact-divide.XXXXXX")}
mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9/source"
FLAGS="-std=c++17 -Wall -Wextra -Werror -I $SRC"
clang++ $FLAGS -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -o "$OUT/exact_divide_test" "$ROOT/tools/host-tests/exact_divide_test.cpp"
"$OUT/exact_divide_test" 20000000
clang++ $FLAGS -O2 -DGAME_CASE_MUTANT_NO_CORRECTION -o "$OUT/exact_divide_mutant" "$ROOT/tools/host-tests/exact_divide_test.cpp"
if "$OUT/exact_divide_mutant" 2000000 > "$OUT/mutant.log" 2>&1; then
    echo "MUTANT GAME_CASE_MUTANT_NO_CORRECTION PASSED: the test does not catch an uncorrected quotient"; exit 1
fi
echo "mutant GAME_CASE_MUTANT_NO_CORRECTION fails as it must ($(grep -c '^FAIL' "$OUT/mutant.log") wrong quotients shown)"
echo "PASS run-exact-divide: every quotient equal to C++'s /, the mutant caught"

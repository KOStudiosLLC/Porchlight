#!/bin/sh
# The one-floor, one-rule proof for every top-screen 3D object's shadow
# (stage_ground_test.cpp), under the address and undefined-behaviour
# sanitisers; then deliberate mutants, each of which must make it FAIL:
#   STAGE_GROUND_MUTANT_OLD_CASE  the case's old shadow (its floor carried by its scale)
#   STAGE_GROUND_MUTANT_HELD_OVER the piece in hand's shadow drawn over the case's, not under it
#   NAV_OBJECT_ENTER_HOVER=0      the old 16-unit Enter sink (the open folder lands on its shadow)
#   NAV_STAGE_GROUND=0            the objects' old shadow (carried by the hover)
# Fails loud: exit non-zero if it does not build, if a check fails, or if a
# mutant passes.
#
#   tools/host-tests/run-stage-ground.sh [<output-directory>]
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/stage-ground.XXXXXX")}
mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"
FLAGS="-std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter -I $SRC/source -I $SRC/include"
clang++ $FLAGS -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -o "$OUT/stage_ground_test" "$ROOT/tools/host-tests/stage_ground_test.cpp"
"$OUT/stage_ground_test" --verbose
MUTANTS="STAGE_GROUND_MUTANT_OLD_CASE STAGE_GROUND_MUTANT_HELD_OVER"
# the objects' own mutants, once the objects stand on the ground too
grep -q NAV_OBJECT_ENTER_HOVER "$SRC/source/navObjectMotion.h" && MUTANTS="$MUTANTS NAV_OBJECT_ENTER_HOVER=0 NAV_STAGE_GROUND=0"
for mutant in $MUTANTS; do
    clang++ $FLAGS -O2 -D$mutant -o "$OUT/stage_ground_mutant" "$ROOT/tools/host-tests/stage_ground_test.cpp"
    if "$OUT/stage_ground_mutant" > "$OUT/mutant.log" 2>&1; then
        echo "MUTANT $mutant PASSED: the test does not catch it"; exit 1
    fi
    echo "mutant $mutant fails as it must ($(grep -c FAIL "$OUT/mutant.log") failing checks)"
done
echo "PASS run-stage-ground: every check, and all $(echo $MUTANTS | wc -w | tr -d ' ') mutants caught"

#!/bin/sh
# What lies behind a body, picture upon picture (stage_under_test.cpp), then the same against a pass broken on purpose: each must fail.
# run-stage-under.sh [OUT]; CXX=g++ and FLAGS=... for another machine; WALKS=n.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/stage-under.XXXXXX")}; mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"; CXX=${CXX:-clang++}
FLAGS=${FLAGS:--std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function -Wno-unknown-pragmas}
build() { $CXX $FLAGS $3 -I "$1/source" -I "$1/include" -I "$ROOT/tools/host-tests" -o "$2" "$ROOT/tools/host-tests/stage_under_test.cpp"; }
one() {   # one NAME OLD NEW: a copy of the sources with one piece of stageUnder.h wrong
    at=$(mktemp -d "$OUT/$1.XXXXXX"); mkdir "$at/source" "$at/include"; cp "$SRC"/source/*.h "$at/source/"; cp "$SRC"/include/*.h "$at/include/"
    OLD=$2 NEW=$3 perl -0pe 's/\Q$ENV{OLD}\E/$ENV{NEW}/g' "$SRC/source/stageUnder.h" > "$at/source/stageUnder.h"
    if cmp -s "$at/source/stageUnder.h" "$SRC/source/stageUnder.h"; then echo "MUTANT $1 changes nothing: its line is gone"; return 1; fi
    build "$at" "$at/test" -O2; if "$at/test" 150 > "$at/log" 2>&1; then echo "MUTANT $1 PASSED: the test does not catch it"; return 1; fi
    echo "mutant $1 fails as it must: $(grep -m1 FAIL "$at/log" | cut -c1-150)"
}
build "$SRC" "$OUT/stage_under_test" "-O2 ${SANITIZE:-}"
"$OUT/stage_under_test" ${WALKS:-400}
one neighbour-forgotten 'is & 0xFFFF ? own | before : own' 'own' & a=$!
one old-net-left '} else if (had) clear(row, kept.w0, kept.w1, low);' '}' & b=$!
one darker-or-lighter 'int(strength) != kept.power ? ~0u : 0' '0' & c=$!
one last-body-left 'was | (moved & whole)' '(moved & whole)' & d=$!
one strength-not-noted '(moved & whole) | (whole & ~known)' '(moved & whole)' & e=$!
bad=0; for p in $a $b $c $d $e; do wait $p || bad=1; done; [ $bad = 0 ]
echo "PASS run-stage-under: every check, and all 5 mutants caught"

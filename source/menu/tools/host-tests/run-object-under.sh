#!/bin/sh
# object_under_test.cpp, then the same against five passes broken on purpose: each must fail. run-object-under.sh [OUT]; CXX=g++ for another machine; WALKS=n.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd); OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/object-under.XXXXXX")}; mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"; CXX=${CXX:-clang++}; FLAGS=${FLAGS:--std=c++17 -w}
build() { $CXX $FLAGS -O2 -I "$1/source" -I "$1/include" -I "$ROOT/tools/host-tests" -o "$2" "$ROOT/tools/host-tests/object_under_test.cpp"; }
one() {   # one NAME FILE OLD NEW
    at=$(mktemp -d "$OUT/$1.XXXXXX"); cp -R "$SRC/source" "$SRC/include" "$at/"
    OLD=$3 NEW=$4 perl -0pe 's/\Q$ENV{OLD}\E/$ENV{NEW}/g' "$SRC/source/$2" > "$at/source/$2"
    if cmp -s "$at/source/$2" "$SRC/source/$2"; then echo "MUTANT $1 changes nothing: its line is gone"; return 1; fi
    build "$at" "$at/test"; if "$at/test" 10 > "$at/log" 2>&1; then echo "MUTANT $1 PASSED: the test does not catch it"; return 1; fi
    echo "mutant $1 fails as it must: $(grep -m1 FAIL "$at/log" | cut -c1-120)"
}
build "$SRC" "$OUT/object_under_test"; "$OUT/object_under_test" ${WALKS:-40}
one gap-hidden objectUnder.h 'if (!(hollow && StageShadow::net.hollow[y])) {' 'if (true) {' & a=$!
one edge-on-backdrop objectUnder.h '< solid' '< 0' & e=$!
one faint-as-edge objectUnder.h '< solid' '< 31' & f=$!
one last-one-left stageUnder.h '((o.body[row] | o.known[row]) & bit)' '(o.body[row] & bit)' & b=$!
one shadow-shows-through objectUnder.h 'composeRow(d, nullptr, back,' 'composeRow(d, nullptr, d,' & c=$!
bad=0; for p in $a $b $c $e $f; do wait $p || bad=1; done; [ $bad = 0 ]
echo "PASS run-object-under: every check, and all 5 mutants caught"

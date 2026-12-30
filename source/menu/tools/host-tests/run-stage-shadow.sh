#!/bin/sh
# The shadows' own rules (stage_shadow_test.cpp), then the same test against shadows broken on purpose: each must fail.
# run-stage-shadow.sh [OUT]; CXX=g++ and FLAGS=... for another machine.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/stage-shadow.XXXXXX")}; mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"; CXX=${CXX:-clang++}
FLAGS=${FLAGS:--std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function}
build() { $CXX $FLAGS $3 -I "$1/source" -I "$1/include" -I "$ROOT/tools/host-tests" -o "$2" "$ROOT/tools/host-tests/stage_shadow_test.cpp"; }
# one NAME SED-EXPRESSION: a copy of the sources with one line of stageShadow.h wrong
one() {
    at=$(mktemp -d "$OUT/$1.XXXXXX"); mkdir -p "$at/source/graphics" "$at/include"; cp "$SRC"/source/*.h "$at/source/"; cp "$SRC"/source/graphics/*.h "$at/source/graphics/"; cp "$SRC"/include/*.h "$at/include/"
    sed "$2" "$SRC/source/stageShadow.h" > "$at/source/stageShadow.h"
    if cmp -s "$at/source/stageShadow.h" "$SRC/source/stageShadow.h"; then echo "MUTANT $1 changes nothing: its line is gone"; return 1; fi
    build "$at" "$at/test" -O2; if "$at/test" > "$at/log" 2>&1; then echo "MUTANT $1 PASSED: the test does not catch it"; return 1; fi
    echo "mutant $1 fails as it must: $(grep -m1 FAIL "$at/log" | cut -c1-150)"
}
build "$SRC" "$OUT/stage_shadow_test" "-O2 ${SANITIZE:-}"
"$OUT/stage_shadow_test"
one goes-out-at-the-touch 's/return h < Touch ? Touch : h;/return h < 256 ? 256 : h;/' & a=$!
one never-lighter 's/look.pale \/ (look.pale + h)/look.pale \/ (look.pale + 0 * h)/' & b=$!
one onto-the-body 's/if (held == 0x1F1F1F1Fu) return;/if (held == 0x1F1F1F1Fu) { px[0] = Black; return; }/' & c=$!
one columns-forgotten 's/if (last \* 8 + 8 > s->x1\[y\]) s->x1\[y\] = int16_t(last \* 8 + 8);//' & d=$!
one rows-apart 's/if (at != j) step(at);/if (at > j + 1 || j < n0) step(at);/' & e=$!
one gaps-forgotten 's|if (found) { net.hollow\[at\] = 1; any = true; }||' & f=$!
bad=0; for p in $a $b $c $d $e $f; do wait $p || bad=1; done; [ $bad = 0 ]
echo "PASS run-stage-shadow: every check, and all 6 mutants caught"

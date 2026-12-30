#!/bin/bash
# Seam check for the paused-game card (tools/card_seam_test.c).
#   1. the working tree's card layout must PASS every pose;
#   2. the per-piece layout it replaced (astra/transition-a, or OLD_REF) must
#      FAIL with holes: the test detects the reported white seams;
#   3. two mutants of the working tree must FAIL: every piece's step one too
#      big (one-pixel gaps at every boundary) and one piece moved one pixel;
#   4. the old layout's exact poses (identity, rest) must PASS the exact check:
#      the raster model does not invent errors.
# Exits non-zero if any expectation is not met. Host only; nothing is written
# outside a temporary directory.
set -euo pipefail
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
old_ref=${OLD_REF:-astra/transition-a}
sweep=${SWEEP_STEP:-16}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/card-seam.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cflags=(-std=gnu11 -O2 -Wall -Wextra -Wno-unused-function)
fail=0
expect() { # name, wanted exit (0 pass / 1 fail), command...
    local name=$1 want=$2; shift 2
    set +e; "$@" > "$tmp/$name.txt" 2>&1; local got=$?; set -e
    sed 's/^/  /' "$tmp/$name.txt"
    if [ "$got" -ne "$want" ]; then echo "UNEXPECTED: $name exited $got, wanted $want"; fail=1
    else echo "ok: $name exited $got as expected"; fi
}

echo "== fix: working tree $(git -C "$repo" rev-parse --short HEAD)$(git -C "$repo" diff --quiet -- retail/homeresident/source || echo '+dirty')"
cc "${cflags[@]}" -I"$repo/retail/homeresident/source" -I"$repo/retail/common/include" \
   "$repo/tools/card_seam_test.c" -lm -o "$tmp/seam_fix"
expect fix 0 "$tmp/seam_fix" --sweep "$sweep"

echo "== old layout: $old_ref ($(git -C "$repo" rev-parse --short "$old_ref"))"
mkdir -p "$tmp/old"
git -C "$repo" archive "$old_ref" retail/homeresident/source retail/common/include | tar -x -C "$tmp/old"
cc "${cflags[@]}" -I"$tmp/old/retail/homeresident/source" -I"$tmp/old/retail/common/include" \
   "$repo/tools/card_seam_test.c" -lm -o "$tmp/seam_old"
expect old 1 "$tmp/seam_old"
grep -q '^poses with holes [1-9]' "$tmp/old.txt" || { echo "UNEXPECTED: old layout failed without holes"; fail=1; }
grep -q '^exact-pose failures 0;' "$tmp/old.txt" || { echo "UNEXPECTED: exact poses of the old layout flagged"; fail=1; }

for m in pa1 shift; do
    echo "== negative control: mutant $m"
    expect "mutant-$m" 1 "$tmp/seam_fix" --mutant "$m"
    grep -q '^poses with holes [1-9]' "$tmp/mutant-$m.txt" || { echo "UNEXPECTED: mutant $m caught without holes"; fail=1; }
done

if [ "$fail" -ne 0 ]; then echo "CARD SEAM CHECK: FAIL"; exit 1; fi
echo "CARD SEAM CHECK: PASS (fix passes every pose; old layout and both mutants fail with holes)"

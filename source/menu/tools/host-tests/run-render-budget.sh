#!/bin/sh
# What every top-screen 3D picture costs the DSi's ARM9 stays within its budget:
# the game case browsing (4 turns and the automatic presentation), Details
# (closed at 1.5x, the lid opening and closing, the open tray with its halo,
# each piece coming out and in hand), the folder (idle, arriving, Enter, Back),
# the plaque and the Back arrow - each one display frame of the product's own
# raster, shadow, object and composite code, built with devkitARM and the ROM's
# flags and run instruction by instruction in armsim (render_cost/render_cost.py
# --no-mem: CPU cycles with every memory access free, so the figure is exact and
# the same on every run). render_budget.txt holds each pose's budget, 10% above
# what the renderer lanes left (lane/renderer-speed at e86f2017d); a change that makes any pose dearer fails
# here, and a change meant to cost more raises that pose's line and says why.
# Control: the budgets scaled by 0.9 must be exceeded (the check bites).
# Fails loud: exit non-zero if devkitARM is missing, the ARM build fails, a
# pose has no budget, a pose is over, or the control passes.
#
#   tools/host-tests/run-render-budget.sh [<output-directory>]
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/render-budget.XXXXXX")}
mkdir -p "$OUT"
HT="$ROOT/tools/host-tests"
python3 "$HT/render_cost/render_cost.py" --no-mem --budget "$HT/render_budget.txt" --budget-control 0.9 > "$OUT/render-budget.log" 2>&1 || {
    cat "$OUT/render-budget.log"; echo "FAIL run-render-budget (see above)"; exit 1; }
grep -E "^(ok|OVER|control|PASS|FAIL)" "$OUT/render-budget.log"
echo "PASS run-render-budget: every pose within its ARM9 cycle budget, the tightened control caught"

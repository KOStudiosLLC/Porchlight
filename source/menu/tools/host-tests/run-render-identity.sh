#!/bin/sh
# Every picture the top screen's 3D objects make - the game case (browsing,
# Details, the tray, the pieces in hand, the quick launch), the folder (its
# animated face too), the plaque and the Back arrow, each with the POWER-tap
# look - composed onto the top screen exactly as it was on
# the base this renderer work started from (render_identity_test.cpp, against
# render_identity.golden), under the address and undefined-behaviour
# sanitisers. Then deliberate mutants, each a real one-number change to what a
# picture is, each of which must make it FAIL:
#   GAME_CASE_FILTER_AXES=1   the case's cover read with one filtered axis, not two
#   NAV_UMBRA_SHADE=20        the folder's cast shadows one step darker
#   STAGE_COMPOSE_MUTANT_FORGET  the case's composite forgets what it covered
#                             last frame (once stageCompose.h exists)
#   GAME_CASE_MUTANT_HALO_TIGHT  the halo reports one pixel less than it draws, so
#                             the tray cache and the composite miss its rim
#                             (once gameCaseTrayCache.h keeps the damage)
#   RENDER_MODEL_MUTANT_LANES the cover art's ready-spread lanes one unit off in
#                             some texels: the raster reads them, not the art
#                             (once gameCaseRaster.h has GAME_CASE_LANES)
#   STAGE_COMPOSE_MUTANT_COLUMNS the case's composite under-reports the columns it
#                             rewrote, so the VBlank never sends the last of them
#                             (once stageCompose.h has STAGE_COMPOSE_COLUMNS)
#   STAGE_COMPOSE_MUTANT_FADE the stage's fade into the backdrop one step ahead
#                             while the case arrives or leaves
#                             (once stageCompose.h has STAGE_COMPOSE_FADE)
#   RENDER_MODEL_MUTANT_ALPHA_SHORT the closed case clears one row too few of
#                             what its last picture covered (gameCase.cpp keeps
#                             that rectangle; once render_model.h mirrors it)
#   NAV_OBJECT_SHADOW_PEAK=1  (not the ground shadow: stays identical - a control
#                              that must PASS, proving the test does not fail on
#                              a number no picture reads)
# Fails loud: exit non-zero if it does not build, if any frame differs, if a
# mutant passes, or if the control fails.
#
#   tools/host-tests/run-render-identity.sh [<output-directory>]
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/render-identity.XXXXXX")}
mkdir -p "$OUT"
SRC="$ROOT/romsel_dsimenutheme/arm9"
HT="$ROOT/tools/host-tests"
GOLDEN="$HT/render_identity.golden"
FLAGS="-std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter -I $SRC/source -I $SRC/include -I $HT"
clang++ $FLAGS -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -o "$OUT/render_identity_test" "$HT/render_identity_test.cpp"
"$OUT/render_identity_test" --check "$GOLDEN"
MUTANTS="GAME_CASE_FILTER_AXES=1 NAV_UMBRA_SHADE=20"
[ -f "$SRC/source/stageCompose.h" ] && MUTANTS="$MUTANTS STAGE_COMPOSE_MUTANT_FORGET"
grep -q GAME_CASE_TRAY_DAMAGE "$SRC/source/gameCaseTrayCache.h" && MUTANTS="$MUTANTS GAME_CASE_MUTANT_HALO_TIGHT"
grep -q GAME_CASE_LANES "$SRC/source/gameCaseRaster.h" && MUTANTS="$MUTANTS RENDER_MODEL_MUTANT_LANES"
grep -q STAGE_COMPOSE_COLUMNS "$SRC/source/stageCompose.h" && MUTANTS="$MUTANTS STAGE_COMPOSE_MUTANT_COLUMNS"
grep -q STAGE_COMPOSE_FADE "$SRC/source/stageCompose.h" && MUTANTS="$MUTANTS STAGE_COMPOSE_MUTANT_FADE"
grep -q RENDER_MODEL_MUTANT_ALPHA_SHORT "$HT/render_model.h" && MUTANTS="$MUTANTS RENDER_MODEL_MUTANT_ALPHA_SHORT"
for mutant in $MUTANTS; do
    clang++ $FLAGS -O2 -D$mutant -o "$OUT/render_identity_mutant" "$HT/render_identity_test.cpp"
    if "$OUT/render_identity_mutant" --check "$GOLDEN" > "$OUT/mutant.log" 2>&1; then
        echo "MUTANT $mutant PASSED: the test does not catch it"; exit 1
    fi
    echo "mutant $mutant fails as it must ($(grep -c '^FAIL' "$OUT/mutant.log") failing drive layers)"
done
clang++ $FLAGS -O2 -DNAV_OBJECT_SHADOW_PEAK=1 -o "$OUT/render_identity_control" "$HT/render_identity_test.cpp"
if ! "$OUT/render_identity_control" --check "$GOLDEN" > "$OUT/control.log" 2>&1; then
    echo "CONTROL NAV_OBJECT_SHADOW_PEAK=1 FAILED: the test fails on a number no picture reads"; cat "$OUT/control.log"; exit 1
fi
echo "control NAV_OBJECT_SHADOW_PEAK=1 passes as it must (the ground shadow does not read it)"
echo "PASS run-render-identity: every frame of every drive identical to the base, all $(echo $MUTANTS | wc -w | tr -d ' ') mutants caught, the control passes"

#!/bin/sh
# Every host proof for the pre-rendered 3D Back arrow, in one run. Fails loud.
#
#   tools/host-tests/run-back-arrow-prerender.sh <output-directory>
#
# Writes only into the output directory and a build directory inside it. Reads
# the design lane's frozen packet and the folder r2 packet's oracles; writes to
# neither (INTEGRATION.md rule 6).
set -eu
(set -o pipefail) 2>/dev/null && set -o pipefail || true
OUT=${1:?usage: run-back-arrow-prerender.sh <output-directory>}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DS=$(cd "$ROOT/.." && pwd)/ds
DESIGN=$DS/top-nongame-20260916/back-arrow-3d-prerender-20260919/round4
R2=$DS/top-nongame-20260916/folder-continuous-r2-20260918/oracle
mkdir -p "$OUT" "$OUT/build" "$OUT/trace"
B=$OUT/build
NEW="-I $ROOT/romsel_dsimenutheme/arm9/source -I $ROOT/romsel_dsimenutheme/arm9/include"
FLAGS="-std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wno-unused-parameter -Wno-unused"

echo "== inputs =="
shasum -a 256 "$ROOT/romsel_dsimenutheme/arm9/source/navObjectMotion.h" \
              "$ROOT/romsel_dsimenutheme/arm9/include/navBackArrowFrames.h" \
              "$ROOT/tools/arrow-prerender/build-frames.py"
shasum -a 256 "$DESIGN"/frames/*.npz "$DESIGN"/frames/meta.json
clang++ --version | head -1

echo
echo "== 1. the asset is exactly what the generator writes from the design lane's frames =="
python3 "$ROOT/tools/arrow-prerender/build-frames.py" --check --stats

echo
echo "== 2. the runtime, driven through the product's own springs and paint() =="
clang++ $FLAGS $NEW -o "$B/prerender" "$ROOT/tools/host-tests/nav_back_arrow_prerender_test.cpp"
"$B/prerender" "$OUT/trace"
echo
python3 "$ROOT/tools/host-tests/check-back-arrow-prerender.py" --out "$OUT/trace" --design "$DESIGN"

echo
echo "== 2b. does it ever STEP? press-at-every-tick and the mirror cases, against the family =="
echo "-- the continuous polygon arrow this one replaces: the like-for-like reference --"
clang++ $FLAGS $NEW -DNAV_BACK_ARROW_PRERENDER=0 -o "$B/jump-poly" "$ROOT/tools/host-tests/nav_back_arrow_jump_test.cpp"
clang++ $FLAGS $NEW -DNAV_BACK_ARROW_PRERENDER=0 -DNAV_OBJECT_SHADOW=0 -o "$B/jump-poly-body" "$ROOT/tools/host-tests/nav_back_arrow_jump_test.cpp"
mkdir -p "$OUT/jumps-poly"
"$B/jump-poly" "$OUT/jumps-poly" | tail -2
"$B/jump-poly-body" "$OUT/jumps-poly" | tail -2
echo
echo "-- the stored arrow, DRAWN picture (body and ground shadow): this is the one that is asserted --"
clang++ $FLAGS $NEW -o "$B/jump" "$ROOT/tools/host-tests/nav_back_arrow_jump_test.cpp"
"$B/jump" "$OUT/trace" --ref "$OUT/jumps-poly/jumps-shadowon.tsv"
echo
echo "-- the same drives, body alone: stricter, and reported rather than asserted (see the file's own note) --"
clang++ $FLAGS $NEW -DNAV_OBJECT_SHADOW=0 -o "$B/jump-body" "$ROOT/tools/host-tests/nav_back_arrow_jump_test.cpp"
"$B/jump-body" "$OUT/trace" --ref "$OUT/jumps-poly/jumps-shadowoff.tsv" | grep -E "envelope|OVER|^NOTE|^PASS|^FAIL"

echo
echo "== 3. the other objects: the folder r2 packet's own oracles, against THIS header =="
echo "-- continuity regression (the folder's own properties) --"
clang++ $FLAGS $NEW -o "$B/continuity" "$R2/continuity-regression.cpp"
"$B/continuity" | tail -3

echo "-- object isolation: 360 poses of the Back arrow and the App plaque --"
rm -rf "$B/v57b"; mkdir -p "$B/v57b"
git -C "$ROOT" archive candidate/v57b romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include | tar -x -C "$B/v57b"
# Since lane/folder-face-anim (2026-09-22) the App plaque shows its WHOLE icon:
# texel edges 0..Icon (WholeIconUV), where v57b's 0..Icon-1 never drew the last
# column and row. The v57b reference gets that one mapping too, so this stays a
# check of the arrow switch alone: every other pixel of the plaque must still
# match v57b byte for byte.
python3 - "$B/v57b/romsel_dsimenutheme/arm9/source/navObjectMotion.h" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "{{-16,-16,-1},{16,-16,-1},{16,16,-1},{-16,16,-1}}; const int uv[4][2] = {{0,0},{Icon-1,0},{Icon-1,Icon-1},{0,Icon-1}};"
if s.count(old) != 1:
    sys.exit("FAIL candidate/v57b's App plaque icon line is not where this check expects it")
open(p, 'w').write(s.replace(old, old.replace("{{0,0},{Icon-1,0},{Icon-1,Icon-1},{0,Icon-1}}", "{{0,0},{Icon,0},{Icon,Icon},{0,Icon}}")))
PY
OLD="-I $B/v57b/romsel_dsimenutheme/arm9/source -I $B/v57b/romsel_dsimenutheme/arm9/include"
clang++ $FLAGS $OLD -o "$B/iso-v57b" "$R2/object-isolation.cpp"
clang++ $FLAGS $NEW -DNAV_BACK_ARROW_PRERENDER=0 -o "$B/iso-off" "$R2/object-isolation.cpp"
clang++ $FLAGS $NEW -o "$B/iso-on" "$R2/object-isolation.cpp"
"$B/iso-v57b" > "$B/iso-v57b.txt"; "$B/iso-off" > "$B/iso-off.txt"; "$B/iso-on" > "$B/iso-on.txt"
# Poses 300-359 are the App plaque AFTER a Back commit (object-isolation.cpp:
# kind 1, commitAt 30, ticks 30-89). On 2026-09-22 Back stopped receding the
# folder and the plaque (turned square-on, then held still - "it just kind of
# goes like 2D ... and then stays completely still") and became a brace and a
# leap (navObjectMotion.h, Brace*/Leap*), so those 60 poses differ from
# candidate/v57b by design. Every other pose - the arrow in all 180, the plaque
# settling and at rest - must still be byte identical: that is the revert.
head -n 300 "$B/iso-v57b.txt" > "$B/iso-v57b-300.txt"; head -n 300 "$B/iso-off.txt" > "$B/iso-off-300.txt"
if cmp -s "$B/iso-v57b-300.txt" "$B/iso-off-300.txt" && [ "$(wc -l < "$B/iso-off.txt")" -eq 360 ]; then
  echo "PASS the switch is a real revert: with NAV_BACK_ARROW_PRERENDER=0 the first 300 of the 360 poses - every face the cull keeps, its points, colour and depth, and the pixels that batch rasterizes - are byte identical to candidate/v57b; the plaque's 60 poses after a Back commit differ by design (Back's brace and leap, 2026-09-22)"
else
  echo "FAIL the switch is not a clean revert"; diff "$B/iso-v57b-300.txt" "$B/iso-off-300.txt" | head -20; exit 1
fi
python3 - "$B/iso-v57b.txt" "$B/iso-on.txt" <<'PY'
import sys
a = open(sys.argv[1]).read().splitlines()
b = open(sys.argv[2]).read().splitlines()
back = sum(1 for i in range(180) if a[i] != b[i])
app = sum(1 for i in range(180, 300) if a[i] != b[i])   # 300-359: the plaque after Back, changed by design (see above)
print('%s the App plaque: %d of its 120 sampled poses before a Back differ from candidate/v57b' % ('PASS' if app <= 1 else 'FAIL', app))
if app == 1:
    print('     the one that does is the plaque\'s FIRST sample, and it is not the plaque: on that tick presence is')
    print('     still 0 and paint() returns before it clears the shared face batch, so the oracle hashes whatever the')
    print('     previous object left in it - in candidate/v57b the Back arrow\'s last polygon frame, here an empty')
    print('     batch, because the arrow no longer fills one. The pixel comparison below is the one that settles it.')
print('NOTE the Back arrow: %d of its 180 poses differ, which is the change - its face batch is empty now '
      'because its body is a stored picture, so the batch hash and the batch\'s own re-raster are empty too' % back)
sys.exit(1 if app > 1 else 0)
PY
echo "-- the folder's and the plaque's own PIXELS, switch on against switch off --"
clang++ $FLAGS $NEW -DNAV_BACK_ARROW_PRERENDER=0 -o "$B/others-off" "$ROOT/tools/host-tests/nav_back_arrow_prerender_test.cpp"
"$B/others-off" "$OUT/trace" > /dev/null
if cmp -s "$OUT/trace/others-on.txt" "$OUT/trace/others-off.txt"; then
  echo "PASS the folder and the plaque: 360 paints each way - every pixel, every alpha and every dirty rectangle paint() wrote - byte identical with the arrow switch on and off"
else
  echo "FAIL the folder or the plaque changed"; diff "$OUT/trace/others-on.txt" "$OUT/trace/others-off.txt" | head -10; exit 1
fi

echo "-- and with the shadow compiled out, paint() must still draw exactly the body (switch off) --"
clang++ $FLAGS $NEW -DNAV_BACK_ARROW_PRERENDER=0 -DNAV_OBJECT_SHADOW=0 -o "$B/iso-body" "$R2/object-isolation.cpp"
"$B/iso-body" | tail -1

echo
echo "== 4. the two builds, side by side =="
echo "   (the .nds figures come from the packet build, not from here)"
echo
echo "HOST PROOFS COMPLETE"

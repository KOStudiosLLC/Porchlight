#!/bin/sh
# Every host proof for the folder tile (option B), in one run. Fails loud.
#
#   tools/host-tests/run-folder-tile-b.sh <output-directory> [<directory of generated .idx files>]
#
# Writes only into the output directory. Reads the catalogue generator in
# ../ds/tools (never writes there). With a second argument, every real .idx in
# that directory is also run through the console's own v1 validation.
set -eu
(set -o pipefail) 2>/dev/null && set -o pipefail || true
OUT=${1:?usage: run-folder-tile-b.sh <output-directory> [<idx-directory>]}
IDX=${2:-}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DS=$(cd "$ROOT/.." && pwd)/ds
GENERATOR=$DS/tools/build_catalogue.py
mkdir -p "$OUT"
export PYTHONDONTWRITEBYTECODE=1

# Every run below writes its log, fails on its own exit status and only then
# shows the log: no shell's missing pipefail can hide a failure behind tee.
run_logged() {
    log=$1; shift
    if "$@" > "$log" 2>&1; then cat "$log"; else cat "$log"; echo "FAIL: $*"; exit 1; fi
}

# Steps 1-3 are folder_tile_preview_test.py, the part the cut's repo guards run
# on an exported tree: (1) the product's CIniFile, navFolderPreview.cpp and
# navFolderContents.cpp built with the host test and run - the tile against the
# row's own code; (2) the console never reads the catalogue's baked folder
# field; (3) the tile's card reads wait for the quiet gate. The binary it
# builds is the one step 4 drives.
BIN="$OUT/folder-tile-preview/folder_tile_preview_test"
# shellcheck disable=SC2086
run_logged "$OUT/folder_tile_preview_test.log" \
    env BUILDER2_FIXTURE_ROOT="$OUT" python3 "$ROOT/tools/host-tests/folder_tile_preview_test.py" $IDX

echo
echo "== 4. a catalogue made by the real generator, against the live folder =="
[ -f "$GENERATOR" ] || { echo "FAIL: no generator at $GENERATOR"; exit 1; }
command -v chflags > /dev/null || { echo "FAIL: chflags is needed to set the hidden bit the generator reads"; exit 1; }
rm -rf "$OUT/card" "$OUT/cat" "$OUT/sd:"
python3 - "$OUT/card" "$DS/tools" <<'PY'
import os, sys
card, tools = sys.argv[1], sys.argv[2]
sys.path.insert(0, tools)
import build_catalogue as bc   # read only: its own fake ROM and banner builders
twl = os.path.join(card, "_nds", "TWiLightMenu")
mixed = os.path.join(card, "roms", "nds", "Mixed")
os.makedirs(os.path.join(twl, "extras"))
os.makedirs(mixed)
with open(os.path.join(twl, "settings.ini"), "w") as f:
    f.write("[SRLOADER]\nSORT_METHOD = 1\nSHOW_DIRECTORIES = 1\nSHOW_HIDDEN = 0\n")
# bravo was played last, so Recent puts it first.
with open(os.path.join(twl, "extras", "recentlyplayed.ini"), "w") as f:
    f.write("[RECENT]\nsd:/roms/nds/Mixed = bravo.nds\n")
SIG = (0xE3A0C301, 0xE58CC208, 0xEB000001, 0xE3A00000)
for name, ident in (("alpha.nds", 0x61), ("bravo.nds", 0x62), ("gamma.nds", 0x63)):
    ban = bytearray(bc._fake_banner(bc.BNR_VER_ORIGINAL, {bc.LANG_ENGLISH: name}))
    ban[bc.BNR_ICON] = ident          # the icon's first byte names the game
    with open(os.path.join(mixed, name), "wb") as f:
        f.write(bc._fake_nds(name.upper()[:9], "GAM" + name[0].upper(), bytes(ban), sig=SIG))
print("fixture card:", card)
PY
python3 "$GENERATOR" --card "$OUT/card" --out "$OUT/cat" --no-art --no-f0 --no-pr --extensions nds \
    > "$OUT/generator.log" 2>&1 || { tail -20 "$OUT/generator.log"; echo "FAIL: the generator did not run"; exit 1; }
echo "generator: $(grep -c . "$OUT/generator.log") log lines, $(ls "$OUT/cat" | wc -l | tr -d ' ') files"
# The console's own paths ("sd:/roms/nds/...") resolve through this link, so the
# 3D folder's papers are read exactly as the console reads them.
ln -sfn card "$OUT/sd:"
run_logged "$OUT/catalogue-before.log" sh -c "cd '$OUT' && '$BIN' --catalogue '$OUT/card' '$OUT/cat' before"
# The owner hides bravo with the menu (the FAT hidden bit - on the Mac, the
# flag the generator itself reads) and plays gamma.
chflags hidden "$OUT/card/roms/nds/Mixed/bravo.nds"
printf '[RECENT]\nsd:/roms/nds/Mixed = gamma.nds:bravo.nds\n' > "$OUT/card/_nds/TWiLightMenu/extras/recentlyplayed.ini"
run_logged "$OUT/catalogue-after.log" sh -c "cd '$OUT' && '$BIN' --catalogue '$OUT/card' '$OUT/cat' after"

echo
echo "== 5. the tests already in the tree =="
for t in nav_input nav_motion nav_recent game_case_raster; do
    # shellcheck disable=SC2086
    c++ -std=c++17 -O1 -g -Wall "$ROOT/tests/$t.cpp" -o "$OUT/$t"
    run_logged "$OUT/$t.log" "$OUT/$t"
done
# shellcheck disable=SC2086
c++ -std=gnu++17 -Wall -O2 -I "$ROOT/romsel_dsimenutheme/arm9/source" \
    "$ROOT/tools/host-tests/nav_key_trace_test.cpp" -o "$OUT/nav_key_trace_test"
"$OUT/nav_key_trace_test" > "$OUT/nav_key_trace_test.log" || { tail -5 "$OUT/nav_key_trace_test.log"; exit 1; }
tail -1 "$OUT/nav_key_trace_test.log"
# shellcheck disable=SC2086
c++ -std=gnu++17 -Wall -O2 -I "$ROOT/romsel_dsimenutheme/arm9/source" \
    "$ROOT/tools/host-tests/nav_key_catcher_test.cpp" -o "$OUT/nav_key_catcher_test"
"$OUT/nav_key_catcher_test" > "$OUT/nav_key_catcher_test.log" || { tail -5 "$OUT/nav_key_catcher_test.log"; exit 1; }
tail -1 "$OUT/nav_key_catcher_test.log"
python3 "$ROOT/tools/host-tests/banner_sequence_test.py"

echo
echo "== 6. the guard =="
"$ROOT/tools/check-features.sh"
echo "run-folder-tile-b: every host proof passed"

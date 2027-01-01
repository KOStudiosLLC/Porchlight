#!/bin/bash
# menu.sh <menu folder> <new output folder> [make VAR=value ...]: the menu (dsimenu.srldr) and Home (guest.hgi). Called by build.sh.
set -euo pipefail

die() { echo "menu.sh: $*" >&2; exit 1; }
[[ $# -ge 2 ]] || die "usage: menu.sh <clone> <new output folder> [make VAR=value ...]"
clone="$(cd "$1" && pwd)" || die "no such clone: $1"
out="$2"; shift 2
[[ ! -e "$out" ]] || die "output folder exists already: $out"
[[ -f "$clone/.local/build.env" ]] || die "clone not prepared: start with build.sh"
# shellcheck disable=SC1091
source "$clone/.local/build.env"
mkdir -p "$out"; out="$(cd "$out" && pwd)"
log="$out/build.log"

commit="${VERSION:-source folder}"
dirty="as given"
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:?}"
export TMPDIR="$out/tmp"; mkdir -p "$TMPDIR"
jobs="${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}"

m="$clone/romsel_dsimenutheme"
step() { echo "== $*" | tee -a "$log"; }
run() { "$@" >>"$log" 2>&1 || { echo "menu.sh: step failed: $* (last lines of $log follow)" >&2; tail -25 "$log" >&2; exit 1; }; }

cd "$m"
# The installer supplies the official fonts. The theme fingerprint enumerates this directory.
mkdir -p nitrofiles/graphics/font
step "boot helper and bootstub"; run make bootloader bootstub LEGACY_BOOT_HELPER="$DSI_BOOT_HELPER" "$@"
# A clone that was copied from another one brings that one's dependency lists: a changed header here then rebuilds
# nothing. Such a tree is not built at all.
stale="$(find arm7 arm9 -name '*.d' -path '*/build*' -exec grep -l '/romsel_dsimenutheme/' {} + 2>/dev/null | while read -r d; do
  grep -ohE '/[^ :]*/romsel_dsimenutheme/' "$d" | grep -vF "$clone/" >/dev/null && echo "$d" || true; done | wc -l | tr -d ' ')" || true
[[ "$stale" == 0 ]] || die "$stale dependency lists name another clone: set arm7/build and arm9/build* aside and build anew"
step "arm7";  run make -j"$jobs" makearm7 CALICO="$DSI_CALICO" "$@"
step "arm9"
# The start needs some room behind the menu's end. Where that end leaves too little, tools/start-room.py says how many bytes to put before it, and only then it is made a second time.
if ! make -j"$jobs" makearm9 CALICO="$DSI_CALICO" "$@" >>"$log" 2>&1; then
  pad="$(sed -n 's/.*Build again with START_PAD=\([0-9]*\)\..*/\1/p' "$log" | tail -1)"
  [[ -z "$pad" ]] || { set -- "$@" START_PAD="$pad"; touch arm9/source/startMark.cpp; }
  run make -j"$jobs" makearm9 CALICO="$DSI_CALICO" "$@"
fi
step "hardware guest (stage 1b)"
run make -j"$jobs" -C arm9 HOME_GUEST=1 HOME_GUEST_HW=1 CALICO="$DSI_CALICO" LEGACY_BOOT_HELPER="$DSI_BOOT_HELPER" "$@"
run python3 ../tools/home-guest/pack_guest.py arm9/romsel_dsimenutheme-guesthw.elf romsel_dsimenutheme-guesthw.hgi

step "stage NitroFS"
files="$out/files"
cp -R nitrofiles "$files"
mkdir -p "$files/cold" "$files/guest/cold"
cp arm9/build/cold/*.bin "$files/cold/"
cp arm9/build-guesthw/cold/*.bin "$files/guest/cold/"

run python3 -B ../tools/home-guest/make-guest-storage.py "$clone" "$files/guest"

step "pack"
# header version 1: this menu may be started without main.srldr (the loader looks at it); only a tree that has the entry for it says so
menuver=(); [[ -f arm9/source/menuEntry.s ]] && menuver=(1)
run ndstool -g SRLA 01 TWLMENUPP ${menuver[@]+"${menuver[@]}"} -c "$out/dsimenu.srldr" -7 romsel_dsimenutheme.arm7.elf -9 romsel_dsimenutheme.arm9.elf \
  -d "$files" -b icon.bmp "DSi-based themes;TWiLight Menu++;Rocket Robz"
run python3 -B ../tools/cold-pages/pack-cold-pages.py --verify-nds "$out/dsimenu.srldr" arm9/romsel_dsimenutheme.elf
run python3 -B ../tools/cold-pages/pack-cold-pages.py --verify-nds "$out/dsimenu.srldr" arm9/romsel_dsimenutheme-guesthw.elf guest/cold
cp romsel_dsimenutheme-guesthw.hgi "$out/guest.hgi"
cp arm9/romsel_dsimenutheme-guesthw.elf "$out/guesthw.elf"
cp arm9/romsel_dsimenutheme.elf "$out/menu9.elf"
# The image check for a hardware guest (--kind menu-hw): a failing check is a failing build.
# Its text is kept beside the build either way.
step "image check (--kind menu-hw)"
if python3 -B ../tools/home-guest/guest_image_check.py arm9/romsel_dsimenutheme-guesthw.elf \
     arm9/build-guesthw/romsel_dsimenutheme-guesthw.map --kind menu-hw --assets arm9/build-guesthw > "$out/image-check.txt" 2>&1; then
  echo "menu.sh: image check PASS"
else
  rc=$?; touch "$out/IMAGE-CHECK-FAILED"
  echo "menu.sh: image check FAILED (exit $rc): $(grep -c . "$out/image-check.txt") lines in $out/image-check.txt" >&2
  grep FAIL "$out/image-check.txt" | head -20 >&2
  exit 1
fi
rmdir "$TMPDIR" 2>/dev/null || true

{ echo "commit $commit"; echo "tree $dirty"; echo "SOURCE_DATE_EPOCH $SOURCE_DATE_EPOCH"; echo "make arguments: ${*:-none}"; } > "$out/BUILD-INFO"
(cd "$out" && shasum -a 256 dsimenu.srldr guest.hgi > SHA256SUMS)
cat "$out/SHA256SUMS"

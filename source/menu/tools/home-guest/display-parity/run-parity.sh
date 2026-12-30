#!/bin/sh
# Build the display parity ROM and run it in the emulator rig (ds/emurig).
#
#   run-parity.sh [OUT_DIR]              the ROM: exits 0 on "PARITY RESULT: PASS"
#   run-parity.sh --controls [OUT_DIR]   the ROM and every negative control (mutate.py):
#                                        exits 0 when the ROM passes and each control fails
#
# Evidence level: EMULATOR (the rig's melonDS). On hardware, run
# display-parity.nds from the card: the other screen turns green on PASS, red
# on FAIL, and lists each scene.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
W=${RIG_HOME:?set RIG_HOME to the folder that holds ds/emurig}
RIG=$W/ds/emurig
CALICO=${CALICO:-$W/ds/builder2-fixtures/wlan-diag-v59e6/sdk/calico}
export PATH=/opt/devkitpro/devkitARM/bin:/opt/devkitpro/tools/bin:$PATH DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
CONTROLS=0
[ "${1:-}" = "--controls" ] && { CONTROLS=1; shift; }
OUT=${1:-${TMPDIR:-/tmp}/display-parity-$(date +%Y%m%d-%H%M%S)}
mkdir -p "$OUT" || exit 2

run() {  # run NAME ROM -> prints the result line, returns 0 on PASS
  make -C "$HERE" CALICO="$CALICO" ${2:+MUTATION=$2} > "$OUT/build-$1.log" 2>&1 || { echo "run-parity: build $1 FAILED (see $OUT/build-$1.log)"; return 2; }
  rom=$HERE/display-parity${2:+-$2}.nds
  (cd "$RIG" && ./emurig run --nds "$rom" --kind game --sd fresh:64 --frames 800 --label "parity-$1" --out "$OUT/$1" --timeout 900) > "$OUT/rig-$1.log" 2>&1 \
    || { echo "run-parity: the rig run $1 FAILED (see $OUT/rig-$1.log)"; return 2; }
  grep -o "PARITY [^[]*" "$OUT/$1/capture/emulator.log" > "$OUT/$1.txt"
  res=$(grep "PARITY RESULT" "$OUT/$1.txt")
  echo "$1: ${res:-no result (see $OUT/$1.txt)}"
  case $res in *"RESULT: PASS"*) return 0 ;; *"RESULT: FAIL"*) return 1 ;; *) return 2 ;; esac
}

rc=0
run rom "" || rc=1
grep "PARITY speed\|PARITY stats" "$OUT/rom.txt"
if [ $CONTROLS = 1 ]; then
  for m in $(python3 -c "import sys; sys.path.insert(0, '$HERE'); import mutate; print(' '.join(mutate.MUTATIONS))"); do
    run "$m" "$m"; r=$?
    [ $r = 1 ] || { echo "run-parity: negative control $m was NOT caught"; rc=1; }
  done
fi
[ $rc = 0 ] && echo "run-parity: PASS" || echo "run-parity: FAIL"
exit $rc

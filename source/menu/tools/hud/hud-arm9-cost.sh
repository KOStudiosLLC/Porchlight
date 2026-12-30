#!/bin/sh
# hud-arm9-cost.sh - the exact number of ARM9 Thumb instructions one hudTick()
# call executes (universal/include/common/hudCore.h), compiled with the menu's
# and Home's real flags, for the idle, single and worst cases, and a labelled
# cycle/microsecond ESTIMATE for the ARM946E-S against the spec's budgets.
#
#   tools/hud/hud-arm9-cost.sh [OUTDIR]      (default: a new temporary directory)
#
# Each step is fatal on failure (non-zero exit, naming the step):
#   1. snapshot hudCore.h, so every build in the run uses the same bytes
#   2. build the interpreter's unit tests: ARM (menu and Home flags) and host
#   3. build hud_arm9_driver.c: ARM with the menu's flags (C++ -O2) and Home's
#      (C -Os), bare metal - no C library and no libgcc, so any library symbol
#      fails the link - and the host (C and C++), which prints every frame's digest
#   4. interpret the unit tests; every result must equal the host's
#   5. interpret the driver; every frame's digest must equal the host's; count
#      each hudTick() call and print the report - for the menu also as it places
#      the tick (ITCM code, DTCM stack; only the core's lines come from main RAM)
# Needs devkitARM (DEVKITARM, default /opt/devkitpro/devkitARM), a host C
# compiler (HOSTCC, default cc) and python3 (PYTHON). Touches no device.
#
# The flags are copied from romsel_dsimenutheme/arm9/Makefile (CFLAGS and
# CXXFLAGS) and home-suspend's retail/homeresident/Makefile (CFLAGS, less
# -fstack-usage, which only writes a report).
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
HEADER="$ROOT/universal/include/common/hudCore.h"
DRIVER="$HERE/hud_arm9_driver.c"
COUNT="$HERE/thumb_count.py"
DKA=${DEVKITARM:-/opt/devkitpro/devkitARM}
X="$DKA/bin/arm-none-eabi-"
HOSTCC=${HOSTCC:-cc}
PYTHON=${PYTHON:-python3}

ARCH="-mthumb -mthumb-interwork -march=armv5te -mtune=arm946e-s"
MENU_FLAGS="$ARCH -O2 -g -Wall -fomit-frame-pointer -ffast-math -fno-rtti -fno-exceptions -std=gnu++17 -fpermissive"
HOME_FLAGS="$ARCH -Os -g -Wall -Wextra -std=gnu11 -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-common"

step=setup
reported=0
fail() { echo "hud-arm9-cost: FAIL at step \"$step\": $*" >&2; reported=1; exit 1; }
on_exit() {
	rc=$?
	[ "$rc" -eq 0 ] || [ "$reported" -eq 1 ] || echo "hud-arm9-cost: FAIL (exit $rc) at step \"$step\"" >&2
}
trap on_exit EXIT

OUT=${1:-}
if [ -z "$OUT" ]; then
	OUT=$(mktemp -d "${TMPDIR:-/tmp}/hud-arm9-cost.XXXXXX") || fail "cannot make a temporary directory"
fi
mkdir -p "$OUT" || fail "cannot create $OUT"
OUT=$(cd "$OUT" && pwd)

for t in gcc g++ nm objdump; do
	[ -x "$X$t" ] || fail "missing $X$t (set DEVKITARM)"
done
command -v "$HOSTCC" >/dev/null 2>&1 || fail "no host C compiler \"$HOSTCC\" (set HOSTCC)"
command -v "$PYTHON" >/dev/null 2>&1 || fail "no \"$PYTHON\" (set PYTHON)"
[ -f "$HEADER" ] || fail "no $HEADER"
[ -f "$DRIVER" ] && [ -f "$COUNT" ] || fail "tools/hud/hud_arm9_driver.c or thumb_count.py is missing"

sha256_of() {
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
	elif command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
	elif command -v openssl >/dev/null 2>&1; then openssl dgst -sha256 "$1" | sed 's/^.*= *//'
	else fail "no SHA-256 tool (sha256sum, shasum or openssl)"
	fi
}

# 1. One snapshot of the header for the whole run (it may be edited meanwhile).
step="snapshot hudCore.h"
mkdir -p "$OUT/include/common"
cp "$HEADER" "$OUT/include/common/hudCore.h"
SHA=$(sha256_of "$OUT/include/common/hudCore.h")
INC="-I$OUT/include"
echo "hud-arm9-cost: output in $OUT"
echo "hud-arm9-cost: hudCore.h sha256 $SHA"

cat > "$OUT/bare.ld" <<'EOF'
/* Bare-metal ARM9 image in DS main RAM; the interpreter maps it and puts the
 * stack at the top of main RAM. */
ENTRY(_start)
MEMORY { MAIN (rwx) : ORIGIN = 0x02000000, LENGTH = 0x003F0000 }
SECTIONS
{
	.text   : ALIGN(32) { *(.text._start) *(.text .text.*) } > MAIN
	.rodata : ALIGN(32) { *(.rodata .rodata.*) } > MAIN
	.data   : ALIGN(32) { *(.data .data.*) } > MAIN
	.bss    : ALIGN(32) { *(.bss .bss.*) *(COMMON) } > MAIN
	/DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.init_array*) *(.fini_array*) }
}
EOF

# arm_build NAME LANG FLAGS DEFINES: compile, refuse any undefined symbol, link.
arm_build() {
	name=$1; lang=$2; flags=$3; defs=$4
	if [ "$lang" = c++ ]; then
		# shellcheck disable=SC2086
		"${X}g++" -x c++ $flags -DARM9 $defs $INC -c "$DRIVER" -o "$OUT/$name.o" || fail "compile $name"
	else
		# shellcheck disable=SC2086
		"${X}gcc" $flags -DARM9 $defs $INC -c "$DRIVER" -o "$OUT/$name.o" || fail "compile $name"
	fi
	undef=$("${X}nm" -u "$OUT/$name.o") || fail "nm $name"
	[ -z "$undef" ] || fail "$name needs library symbols (bare metal has none):
$undef"
	# shellcheck disable=SC2086
	"${X}gcc" $ARCH -nostdlib -nostartfiles -Wl,--no-warn-rwx-segments -Wl,-T,"$OUT/bare.ld" \
		"$OUT/$name.o" -o "$OUT/$name.elf" || fail "link $name (bare metal: no C library, no libgcc)"
}

# 2. The interpreter's unit tests.
step="build the unit tests"
arm_build st_menu c++ "$MENU_FLAGS" -DHUD_ARM9_SELFTEST
arm_build st_home c "$HOME_FLAGS" -DHUD_ARM9_SELFTEST
"$HOSTCC" -std=gnu11 -O1 -Wall -Wextra -DHUD_ARM9_HOST -DHUD_ARM9_SELFTEST $INC "$DRIVER" -o "$OUT/st_host" ||
	fail "host build of the unit tests"
"$OUT/st_host" > "$OUT/st_host.txt" || fail "host unit-test reference"

# 3. The driver.
step="build the driver"
arm_build hud_menu c++ "$MENU_FLAGS" ""
arm_build hud_home c "$HOME_FLAGS" ""
"$HOSTCC" -std=gnu11 -O2 -Wall -Wextra -DHUD_ARM9_HOST $INC "$DRIVER" -o "$OUT/hud_host_c" || fail "host C build"
"$HOSTCC" -x c++ -std=gnu++17 -O2 -Wall -fno-exceptions -fno-rtti -DHUD_ARM9_HOST $INC "$DRIVER" -o "$OUT/hud_host_cxx" ||
	fail "host C++ build"
"$OUT/hud_host_c" > "$OUT/hud_host.txt" || fail "host C run"
"$OUT/hud_host_cxx" > "$OUT/hud_host_cxx.txt" || fail "host C++ run"
cmp -s "$OUT/hud_host.txt" "$OUT/hud_host_cxx.txt" || fail "the host C and C++ builds disagree on the frame digests"
echo "hud-arm9-cost: host C and C++ builds agree on every frame digest"

# 4. Unit tests in the interpreter.
step="interpreter unit tests"
"$PYTHON" "$COUNT" selftest --elf "$OUT/st_menu.elf" --host "$OUT/st_host.txt" --label "menu flags" \
	--objdump "${X}objdump" --coverage-out "$OUT/cov_menu.json" || fail "unit tests, menu flags"
"$PYTHON" "$COUNT" selftest --elf "$OUT/st_home.elf" --host "$OUT/st_host.txt" --label "Home flags" \
	--objdump "${X}objdump" --coverage-out "$OUT/cov_home.json" || fail "unit tests, Home flags"

# 5. The counts.
step="count the menu build"
# The menu also prices its own placement (HUD step 2): the tick in ITCM
# (romsel_dsimenutheme/arm9/source/navHudTick.itcm.cpp) and the VBlank stack in
# DTCM; the core stays in main RAM (32-byte aligned: DTCM is the main stack's).
"$PYTHON" "$COUNT" measure --elf "$OUT/hud_menu.elf" --host "$OUT/hud_host.txt" --label menu \
	--flags "C++, $MENU_FLAGS" --objdump "${X}objdump" --coverage "$OUT/cov_menu.json" --coverage "$OUT/cov_home.json" \
	--json "$OUT/menu.json" --csv "$OUT/menu-calls.csv" --header-sha "$SHA" --tcm || fail "menu build"
step="count the Home build"
"$PYTHON" "$COUNT" measure --elf "$OUT/hud_home.elf" --host "$OUT/hud_host.txt" --label Home \
	--flags "C, $HOME_FLAGS" --objdump "${X}objdump" --coverage "$OUT/cov_menu.json" --coverage "$OUT/cov_home.json" \
	--json "$OUT/home.json" --csv "$OUT/home-calls.csv" --header-sha "$SHA" || fail "Home build"
step="summary"
"$PYTHON" "$COUNT" report --json "$OUT/menu.json" --json "$OUT/home.json" || fail "summary"
echo
echo "hud-arm9-cost: done; every counted call is in $OUT/menu-calls.csv and $OUT/home-calls.csv"

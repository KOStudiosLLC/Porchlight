#!/bin/sh
# sync-hud-core.sh - Home's copy of the one HUD core (HUD-SYSTEM-SPEC.md 5.1).
#
#   tools/hud/sync-hud-core.sh <home-suspend-root | copy.h>              write Home's copy
#   tools/hud/sync-hud-core.sh --check <home-suspend-root | copy.h>      fail unless it matches
#   tools/hud/sync-hud-core.sh --check-copy <home-suspend-root | copy.h> the copy alone (Home's side)
#
# The canonical file is universal/include/common/hudCore.h in this repository.
# Home's copy (home-suspend/retail/common/include/hud_core.h) is a 6-line banner
# carrying the canonical file's SHA-256, then the canonical file byte for byte:
# a whole header rather than generated constants, because the queue, priority
# and lid logic must be identical too, not only the numbers.
#
# --check fails loudly (exit 1, and says which) when either:
#   - the copy's body no longer matches its own banner: someone edited Home's copy;
#   - the banner does not match the canonical file: the canonical moved on and the
#     copy was not re-synced.
# --check-copy runs only the first test, for a tree that has Home but not the menu.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
CANON="$ROOT/universal/include/common/hudCore.h"
REL=retail/common/include/hud_core.h
BANNER_LINES=6

die() { echo "sync-hud-core: FAIL: $*" >&2; exit 1; }

sha256_of() {   # file -> hex digest on stdout
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
	elif command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
	elif command -v openssl >/dev/null 2>&1; then openssl dgst -sha256 "$1" | sed 's/^.*= *//'
	else echo "sync-hud-core: no SHA-256 tool (sha256sum, shasum or openssl)" >&2; exit 2
	fi
}

target_of() {   # a .h path is used as is; anything else is a home-suspend root
	case "$1" in
		*.h) echo "$1" ;;
		*) echo "$1/$REL" ;;
	esac
}

check_copy() {   # copy -> the banner's hash on stdout, or fail
	copy=$1
	[ -f "$copy" ] || die "no copy at $copy (run: tools/hud/sync-hud-core.sh <home-suspend-root>)"
	banner=$(sed -n 5p "$copy")
	want=$(printf '%s\n' "$banner" | sed -n 's/^ \* canonical-sha256: \([0-9a-f]\{64\}\)$/\1/p')
	[ -n "$want" ] || die "$copy has no canonical-sha256 banner on line 5; it was not written by this script"
	body=$(mktemp "${TMPDIR:-/tmp}/hud-core-body.XXXXXX")
	tail -n +$((BANNER_LINES + 1)) "$copy" > "$body"
	got=$(sha256_of "$body")
	rm -f "$body"
	[ "$got" = "$want" ] || die "Home's copy was edited: its body hashes to $got, its banner says $want. Make the change in universal/include/common/hudCore.h and re-sync"
	echo "$want"
}

mode=sync
case "${1:-}" in
	--check) mode=check; shift ;;
	--check-copy) mode=copy; shift ;;
	-h|--help|"") sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; [ -n "${1:-}" ] && exit 0; exit 2 ;;
esac
[ $# -eq 1 ] || die "expected one <home-suspend-root | copy.h>"
COPY=$(target_of "$1")
[ -f "$CANON" ] || [ "$mode" = copy ] || die "canonical file missing: $CANON"

case "$mode" in
sync)
	[ -d "$(dirname "$COPY")" ] || die "no directory for $COPY"
	canon=$(sha256_of "$CANON")
	tmp="$COPY.tmp.$$"
	{
		echo "/* GENERATED - DO NOT EDIT. Home's copy of the menu's one HUD core."
		echo " * Source: universal/include/common/hudCore.h in the menu repository."
		echo " * Change it there and run tools/hud/sync-hud-core.sh <home-suspend-root>;"
		echo " * sync-hud-core.sh --check fails loudly if this copy drifts from it."
		echo " * canonical-sha256: $canon"
		echo " */"
		cat "$CANON"
	} > "$tmp"
	mv "$tmp" "$COPY"
	check_copy "$COPY" > /dev/null
	echo "sync-hud-core: wrote $COPY ($canon)"
	;;
check)
	want=$(check_copy "$COPY")
	canon=$(sha256_of "$CANON")
	[ "$want" = "$canon" ] || die "Home's copy is stale: its banner says $want, the canonical hudCore.h is $canon. Re-sync: tools/hud/sync-hud-core.sh <home-suspend-root>"
	echo "sync-hud-core: OK $COPY matches the canonical hudCore.h ($canon)"
	;;
copy)
	want=$(check_copy "$COPY")
	echo "sync-hud-core: OK $COPY matches its own banner ($want)"
	;;
esac

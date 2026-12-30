#!/bin/sh
# From this checkout only. Set TMPDIR to a folder for the two small host binaries.
set -eu
cd "$(dirname "$0")/.."
dest=$(mktemp -d "${TMPDIR:-/tmp}/closed-room.XXXXXX")
for kind in ds keeper; do
    flags=
    if [ "$kind" = keeper ]; then flags=-DHSV_KEPT; fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -Iretail/common/include -Iretail/homesupervisor/source tools/closed_room_test.c -o "$dest/$kind" || { echo "compile $kind failed" >&2; exit 1; }
    "$dest/$kind"
done

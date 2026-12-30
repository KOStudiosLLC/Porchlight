#!/bin/sh
# pack.sh TARGET OUTPUT NITRODATA ICON TITLE : the loader's file, with its list of names and places at the beginning of a 4 KB page.
# That list is looked up at every file the loader opens. It takes 3.9 KB and the card is read by 4 KB: where it begins with a page
# one read has all of it, anywhere else it takes two or three, again and again. So the ARM9's part is made longer by what is
# missing (arm9/pad.bin, in pad_bin.s). OUTPUT appears only when the list lies right.
# The header's version, 1: the console's restart may open this loader itself for a game (common/include/home_next.h).
set -eu
target=$1 output=$2 data=$3 icon=$4 title=$5
trial=$output.trial

pack() {
	ndstool -c "$trial" -7 "arm7/$target.elf" -9 "arm9/$target.elf" -d "$data" -b "$icon" "$title" \
		-g KBSE 01 "NDSBOOTSTRAP" 1 -z 80040000 -u 00030004 -a 00000138 -p 00000001
	list=$(od -An -tu4 -j64 -N4 "$trial" | tr -d ' ')
	over=$((list % 4096))
}

pack
if [ "$over" -ne 0 ]; then
	had=$(wc -c < arm9/pad.bin | tr -d ' ')
	pad=$(((had + 4096 - over) % 4096))
	echo "pack.sh: the list of names and places is $over bytes into a page, $pad bytes put in (were $had)"
	head -c "$pad" /dev/zero > arm9/pad.bin
	"${MAKE:-make}" -C arm9
	pack
fi
if [ "$over" -ne 0 ]; then
	echo "pack.sh: the list of names and places is still $over bytes into a page" >&2
	exit 1
fi
mv "$trial" "$output"

// The menu's own (romsel_dsimenutheme/arm9/source/graphics/fontMapRead.h), here once more: the start program is built from title/ and universal/ alone.
// NFTR character maps (PAMC blocks) into a font's tile -> character table.
// Shared by FontGraphic.cpp and tools/host-tests/font_map_test.py, which
// checks it against the per-character reads it replaced on the menu's fonts.
#pragma once
#include <stdio.h>
#include <stdint.h>
#include <new>

// must: a refused request ends the program; else false, and the table is not whole. False in any case for a file whose maps lead back:
// it is damaged, and its letters would be another's.
static inline bool nftrReadMaps(FILE *file, uint32_t fileSize, uint16_t *fontMap, int tileAmount, bool must = true)
{
	typedef uint16_t u16;
	typedef uint32_t u32;
	fseek(file, 0x28, SEEK_SET);
	u32 locPAMC = 0, mapType = 0, before = 0;
	fread(&locPAMC, 4, 1, file);

	// Each map stands behind the one before it; a file that leads back to one would be read for ever.
	while (locPAMC > before && locPAMC < fileSize) {
		u16 firstChar = 1, lastChar = 0;
		before = locPAMC;
		fseek(file, locPAMC, SEEK_SET);
		fread(&firstChar, 2, 1, file);
		fread(&lastChar, 2, 1, file);
		fread(&mapType, 4, 1, file);
		if (fread(&locPAMC, 4, 1, file) != 1) { locPAMC = 0; break; }   // cut short: the letters up to here are good

		switch(mapType) {
			case 0: {
				u16 firstTile = 0xFFFF;
				fread(&firstTile, 2, 1, file);
				for (unsigned i=firstChar;i<=lastChar;i++) {
					if (firstTile+(i-firstChar) < (unsigned)tileAmount)
						fontMap[firstTile+(i-firstChar)] = i;
				}
				break;
			} case 1: {
				// The whole table in one read (a 2-byte fread per character
				// took seconds of the start-up for a large font). A table the
				// file cuts short maps only the characters it holds.
				if (firstChar <= lastChar) {
					const unsigned count = lastChar - firstChar + 1u;
					u16 *tiles = must ? new u16[count] : new (std::nothrow) u16[count];
					if (!tiles) return false;
					const size_t got = fread(tiles, 2, count, file);
					for (size_t k = 0; k < got; k++) {
						if (tiles[k] < tileAmount)
							fontMap[tiles[k]] = firstChar + k;
					}
					delete[] tiles;
				}
				break;
			} case 2: {
				u16 groupAmount = 0;
				fread(&groupAmount, 2, 1, file);
				if (groupAmount) {
					u16 *pairs = must ? new u16[2u * groupAmount] : new (std::nothrow) u16[2u * groupAmount];   // charNo, tileNo
					if (!pairs) return false;
					const size_t got = fread(pairs, 4, groupAmount, file);
					for (size_t k = 0; k < got; k++) {
						const u16 charNo = pairs[2 * k], tileNo = pairs[2 * k + 1];
						if (tileNo < tileAmount)
							fontMap[tileNo] = charNo;
					}
					delete[] pairs;
				}
				break;
			}
		}
	}
	return !locPAMC || locPAMC > before;
}

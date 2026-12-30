#pragma once
// widescreen.pck: patches that make a DS game fill a wide screen. ".PCK", how many, then from 16 on one entry of 16 bytes for
// each, sorted by game code and check sum: code, check sum of the header, place, length, flags, one byte (resources/pack.py).
// The numbers are checked against the file: a cut one made the menu ask for gigabytes and end, or look for ever.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace WidescreenPack {
constexpr uint32_t Most = 0x8000;      // the loader's room for all codes of a game is no larger

// The patch for this game: the one for this very version, or the one for all of them (0xFFFF). False: there is none.
inline bool find(FILE *file, const char *tid, uint16_t crc, uint32_t &offset, uint32_t &size) {
	struct __attribute__((packed)) { char tid[4]; uint16_t crc; uint32_t offset, size; uint8_t flags, none; } e;   // as pack.py writes it
	static_assert(sizeof(e) == 16, "an entry of widescreen.pck is 16 bytes");
	char sign[4];
	uint32_t count = 0;
	if (fseek(file, 0, SEEK_END) != 0) return false;
	const long length = ftell(file);
	if (length < 32 || fseek(file, 0, SEEK_SET) != 0 || fread(sign, 1, 4, file) != 4 || memcmp(sign, ".PCK", 4) != 0
	 || fread(&count, 4, 1, file) != 1) return false;
	const uint32_t bytes = length, room = (bytes - 16) / 16;
	for (const uint16_t want : {crc, uint16_t(0xFFFF)}) {
		uint32_t left = 0, right = count < room ? count : room;
		while (left < right) {
			const uint32_t mid = left + (right - left) / 2;
			if (fseek(file, 16 + mid * 16, SEEK_SET) != 0 || fread(&e, sizeof(e), 1, file) != 1) return false;
			const int cmp = memcmp(e.tid, tid, 4);
			if (cmp == 0 && e.crc == want) {
				// of no length: the game needs no codes, only the wide screen
				if (e.offset < 16 || e.offset > bytes || e.size > Most || e.size > bytes - e.offset) return false;
				offset = e.offset; size = e.size;
				return true;
			}
			if (cmp < 0 || (cmp == 0 && e.crc < want)) left = mid + 1;
			else right = mid;
		}
	}
	return false;
}
} // namespace WidescreenPack

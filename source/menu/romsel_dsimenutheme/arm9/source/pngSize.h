// A PNG's own word on how large it is, before anything is asked for it: a photo of a camera under the name of a cover, an icon or a
// preview takes more memory than the console has, and a request that is refused ends the menu.
// Pure (no libnds); tools/card-fuzz runs this.
#pragma once
#include <stdio.h>
#include <string.h>

inline bool pngFits(const unsigned char *head, size_t bytes, unsigned mostWide, unsigned mostHigh) {
	if (bytes < 24 || memcmp(head, "\x89PNG", 4) != 0 || memcmp(head + 12, "IHDR", 4) != 0) return false;
	const auto number = [head](int at) { return (unsigned)head[at] << 24 | head[at + 1] << 16 | head[at + 2] << 8 | head[at + 3]; };
	const unsigned wide = number(16), high = number(20);
	return wide && high && wide <= mostWide && high <= mostHigh;
}
inline bool pngFits(const char *path, unsigned mostWide, unsigned mostHigh, long mostBytes) {
	unsigned char head[24];
	FILE *const file = fopen(path, "rb");
	if (!file) return false;
	const size_t got = fread(head, 1, sizeof head, file);
	const bool fits = pngFits(head, got, mostWide, mostHigh) && fseek(file, 0, SEEK_END) == 0 && ftell(file) <= mostBytes;
	fclose(file);
	return fits;
}

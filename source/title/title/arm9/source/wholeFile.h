// The start program's small files: the console's settings and BIOS copies for games, read and written at a start. A card or a NAND that
// does not answer gives none, and a file is there whole or not at all: whoever finds it later takes it as it is.
#pragma once
#include <stdio.h>
#include <unistd.h>
#include "common/cardMount.h"
#include "common/firmFile.h"

static inline long fileBytes(const char *path) {	// -1: not there
	FILE *f = fopen(path, "rb");
	if (!f) return -1;
	const long bytes = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
	fclose(f);
	return bytes;
}
static inline bool filePart(const char *path, long at, void *to, size_t bytes) {
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	const bool ok = fseek(f, at, SEEK_SET) == 0 && fread(to, 1, bytes, f) == bytes;
	fclose(f);
	return ok;
}
static inline bool fileWhole(const char *path, const void *first, size_t firstBytes, const void *then = NULL, size_t thenBytes = 0) {
	if (!cardRoom(path, firstBytes + thenBytes)) {	// a full card is not searched for a place at every start; the old file's own may do
		remove(path);
		if (!cardRoom(path, firstBytes + thenBytes)) return false;
	}
	FILE *f = fopen(path, "wb");
	if (!f) return false;
	bool ok = fwrite(first, 1, firstBytes, f) == firstBytes && (!thenBytes || fwrite(then, 1, thenBytes, f) == thenBytes);
	firmFile(f, path);
	ok = !ferror(f) && ok;	// a full card is only known now, and fclose() says nothing of it any more
	ok = fclose(f) == 0 && ok;
	if (!ok) remove(path);
	return ok;
}

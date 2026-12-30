// The table of colours chosen in Settings, for the start program, Settings and the manual: _nds/colorLut/currentSetting.txt names
// it, <name>.lut beside it is 64 KB. A name that is none, a file of another size or one the card does not give: no table.
#pragma once
#include <nds/ndstypes.h>
#include <stdio.h>
#include <new>
#include <string>

static inline u16 *colorTableRead(const char *card, std::string *is = nullptr) {
	char name[128] = {0}, path[256];
	snprintf(path, sizeof path, "%s:/_nds/colorLut/currentSetting.txt", card);
	FILE *file = fopen(path, "rb");
	if (!file) return nullptr;
	fread(name, 1, sizeof name - 1, file);
	fclose(file);
	if (is) *is = name;

	snprintf(path, sizeof path, "%s:/_nds/colorLut/%s.lut", card, name);
	file = fopen(path, "rb");
	if (!file) return nullptr;
	u16 *table = nullptr;
	fseek(file, 0, SEEK_END);
	if (ftell(file) == 0x10000 && (table = new (std::nothrow) u16[0x10000 / sizeof(u16)])) {
		fseek(file, 0, SEEK_SET);
		if (fread(table, 1, 0x10000, file) != 0x10000) {
			delete[] table;
			table = nullptr;
		}
	}
	fclose(file);
	return table;
}

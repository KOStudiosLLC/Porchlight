// Luma3DS starts Porchlight when a 3DS is turned on. Its own file is changed in place: its comments and its length stay.
// False: no such file, or not both lines in it. For Settings and the menu.
#pragma once
#include <stdio.h>
#include <string.h>
#include <string>

static bool lumaAutobootDsi(const char *path)
{
	FILE* file = fopen(path, "r+");
	if (!file) return false;

	std::string lumaConfig(0x2000, '\0');
	lumaConfig.resize(fread(&lumaConfig[0], 1, lumaConfig.size(), file));

	const char *const lines[2][2] = {{"autoboot_mode = ", "dsi"}, {"autoboot_dsi_titleid = ", "0003000453524c41"}};
	size_t at[2], from = 0;
	bool done = true;
	for (int i = 0; i < 2 && done; i++) {
		at[i] = lumaConfig.find(lines[i][0], from);
		done = at[i] != std::string::npos && (at[i] += strlen(lines[i][0])) + strlen(lines[i][1]) <= lumaConfig.size();
		from = at[i];
	}
	for (int i = 0; i < 2 && done; i++) {
		done = fseek(file, at[i], SEEK_SET) == 0 && fwrite(lines[i][1], 1, strlen(lines[i][1]), file) == strlen(lines[i][1]);
	}
	return fclose(file) == 0 && done;
}

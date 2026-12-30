#pragma once
// Whoever has chosen in Settings need not be asked by the menu any more: "asked" in update/wifi.bin (the menu's porchlight/porchWifi.h,
// the eighth number of 512 bytes). Settings does it as it saves, the menu as it takes over what was chosen over a held game.
#include "common/firmFile.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
static inline bool updatesAsked(void) {
	static uint32_t b[128];
	FILE *f = fopen("/_nds/TWiLightMenu/update/wifi.bin", "r+b"); const bool there = f && fread(b, 1, sizeof b, f) == sizeof b && !memcmp(b, "PWF1", 4);
	if (!there) {
		if (f) fclose(f);
		mkdir("/_nds/TWiLightMenu/update", 0777); memset(b, 0, sizeof b); memcpy(b, "PWF1", 4); f = fopen("/_nds/TWiLightMenu/update/wifi.bin", "wb");
	}
	if (!f) return false;
	b[7] = 1; rewind(f);
	const bool ok = fwrite(b, 1, sizeof b, f) == sizeof b && !fflush(f);
	if (ok) { if (!there) firmFile(f, "/_nds/TWiLightMenu/update/wifi.bin"); fsync(fileno(f)); }
	return !fclose(f) && ok;
}

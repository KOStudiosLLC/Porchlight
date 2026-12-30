// Home guest variant, lever L4 (STUDY-A-MENU-AS-HOME.md section 7).
//
// Two tables that were compiled into the image are read from storage instead,
// so their bytes leave the resident arena (they cost heap, which lives in the
// lent card cache during Home, and only while in use):
//  - the pre-rendered Back arrow's run-length blob (84,953 chosen-camera bytes;
//    92,763 with the shared-camera diagnostic), loaded once
//    on first draw; if it cannot be read the arrow simply does not draw;
//  - the game-code -> save-type table (6,778 entries, 54,224 bytes), searched
//    in 4 KiB chunks when a save file is created, never held in memory.
// Files: guest-storage/backarrow.bin and guest-storage/romlist.bin, generated
// from the same headers by tools/home-guest/make-guest-storage.py; the Home
// pack pipeline (study WP8) ships them. The normal build keeps both in the
// image and is unaffected.
#if defined(HOME_GUEST) && HOME_GUEST_ASSETS_ON_STORAGE
#include <nds/ndstypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "navBackArrowFrames.h"
#include "homeGuest/assetsOnStorage.h"

namespace {
const uint8_t *s_arrow = nullptr;
bool s_arrowTried = false;
}

const uint8_t *navBackArrowBytes() {
	if (s_arrow || s_arrowTried) return s_arrow;
	s_arrowTried = true;
	FILE *f = fopen(HOME_GUEST_STORAGE "backarrow.bin", "rb");
	if (!f) return nullptr;
	uint8_t *buf = (uint8_t *)malloc(NavBackArrowFrames::Bytes_size);
	const bool ok = buf && fread(buf, 1, NavBackArrowFrames::Bytes_size, f) == NavBackArrowFrames::Bytes_size && fgetc(f) == EOF;
	fclose(f);
	if (!ok) { free(buf); return nullptr; }
	s_arrow = buf;
	return s_arrow;
}

u32 romListSaveMemType(u32 gameCode) {
	FILE *f = fopen(HOME_GUEST_STORAGE "romlist.bin", "rb");
	if (!f) return 0xFFFFFFFF;
	static u32 chunk[1024]; // 4 KiB: 512 entries of {GameCode, SaveMemType}
	u32 result = 0xFFFFFFFF;
	size_t n;
	while (result == 0xFFFFFFFF && (n = fread(chunk, 8, 512, f)) > 0) {
		for (size_t i = 0; i < n; ++i) {
			if (chunk[i * 2] == gameCode) { result = chunk[i * 2 + 1]; break; }
		}
		if (n < 512) break;
	}
	fclose(f);
	return result;
}
#endif

#pragma once
// porchWifi.h - update/wifi.bin: what the menu and the updates program (updates/) tell each other. Always the same 512 bytes, made firm once and written
// over in place from then on, so the power may go at any time. Times are the console's clock in seconds.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "common/firmFile.h"
#include "porchCopied.h"

struct PorchWifi {
	char word[4];
	uint32_t looked;                // when a page answered last
	uint32_t tried;                 // when the menu last started a look by itself: noted before it does
	uint32_t hung, hungTold;        // when the console had to be restarted because the radio did not let go; the one the person was told of
	uint32_t found, foundTold;      // the number of a newer version that is there; the one the menu spoke of
	uint32_t asked;                 // 1: the person has chosen (the question, Settings, or "Check now"). Before that nothing asks the network
	uint32_t met;                   // the day (of the console's clock) on which this menu first stood; the question comes on another one
	uint32_t copied;                // the newest update file somebody copied to the card, by its number; then found is the same. 0: none, or a page had told of that version before
	uint32_t copiedTried;           // the one the menu last started the program for by itself: noted before it does
	PorchUpdate::Refused no;        // the file the program did not take, and why (porchCopied.h)
	uint8_t rest[440];

	static constexpr const char *kPath = "sd:" PORCH_UPDATE "/wifi.bin";
	static constexpr uint32_t kDay = 20 * 3600, kRest = 7 * 24 * 3600;      // between two looks; after a radio that hung
	static bool since(uint32_t then, uint32_t now, uint32_t time) { return !then || now < then || now - then >= time; }     // a clock that was set back counts as time gone by
	bool read(void) { FILE *f = fopen(kPath, "rb"); const bool ok = f && fread(this, 1, sizeof *this, f) == sizeof *this && !memcmp(word, "PWF1", 4); if (f) fclose(f); if (!ok) { memset(this, 0, sizeof *this); memcpy(word, "PWF1", 4); } return ok; }
	bool make(void) {
		if (read()) return true;
		FILE *f = fopen(kPath, "wb"); if (!f) return false;
		const bool ok = fwrite(this, 1, sizeof *this, f) == sizeof *this; firmFile(f, kPath); return !fclose(f) && ok;
	}
	bool save(void) const { FILE *f = fopen(kPath, "r+b"); if (!f) return false; const bool ok = fwrite(this, 1, sizeof *this, f) == sizeof *this && !fflush(f) && !fsync(fileno(f)); return !fclose(f) && ok; }
};
static_assert(sizeof(PorchWifi) == 512, "");

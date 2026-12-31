#include <nds.h>
#include <string>
#include <string.h>
#include <fat.h>
#include "configuration.h"
#include "nitrofs.h"
#include "locations.h"

extern off_t getFileSize(const char* path);
extern off_t getFileSize(FILE* fp);

static const char* getSdatPath(const char* romTid) {
	if (strncmp(romTid, "CDZ", 3) == 0 // Dragon Ball: Origins
	 || strncmp(romTid, "BDB", 3) == 0) { // Dragon Ball: Origins 2
		return "rom:/sound/data.sdat";
	} else if (strncmp(romTid, "AOS", 3) == 0) { // Elite Beat Agents & Osu! Tatakae! Ouendan
		return "rom:/data/sound_data.sdat";
	} else if (strncmp(romTid, "ADA", 3) == 0 // Mainline Gen 4 Pokemon games
			|| strncmp(romTid, "APA", 3) == 0) {
		return "rom:/data/sound/sound_data.sdat";
	} else if (strncmp(romTid, "CPU", 3) == 0) {
		return "rom:/data/sound/pl_sound_data.sdat";
	} else if (strncmp(romTid, "IPK", 3) == 0
			|| strncmp(romTid, "IPG", 3) == 0) {
		return "rom:/data/sound/gs_sound_data.sdat";
	} else if (strncmp(romTid, "A6C", 3) == 0 // MegaMan Star Force
			|| strncmp(romTid, "A6B", 3) == 0 
			|| strncmp(romTid, "A6A", 3) == 0
			|| strncmp(romTid, "YRV", 3) == 0 // MegaMan Star Force 2
			|| strncmp(romTid, "YRW", 3) == 0
			|| strncmp(romTid, "CRB", 3) == 0 // MegaMan Star Force 3
			|| strncmp(romTid, "CRR", 3) == 0) {
		return "rom:/datbin/com/sound_data.sdat";
	} else if (strncmp(romTid, "ASC", 3) == 0) { // Sonic Rush
		return "rom:/snd/sys/sound_data.sdat";
	} else if (strncmp(romTid, "BJM", 3) == 0	// Stitch Jam
			|| strncmp(romTid, "B3I", 3) == 0) { // Stitch Jam 2
		return "rom:/sound_data.sdat";
	} else if (strncmp(romTid, "AYG", 3) == 0) { // Yu-Gi-Oh!: Nightmare Troubadour
		return "rom:/sound/sound_data.sdat";
	}
	return "rom:/NULL.sdat";
}

static u32 getSdatStrmId(const char* romTid) {
	if (strncmp(romTid, "A6C", 3) == 0 // MegaMan Star Force
			|| strncmp(romTid, "A6B", 3) == 0 
			|| strncmp(romTid, "A6A", 3) == 0) {
		return 0x77;
	} else if (strncmp(romTid, "YRV", 3) == 0 // MegaMan Star Force 2
			|| strncmp(romTid, "YRW", 3) == 0) {
		return 0xA6;
	} else if (strncmp(romTid, "CRB", 3) == 0 // MegaMan Star Force 3
			|| strncmp(romTid, "CRR", 3) == 0) {
		return 0x16F;
	} else if (strncmp(romTid, "ASC", 3) == 0) { // Sonic Rush
		return 0x69;
	} else if (strcmp(romTid, "AOSJ") == 0) { // Osu! Tatakae! Ouendan
		return 0x102;
	} else if (strncmp(romTid, "AYG", 3) == 0) { // Yu-Gi-Oh!: Nightmare Troubadour
		return (romTid[3] == 'P') ? 0x102 : 0x107;
	}
	return 0xFFFFFFFF;
}

bool loadPreLoadSettings(configuration* conf, const char* pckPath, const char* romTid, const u16 headerCRC) {
	FILE *file = NULL;
	bool openSdat = false;

	if (strncmp(romTid, "CLF", 3) == 0) { // Code Lyoko: Fall of X.A.N.A.
		if (romFSInit(conf->ndsPath)) {
			file = fopen("rom:/data.bf", "rb");
		}
	} else
	// Pre-load sound data
	if (strncmp(romTid, "CDZ", 3) == 0 // Dragon Ball: Origins
	 || strncmp(romTid, "BDB", 3) == 0 // Dragon Ball: Origins 2
	 || strncmp(romTid, "ADA", 3) == 0 // Mainline Gen 4 Pokemon games
	 || strncmp(romTid, "APA", 3) == 0
	 || strncmp(romTid, "CPU", 3) == 0
	 || strncmp(romTid, "IPK", 3) == 0
	 || strncmp(romTid, "IPG", 3) == 0) {
		openSdat = true;
	} else if (conf->consoleModel > 0 &&
			  (strncmp(romTid, "BJM", 3) == 0	// Stitch Jam
			|| strncmp(romTid, "B3I", 3) == 0)) { // Stitch Jam 2
		openSdat = true;
	} else if (conf->consoleModel > 0 && strncmp(romTid, "B3R", 3) == 0) { // Pokemon Ranger: Guardian Signs
		if (romFSInit(conf->ndsPath)) {
			file = fopen((romTid[3] == 'J') ? "rom:/data/data_game.acf": "rom:/data/data_game_us.acf", "rb");
		}
	}

	if (openSdat) {
		if (romFSInit(conf->ndsPath)) {
			file = fopen(getSdatPath(romTid), "rb");
		}
	}

	if (file) {
		conf->dataToPreloadAddr[0] = offsetOfOpenedNitroFile;
		conf->dataToPreloadSize[0] = getFileSize(file);
		// conf->dataToPreloadFrame = 0;
		fclose(file);
		if (strncmp(romTid, "BDB", 3) == 0) {
			file = fopen("rom:/sound/datastr.sdat", "rb");
			if (file) {
				conf->dataToPreloadAddr[1] = offsetOfOpenedNitroFile;
				conf->dataToPreloadSize[1] = getFileSize(file);
				fclose(file);
			}
		}
		return true;
	}

	file = fopen(pckPath, "rb");
	if (!file) {
		return false;
	}

	char buf[5] = {0};
	fread(buf, 1, 4, file);
	if (strcmp(buf, ".PCK") != 0) {
		return false;
	}

	u32 fileCount;
	fread(&fileCount, 1, sizeof(fileCount), file);

	u32 offset = 0, size = 0;

	// Try binary search for the game
	int left = 0;
	int right = fileCount;

	while (left <= right) {
		fseek(file, 16 + left * 16, SEEK_SET);
		fread(buf, 1, 4, file);
		int cmp = strcmp(buf, romTid);
		if (cmp == 0) { // TID matches, check CRC
			u16 crc;
			fread(&crc, 1, sizeof(crc), file);

			if (crc == headerCRC) { // CRC matches
				fread(&offset, 1, sizeof(offset), file);
				fread(&size, 1, sizeof(size), file);
				break;
			} else {
				left++;
			}
		} else {
			left++;
		}
	}

	if (offset > 0) {
		if (size > 0x20) {
			size = 0x20;
		}
		fseek(file, offset, SEEK_SET);
		u32 *buffer = new u32[size/4];
		fread(buffer, 1, size, file);

		for (u32 i = 0; i < size/8; i++) {
			conf->dataToPreloadAddr[i] = buffer[0+(i*2)];
			conf->dataToPreloadSize[i] = buffer[1+(i*2)];
		}
		// conf->dataToPreloadFrame = (size == 0xC) ? buffer[2] : 0;
		delete[] buffer;
	} else {
		fclose(file);
		return false;
	}

	fclose(file);
	return true;
}

void loadAsyncLoadSettings(configuration* conf, const char* romTid, const u16 headerCRC) {
	if (conf->asyncCardRead == 0) {
		return;
	}

	// Set data to be asynchrously loadable
	FILE *file = NULL;
	u32 sizeOverride = 0;
	u32 sdatFileId = getSdatStrmId(romTid);
	bool readStrmFile = false;

	if (sdatFileId != 0xFFFFFFFF) {
		if (romFSInit(conf->ndsPath)) {
			file = fopen(getSdatPath(romTid), "rb");
			readStrmFile = true;
		}
	} /* else if (strncmp(romTid, "DSY", 3) == 0) { // System Flaw
		if (romFSInit(conf->ndsPath)) {
			file = fopen("rom:/data/mobiclip/intro.avi.mods", "rb");
		}
	} */

	if (file && readStrmFile) {
		const u32 sdatSize = getFileSize(file);
		u32 sdatFatOffset = 0;
		u32 sdatFatString = 0;
		u32 sdatFatSize = 0;
		u32 sdatFatFiles = 0;

		fseek(file, 0x20, SEEK_SET);
		fread(&sdatFatOffset, 1, sizeof(u32), file);
		fseek(file, sdatFatOffset, SEEK_SET);
		fread(&sdatFatString, 1, sizeof(u32), file);
		if (sdatFatString == 0x20544146) { // 'FAT '
			fread(&sdatFatSize, 1, sizeof(u32), file);
			fread(&sdatFatFiles, 1, sizeof(u32), file);
			sdatFatOffset += 0xC;
			sdatFatSize -= 0xC;

			// Fast method
			if (sdatFileId == 0xFFFFFFFF) {
				sdatFatSize -= 0x10;
				sdatFatOffset += sdatFatSize;
			} else {
				sdatFatOffset += 0x10*sdatFileId;
			}

			fseek(file, sdatFatOffset, SEEK_SET);
			u32 info[4];
			fread(info, 4, sizeof(u32), file);
			fseek(file, info[0], SEEK_SET);
			u32 string = 0;
			fread(&string, 1, sizeof(u32), file);
			if (string == 0x4D525453) { // 'STRM'
				offsetOfOpenedNitroFile += info[0];
				sizeOverride = (sdatFileId == 0xFFFFFFFF) ? info[1] : (sdatSize-info[0]);
			}

			// Slow method
			/* for (u32 i = 0; i < sdatFatFiles; i++) {
				fseek(file, sdatFatOffset, SEEK_SET);
				u32 info[4];
				fread(info, 4, sizeof(u32), file);
				fseek(file, info[0], SEEK_SET);
				u32 string = 0;
				fread(&string, 1, sizeof(u32), file);
				if (string == 0x4D525453) { // 'STRM'
					offsetOfOpenedNitroFile += info[0];
					sizeOverride = info[1];
					break;
				}
				sdatFatOffset += 0x10;
			} */

			if (sizeOverride == 0) {
				fclose(file);
			}
		} else {
			fclose(file);
		}
	}

	if (file) {
		conf->asyncDataAddr[0] = offsetOfOpenedNitroFile;
		conf->asyncDataSize[0] = sizeOverride ? sizeOverride : getFileSize(file);
		fclose(file);
		/* if (strncmp(romTid, "DSY", 3) == 0) {
			file = fopen("rom:/data/mobiclip/outro.avi.mods", "rb");
			if (file) {
				conf->asyncDataAddr[1] = offsetOfOpenedNitroFile;
				conf->asyncDataSize[1] = getFileSize(file);
				fclose(file);
			}
		} */
		return;
	}

	/* file = fopen("nitro:/asyncLoadSettings.pck", "rb");
	if (!file) {
		return;
	}

	char buf[5] = {0};
	fread(buf, 1, 4, file);
	if (strcmp(buf, ".PCK") != 0) {
		return;
	}

	u32 fileCount;
	fread(&fileCount, 1, sizeof(fileCount), file);

	u32 offset = 0, size = 0;

	// Try binary search for the game
	int left = 0;
	int right = fileCount;

	while (left <= right) {
		fseek(file, 16 + left * 16, SEEK_SET);
		fread(buf, 1, 4, file);
		int cmp = strcmp(buf, romTid);
		if (cmp == 0) { // TID matches, check CRC
			u16 crc;
			fread(&crc, 1, sizeof(crc), file);

			if (crc == headerCRC) { // CRC matches
				fread(&offset, 1, sizeof(offset), file);
				fread(&size, 1, sizeof(size), file);
				break;
			} else {
				left++;
			}
		} else {
			left++;
		}
	}

	if (offset > 0) {
		if (size > 0x10) {
			size = 0x10;
		}
		fseek(file, offset, SEEK_SET);
		u32 *buffer = new u32[size/4];
		fread(buffer, 1, size, file);

		for (u32 i = 0; i < size/8; i++) {
			conf->asyncDataAddr[i] = buffer[0+(i*2)];
			conf->asyncDataSize[i] = buffer[1+(i*2)];
		}
		delete[] buffer;
	}

	fclose(file); */
}

// The start's second half walks through an IPS file without looking where it ends or what it writes on (bootloaderi, ips.c).
// Here the same way with an eye on both: every change has to stay in the part of the game that it is for.
static bool ipsGood(const char* path, const char* ndsPath, const u32 size) {
	static u8 ips[0x1000+8];
	u32 header[0x40/4];
	if (size < 5+3 || size > 0x1000) return false;
	FILE* file = fopen(ndsPath, "rb");
	if (!file) return false;
	bool good = fread(header, 1, sizeof(header), file) == sizeof(header);
	fclose(file);
	file = good ? fopen(path, "rb") : NULL;
	if (!file) return false;
	good = fread(ips, 1, size, file) == size;
	fclose(file);
	if (!good || memcmp(ips, "PATCH", 5) != 0) return false;

	const u32* const arm9 = &header[0x20/4];	// in the file, start, in memory, length
	const u32* const arm7 = &header[0x30/4];
	const bool arm9Only = ips[size-1] == 0xA9;
	const u32 arm9Room = arm9[2] < IPS_LOCATION ? IPS_LOCATION-arm9[2] : 0;	// (what is unpacked is longer than in the file)
	bool begun = false;
	u32 at = 5;
	do {
		if (at+5 > size) return false;
		const u32 offset = ips[at]<<16 | ips[at+1]<<8 | ips[at+2];
		u32 bytes = ips[at+3]<<8 | ips[at+4];
		at += 5;
		if (bytes == 0) {
			if (at+3 > size) return false;
			bytes = ips[at]<<8 | ips[at+1];
			at += 3;
		} else {
			at += bytes;
		}
		if (at+3 > size) return false;

		if (arm9Only || (offset >= arm9[0] && offset-arm9[0] < arm9[3])) {
			const u32 from = arm9Only ? 0x4000 : arm9[0];
			if (offset < from || offset-from+bytes > arm9Room) return false;
		} else if (offset >= arm7[0] && offset-arm7[0] < arm7[3]) {
			if (offset-arm7[0]+bytes > arm7[3]) return false;
		} else if (offset >= arm9[0]+arm9[3] && offset < arm7[0]) {	// overlays
			if (offset+bytes > arm7[0]) return false;
		} else if (begun) {
			return false;
		} else {
			continue;	// (before the first of these it goes nowhere: a new sum for the header)
		}
		begun = true;
	} while (memcmp(ips+at, "EOF", 3) != 0);
	return true;
}

// Has the game's fix a change behind its main program? Only then does the start write the overlays into a file of 10 MB (bootloaderi, ipsHasOverlayPatch):
// for the others nobody needs it, and making it took ten seconds on the console (Kirby Super Star Ultra, 30 Dec 2026). Not read, or not understood: yes.
bool apFixInOverlays(const configuration* conf) {
	extern u8* lz77ImageBuffer;	// (whoever uses it fills it first. Not a buffer of its own: this program's heap already reaches the pictures' place, IMAGES_LOCATION)
	u8* const ips = lz77ImageBuffer;
	u32 header[0x40/4];
	const u32 size = conf->apPatchSize;
	if (size == 0 || size > 0x1000 || (conf->valueBits & BIT(5))) return false;	// (none, or one that is no such list: main.arm7.c useApPatch)
	FILE* file = fopen(conf->ndsPath, "rb");
	if (!file) return true;
	bool good = fread(header, 1, sizeof(header), file) == sizeof(header);
	fclose(file);
	file = good ? fopen(conf->apPatchPath, "rb") : NULL;
	if (!file) return true;
	good = fseek(file, conf->apPatchOffset, SEEK_SET) == 0 && fread(ips, 1, size, file) == size;
	fclose(file);
	if (!good) return true;
	if (ips[size-1] == 0xA9) return false;	// (for the main program alone)
	for (u32 at = 5; at+5 <= size && memcmp(ips+at, "EOF", 3) != 0;) {
		if ((u32)(ips[at]<<16 | ips[at+1]<<8 | ips[at+2]) >= header[0x20/4] + header[0x2C/4]) return true;
		const u32 bytes = ips[at+3]<<8 | ips[at+4];
		at += 5 + (bytes ? bytes : 3);
	}
	return false;
}

// The player's own fix. One that is no such file is passed over, for the next one.
static bool apFixThere(configuration* conf, const bool cheat) {
	const u32 size = getFileSize(conf->apPatchPath);
	if (size == 0 || size > 0x4000 || (!cheat && !ipsGood(conf->apPatchPath, conf->ndsPath, size))) return false;
	conf->apPatchSize = size;
	if (cheat) conf->valueBits |= BIT(5);
	return true;
}

void loadApFix(configuration* conf, const char* bootstrapPath, const char* romTid, const u16 headerCRC) {
	{
		std::string romFilename = conf->ndsPath;
		const size_t last_slash_idx = romFilename.find_last_of("/");
		if (std::string::npos != last_slash_idx)
		{
			romFilename.erase(0, last_slash_idx + 1);
		}

		sprintf(conf->apPatchPath, "%s:/_nds/nds-bootstrap/apFix/%s.ips", conf->bootstrapOnFlashcard ? "fat" : "sd", romFilename.c_str());
		if (apFixThere(conf, false)) return;

		sprintf(conf->apPatchPath, "%s:/_nds/nds-bootstrap/apFix/%s.bin", conf->bootstrapOnFlashcard ? "fat" : "sd", romFilename.c_str());
		if (apFixThere(conf, true)) return;

		sprintf(conf->apPatchPath, "%s:/_nds/nds-bootstrap/apFix/%s-%04X.ips", conf->bootstrapOnFlashcard ? "fat" : "sd", romTid, headerCRC);
		if (apFixThere(conf, false)) return;

		sprintf(conf->apPatchPath, "%s:/_nds/nds-bootstrap/apFix/%s-%04X.ips", conf->bootstrapOnFlashcard ? "fat" : "sd", romTid, 0xFFFF);
		if (apFixThere(conf, false)) return;

		sprintf(conf->apPatchPath, "%s:/_nds/nds-bootstrap/apFix/%s-%04X.bin", conf->bootstrapOnFlashcard ? "fat" : "sd", romTid, headerCRC);
		if (apFixThere(conf, true)) return;

		sprintf(conf->apPatchPath, "%s:/_nds/nds-bootstrap/apFix/%s-%04X.bin", conf->bootstrapOnFlashcard ? "fat" : "sd", romTid, 0xFFFF);
		if (apFixThere(conf, true)) return;

		conf->apPatchPath[0] = 0;
	}

	FILE *file = fopen("nitro:/apfix.pck", "rb");
	if (!file) {
		return;
	}

	char buf[5] = {0};
	fread(buf, 1, 4, file);
	if (strcmp(buf, ".PCK") != 0) {
		return;
	}

	u32 fileCount;
	fread(&fileCount, 1, sizeof(fileCount), file);

	u32 offset = 0, size = 0;
	bool cheatVer = false;

	// Try binary search for the game
	int left = 0;
	int right = fileCount;
	bool tidFound = false;

	// The whole list at once: a seek for each of its hundreds of entries took longer than all the rest here
	u8* list = (fileCount < 0x4000) ? (u8*)calloc(fileCount + 1, 16) : NULL;
	if (!list) {
		fclose(file);
		return;
	}
	fseek(file, 16, SEEK_SET);
	fread(list, 16, fileCount + 1, file);

	while (left <= right) {
		const u8* entry = list + left * 16;
		memcpy(buf, entry, 4);
		int cmp = strcmp(buf, romTid);
		if (cmp == 0) { // TID matches, check other info
			tidFound = true;
			u16 crc;
			memcpy(&crc, entry + 4, sizeof(crc));
			memcpy(&offset, entry + 6, sizeof(offset));
			memcpy(&size, entry + 10, sizeof(size));
			cheatVer = entry[14] & 1;

			if (crc == 0xFFFF || crc == headerCRC) {
				break;
			} else {
				offset = 0, size = 0;
				left++;
			}
		} else if (tidFound) {
			break;
		} else {
			left++;
		}
	}

	free(list);

	if (offset > 0 && size > 0) {
		strcpy(conf->apPatchPath, bootstrapPath);
		conf->apPatchOffset = offsetOfOpenedNitroFile+offset;
		conf->apPatchSize = size;
		if (cheatVer) {
			conf->valueBits |= BIT(5);
		}
	}

	fclose(file);
}

/* void loadApFixPostCardRead(configuration* conf, const char* bootstrapPath, const char* romTid, const u16 headerCRC) {
	FILE *file = fopen("nitro:/apfixPostCardRead.pck", "rb");
	if (!file) {
		return;
	}

	char buf[5] = {0};
	fread(buf, 1, 4, file);
	if (strcmp(buf, ".PCK") != 0) {
		return;
	}

	u32 offset = 0, size = 0;

	// Try binary search for the game
	int left = 0;
	bool tidFound = false;

	while (1) {
		fseek(file, 16 + left * 16, SEEK_SET);
		if (fread(buf, 1, 4, file) == 0) {
			break;
		}
		if (strcmp(buf, romTid) == 0) { // TID matches, check other info
			tidFound = true;
			u16 crc;
			fread(&crc, 1, sizeof(crc), file);
			fread(&offset, 1, sizeof(offset), file);
			fread(&size, 1, sizeof(size), file);

			if (crc == 0xFFFF || crc == headerCRC) {
				break;
			} else {
				offset = 0, size = 0;
				left++;
			}
		} else if ((strcmp(buf, "END") == 0) || tidFound) {
			break;
		} else {
			left++;
		}
	}

	if (offset > 0 && size > 0) {
		sprintf(conf->apPatchPostCardReadPath, bootstrapPath);
		conf->apPatchPostCardReadOffset = offsetOfOpenedNitroFile+offset;
		conf->apPatchPostCardReadSize = size;
	}

	fclose(file);
} */

void loadMobiclipOffsets(configuration* conf, const char* bootstrapPath, const char* romTid, const u8 romVersion, const u16 headerCRC) {
	FILE *file = fopen("nitro:/mobiclipOffsets.pck", "rb");
	if (!file) {
		return;
	}

	char buf[5] = {0};
	fread(buf, 1, 4, file);
	if (strcmp(buf, ".PCK") != 0) {
		return;
	}

	u32 fileCount;
	fread(&fileCount, 1, sizeof(fileCount), file);

	u32 offset = 0, size = 0;

	// Try binary search for the game
	int left = 0;
	int right = fileCount;
	bool tidFound = false;

	while (left <= right) {
		fseek(file, 16 + left * 16, SEEK_SET);
		fread(buf, 1, 4, file);
		int cmp = strcmp(buf, romTid);
		if (cmp == 0) { // TID matches, check other info
			tidFound = true;
			u16 crc;
			u8 ver;
			fread(&crc, 1, sizeof(crc), file);
			fread(&offset, 1, sizeof(offset), file);
			fread(&size, 1, sizeof(size), file);
			fread(&ver, 1, sizeof(ver), file);

			if ((crc == 0xFFFF || crc == headerCRC) && (ver == 0xFF || ver == romVersion)) {
				break;
			} else {
				offset = 0, size = 0;
				left++;
			}
		} else if (tidFound) {
			break;
		} else {
			left++;
		}
	}

	if (offset > 0) {
		if (size > 4) {
			size = 4;
		}

		fseek(file, offset, SEEK_SET);
		u32 buffer = 0;
		fread(&buffer, 1, size, file);

		conf->mobiclipStartOffset = buffer;
		conf->mobiclipEndOffset = buffer+0x5B0;
	}

	fclose(file);
}

void loadDSi2DSSavePatch(configuration* conf, const char* bootstrapPath, const char* romTid, const u8 romVersion, const u16 headerCRC) {
	FILE *file = fopen("nitro:/dsi2dsSavePatches.pck", "rb");
	if (!file) {
		return;
	}

	char buf[5] = {0};
	fread(buf, 1, 4, file);
	if (strcmp(buf, ".PCK") != 0) {
		return;
	}

	u32 fileCount;
	fread(&fileCount, 1, sizeof(fileCount), file);

	u32 offset = 0, size = 0;

	// Try binary search for the game
	int left = 0;
	int right = fileCount;
	bool tidFound = false;

	while (left <= right) {
		fseek(file, 16 + left * 16, SEEK_SET);
		fread(buf, 1, 4, file);
		int cmp = strcmp(buf, romTid);
		if (cmp == 0) { // TID matches, check other info
			tidFound = true;
			u16 crc;
			u8 ver;
			fread(&crc, 1, sizeof(crc), file);
			fread(&offset, 1, sizeof(offset), file);
			fread(&size, 1, sizeof(size), file);
			fread(&ver, 1, sizeof(ver), file);

			if ((crc == 0xFFFF || crc == headerCRC) && (ver == 0xFF || ver == romVersion)) {
				break;
			} else {
				offset = 0, size = 0;
				left++;
			}
		} else if (tidFound) {
			break;
		} else {
			left++;
		}
	}

	if (offset > 0) {
		strcpy(conf->dsi2dsSavePatchPath, bootstrapPath);
		conf->dsi2dsSavePatchOffset = offsetOfOpenedNitroFile+offset;
		conf->dsi2dsSavePatchSize = size;
	}

	fclose(file);
}

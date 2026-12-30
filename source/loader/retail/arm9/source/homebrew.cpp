/*
 * A homebrew program's start (HOMEBREW = 1 in nds-bootstrap.ini). None of what a game needs: no save file, no patches, no
 * card store. Only what Home needs to hold it (retail/common/include/home_keeper.h) and the program's arguments, for the
 * boot code of its own (retail/bootloaderi3).
 */
#ifdef HOME_KEEPER
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <nds.h>
#include "configuration.h"
#include "homeLaunch.h"
#include "home_close.h"
#include "load_crt0.h"
#include "waitScene.h"

extern void homeKeeperLocate(configuration* conf);
extern void homeGuestLocate(configuration* conf, const char* romTid);
extern void brewSaveReady(const configuration* conf, u32 file[4]);
extern bool (*brewSaveAsk)(int what);
extern "C" bool brewPage(int what);

int homebrewPrepare(configuration* conf) {
	struct stat info;
	if (stat(conf->ndsPath, &info) != 0 || info.st_size < 0x200) return -1;
	conf->romSize = info.st_size;
	conf->loaderType = 3;
	conf->dsiMode = 1;
	conf->saveOnFlashcard = false;
	char code[5] = {0};
	u32 head[0x40/4] = {0};
	if (FILE* program = std::fopen(conf->ndsPath, "rb")) {
		std::fread(head, 1, sizeof head, program);
		std::fclose(program);
	}
	std::memcpy(code, &head[0xC/4], 4);
	waitSceneHomebrew(head[0x2C/4] + head[0x3C/4]);
	homeKeeperLocate(conf);
	if (conf->homeKeeperBytes) homeGuestLocate(conf, code);
	/* Home knows a program by both paths (home_game_info.h); one that has no save file is its own */
	if (!conf->savPath || std::strncmp(conf->savPath, "sd:/", 4) != 0 || !conf->savPath[4]) conf->savPath = strdup(conf->ndsPath);
	return 0;
}

static u32 argument(loadCrt0* loader, u32 at, const char* text) {
	const u32 bytes = std::strlen(text) + 1;
	if (at + bytes > sizeof loader->brewArgs) return at;
	std::memcpy(loader->brewArgs + at, text, bytes);
	return at + bytes;
}

/* The kinds of game that an emulator of the DS kind gets as a disk in memory, by the last letters of the name: the name there. */
static const char* diskKind(const char* path) {
	static const char* const kinds[][2] = { {".gen", "BIN"}, {".md", "BIN"}, {".smc", "SMC"}, {".sfc", "SMC"}, {".sms", "SMS"}, {".gg", "GG "}, {".pce", "PCE"} };
	const char* const end = std::strrchr(path, '.');
	for (const auto& k : kinds) if (end && strcasecmp(end, k[0]) == 0) return k[1];
	return nullptr;
}

extern "C" void homebrewHandOver(const configuration* conf, loadCrt0* loader) {
	u32 bytes = argument(loader, 0, conf->ndsPath);
	if (conf->homebrewArg && conf->homebrewArg[0]) bytes = argument(loader, bytes, conf->homebrewArg);
	loader->brewArgBytes = bytes;
	loader->brewHotkey = conf->hotkey;
	struct stat info;
	std::memset(loader->brewDisk, 0, sizeof loader->brewDisk);
	std::memset(loader->brewSaveFile, 0, sizeof loader->brewSaveFile);
	loader->brewSaveFolder = 0;
	const char* const kind = conf->homebrewDisk ? diskKind(conf->homebrewDisk) : nullptr;
	if (kind && stat(conf->homebrewDisk, &info) == 0) {
		loader->brewDisk[0] = info.st_ino;
		loader->brewDisk[1] = info.st_size;
		std::memcpy(loader->brewDiskKind, kind, 4);
		brewSaveAsk = brewPage;
		brewSaveReady(conf, loader->brewSaveFile);
		if (loader->brewSaveFile[1]) {
			const std::string save = conf->homebrewSave;
			if (stat(save.substr(0, save.rfind('/')).c_str(), &info) == 0) loader->brewSaveFolder = info.st_ino;
		}
		if (stat("sd:/snemul.cfg", &info) == 0) {
			loader->brewDisk[2] = info.st_ino;
			loader->brewDisk[3] = info.st_size;
		}
	}
	if (FILE* id = std::fopen("sd:/_nds/nds-bootstrap/srFrontendId.bin", "rb")) {
		std::fread(loader->brewFrontId, sizeof(u32), 2, id);
		std::fclose(id);
	}
	std::memset(loader->brewWayBack, 0, sizeof loader->brewWayBack);
	std::strcpy(loader->brewWayBack, HOME_CLOSE_RETURN_PATH);
	homeBackPrepare(loader->brewWayBack, conf->menuGround);
}
#endif

#include <stdlib.h> // strtol
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
//#include <stdio.h>
#include <nds.h>
#include <nds/arm9/dldi.h>
#include "io_m3_common.h"
#include "io_g6_common.h"
#include "io_sc_common.h"
#include "exptools.h"
#include <string>
#include <string.h>
#include <limits.h> // PATH_MAX
/*#include <nds/ndstypes.h>
#include <nds/fifocommon.h>
#include <nds/arm9/console.h>
#include <nds/debug.h>*/
#include <fat.h>
#include <easysave/ini.hpp>
#include "myDSiMode.h"
#include "blz.h"
#include "lzss.h"
#include "lzx.h"
#include "text.h"
#include "tonccpy.h"
#include "hex.h"
#include "cardengine_header_arm7.h"
#include "cheat_engine.h"
#include "configuration.h"
#include "conf_sd.h"
#include "firm.h"
#include "home_close.h"
#include "home_hud.h"
#include "home_title.h"
#include "waitScene.h"
#include "slot1Take.h"
#include "slot1_file.h"
#include "nitrofs.h"
#include "igm_text.h"
#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO
#include "home_catalogue_io.h"
static void setHomeCatalogue(struct IgmText *text, bool eligible) {
	HomeCatalogueIo *io = (HomeCatalogueIo*)((u8*)text + HOME_CATALOGUE_IO_OFFSET);
	memset(io, 0, sizeof(*io));
	io->magic = HOME_CATALOGUE_IO_MAGIC;
	io->version = HOME_CATALOGUE_IO_VERSION;
	io->bytes = sizeof(*io);
	// Resolve this application-owned catalogue before retail code starts.
	// Paused requests contain offsets only; they cannot choose another file.
	if (!eligible) return;
	const char *path = "sd:/_nds/TWiLightMenu/extras/suspend-catalogue.shc";
	struct stat info;
	if (stat(path, &info) != 0 || !S_ISREG(info.st_mode) || info.st_ino < 2 ||
		info.st_size < 64 || info.st_size > HOME_CATALOGUE_IO_MAX_FILE_BYTES) return;
	FILE *file = fopen(path, "rb");
	if (!file) return;
	u8 header[8];
	const bool valid = fread(header, 1, sizeof(header), file) == sizeof(header) &&
		memcmp(header, "SHC1\1\0\100\0", sizeof(header)) == 0;
	fclose(file);
	if (!valid) return;
	io->fileCluster = info.st_ino;
	io->fileBytes = info.st_size;
}
#endif
#ifdef SUSPEND_HOME_EXPERIMENT
#include "home_data.h"
#include "homeAssets.h"
static_assert(HSV_HUD_LOOK == 0x02AC4848u && HSV_HUD_MAGIC == HOME_LEVELS_MARK && HSV_HUD_VERSION == HOME_LEVELS_VERSION, "Home finds the pill's colours there (HOME_LEVELS_AT)");
static_assert(sizeof(HomeData) <= 1024, "Home metadata must fit the owned IGM tail");
static_assert(sizeof(HomeCarouselAssets) == 1784, "Keep assembly asset allocation in sync");
static void setHomeTitle(struct IgmText *text, const char *path) {
	HomeData *data = (HomeData*)((u8*)text + HOME_DATA_OFFSET);
	memset(data, 0, sizeof(*data));
	data->magic = HOME_DATA_MAGIC;
	data->version = HOME_DATA_VERSION;
	data->bytes = sizeof(*data);
	const char *name = strrchr(path, '/');
	name = name ? name + 1 : path;
	size_t size = strlen(name);
	if (size >= 4 && strcasecmp(name + size - 4, ".nds") == 0) size -= 4;
	if (size >= sizeof(data->title)) size = sizeof(data->title) - 1;
	memcpy(data->title, name, size);
	// This relative offset is emitted by the IGM image itself; it never points
	// into spare game RAM. Both the image and metadata are swapped together.
	const u16 assetOffset = *(const u16*)((u8*)text + HOME_ASSETS_POINTER_OFFSET);
	if (assetOffset >= 0xF60 && assetOffset <= HOME_DATA_OFFSET - sizeof(HomeCarouselAssets))
		loadHomeAssets((HomeCarouselAssets*)((u8*)text + assetOffset), data, path);
}
#endif
#ifdef HOME_THEMED
#include "homeLaunch.h"
#endif
#include "locations.h"
#include "version.h"
#include "boundedVersion.h"

#include "nandio.h"
#include "f_xy.h"
#include "dsi.h"
#include "u128_math.h"

#include "dsiwaresSetForBootloader.h"
#include "asyncReadExcludeMap.h"
#include "dmaExcludeMap.h"
#include "twlClockExcludeMap.h"
#include "colorLutBlacklist.h"

#define REG_SCFG_EXT7 *(u32*)0x02FFFDF0

#define ntrPageFileSize 0x400000
#define twlPageFileSize 0x600000

struct IgmText *igmText = (struct IgmText *)INGAME_MENU_LOCATION;

// Whether a DSi-enhanced ROM came without its DSi half. A dumper that runs in DS mode cannot read past the DSi area's start: the
// card answers with the block at 0x8000 again and again. Other copies are cut off there or filled up with one byte.
static bool dsiHalfMissing(FILE* ndsFile, const u32 arm9iOffset, const u32 arm9iSize) {
	u8 half[0x200], mirror[0x200];
	if (arm9iSize < sizeof(half)) return false;
	if (fseek(ndsFile, arm9iOffset, SEEK_SET) != 0 || fread(half, 1, sizeof(half), ndsFile) != sizeof(half)) return true;
	if (memcmp(half, half + 1, sizeof(half) - 1) == 0) return true;
	return fseek(ndsFile, 0x8000 + (arm9iOffset & 0xFFF), SEEK_SET) == 0 && fread(mirror, 1, sizeof(mirror), ndsFile) == sizeof(mirror)
		&& memcmp(half, mirror, sizeof(half)) == 0;
}

void decrypt_modcrypt_area(dsi_context* ctx, u8 *buffer, unsigned int size)
{
	uint32_t len = size / 0x10;
	u8 block[0x10];

	while(len>0)
	{
		toncset(block, 0, 0x10);
		dsi_crypt_ctr_block(ctx, buffer, block);
		tonccpy(buffer, block, 0x10);
		buffer+=0x10;
		len--;
	}
}

extern const DISC_INTERFACE __my_io_dsisd;

extern char patchOffsetCacheFilePath[64];
extern std::string wideCheatFilePath;
extern std::string cheatFilePath;
extern std::string ramDumpPath;
extern std::string srParamsFilePath;
extern std::string screenshotPath;
extern std::string apFixOverlaysPath;
extern std::string musicsFilePath;
extern std::string pageFilePath;
#ifdef HOME_HOP
#include "home_hop.h"
extern "C" int homePlaceTake(const char* game, const char* save, const unsigned software[2]);
extern "C" void homePlaceNone(void);
extern "C" bool homePlaceAsks(const char* game, const char* save, const unsigned software[2]);
extern "C" bool homePlaceAsked(void);
extern "C" void homePlaceChosen(const char* game, const char* save);
extern "C" int homePlaceGoesOn(void);
extern "C" bool homeFileThere(const char* where, unsigned bytes);
int hopPlace = 0;	// this game's, 1 to 6; 0: none, and all files are the ones for every game
#endif
extern std::string sharedFontPath;

extern u8* lz77ImageBuffer;
#define sizeof_lz77ImageBuffer 0x30000

extern bool colorTable;
#ifdef HOME_HOP
unsigned hopSoftware[2];
std::string startIni;	// the settings this start was given
extern bool homeNoteTake(const configuration* conf, FILE* game);
extern void homeNoteClear(void);
#endif
extern bool invertedColors;
extern bool noWhiteFade;

extern void myConsoleDemoInit(void);

off_t getFileSize(const char* path) {
	FILE* fp = fopen(path, "rb");
	off_t fsize = 0;
	if (fp) {
		fseek(fp, 0, SEEK_END);
		fsize = ftell(fp);
		if (!fsize) fsize = 0;
		fclose(fp);
	}
	return fsize;
}

off_t getFileSize(FILE* fp) {
	fseek(fp, 0, SEEK_END);
	off_t fsize = ftell(fp);
	if (!fsize) fsize = 0;

	return fsize;
}

void s2RamAccess(bool open) {
	if (io_dldi_data->ioInterface.features & FEATURE_SLOT_NDS) return;

	const u16 s2FlashcardId = *(u16*)0x020000C0;

	if (open) {
		if (s2FlashcardId == 0x334D) {
			_M3_changeMode(M3_MODE_RAM);
		} else if (s2FlashcardId == 0x3647) {
			_G6_SelectOperation(G6_MODE_RAM);
		} else if (s2FlashcardId == 0x4353) {
			_SC_changeMode(SC_MODE_RAM);
		}
	} else {
		if (s2FlashcardId == 0x334D) {
			_M3_changeMode(M3_MODE_MEDIA);
		} else if (s2FlashcardId == 0x3647) {
			_G6_SelectOperation(G6_MODE_MEDIA);
		} else if (s2FlashcardId == 0x4353) {
			_SC_changeMode(SC_MODE_MEDIA);
		}
	}
}

char sdmcText[4] = {'s','d','m','c'};

void addTwlDevice(const char letter, u8 flags, u8 accessRights, const char* name, const char* path) {
	static char currentLetter = 'A';
	static u8* deviceList = (u8*)0x02EFF000;
	if (letter == 'A') {	// (the first one)
		deviceList = (u8*)0x02EFF000;
		toncset(deviceList, 0, 0x400);
	}

	toncset(deviceList, (letter == 0) ? currentLetter : letter, 1);
	toncset(deviceList+1, flags, 1);
	toncset(deviceList+2, accessRights, 1);
	tonccpy(deviceList+4, name, strlen(name));
	tonccpy(deviceList+0x14, path, strlen(path));

	deviceList += 0x54;
	if (letter == 0) {
		currentLetter++;
	}
}

static const char titleFolder[] = "sd:/title/";
static bool inTitleFolder(const char* path) { return strncasecmp(path, titleFolder, sizeof(titleFolder)-1) == 0; }

// A title in that folder (its own folder, "xxxxxxxx/xxxxxxxx"): the number of its program, which its title.tmd names
static bool titleContent(const char* title, u8 id[4]) {
	FILE* file = fopen((std::string(titleFolder) + title + "/content/title.tmd").c_str(), "rb");
	if (!file) return false;
	u8 start[2];	// (which of its contents is the program)
	const bool read = fseek(file, 0x1E0, SEEK_SET) == 0 && fread(start, 1, 2, file) == 2
		&& fseek(file, 0x1E4 + (start[0] << 8 | start[1]) * 0x24, SEEK_SET) == 0 && fread(id, 1, 4, file) == 4;
	fclose(file);
	return read;
}

// The console's own menu, or what was started in it (home_title.h): lower and upper half; 0: none of them
u32 startedTitle[2];
static std::string startedProgram(void) {
	char path[64];
	u8 id[4];
	snprintf(path, sizeof(path), "%08lx/%08lx", startedTitle[1], startedTitle[0]);
	if (!startedTitle[1] || !titleContent(path, id)) return "";
	snprintf(path, sizeof(path), "%s%08lx/%08lx/content/%02x%02x%02x%02x.app", titleFolder, startedTitle[1], startedTitle[0], id[0], id[1], id[2], id[3]);
	return path;
}

// A title of the system by the first three letters of its code; the fourth is the console's region. 0: not there
static u32 systemTitle(const char* upperHalf, const char* letters) {
	DIR* dir = opendir((std::string(titleFolder) + upperHalf).c_str());
	if (!dir) return 0;
	u32 lowerHalf = 0;
	while (const dirent* entry = readdir(dir)) {
		if (strncasecmp(entry->d_name, letters, 6) == 0) lowerHalf = strtoul(entry->d_name, NULL, 16);
	}
	closedir(dir);
	return lowerHalf;
}

// The System Menu tells a program the name and region of the system version's file; System Settings ends with an error without it.
static void tellSystemVersion(void) {
	const u32 title = systemTitle("0003000f", "484e4c");	// HNL
	char path[32];
	u8 id[4];
	snprintf(path, sizeof(path), "0003000f/%08lx", title);
	if (!title || !titleContent(path, id)) return;
	sprintf((char*)0x02FFD7B0, "%02x%02x%02x%02x", id[0], id[1], id[2], id[3]);
	*(u8*)0x02FFD7B9 = title;
}

static const char* getLangString(const int language) {
	switch (language) {
		case 0:
			return "ja";
		case 1:
		default:
			return "en";
		case 2:
			return "fr";
		case 3:
			return "de";
		case 4:
			return "it";
		case 5:
			return "es";
		case 6:
			return "zh";
		case 7:
			return "ko";
	}
	return "en";
}

extern std::string ReplaceAll(std::string str, const std::string& from, const std::string& to);
extern bool extension(const std::string& filename, const char* ext);

extern bool loadPreLoadSettings(configuration* conf, const char* pckPath, const char* romTid, const u16 headerCRC);
extern void loadAsyncLoadSettings(configuration* conf, const char* romTid, const u16 headerCRC);
extern void loadApFix(configuration* conf, const char* bootstrapPath, const char* romTid, const u16 headerCRC);
extern bool apFixInOverlays(const configuration* conf);
// extern void loadApFixPostCardRead(configuration* conf, const char* bootstrapPath, const char* romTid, const u16 headerCRC);
extern void loadMobiclipOffsets(configuration* conf, const char* bootstrapPath, const char* romTid, const u8 romVersion, const u16 headerCRC);
extern void loadDSi2DSSavePatch(configuration* conf, const char* bootstrapPath, const char* romTid, const u8 romVersion, const u16 headerCRC);

// Unpacks one of the loader's own files. Half of one, from a card that stops, would go over everything
static bool unpackFile(FILE* file, u8* location) {
	fseek(file, 0, SEEK_END);
	const u32 size = ftell(file);
	fseek(file, 0, SEEK_SET);
	if (size < 4 || size > sizeof_lz77ImageBuffer || fread(lz77ImageBuffer, 1, size, file) != size) return false;
	LZ77_Decompress(lz77ImageBuffer, location);
	return true;
}

static int loadCardEngineBinary(const char* cardenginePath, u8* location) {
	FILE* cebin = fopen(cardenginePath, "rb");
	if(!cebin) {
		return -ENOENT;
	}
	bool there;
	if(extension(cardenginePath, ".lz77")) {
		there = unpackFile(cebin, location);
	}
	else {
		fseek(cebin, 0, SEEK_END);
		const u32 size = ftell(cebin);
		fseek(cebin, 0, SEEK_SET);
		there = fread(location, 1, size, cebin) == size;
	}
	fclose(cebin);
	return there ? 0 : -EIO;
}

// One of the loader's own files, also when it is marked read-only (as all are on a card that was copied from somewhere).
static FILE* ownOpen(const char* path, const char* mode) {
	FILE* file = fopen(path, mode);
	const int attr = file ? -1 : FAT_getAttr(path);
	if (attr >= 0 && (attr & ATTR_READONLY) && !(attr & ATTR_DIRECTORY) && FAT_setAttr(path, attr & ~ATTR_READONLY) == 0) file = fopen(path, mode);
	return file;
}

// A file of the loader's own, at least so long. What it holds stays, it only gets longer. false: it is not there and can not be made.
static bool ownFile(const char* path, const u32 size) {
	struct stat now;
	bool there = false;
	for (int n = 0; n < 2 && !there; n++) {	// (it says "not there" for a card it can not read as well: asked twice)
		there = stat(path, &now) == 0;
		if (!there && errno != ENOENT) return false;
	}
	if (there && !S_ISREG(now.st_mode)) return false;
	if (there && (u32)now.st_size >= size) return true;

	FILE* file = ownOpen(path, there ? "r+b" : "wb");
	if (!file) return false;
	const bool whole = fseek(file, size - 1, SEEK_SET) == 0 && fputc('\0', file) != EOF;
	if (firmClose(file, path) == 0 && whole) return true;
	if (!there) remove(path);	// (what came of a new one: the room it holds is free for the next try)
	return false;
}

// One of the small ones, written whole. false: it can not be made.
static bool ownNew(const char* path, const void* data, const u32 bytes) {
	FILE* file = ownOpen(path, "wb");
	if (!file) return false;
	const bool whole = fwrite(data, 1, bytes, file) == bytes;
	if (firmClose(file, path) == 0 && whole) return true;
	remove(path);
	return false;
}

// A start that cannot go on: one page that says why, and A opens the menu again, through the console's restart.
__attribute__((noreturn)) static void startStops(const configuration* conf, const char* text) {
	const bool menu = isDSiMode() && conf->sdFound;	// (else nothing here can restart the console)
	myConsoleDemoInit();
	BG_PALETTE[0] = 0;
	REG_DISPCNT = 1 << 16;	// the upper screen black like the page, not white: on, without a layer
	consoleClear();
	iprintf("%s\n%s", text, menu ? "A  Back to the menu\n" : "");
	scanKeys();	// a button that is held since the menu is no answer
	do {
		swiWaitForVBlank();
		scanKeys();
	} while (!menu || !(keysDown() & KEY_A));
	std::string back = conf->quitPath ? conf->quitPath : "";
	struct stat there;
	if (back.compare(0, 4, "sd:/") != 0 || back.size() + 3 > SLOT1_NAMED || stat(back.c_str(), &there) != 0) back = "sd:/_nds/TWiLightMenu/dsimenu.srldr";
	slot1OtherWay(("sdmc" + back.substr(2)).c_str());
	DC_FlushRange((void*)0x02000800, 0x400);
	fifoSendValue32(FIFO_USER_07, 1);	// the ARM7 restarts the console (arm7/source/main.c)
	while (1) swiWaitForVBlank();
}

// The files of a fixed size that a start makes once: how many bytes of them are still missing on this card, with some room for the small ones; 0: none.
#define SMALL_ROOM 0x80000u
#define SHOTS_SIZE 0x4BCC00u
static bool overlaysCommon = false;	// the start has come to the file for every game (createApFixOverlayBin)
static u32 stillMissing(const configuration* conf, const bool homebrew, const bool flashcard) {
	const bool dsi = dsiFeatures() && !conf->b4dsMode;
#ifdef HOME_HOP
	const bool own = hopPlace;	// a place of its own: its page file is there (homePlaceTake), its overlays have a file of their own or are not needed
#else
	const bool own = false;
#endif
	const struct { bool wanted, flashcard; const char* path; u32 bytes; } files[] = {
		{ true, !dsi || conf->bootstrapOnFlashcard, "/_nds/nds-bootstrap/ramDump.bin", dsi ? 0x02000000u : 0x800000u },
		{ !homebrew && !own, conf->b4dsMode || conf->bootstrapOnFlashcard, "/_nds/pagefile.sys", (u32)(dsi ? twlPageFileSize : ntrPageFileSize) },
		{ !homebrew && (!own || overlaysCommon) && !conf->isDSiWare, !dsi || conf->gameOnFlashcard, "/_nds/nds-bootstrap/apFixOverlays.bin", 0xA00000u },
	};
	u32 missing = 0;
	for (const auto& file : files) {
		if (!file.wanted || file.flashcard != flashcard) continue;
		const std::string path = (flashcard ? "fat:" : "sd:") + std::string(file.path);
		struct stat now;
		if (stat(path.c_str(), &now) == 0 && !S_ISREG(now.st_mode)) continue;	// (a folder has its name: no room makes it a file)
		const u32 there = getFileSize(path.c_str());
		if (there < file.bytes) missing += file.bytes - there;
	}
	return missing ? missing + SMALL_ROOM : 0;
}

// The card's free room, by the number that is written down on it. The library does not write it down again after it has made or removed a file, so
// it can be wrong either way. recount: the whole table is walked (seconds on a large card), and the right number is put there.
static u64 cardFree(const bool flashcard, const bool recount) {
	const char* const card = flashcard ? "fat:/" : "sd:/";
	FirmPart* const part = recount ? _FAT_partition_getPartitionFromPath(card) : NULL;
	if (part) _FAT_partition_createFSinfo(part);
	struct statvfs st;
	return statvfs(card, &st) == 0 ? (u64)st.f_bfree * st.f_frsize : ~0ull;
}

static int onFlashcard(const char* path) { return strncmp(path, "fat:", 4) == 0; }
static bool cardAnswers(const int flashcard) {
	alignas(32) static u8 sector[512];
	const FirmPart* const part = _FAT_partition_getPartitionFromPath(flashcard ? "fat:/" : "sd:/");
	return part && ((const DISC_INTERFACE*)part->disc)->readSectors(0, 1, sector);
}

// What is missing has to fit before any of it is made, and before a shorter one goes. The free room is asked for only then, and counted anew only
// where the written number is not far above what is needed. screenshots.tar comes before some of the others, and a game starts without it: whether
// it has room beside them is settled here. failed: this file could not be made after all; is it the room on its card?
static bool roomAsked = false, shotsFit = true, homebrewStarts = false;
static void cardRoom(const configuration* conf, const bool homebrew, const char* const failed = nullptr) {
	homebrewStarts = homebrew;
	for (int flashcard = 0; flashcard < 2; flashcard++) {
		if (failed && flashcard != onFlashcard(failed)) continue;
		const u32 missing = stillMissing(conf, homebrew, flashcard), needed = missing ? missing : SMALL_ROOM;
		if (!missing && !failed) continue;
		const bool shots = !homebrew && (bool)flashcard == (!dsiFeatures() || conf->b4dsMode || conf->bootstrapOnFlashcard);
		const u32 all = needed + (shots ? SHOTS_SIZE : 0);
		u64 room = cardFree(flashcard, failed != nullptr);
		if (!failed && room && room < (u64)all + 0x10000000) room = cardFree(flashcard, true);	// (none: the library has just counted)
		if (room < needed) {
			char text[96];
			sniprintf(text, sizeof(text), "Not enough room on the SD card.\n\nFree up %u MB to start a game.\n", (unsigned)((needed - room + 0xFFFFF) >> 20));
			startStops(conf, text);
		}
		if (shots) shotsFit = room >= all;
		roomAsked = true;
	}
}
// A card that does not answer is not counted: that asks for every sector of its table.
static void roomFor(const configuration* conf, const char* path) {
	if (cardAnswers(onFlashcard(path))) cardRoom(conf, homebrewStarts, path);
}
__attribute__((noreturn)) static void notMade(const configuration* conf, const char* path) {
	roomFor(conf, path);
	startStops(conf, "The SD card can't be written.\n");
}
// One that a game does without could not be made: for want of room the page says so, else the start goes on.
static void goesWithout(const configuration* conf, std::string& path) {
	struct stat now;
	if (stat(path.c_str(), &now) != 0 || S_ISREG(now.st_mode)) roomFor(conf, path.c_str());
	path.clear();
}
// All is made: the library's own number, which it has kept up since the start, goes onto the card.
static void cardRoomLeft(void) {
	if (!roomAsked) return;
	for (const char* card : { "sd:/", "fat:/" }) {
		FirmPart* const part = _FAT_partition_getPartitionFromPath(card);
		if (part) _FAT_partition_writeFSinfo(part);
	}
}

// (Between cardRoom and cardRoomLeft nobody else may ask for the free room: the library would take the old number from the card again.)
static bool shotsRoom(const char* path) {
	return roomAsked ? shotsFit : cardFree(onFlashcard(path), false) >= SHOTS_SIZE + SMALL_ROOM;
}
// Not whole: what came of a new one leaves its room to the game (an old one may hold pictures: it stays), and the number is put right, so that the
// next start does not try again.
static void shotsMade(const char* path, const bool isNew) {
	if (getFileSize(path) >= (off_t)SHOTS_SIZE) {
		roomAsked = true;
		return;
	}
	if (isNew) remove(path);
	cardFree(onFlashcard(path), true);
}

static void createRamDumpBin(configuration* conf) {
	int ramDumpSize;
	if (dsiFeatures() && !conf->b4dsMode)
	{
		ramDumpPath = conf->bootstrapOnFlashcard ? "fat:" : "sd:";
		ramDumpPath.append("/_nds/nds-bootstrap/ramDump.bin");
		ramDumpSize = 0x02000000;
	}
	else {
		ramDumpPath = "fat:/_nds/nds-bootstrap/ramDump.bin";
		ramDumpSize = 0x800000;
	}

	if (getFileSize(ramDumpPath.c_str()) < ramDumpSize) {
		myConsoleDemoInit();
		iprintf("Allocating space for\n");
		iprintf("creating a RAM dump.\n");
		iprintf("Please wait...");

		if (!ownFile(ramDumpPath.c_str(), ramDumpSize)) goesWithout(conf, ramDumpPath);
		consoleClear();
	}
}

// 50 places for the player's screenshots, one behind the other in one file, each with its head in front. What is in there stays, whatever
// the file looks like: one that was cut off gets the places that are missing.
static void screenshotsThere(void) {
	enum { Places = 50, Place = 0x18400, Whole = 0x4BCC00 };
	const char* const path = screenshotPath.c_str();
	const u32 was = getFileSize(path);

	struct stat now;
	const bool there = stat(path, &now) == 0, isNew = !there && errno == ENOENT;

	igmText->currentScreenshot = Places;	// (none can be taken)
	if (was < Whole && (isNew || (there && S_ISREG(now.st_mode))) && shotsRoom(path)) {
		char buffer[2][0x100] = {{0}};

		myConsoleDemoInit();
		iprintf("Creating screenshots.tar\n");
		iprintf("Please wait...");

		FILE* headerFile = fopen("nitro:/screenshotTarHeaders.bin", "rb");
		FILE* screenshotFile = headerFile && ownFile(path, Whole) ? ownOpen(path, "r+b") : NULL;
		if (screenshotFile) {
			fread(buffer[0], 1, 0x100, headerFile);
			for (u32 i = 0; i < Places; i++) {
				fread(buffer[1], 1, 0x100, headerFile);
				if (i * Place + 0x200 >= was) {	// (its picture's first letter tells whether there is one)
					fseek(screenshotFile, i * Place, SEEK_SET);
					fwrite(buffer[1], 1, 0x100, screenshotFile);
					fwrite(buffer[0], 1, 0x100, screenshotFile);
					fputc('\0', screenshotFile);
				}
			}
			firmClose(screenshotFile, path);
		}
		fclose(headerFile);
		shotsMade(path, isNew);

		consoleClear();
	}

	FILE* screenshotFile = getFileSize(path) >= Whole ? fopen(path, "rb") : NULL;
	if (!screenshotFile) {
		screenshotPath.clear();
		return;
	}
	for (int i = 0; i < Places; i++) {
		if (fseek(screenshotFile, i * Place + 0x200, SEEK_SET) != 0) break;
		const int first = fgetc(screenshotFile);
		if (first == EOF) break;	// not read: it may be one
		if (first != 'B') {
			igmText->currentScreenshot = i;
			break;
		}
	}
	fclose(screenshotFile);
}

static void createApFixOverlayBin(configuration* conf, const char* romTid) {
	if (dsiFeatures() && !conf->b4dsMode)
	{
		apFixOverlaysPath = conf->gameOnFlashcard ? "fat:" : "sd:";
		apFixOverlaysPath.append("/_nds/nds-bootstrap/apFixOverlays.bin");
#ifdef HOME_HOP
		if (hopPlace) {
			if (!apFixInOverlays(conf) && strncmp(romTid, "ASM", 3) != 0) {	// nobody writes any (main.arm7.c overlayPatch)
				apFixOverlaysPath.clear();
				return;
			}
			std::string own = HOP_OVER_PATH;
			own[own.size() - HOP_DIGIT] = '0' + hopPlace;
			if (homeFileThere(own.c_str(), 0xA00000)) {
				apFixOverlaysPath = own;
				return;
			}	// no room for its own: the one for every game, and this game can not wait (hop7.c finds it is not the place's)
			overlaysCommon = true;
		}
#endif
	}
	else {
		apFixOverlaysPath = "fat:/_nds/nds-bootstrap/apfixOverlays.bin";
	}

	if (!conf->isDSiWare && getFileSize(apFixOverlaysPath.c_str()) < 0xA00000) {
		myConsoleDemoInit();
		iprintf("Allocating space for\n");
		iprintf("AP-fixed overlays.\n");
		iprintf("Please wait...");

		if (!ownFile(apFixOverlaysPath.c_str(), 0xA00000)) goesWithout(conf, apFixOverlaysPath);	// (only a patched game would need it)
		consoleClear();
	}
}

static void loadColorLut(const bool isRunFromFlashcard, const bool phatColors) {
	if (phatColors) {
		FILE* file = fopen("nitro:/NTR-001.lut", "rb");
		fread(lz77ImageBuffer, 1, 0x10000, file);
		fclose(file);

		vramSetBankE(VRAM_E_LCD);
		tonccpy(VRAM_E, lz77ImageBuffer, 0x10000); // Copy LUT to VRAM
		tonccpy((u16*)COLOR_LUT_BUFFERED_LOCATION, lz77ImageBuffer, 0x10000);

		colorTable = true;
	}

	const char* txtPath = isRunFromFlashcard ? "fat:/_nds/colorLut/currentSetting.txt" : "sd:/_nds/colorLut/currentSetting.txt";
	if (access(txtPath, F_OK) == 0) {
		// Load color LUT
		char lutName[128] = {0};
		FILE* file = fopen(txtPath, "rb");
		if (file) {
			fread(lutName, 1, sizeof(lutName)-1, file);
			fclose(file);
		}

		char colorLutPath[256];
		snprintf(colorLutPath, sizeof(colorLutPath), "%s:/_nds/colorLut/%s.lut", isRunFromFlashcard ? "fat" : "sd", lutName);

		if (getFileSize(colorLutPath) == 0x10000) {
			file = fopen(colorLutPath, "rb");
			const bool whole = file && fread(lz77ImageBuffer, 1, 0x10000, file) == 0x10000;
			fclose(file);
			if (!whole) return;

			if (colorTable) {
				u16* newColorTable = (u16*)lz77ImageBuffer;
				for (u16 i = 0; i < 0x8000; i++) {
					VRAM_E[i] = newColorTable[VRAM_E[i] % 0x8000];
				}
			} else {
				vramSetBankE(VRAM_E_LCD);
				tonccpy(VRAM_E, lz77ImageBuffer, 0x10000); // Copy LUT to VRAM

				colorTable = true;
			}

			const u16 color0 = VRAM_E[0] | BIT(15);
			const u16 color7FFF = VRAM_E[0x7FFF] | BIT(15);

			invertedColors =
			  (color0 >= 0xF000 && color0 <= 0xFFFF
			&& color7FFF >= 0x8000 && color7FFF <= 0x8FFF);
			if (!invertedColors) noWhiteFade = (color7FFF < 0xF000);

			// The menu drew the scene in the filter's colours already.
			if ((invertedColors || noWhiteFade) && !waitSceneBlack()) {
				waitSceneStop(); // nor does one begin later
				powerOff(PM_BACKLIGHT_TOP);
				powerOff(PM_BACKLIGHT_BOTTOM);
			}
		}
	}
}

// The same file can be named with a doubled slash (the starters of installed icons write "sd://roms/..."). The file system does not mind,
// but Home and the menu tell games apart by the letters of this path.
static char* singleSlashes(char* path) {
	char* to = path;
	for (const char* from = path; *from; from++) {
		if (*from != '/' || to == path || to[-1] != '/') *to++ = *from;
	}
	*to = 0;
	return path;
}

static void load_conf(configuration* conf, const char* fn) {
	easysave::ini config_file(fn);

	// Debug
	conf->debug = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "DEBUG", "0").c_str(), NULL, 0);

	// B4DS mode
	conf->b4dsMode = strtol(config_file.fetch("NDS-BOOTSTRAP", "B4DS_MODE", "0").c_str(), NULL, 0);

	// NDS path
	conf->ndsPath = singleSlashes(strdup(config_file.fetch("NDS-BOOTSTRAP", "NDS_PATH").c_str()));

	// APP path (SFN version of NDS path)
	conf->appPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "APP_PATH").c_str());

	// What was started in the console's own menu, or that menu itself: all other settings are those it was started with
	const bool cardStarted = startedTitle[1] == HOME_TITLE_CARD;
	std::string program = cardStarted ? SLOT1_NAME : startedProgram();
	if (program.empty()) {
		startedTitle[1] = 0;
		if (strcasecmp(conf->ndsPath, HOME_TITLE_NAME) == 0 || strncasecmp(conf->ndsPath, "sd:/title/00030017/", 19) == 0) {
			startedTitle[0] = systemTitle("00030017", "484e41");	// HNA
			startedTitle[1] = HOME_TITLE_MENU;
			program = startedProgram();
		}
	}
	if (!program.empty()) {
		conf->ndsPath = strdup(program.c_str());
		conf->appPath = strdup(program.c_str());	// (short names already)
	}

	// SAV/PUB path
	conf->savPath = singleSlashes(strdup(config_file.fetch("NDS-BOOTSTRAP", "SAV_PATH").c_str()));

	// PRV path
	conf->prvPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "PRV_PATH").c_str());

	// Banner SAV path
	conf->bnrPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "BNR_PATH").c_str());

	// SDK2.0 Donor NDS path
	conf->donor20Path = strdup(config_file.fetch("NDS-BOOTSTRAP", "DONOR20_NDS_PATH").c_str());

	// SDK5.x (NTR) Donor NDS path
	conf->donor5Path = strdup(config_file.fetch("NDS-BOOTSTRAP", "DONOR5_NDS_PATH").c_str());

	// SDK5.x (NTR) Donor NDS path (VRAM Wireless alternative)
	conf->donor5PathAlt = strdup(config_file.fetch("NDS-BOOTSTRAP", "DONOR5_NDS_PATH_ALT").c_str());

	// SDK5.0 (TWL) DSi-Enhanced Donor NDS path
	conf->donorTwl0Path = strdup(config_file.fetch("NDS-BOOTSTRAP", "DONORTWL0_NDS_PATH").c_str());

	// SDK5.x (TWL) DSi-Enhanced Donor NDS path
	conf->donorTwlPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "DONORTWL_NDS_PATH").c_str());

	// SDK5.0 (TWL) DSi-Exclusive Donor NDS path
	conf->donorTwlOnly0Path = strdup(config_file.fetch("NDS-BOOTSTRAP", "DONORTWLONLY0_NDS_PATH").c_str());

	// SDK5.x (TWL) DSi-Exclusive Donor NDS path
	conf->donorTwlOnlyPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "DONORTWLONLY_NDS_PATH").c_str());

	// NDS path used when quitting game
	conf->quitPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "QUIT_PATH").c_str());
	conf->menuGround = strtol(config_file.fetch("NDS-BOOTSTRAP", HOME_BACK_KEY, "-1").c_str(), NULL, 0);
#ifdef HOME_HUD
	const std::string levels = config_file.fetch("NDS-BOOTSTRAP", HOME_LEVELS_KEY, "");
	const u32 plain[3] = HUD_LOOK_PLAIN;
	for (int i = 0; i < 3; i++) conf->homeHudLook[i] = levels.size() == 24 ? strtoul(levels.substr(i*8, 8).c_str(), NULL, 16) : plain[i];
	waitSceneLook(conf->homeHudLook);
#endif

	// GBA path
	// conf->gbaPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "GBA_PATH").c_str());

	// GBA SAV path
	// conf->gbaSavPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "GBA_SAV_PATH").c_str());

	// AP-patch path
	// conf->apPatchPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "AP_FIX_PATH").c_str());

	// Language
	conf->language = strtol(config_file.fetch("NDS-BOOTSTRAP", "LANGUAGE", "-1").c_str(), NULL, 0);
	if (conf->language < -1) conf->language = -1;

	// Region
	conf->region = strtol(config_file.fetch("NDS-BOOTSTRAP", "REGION", "-1").c_str(), NULL, 0);
	if (conf->region < -1) conf->region = -1;

	// Use ROM Region
	conf->useRomRegion = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "USE_ROM_REGION", "1").c_str(), NULL, 0);

	// SDNAND
	conf->sdNand = strtol(config_file.fetch("NDS-BOOTSTRAP", "SDNAND", "0").c_str(), NULL, 0);
	if (inTitleFolder(conf->ndsPath)) {
		// One of the System Menu on the card: its files are there too, and its saves beside it
		conf->sdNand = true;
		const std::string path = conf->ndsPath, data = path.substr(0, sizeof(titleFolder)-1 + 18) + "data/";	// 8 digits, 8 digits
		conf->savPath = strdup((data + "public.sav").c_str());
		conf->prvPath = strdup((data + "private.sav").c_str());
	}

	// Slot-1 mode for DSiWare
	conf->dsiWareSlot1Mode = strtol(config_file.fetch("NDS-BOOTSTRAP", "DSIWARE_SLOT1_MODE", "0").c_str(), NULL, 0);

	if (dsiFeatures()) {
		// DSi mode
		conf->dsiMode = strtol(config_file.fetch("NDS-BOOTSTRAP", "DSI_MODE", "1").c_str(), NULL, 0);
	}

	// The real card in the slot: what is loaded of it at the start has a file of its own, the rest its game reads itself (slot1_file.h)
	if (strcmp(conf->ndsPath, SLOT1_NAME) == 0) {
		std::string other = config_file.fetch("NDS-BOOTSTRAP", "SLOT1_OTHER_PATH", "");
		if (other.compare(0, 4, "sd:/") != 0 || other.size() + 3 > SLOT1_NAMED || access(other.c_str(), F_OK) != 0) other = "";
		else other = "sdmc" + other.substr(2);
		if (slot1Take(conf->dsiMode > 0, other.c_str()) == SLOT1_OK) {
			conf->ndsPath = strdup(SLOT1_FILE);
		} else {
			if (!other.empty()) {
				slot1OtherWay(other.c_str());
				DC_FlushRange((void*)0x02000800, 0x400);
				fifoSendValue32(FIFO_USER_07, 1); // the ARM7 restarts the console (arm7/source/main.c)
				while (1) swiWaitForVBlank();
			}
			conf->ndsPath = strdup("");
		}
		conf->savPath = strdup(SLOT1_SAVE);
		conf->valueBits4 |= BIT(6); // cardInSlot
	}

	// Donor SDK version
	conf->donorSdkVer = strtol(config_file.fetch("NDS-BOOTSTRAP", "DONOR_SDK_VER", "0").c_str(), NULL, 0);

	// Patch MPU region
	conf->patchMpuRegion = strtol(config_file.fetch("NDS-BOOTSTRAP", "PATCH_MPU_REGION", "0").c_str(), NULL, 0);

	// Patch MPU size
	conf->patchMpuSize = strtol(config_file.fetch("NDS-BOOTSTRAP", "PATCH_MPU_SIZE", "0").c_str(), NULL, 0);

	// Console model
	conf->consoleModel = strtol(config_file.fetch("NDS-BOOTSTRAP", "CONSOLE_MODEL", "0").c_str(), NULL, 0);

	// Color mode
	//conf->colorMode = strtol(config_file.fetch("NDS-BOOTSTRAP", "COLOR_MODE", "0").c_str(), NULL, 0);

	// ROM read LED
	conf->romRead_LED = strtol(config_file.fetch("NDS-BOOTSTRAP", "ROMREAD_LED", "0").c_str(), NULL, 0);

	// DMA ROM read LED
	conf->dmaRomRead_LED = strtol(config_file.fetch("NDS-BOOTSTRAP", "DMA_ROMREAD_LED", "0").c_str(), NULL, 0);

	// Remapped buttons
	conf->remappedKeys[0] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_A", "0").c_str(), NULL, 0);
	conf->remappedKeys[1] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_B", "1").c_str(), NULL, 0);
	conf->remappedKeys[2] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_SELECT", "2").c_str(), NULL, 0);
	conf->remappedKeys[3] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_START", "3").c_str(), NULL, 0);
	conf->remappedKeys[4] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_RIGHT", "4").c_str(), NULL, 0);
	conf->remappedKeys[5] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_LEFT", "5").c_str(), NULL, 0);
	conf->remappedKeys[6] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_UP", "6").c_str(), NULL, 0);
	conf->remappedKeys[7] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_DOWN", "7").c_str(), NULL, 0);
	conf->remappedKeys[8] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_R", "8").c_str(), NULL, 0);
	conf->remappedKeys[9] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_L", "9").c_str(), NULL, 0);
	conf->remappedKeys[10] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_X", "10").c_str(), NULL, 0);
	conf->remappedKeys[11] = strtol(config_file.fetch("NDS-BOOTSTRAP", "REMAPPED_KEY_Y", "11").c_str(), NULL, 0);

	// get the gamecode
	FILE* romFile = fopen(conf->ndsPath, "rb");
	char gameTid[5] = {0};
	u8 gameUnit = 0xFF;	// 0: a DS game (0x12 of its header)
	if (romFile) {
		fseek(romFile, 0xC, SEEK_SET);
		fread(gameTid, 4, 1, romFile);
		fseek(romFile, 0x12, SEEK_SET);
		fread(&gameUnit, 1, 1, romFile);
		fclose(romFile);
	}

	// Async card read
	conf->asyncCardRead = strtol(config_file.fetch("NDS-BOOTSTRAP", "ASYNC_CARD_READ", "-1").c_str(), NULL, 0);
	if (conf->asyncCardRead == -1) {
#ifdef DEFAULT_ASYNC_CARD_READ
			// TODO: If the list gets large enough, switch to bsearch().
			for (unsigned int i = 0; i < sizeof(asyncReadExcludeList)/sizeof(asyncReadExcludeList[0]); i++) {
				if (memcmp(gameTid, asyncReadExcludeList[i], 3) == 0) {
					// Found match
					conf->asyncCardRead = 0;
					break;
				}
			}
			conf->asyncCardRead = 1;
#endif
			conf->asyncCardRead = 1;
	}

	// Card read DMA
	switch(strtol(config_file.fetch("NDS-BOOTSTRAP", "CARD_READ_DMA", "-1").c_str(), NULL, 0)) {
		case 0:
			conf->cardReadDMA = false;
			break;
		case 1:
			conf->cardReadDMA = true;
		default:
#ifdef DEFAULT_CARD_READ_DMA
			// TODO: If the list gets large enough, switch to bsearch().
			for (unsigned int i = 0; i < sizeof(cardReadDMAExcludeList)/sizeof(cardReadDMAExcludeList[0]); i++) {
				if (memcmp(gameTid, cardReadDMAExcludeList[i], 3) == 0) {
					// Found match
					conf->cardReadDMA = false;
					break;
				}
			}
			// default settings if not in list
			conf->cardReadDMA = true;
#else
			conf->cardReadDMA = false;
#endif
			break;
	}

	// Home gets ready before the game's first instruction (0: at its first picture)
	if (strtol(config_file.fetch("NDS-BOOTSTRAP", "HOME_BEFORE_GAME", "1").c_str(), NULL, 0) == 0) conf->valueBits4 |= BIT(2);

	// Home's picture of a game that has the other screen's engine on top: its writes there are noted (0: not, and Home shows the game's box)
	if (strtol(config_file.fetch("NDS-BOOTSTRAP", "HOME_TOP_PICTURE", "1").c_str(), NULL, 0) == 0) conf->valueBits4 |= BIT(3);

	// Force sleep patch
	conf->forceSleepPatch = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "FORCE_SLEEP_PATCH", "0").c_str(), NULL, 0);

	// Precise volume control
	conf->preciseVolumeControl = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "PRECISE_VOLUME_CONTROL", "0").c_str(), NULL, 0);

	// Logging
	conf->logging = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "LOGGING", "0").c_str(), NULL, 0);

	// Macro mode
	conf->macroMode = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "MACRO_MODE", "0").c_str(), NULL, 0);

	// Sleep mode
	conf->sleepMode = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "SLEEP_MODE", "1").c_str(), NULL, 0);

	// Boost CPU
	switch(strtol(config_file.fetch("NDS-BOOTSTRAP", "BOOST_CPU", "-1").c_str(), NULL, 0)) {
		case 0:
			conf->boostCpu = false;
			break;
		case 1:
			conf->boostCpu = true;
			break;
		default:
#ifdef DEFAULT_CPU_BOOST
			// TODO: If the list gets large enough, switch to bsearch().
			for (unsigned int i = 0; i < sizeof(twlClockExcludeList)/sizeof(twlClockExcludeList[0]); i++) {
				if (memcmp(gameTid, twlClockExcludeList[i], 3) == 0) {
					// Found match
					if(dsiFeatures() && conf->dsiMode != 0) conf->dsiMode = 0;
					conf->boostCpu = false;
					break;
				}
			}
			conf->boostCpu = true;
#else
			conf->boostCpu = false;
#endif
			break;
	}

	// Boost VRAM
	conf->boostVram = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "BOOST_VRAM", "0").c_str(), NULL, 0);

	if (cardStarted) conf->boostCpu = conf->boostVram = false; // as that menu itself starts a card

	#ifdef HOME_GUEST
	/* A DS game set to DSi mode: it has no program for it, so all that it gets is the fast clock, and Home does not come to such a start (homeResidentEligible).
	 * With Home on the card it starts as the DS game it is, with the fast clock. */
	extern bool homeGuestThere(void);
	if (conf->dsiMode == 2 && gameUnit == 0 && !cardStarted && conf->consoleModel == 0 && strncmp(conf->ndsPath, "sd:", 3) == 0 && homeGuestThere()) {
		conf->dsiMode = 1;
		conf->boostCpu = true;
	}
	#endif

	// Sound/Mic frequency
	conf->soundFreq = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "SOUND_FREQ", "0").c_str(), NULL, 0);

	// DS Phat colors
	conf->phatColors = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "PHAT_COLORS", "0").c_str(), NULL, 0);

	// GUI Language
	conf->guiLanguage = strdup(config_file.fetch("NDS-BOOTSTRAP", "GUI_LANGUAGE").c_str());

	// Hotkey
	conf->hotkey = strtol(config_file.fetch("NDS-BOOTSTRAP", "HOTKEY", "284").c_str(), NULL, 16);

#ifdef HOME_KEEPER
	// A homebrew program, and its argument
	conf->homebrew = strtol(config_file.fetch("NDS-BOOTSTRAP", "HOMEBREW", "0").c_str(), NULL, 0) == 1;
	conf->homebrewArg = strdup(config_file.fetch("NDS-BOOTSTRAP", "HOMEBREW_ARG").c_str());
	conf->homebrewDisk = strdup(config_file.fetch("NDS-BOOTSTRAP", "RAM_DRIVE_PATH").c_str());
	conf->homebrewSave = strdup(config_file.fetch("NDS-BOOTSTRAP", "HOMEBREW_SAVE").c_str());
	conf->homePlain = strtol(config_file.fetch("NDS-BOOTSTRAP", HOME_PLAIN_KEY, "0").c_str(), NULL, 0);
#endif

	// Screen Swap Hotkey
	conf->screenSwapHotkey = strtol(config_file.fetch("NDS-BOOTSTRAP", "SCREEN_SWAP_HOTKEY", "740").c_str(), NULL, 16);

	// Manual file path
	conf->manualPath = strdup(config_file.fetch("NDS-BOOTSTRAP", "MANUAL_PATH").c_str());

	// Save Relocation
	conf->saveRelocation = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "SAVE_RELOCATION", "1").c_str(), NULL, 0);
}

/*static void load_game_conf(configuration* conf, const char* fn, char* romTid) {
	easysave::ini config_file(fn);

	// SDK5 (TWL) Donor NDS path
	conf->cleanDonorPath = strdup(config_file.fetch(romTid, "DONOR_NDS_PATH").c_str());
}*/

void getIgmStrings(configuration* conf, bool b4ds) {
	// Set In-Game Menu strings
	copyBoundedVersion(igmText->version, sizeof(igmText->version), VER_NUMBER, sizeof(VER_NUMBER));
	tonccpy(igmText->ndsBootstrap, "nds-bootstrap", sizeof("nds-bootstrap"));
	igmText->rtl = false;

	// Load In-Game Menu font
	extendedFont = IgmFont::extendedLatin;
	const char *extendedFontPath = "nitro:/fonts/extended_latin.lz77";
	if (strcmp(conf->guiLanguage, "ar") == 0) {
		extendedFont = IgmFont::arabic;
		extendedFontPath = "nitro:/fonts/arabic.lz77";
		igmText->rtl = true;
	} else if (strncmp(conf->guiLanguage, "zh", 2) == 0) {
		extendedFont = IgmFont::chinese;
		extendedFontPath = "nitro:/fonts/chinese.lz77";
	} else if (strcmp(conf->guiLanguage, "ru") == 0 || strcmp(conf->guiLanguage, "uk") == 0) {
		extendedFont = IgmFont::cyrillic;
		extendedFontPath = "nitro:/fonts/cyrillic.lz77";
	} else if (strcmp(conf->guiLanguage, "el") == 0) {
		extendedFont = IgmFont::greek;
		extendedFontPath = "nitro:/fonts/greek.lz77";
	} else if (strcmp(conf->guiLanguage, "ko") == 0) {
		extendedFont = IgmFont::hangul;
		extendedFontPath = "nitro:/fonts/hangul.lz77";
	} else if (strcmp(conf->guiLanguage, "he") == 0) {
		extendedFont = IgmFont::hebrew;
		extendedFontPath = "nitro:/fonts/hebrew.lz77";
		igmText->rtl = true;
	} else if (strcmp(conf->guiLanguage, "ja") == 0 || strcmp(conf->guiLanguage, "ry") == 0) {
		extendedFont = IgmFont::japanese;
		extendedFontPath = "nitro:/fonts/japanese.lz77";
	} else if (strncmp(conf->guiLanguage, "vi", 2) == 0) {
		extendedFont = IgmFont::vietnamese;
		extendedFontPath = "nitro:/fonts/vietnamese.lz77";
	}

	FILE *font = fopen("nitro:/fonts/ascii.lz77", "rb");
	if (font) {
		unpackFile(font, igmText->font);
		fclose(font);
	}
	font = fopen(extendedFontPath, "rb");
	if (font) {
		unpackFile(font, igmText->font + 0x400);
		fclose(font);
	}

	// Set In-Game Menu hotkey
	igmText->hotkey = conf->hotkey;

	if (b4ds) {
		cardengineArm7B4DS* ce7 = (cardengineArm7B4DS*)CARDENGINE_ARM7_LOCATION_BUFFERED;
		ce7->igmHotkey = conf->hotkey;
		ce7->screenSwapHotkey = conf->screenSwapHotkey;
	} else {
		cardengineArm7* ce7 = (cardengineArm7*)CARDENGINEI_ARM7_BUFFERED_LOCATION;
		ce7->igmHotkey = conf->hotkey;
		ce7->screenSwapHotkey = conf->screenSwapHotkey;
	}

	char path[40];
	snprintf(path, sizeof(path), "nitro:/languages/%s/in_game_menu.ini", conf->guiLanguage);
	easysave::ini lang(path);

	setIgmString(lang.fetch("TITLES", "RAM_VIEWER", "RAM Viewer").c_str(), igmText->ramViewer);
	setIgmString(lang.fetch("TITLES", "JUMP_ADDRESS", "Jump to Address").c_str(), igmText->jumpAddress);
	setIgmString(lang.fetch("TITLES", "SELECT_BANK", "Select VRAM Bank").c_str(), igmText->selectBank);
	setIgmString(lang.fetch("TITLES", "COUNT", "Count:").c_str(), igmText->count);
	setIgmString(lang.fetch("TITLES", "A_YES", "A: Yes").c_str(), igmText->aYes);
	setIgmString(lang.fetch("TITLES", "B_NO", "B: No").c_str(), igmText->bNo);

	setIgmString(lang.fetch("MESSAGES", "RESET_GAME", "Reset the game? What you have not saved is lost.").c_str(), igmText->resetGameMessage);
	setIgmString(lang.fetch("MESSAGES", "QUIT_GAME", "Close the game? What you have not saved is lost.").c_str(), igmText->quitGameMessage);

	setIgmString(lang.fetch("MENU", "RETURN_TO_GAME", "Return to Game").c_str(), igmText->menu[0]);
	setIgmString(lang.fetch("MENU", "RESET_GAME", "Reset Game").c_str(), igmText->menu[1]);
	setIgmString(lang.fetch("MENU", "SCREENSHOT", "Screenshot...").c_str(), igmText->menu[2]);
	setIgmString(lang.fetch("MENU", "MANUAL", "Manual...").c_str(), igmText->menu[3]);
	setIgmString(lang.fetch("MENU", "DUMP_RAM", "Dump RAM").c_str(), igmText->menu[4]);
	setIgmString(lang.fetch("MENU", "OPTIONS", "Options...").c_str(), igmText->menu[5]);
	// setIgmString(lang.fetch("MENU", "CHEATS", "Cheats...").c_str(), igmText->menu[6]);
	setIgmString(lang.fetch("MENU", "RAM_VIEWER", "RAM Viewer...").c_str(), igmText->menu[6]);
	setIgmString(lang.fetch("MENU", "QUIT_GAME", "Close Game").c_str(), igmText->menu[7]);

	setIgmString(lang.fetch("OPTIONS", "MAIN_SCREEN", "Main Screen").c_str(), igmText->optionsLabels[0]);
	setIgmString(lang.fetch("OPTIONS", "BRIGHTNESS", "Brightness").c_str(), igmText->optionsLabels[1]);
	setIgmString(lang.fetch("OPTIONS", "VOLUME", "Volume").c_str(), igmText->optionsLabels[2]);
	setIgmString(lang.fetch("OPTIONS", "REFRESH_RATE", "Refresh Rate").c_str(), igmText->optionsLabels[3]);
	setIgmString(lang.fetch("OPTIONS", "CLOCK_SPEED", "Clock Speed").c_str(), igmText->optionsLabels[4]);
	setIgmString(lang.fetch("OPTIONS", "VRAM_MODE", "VRAM Mode").c_str(), igmText->optionsLabels[5]);
	setIgmString(lang.fetch("OPTIONS", "AUTO", "Auto").c_str(), igmText->optionsValues[0]);
	setIgmString(lang.fetch("OPTIONS", "BOTTOM", "Bottom").c_str(), igmText->optionsValues[1]);
	setIgmString(lang.fetch("OPTIONS", "TOP", "Top").c_str(), igmText->optionsValues[2]);
	setIgmString(lang.fetch("OPTIONS", "67_MHZ", "67 MHz").c_str(), igmText->optionsValues[3]);
	setIgmString(lang.fetch("OPTIONS", "133_MHZ", "133 MHz").c_str(), igmText->optionsValues[4]);
	setIgmString(lang.fetch("OPTIONS", "DS_MODE", "DS mode").c_str(), igmText->optionsValues[5]);
	setIgmString(lang.fetch("OPTIONS", "DSI_MODE", "DSi mode").c_str(), igmText->optionsValues[6]);
	int description = 0;
	setIgmString(lang.fetch("OPTIONS", "MAIN_SCREEN_DESC", "Set whether to show the main screen on the top or bottom. Does not change which screen gets a screenshot.").c_str(), igmText->optionsDescriptions[description]);
	if (b4ds || conf->consoleModel < 2) {
		description++;
		setIgmString(lang.fetch("OPTIONS", "BRIGHTNESS_DESC", "Change the screen brightness level.").c_str(), igmText->optionsDescriptions[description]);
	}
	if (!b4ds) {
		description++;
		setIgmString(lang.fetch("OPTIONS", "VOLUME_DESC", "Change the sound volume.").c_str(), igmText->optionsDescriptions[description]);
		description++;
		setIgmString(lang.fetch("OPTIONS", "REFRESH_RATE_DESC", "Makes the game faster or slower. 59.9 Hz is normal. Above that, games in 3D show no picture.").c_str(), igmText->optionsDescriptions[description]);
		description++;
		setIgmString(lang.fetch("OPTIONS", "CLOCK_SPEED_DESC", "How fast the console works: 67 MHz as on a DS, 133 MHz as on a DSi.").c_str(), igmText->optionsDescriptions[description]);
		description++;
		setIgmString(lang.fetch("OPTIONS", "VRAM_MODE_DESC", "How the picture memory works. DSi mode can spoil the picture in some games.").c_str(), igmText->optionsDescriptions[description]);
	}

	// Get manual line count if there's a manual. (Of a text without end, or of something else with its name, the first MB.)
	FILE *manualFile = fopen(conf->manualPath, "r");
	if(manualFile) {
		static char buffer[0x1000];
		igmText->manualMaxLine = 0;
		size_t bytesRead;
		for(u32 whole = 0; whole < 0x100000 && (bytesRead = fread(buffer, 1, sizeof(buffer), manualFile)) > 0; whole += bytesRead) {
			for(size_t i = 0; i < bytesRead; i++) {
				if(buffer[i] == '\n') igmText->manualMaxLine++;
			}
		}
		fclose(manualFile);
	}
}

std::string ownPath;	// the loader's own file

#ifdef HOME_GUEST
#include "home_switch.h"
#define HOME_NEXT_TAKES
#include "home_next.h"
// Over what is there, so that a full card has room for it as well
static bool homeStartWrite(const char* name, const char* text, u32 bytes) {
	FILE* file = fopen(name, "r+b");
	if (!file) file = fopen(name, "wb");
	if (!file) return false;
	bool whole = fwrite(text, 1, bytes, file) == bytes && fflush(file) == 0 && ftruncate(fileno(file), bytes) == 0;
	return firmClose(file, name) == 0 && whole;
}
// Home started this program itself, without a restart: what the menu does on the card before a start is still to be done. What the last game
// left there for this program goes, unless Home says that it is this game's.
#ifdef HOME_HOP
static bool homeStarts = false;	// Home has started this game itself: it was chosen, and no menu has come between
#endif
static void homeStartFile(void) {
	static const char* const ini = "sd:/_nds/nds-bootstrap.ini";
	static const char* const its[] = { "sd:/_nds/nds-bootstrap/cheatData.bin", "sd:/_nds/nds-bootstrap/wideCheatData.bin", "sd:/_nds/nds-bootstrap/esrb.bin" };	// HOME_START_KEEPS_*
	HomeStartFile* const start = (HomeStartFile*)HOME_START_AT;
	if (start->magic != HOME_START_MAGIC) return;
	start->magic = 0;
	// The number of the console's own memory, which the menu leaves for this program, is the last game's by now: asked again (nandio.c)
	*(u32*)0x02FFD7BC = 0;
	DC_FlushRange((void*)0x02FFD7BC, 4);
	std::string back = easysave::ini(ini).fetch("NDS-BOOTSTRAP", "QUIT_PATH", "sd:/_nds/TWiLightMenu/dsimenu.srldr"), was;
	if (FILE* const file = fopen(ini, "rb")) {
		was.resize(HOME_START_ROOM);
		was.resize(fread(&was[0], 1, was.size(), file));
		fclose(file);
	}
	const bool good = start->bytes && start->bytes <= HOME_START_ROOM && start->sum == homeStartSum(start->text, start->bytes);
	#ifdef HOME_HOP
	homeStarts = good;
	#endif
	const bool whole = good && homeStartWrite(ini, start->text, start->bytes);
	if (good && !whole && !was.empty()) homeStartWrite(ini, was.data(), was.size());	// the player's settings stay as they were
	if (!whole) {	// the last game would start in its place: the menu, then
		if (back.compare(0, 4, "sd:/") != 0) back = "sd:/_nds/TWiLightMenu/dsimenu.srldr";
		slot1OtherWay(("sdmc" + back.substr(2)).c_str());
		DC_FlushRange((void*)0x02000800, 0x400);
		fifoSendValue32(FIFO_USER_07, 1);
		while (1) swiWaitForVBlank();
	}
	for (u32 i = 0; i < sizeof(its) / sizeof(its[0]); i++) if (!(start->keeps & BIT(i))) remove(its[i]);
}
#endif

#ifdef HOME_GUEST
// The console's restart has opened this program itself, for a game that Home could not start without it (home_next.h): what the menu does then is still
// to be done, out of the file that Home left. Its settings go where Home's own starts have them (homeStartFile). False: not such a start.
static bool homeNextFile(const char** loader) {
	HomeSwitchRequest* const asked = homeNextAsked();
	u32 sum;
	const int which = asked ? homeNext(asked, &sum) : 0;
	if (!which) return false;
	HomeNext* const next = (HomeNext*)memalign(32, HOME_NEXT_ROOM);
	FILE* const file = next ? fopen(HOME_NEXT_FILE, "rb") : NULL;
	const u32 bytes = file ? fread(next, 1, HOME_NEXT_ROOM, file) : 0;
	if (file) fclose(file);
	if (bytes < sizeof(HomeNext) || next->magic != HOME_NEXT_MAGIC || next->bytes != bytes || homeStartSum((const char*)next, bytes) != sum
	 || next->start.magic != HOME_START_MAGIC || next->start.bytes != bytes - sizeof(HomeNext)) {
		// It was not written to its end: the menu, for which the request is a Switch like any other
		u16 two[2];
		volatile u16* const record = (volatile u16*)0x02000800;
		slot1OtherWay("sdmc:" HOME_CLOSE_MENU_FILE);
		if (homeSwitchPaper(asked, two)) {
			record[0x14/2] = two[0]; record[0x16/2] = two[1];
			record[0x0E/2] = swiCRC16(0xFFFF, (void*)(record + 0x10/2), 0x3F0);
		}
		DC_FlushRange((void*)0x02000800, 0x400);
		fifoSendValue32(FIFO_USER_07, 1);
		while (1) swiWaitForVBlank();
	}
	asked->magic = 0;	// for this start only
	*(vu32*)0x02000000 = *(vu32*)0x02000004 = 0;
	DC_FlushRange((void*)0x02000000, HOME_SWITCH_HANDOFF + HOME_SWITCH_BYTES - 0x02000000);
	tonccpy((void*)HOME_START_AT, &next->start, bytes - offsetof(HomeNext, start));
	waitSceneNext(next->scene);
	if (next->lights >> 16 == HOME_NEXT_LIGHTS >> 16) fifoSendValue32(FIFO_USER_07, next->lights);
	free(next);
	*loader = which == HOME_NEXT_NIGHTLY ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds";	// the console names it in short names
	return true;
}
#endif

// The second processor looks for the card's partition by itself (my_fat.c): the one that is marked active, else the first, and it knows the first 8 GB. The
// library here takes the first with a file system. Where that is another one, all that is written while a game runs would go over files in the wrong one.
static bool samePartition(void) {
	static u8 sector[512] __attribute__((aligned(32)));
	const auto fat = [] { return memcmp(sector+0x36, "FAT", 3) == 0 || memcmp(sector+0x52, "FAT", 3) == 0; };
	if (!__my_io_dsisd.readSectors(0, 1, sector) || fat()) return true;	// (no list of partitions)
	u8 list[4][16];
	memcpy(list, sector+0x1BE, sizeof(list));
	int here = -1, there = -1;
	for (int i = 3; i >= 0; i--) if (list[i][4]) there = i;
	for (int i = 3; i >= 0; i--) if (list[i][0] == 0x80) there = i;
	for (int i = 0; i < 4 && here < 0; i++) {
		if (list[i][4] == 0x0F || (list[i][4] && __my_io_dsisd.readSectors(list[i][8] | list[i][9]<<8 | list[i][10]<<16 | list[i][11]<<24, 1, sector) && fat())) here = i;
	}
	return here < 0 || (here == there && list[here][4] != 0x0F && list[here][11] == 0);
}

// Whether the card has a place for each byte of a save. On a damaged card its list can break off before its size is reached, lead off the card, or back into
// itself. The second processor writes nothing of a save whose list is too short (my_fat.c, fileWhole): the game would run, and all that is saved be gone.
static_assert(offsetof(FirmPart, bytesPerCluster) == 0x30 && offsetof(FirmPart, lastCluster) == 0x40, "the library's own record (libfat 1.1.5)");
static bool saveKept(const char* path) {
	struct stat info;
	if (!path || !path[0] || stat(path, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size == 0) return true;	// (none, or nothing in it yet)
	FirmPart* const part = _FAT_partition_getPartitionFromPath(path);
	if (!part || part->bytesPerSector != 512 || !part->sectorsPerCluster || part->bytesPerCluster != part->sectorsPerCluster*512) return true;
	const u32 needed = ((u32)info.st_size-1) / part->bytesPerCluster + 1;
	u32 there = 0, mark = 0;
	for (u32 cluster = info.st_ino; cluster >= 2 && cluster <= part->lastCluster; cluster = _FAT_fat_nextCluster(part, cluster)) {
		if (cluster == mark) return false;	// round and round
		there++;
		if (!(there & (there-1))) mark = cluster;
	}
	return there >= needed;
}

__attribute__((noreturn)) static void notThisGame(const configuration* conf) {
	startStops(conf, "The game's file can't be read.\n");
}

// A part of the game: in its file from here, so long, and loaded to there. All of it has to be in the file and to end up between the two places.
static bool partGood(const u32 from, const u32 bytes, const u32 file, const u32 to, const u32 start, const u32 end) {
	return from <= file && bytes <= file-from && to >= start && to <= end && bytes <= end-to;
}

// Whether there is a file with a whole header, and both programs are in it. The second one loads them to wherever the header says. A homebrew program that
// the boot code of its own starts may be as large as the memory.
static bool gameThere(const char* path, const bool brew) {
	FILE* file = fopen(path, "rb");
	if (!file) return false;
	u32 header[0x200/4];
	const bool whole = fread(header, 1, sizeof(header), file) == sizeof(header);
	const u32 size = getFileSize(file);
	fclose(file);
	if (!whole) return false;

	const u32* const arm9 = &header[0x20/4];	// in the file, start, in memory, length
	const u32* const arm7 = &header[0x30/4];
	return arm9[3] && arm7[3]
		&& (partGood(arm9[0], arm9[3], size, arm9[2], 0x02000000, brew ? 0x02FF0000 : DONOR_ROM_ARM7_LOCATION)
		 || partGood(arm9[0], arm9[3], size, arm9[2], DONOR_ROM_ARM7_LOCATION, 0x02760000))	// (the System Menu's, programAbove)
		&& (partGood(arm7[0], arm7[3], size, arm7[2], 0x02000000, 0x03000000)
		 || partGood(arm7[0], arm7[3], size, arm7[2], 0x03000000, 0x03810000));
}

// Whether something of the game is locked: only then the header's words on how much of it are looked at (the unlocking below asks the same).
static bool partsLocked(const u32* header) { return header[0x1C/4] & BIT(1); }

// The DSi's half is loaded by this program itself, which must not go under in it. With its keys as long as the parts they are for.
static bool halfGood(FILE* file, const u32 size) {
	u32 header[0x240/4];
	if (fseek(file, 0, SEEK_SET) != 0 || fread(header, 1, sizeof(header), file) != sizeof(header)) return false;
	const u32* const arm9i = &header[0x1C0/4];
	const u32* const arm7i = &header[0x1D0/4];
	const u32 locked9 = (header[0x220/4] == header[0x20/4]) ? header[0x2C/4] : arm9i[3];
	for (const u32* part = arm9i; part <= arm7i; part += arm7i-arm9i) {
		if (part[3] && !partGood(part[0], part[3], size, part[2], 0x02000000, 0x02280000) && !partGood(part[0], part[3], size, part[2], 0x02380000, INGAME_MENU_LOCATION)) return false;
	}
	return (header[0x28/4] < 0x02400000 || partGood(header[0x20/4], arm9i[3], size, header[0x28/4], 0x02400000, INGAME_MENU_LOCATION))
		&& (!partsLocked(header) || (header[0x224/4] <= ((locked9+0xF) & ~0xF) && header[0x22C/4] <= ((arm7i[3]+0xF) & ~0xF)));
}

// Whether the game that lends its second program has it whole, and it fits: the program itself, its half for the DSi (which goes to where the game's own would),
// and as much of that is locked as there is.
static bool donorGood(FILE* file, const bool twl, const u32 arm7idst) {
	u32 header[0x240/4];
	if (fseek(file, 0, SEEK_SET) != 0 || fread(header, 1, sizeof(header), file) != sizeof(header)) return false;
	const u32 size = getFileSize(file);
	const u32* const arm7i = &header[0x1D0/4];
	return header[0x3C/4] && partGood(header[0x30/4], header[0x3C/4], size, DONOR_ROM_ARM7_LOCATION, DONOR_ROM_ARM7_LOCATION, DONOR_ROM_ARM7_SIZE_LOCATION)
		&& (!twl || (partGood(arm7i[0], arm7i[3], size, arm7idst, 0x02380000, INGAME_MENU_LOCATION) && (!partsLocked(header) || header[0x22C/4] <= ((arm7i[3]+0xF) & ~0xF))));
}

#ifdef HOME_KEEPER
// A homebrew program's half for the DSi, which the boot code of its own (bootloaderi3) loads to wherever the header says. None: it is good.
static bool brewHalfGood(const char* path) {
	FILE* file = fopen(path, "rb");
	if (!file) return false;
	u32 header[0x200/4];
	const bool whole = fread(header, 1, sizeof(header), file) == sizeof(header);
	const u32 size = getFileSize(file);
	fclose(file);
	if (!whole) return false;
	if (!(header[0x10/4] & BIT(17))) return true;
	for (const u32* part = &header[0x1C0/4]; part <= &header[0x1D0/4]; part += 4) {
		if (part[3] && !partGood(part[0], part[3], size, part[2], 0x02000000, 0x02FF0000) && !partGood(part[0], part[3], size, part[2], 0x03000000, 0x03810000)) return false;
	}
	return true;
}
#endif

int loadFromSD(configuration* conf, const char *bootstrapPath, const char *iniPath) {
	int rc = 0;
#ifdef HOME_HOP
	bool memoryLeft = *(vu32*)0x02004000 == 0x5446454C;	// the menu's boot helper has not cleared it (below). Asked first: that word lies in lz77ImageBuffer, and a colour filter is read there
#endif
	fatMountSimple("sd", &__my_io_dsisd);
	fatMountSimple("fat", dldiGetInternal());

	conf->sdFound = (access("sd:/", F_OK) == 0);
	const bool flashcardFound = (access("fat:/", F_OK) == 0);
	const bool scfgSdmmcEnabled = (*(u8*)0x02FFFDF4 == 1);

	if (!conf->sdFound && !flashcardFound) {
		myConsoleDemoInit();
		iprintf("The SD card can't be read.\n");
		return -1;
	}
	nocashMessage("fatInitDefault");

#ifdef HOME_GUEST
	const bool restarted = conf->sdFound && homeNextFile(&bootstrapPath);
	#ifdef HOME_HOP
	memoryLeft |= restarted;	// no boot helper has come between
	#endif
#endif
	if (strncmp(bootstrapPath, "sdmc:/", 6) == 0) {	// (from Unlaunch)
		ownPath = std::string("sd") + (bootstrapPath+4);
		bootstrapPath = ownPath.c_str();
	}
	if ((strncmp (bootstrapPath, "sd:/", 4) != 0) && (strncmp (bootstrapPath, "fat:/", 5) != 0)) {
		//bootstrapPath = "sd:/_nds/nds-bootstrap-release.nds";
		bootstrapPath = conf->sdFound ? "sd:/_nds/nds-bootstrap-nightly.nds" : "fat:/_nds/nds-bootstrap-nightly.nds";
	}
	ownPath = bootstrapPath;
	if (!nitroFSInit(bootstrapPath)) {
		myConsoleDemoInit();
		iprintf("nitroFSInit failed!\n");
		return -1;
	}
	waitSceneFiles();
	
	{
		struct stat st;

		if (stat(bootstrapPath, &st) < 0) {
			myConsoleDemoInit();
			iprintf("Failed to get cluster of\nnds-bootstrap!\n");
			return -1;
		}

		conf->ndsBootstrapCluster = st.st_ino;
	}

	bool expansionPakFound = false;

	if (*(u16*)0x02FFFC30 == 0) {
		sysSetCartOwner(BUS_OWNER_ARM9); // Allow arm9 to access GBA ROM
		if (*(u16*)(0x020000C0) != 0x334D && *(u16*)(0x020000C0) != 0x3647 && *(u16*)(0x020000C0) != 0x4353 && *(u16*)(0x020000C0) != 0x5A45) {
			*(u16*)(0x020000C0) = 0;	// Clear Slot-2 flashcard flag
		}

		if (*(u16*)(0x020000C0) == 0) {
			if (io_dldi_data->ioInterface.features & FEATURE_SLOT_NDS) {
				*(vu16*)(0x08000000) = 0x4D54;	// Write test
				if (*(vu16*)(0x08000000) != 0x4D54) {	// If not writeable
					_M3_changeMode(M3_MODE_RAM);	// Try again with M3
					*(u16*)(0x020000C0) = 0x334D;
					*(vu16*)(0x08000000) = 0x4D54;
				}
				if (*(vu16*)(0x08000000) != 0x4D54) {
					_G6_SelectOperation(G6_MODE_RAM);	// Try again with G6
					*(u16*)(0x020000C0) = 0x3647;
					*(vu16*)(0x08000000) = 0x4D54;
				}
				if (*(vu16*)(0x08000000) != 0x4D54) {
					_SC_changeMode(SC_MODE_RAM);	// Try again with SuperCard
					*(u16*)(0x020000C0) = 0x4353;
					*(vu16*)(0x08000000) = 0x4D54;
				}
				/* if (*(vu16*)(0x08000000) != 0x4D54) {
					cExpansion::SetRompage(381);	// Try again with EZ Flash (TWLMenu++ required)
					cExpansion::OpenNorWrite();
					cExpansion::SetSerialMode();
					*(u16*)(0x020000C0) = 0x5A45;
					*(vu16*)(0x08000000) = 0x4D54;
				} */
				if (*(vu16*)(0x08000000) != 0x4D54) {
					*(u16*)(0x020000C0) = 0;
				}
				sysSetCartOwner(BUS_OWNER_ARM7);
			} else if (io_dldi_data->ioInterface.features & FEATURE_SLOT_GBA) {
				if (memcmp(io_dldi_data->friendlyName, "M3 Adapter", 10) == 0) {
					*(u16*)(0x020000C0) = 0x334D;
				} else if (memcmp(io_dldi_data->friendlyName, "G6", 2) == 0) {
					*(u16*)(0x020000C0) = 0x3647;
				} else if (memcmp(io_dldi_data->friendlyName, "SuperCard", 9) == 0 || memcmp(io_dldi_data->friendlyName, "SuperFW Supercard", 17) == 0 || memcmp(io_dldi_data->friendlyName, "SCSD", 4) == 0) {
					_SC_changeMode(SC_MODE_RAM);
					*(vu16*)(0x08000000) = 0x4D54;
					if(*(vu16*)(0x08000000) == 0x4D54) {
						*(u16*)(0x020000C0) = 0x4353;
					}
					_SC_changeMode(SC_MODE_MEDIA);
				}
			}
		}
		expansionPakFound = (*(u16*)(0x020000C0) != 0);
		if (!expansionPakFound) {
			sysSetCartOwner(BUS_OWNER_ARM9);

			*(vu16*)0x08240000 = 1;
			expansionPakFound = (*(vu16*)0x08240000 == 1);

			sysSetCartOwner(BUS_OWNER_ARM7);
		}
	} else if (!conf->forceSleepPatch) {
		conf->forceSleepPatch = (
		   (memcmp(io_dldi_data->friendlyName, "Ace3DS+", 7) == 0)
		|| (memcmp(io_dldi_data->friendlyName, "Acekard AK2", 11) == 0)
		|| (memcmp(io_dldi_data->friendlyName, "DEMON", 5) == 0)
		|| (memcmp(io_dldi_data->friendlyName, "DSTT", 4) == 0)
		|| (memcmp(io_dldi_data->friendlyName, "EZ-Flash Parallel", 17) == 0)
		|| (memcmp(io_dldi_data->friendlyName, "R4iDSN", 6) == 0)
		|| (memcmp(io_dldi_data->friendlyName, "TTCARD", 6) == 0)
		);
	}

	// Fix DLDI driver size
	if ((memcmp(io_dldi_data->friendlyName, "CycloDS iEvolution", 18) == 0
	  || memcmp(io_dldi_data->friendlyName, "SuperCard Rumble (MiniSD)", 25) == 0)
	&& io_dldi_data->driverSize >= 0x0E) {
		DLDI_INTERFACE* dldiWrite = (DLDI_INTERFACE*)io_dldi_data;
		dldiWrite->driverSize = 0x0D;
	}

	conf->bootstrapOnFlashcard = ((bootstrapPath[0] == 'f' && bootstrapPath[1] == 'a' && bootstrapPath[2] == 't') || !conf->sdFound);

#ifdef HOME_GUEST
	homeStartFile();
#endif
	/* the menu names a file of its own for a homebrew program: in this one the last game stays as it was */
	const bool ownIni = iniPath && strncmp(iniPath, "sd:/", 4) == 0 && extension(iniPath, ".ini") && access(iniPath, F_OK) == 0;
	const char* const ini = ownIni ? iniPath : conf->bootstrapOnFlashcard ? "fat:/_nds/nds-bootstrap.ini" : "sd:/_nds/nds-bootstrap.ini";
	load_conf(conf, ini);
#ifdef HOME_HOP
	startIni = ini;
#endif

	if (conf->sdFound && isDSiMode() && !samePartition()) startStops(conf, "This SD card has several\npartitions.\n\nGames need a card with one.\n");
	if (strcasecmp(conf->savPath, conf->ndsPath) == 0) conf->savPath = strdup("");	// never the save into the game's own file

	conf->gameOnFlashcard = (conf->ndsPath[0] == 'f' && conf->ndsPath[1] == 'a' && conf->ndsPath[2] == 't');
#ifdef HOME_KEEPER
	/* (a save file: a game, whose start left the last homebrew program's HOMEBREW = 1 in the file) */
	const bool brew = conf->homebrew && !(conf->savPath && conf->savPath[0]) && isDSiMode() && conf->sdFound && !conf->bootstrapOnFlashcard && !conf->gameOnFlashcard;
#else
	const bool brew = false;
#endif
	if (!gameThere(conf->ndsPath, brew)) notThisGame(conf);

	if (!saveKept(conf->savPath)) startStops(conf, "Couldn't load your save.\n\nIf it keeps happening, check\nyour SD card on a computer.\n");

	conf->initDisc = (REG_SCFG_EXT == 0);

	conf->saveOnFlashcard = (conf->savPath[0] == 'f' && conf->savPath[1] == 'a' && conf->savPath[2] == 't');

	if (conf->quitPath[0] == 'f' && conf->quitPath[1] == 'a' && conf->quitPath[2] == 't') {
		conf->valueBits2 |= BIT(6);
	}

#ifdef HOME_KEEPER
	if (brew) {
		extern int homebrewPrepare(configuration* conf);
		if (!brewHalfGood(conf->ndsPath)) notThisGame(conf);
		cardRoom(conf, true);
		createRamDumpBin(conf);	// where the program's memory goes while Home is open
		cardRoomLeft();
		return homebrewPrepare(conf);
	}
#endif

	if (conf->b4dsMode) {
		if (!dsiFeatures() || !conf->gameOnFlashcard || !conf->saveOnFlashcard) {
			conf->b4dsMode = 0;
		} else {
			conf->initDisc = true;
		}
	}

	if (dsiFeatures() && !conf->b4dsMode) {
		loadColorLut(conf->bootstrapOnFlashcard, conf->phatColors);
	}

	if (conf->boostVram) {
		conf->valueBits |= BIT(1);
	}
	if (conf->forceSleepPatch) {
		conf->valueBits |= BIT(2);
	}
	if (conf->preciseVolumeControl) {
		conf->valueBits |= BIT(4);
	}
	/* if (extension(conf->apPatchPath, ".bin")) {
		conf->valueBits |= BIT(5);
	} */
	if (conf->macroMode) {
		conf->valueBits |= BIT(6);
	}
	if (conf->logging) {
		conf->valueBits |= BIT(7);
	}
	if (conf->asyncCardRead == 1) {
		conf->valueBits4 |= BIT(1); // asyncCardReadMinimal
	}
	if (conf->asyncCardRead == 2) {
		conf->valueBits2 |= BIT(1); // asyncCardRead
	}
	if (conf->cardReadDMA) {
		conf->valueBits2 |= BIT(2);
	}
	if (conf->useRomRegion) {
		conf->valueBits2 |= BIT(7);
	}
	if (conf->boostCpu) {
		conf->valueBits3 |= BIT(0);
	}
	if (conf->sleepMode) {
		conf->valueBits3 |= BIT(2);
	}
	if (conf->sdFound) {
		FILE* pit = fopen("sd:/private/ds/app/484E494A/pit.bin", "rb");
		if (pit) {
			fseek(pit, 0x18, SEEK_SET);
			u32 word = 0;
			fread(&word, sizeof(u32), 1, pit);
			if (word == 0x022D0000 || word == 0x023213A0) {
				// Memory Pit found
				conf->valueBits3 |= BIT(1);
			}
			fclose(pit);
		}
	}

	if (conf->sdFound) {
		firmFolder("sd:/_nds");
		firmFolder("sd:/_nds/nds-bootstrap");
		firmFolder("sd:/_nds/nds-bootstrap/patchOffsetCache");
	}
	if (flashcardFound) {
		firmFolder("fat:/_nds");
		firmFolder("fat:/_nds/nds-bootstrap");
		firmFolder("fat:/_nds/nds-bootstrap/patchOffsetCache");
	}

	pageFilePath = "sd:/_nds/pagefile.sys";
	if (conf->b4dsMode || conf->bootstrapOnFlashcard) {
		pageFilePath = "fat:/_nds/pagefile.sys";	
	}

	conf->romSize = getFileSize(conf->ndsPath);

	/* {
		struct statvfs st;
		statvfs(conf->gameOnFlashcard ? "fat:/" : "sd:/", &st);
		conf->cacheBlockSize = (st.f_bsize < (32 << 10)) ? 0x4000 : 0x8000;
	} */

	char romTid[5] = {0};
	u8 unitCode = 0;
	u8 romVersion = 0;
	u32 ndsArm9BinOffset = 0;
	u32 ndsArm9Offset = 0;
	u32 ndsArm7BinOffset = 0;
	u32 ndsArm7Size = 0;
	u32 fatAddr = 0;
	u32 internalRomSize = 0;
	u16 headerCRC = 0;
	u32 a7mbk6 = 0;
	u32 accessControl = 0;
	u8 dsiFlags = 0;
	u32 ndsArm9isrc = 0;
	u32 ndsArm9idst = 0;
	u32 ndsArm9ilen = 0;
	u32 ndsArm7isrc = 0;
	u32 ndsArm7idst = 0;
	u32 ndsArm7ilen = 0;
	u8 shared2len = 0;
	u32 totalRomSize = 0;
	u32 modcrypt1off = 0;
	u32 modcrypt1len = 0;
	u32 modcrypt2len = 0;
	u32 pubSize = 0;
	u32 prvSize = 0;
	FILE* ndsFile = fopen(conf->ndsPath, "rb");
	if (ndsFile) {
		fseek(ndsFile, 0xC, SEEK_SET);
		fread(&romTid, 1, 4, ndsFile);
		fseek(ndsFile, 0x12, SEEK_SET);
		fread(&unitCode, 1, 1, ndsFile);
		fseek(ndsFile, 0x1E, SEEK_SET);
		fread(&romVersion, 1, 1, ndsFile);
		fseek(ndsFile, 0x20, SEEK_SET);
		fread(&ndsArm9BinOffset, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x28, SEEK_SET);
		fread(&ndsArm9Offset, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x30, SEEK_SET);
		fread(&ndsArm7BinOffset, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x3C, SEEK_SET);
		fread(&ndsArm7Size, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x48, SEEK_SET);
		fread(&fatAddr, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x80, SEEK_SET);
		fread(&internalRomSize, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x15E, SEEK_SET);
		fread(&headerCRC, sizeof(u16), 1, ndsFile);
		fseek(ndsFile, 0x1A0, SEEK_SET);
		fread(&a7mbk6, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x1B4, SEEK_SET);
		fread(&accessControl, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x1BF, SEEK_SET);
		fread(&dsiFlags, sizeof(u8), 1, ndsFile);
		// fseek(ndsFile, 0x1C0, SEEK_SET);
		fread(&ndsArm9isrc, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x1C8, SEEK_SET);
		fread(&ndsArm9idst, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x1CC, SEEK_SET);
		fread(&ndsArm9ilen, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x1D0, SEEK_SET);
		fread(&ndsArm7isrc, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x1D8, SEEK_SET);
		fread(&ndsArm7idst, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x1DC, SEEK_SET);
		fread(&ndsArm7ilen, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x20C, SEEK_SET);
		fread(&shared2len, sizeof(u8), 1, ndsFile);
		fseek(ndsFile, 0x210, SEEK_SET);
		fread(&totalRomSize, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x220, SEEK_SET);
		fread(&modcrypt1off, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x224, SEEK_SET);
		fread(&modcrypt1len, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x22C, SEEK_SET);
		fread(&modcrypt2len, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x238, SEEK_SET);
		fread(&pubSize, sizeof(u32), 1, ndsFile);
		fseek(ndsFile, 0x23C, SEEK_SET);
		fread(&prvSize, sizeof(u32), 1, ndsFile);

		// A copy without its DSi half can only run as a DS game: in DSi mode its patches find nothing and the start ends in an error
		if (unitCode == 2 && conf->dsiMode && dsiHalfMissing(ndsFile, ndsArm9isrc, ndsArm9ilen)) {
			conf->dsiMode = 0;
		}
		if (unitCode > 0 && !halfGood(ndsFile, conf->romSize)) {
			if (unitCode == 3) {
				fclose(ndsFile);
				notThisGame(conf);
			}
			conf->dsiMode = 0;
			ndsArm9ilen = ndsArm7ilen = modcrypt1len = modcrypt2len = 0;
		}

		char cachePath[64];
		sprintf(cachePath, "%s:/_nds/nds-bootstrap/patchOffsetCache/%s-%04X.bin", conf->gameOnFlashcard ? "fat" : "sd", romTid, headerCRC);
		FILE* icon = startedTitle[1] == HOME_TITLE_MENU ? fopen("nitro:/sysmenu.icon", "rb") : NULL;	// that menu's own is the system kit's sample
		if (icon) {
			u32 header[0x160/4], banner[0x240/4];
			fseek(ndsFile, 0, SEEK_SET);
			if (fread(header, sizeof(header), 1, ndsFile) == 1 && fread(banner, sizeof(banner), 1, icon) == 1) waitSceneIcon(header, banner);
			fclose(icon);
		}
		bool home = false; // will Home get ready before this game? What is known by now, as homeResidentEligible has it; the second program has the last word
		#ifdef HOME_GUEST
		extern bool homeGuestThere(void);
		home = dsiFeatures() && !conf->b4dsMode && conf->loaderType == 0 && conf->consoleModel == 0 && conf->sdFound && !conf->gameOnFlashcard && !conf->saveOnFlashcard
			&& (unitCode == 0 || (unitCode == 2 && !conf->dsiMode)) && !conf->isDSiWare && !(conf->valueBits4 & BIT(2)) && homeGuestThere();
		#endif
		waitSceneGame(ndsFile, cachePath, (conf->dsiMode > 0 && unitCode > 0) || conf->isDSiWare, home);
#ifdef HOME_HOP
		if (conf->sdFound && !conf->b4dsMode && !conf->gameOnFlashcard) {	// homePlace.c: files of its own, so that it can wait for another game
			extern int homeSoftware(const char* loader, unsigned software[2]);
			extern void homeMenuInstead(const char* quit, long ground, bool (*asked)(void));
			unsigned* const software = hopSoftware;
			const bool known = home && homeSoftware(bootstrapPath, software);
			if (homeStarts) homePlaceChosen(conf->ndsPath, conf->savPath);
			if (homePlaceAsks(conf->ndsPath, conf->savPath, known ? software : NULL)) homeMenuInstead(conf->quitPath, conf->menuGround, homePlaceAsked);	// comes back if that can not be
			if (known) hopPlace = homePlaceTake(conf->ndsPath, conf->savPath, software);
			else homePlaceNone();
			if (homePlaceGoesOn()) conf->valueBits4 |= homePlaceGoesOn() > 1 ? BIT(7) | BIT(2) : BIT(7);	// (value_bits.h homeGoesOn, homeNotEarly)
		} else if (conf->sdFound) {
			homePlaceNone();
		}
		if (hopPlace) {
			pageFilePath = HOP_PAGE_PATH;
			pageFilePath[pageFilePath.size() - HOP_DIGIT] = '0' + hopPlace;
			if (homePlaceGoesOn() == 1 && homeNoteTake(conf, ndsFile)) {
				fclose(ndsFile);
				return HOME_START_KEPT;	// all of it is in place, as at this game's first start
			}
		}
		if (dsiFeatures() && !conf->b4dsMode) homeNoteClear();	// (these places are DSi memory)
		// The menu's boot helper left the lowest 2.5 MB and two in the middle as they were, for a game that waits comes over them (its boot.c, LEFT_MARK). It is not that start after all.
		if (memoryLeft) {
			toncset((void*)0x02004000, 0, 0x02280000 - 0x02004000);
			DC_FlushRange((void*)0x02004000, 0x02280000 - 0x02004000);
			toncset((void*)0x02480000, 0, 0x02680000 - 0x02480000);
			DC_FlushRange((void*)0x02480000, 0x02680000 - 0x02480000);
		}
#endif
	}

	conf->useSdk20Donor = (memcmp(romTid, "AYI", 3) == 0 && unitCode == 0 && ndsArm7Size == 0x25F70);

	u32 donorArm7iOffset = 0;
	u32 donorModcrypt2len = 0;

	FILE* cebin = NULL;
	FILE* donorNdsFile = NULL;
	bool donorLoaded = false;
	conf->isDSiWare = (dsiFeatures() && !conf->b4dsMode && ((unitCode == 3 && (accessControl & BIT(4)))
					|| (unitCode == 2 && conf->dsiMode && romTid[0] == 'K')));
	cardRoom(conf, false);	// nothing has been made yet but small files
	if (conf->isDSiWare && (totalRomSize >= 0x04000000 || conf->dsiWareSlot1Mode || !scfgSdmmcEnabled || !isDSiMode())) {
		conf->valueBits4 |= BIT(0);
	}
	bool dsiEnhancedMbk = false;
	bool b4dsDebugRam = false;
	bool romFSInited = false;
	bool donorInsideNds = (strncmp(romTid, "KCX", 3) == 0 || strncmp(romTid, "KAV", 3) == 0 || strncmp(romTid, "KNK", 3) == 0 || strncmp(romTid, "KE3", 3) == 0); // B4DS-specific
	bool startMultibootSrl = false; // B4DS-specific

	const char* multibootSrl = "rom:/child.srl"; // Art Style: DIGIDRIVE (strncmp(romTid, "KAV", 3) == 0)
												// PictureBook Games: The Royal Bluff (USA) (strcmp(romTid, "KE3E") == 0)
	if (strncmp(romTid, "KCX", 3) == 0) {
		multibootSrl = "rom:/mb_main.srl"; // Cosmo Fighters
	} else if (strncmp(romTid, "KNK", 3) == 0) {
		multibootSrl = "rom:/main_rom.srl"; // Ideyou Sukeno: Kenkou Maja DSi
	} else if (strcmp(romTid, "KE3V") == 0) {
		multibootSrl = "rom:/child_eng.srl"; // PictureBook Games: The Royal Bluff (Europe, Australia)
	} else if (strcmp(romTid, "KE3P") == 0) {
		multibootSrl = "rom:/child_fre.srl"; // PictureBook Games: The Royal Bluff (Europe)
	}

	if (conf->isDSiWare) {
		conf->valueBits2 |= BIT(0);
	}

	if (conf->isDSiWare || (accessControl & BIT(4))) {
		if (romTid[3] == 'K') {
			sharedFontPath = (conf->bootstrapOnFlashcard || conf->b4dsMode) ? "fat:/_nds/nds-bootstrap/KORFontTable.dat" : "sd:/_nds/nds-bootstrap/KORFontTable.dat";
			if (access(sharedFontPath.c_str(), F_OK) == 0) {
				conf->valueBits3 |= BIT(5);
			}
		} else if (romTid[3] == 'C') {
			sharedFontPath = (conf->bootstrapOnFlashcard || conf->b4dsMode) ? "fat:/_nds/nds-bootstrap/CHNFontTable.dat" : "sd:/_nds/nds-bootstrap/CHNFontTable.dat";
			if (access(sharedFontPath.c_str(), F_OK) == 0) {
				conf->valueBits3 |= BIT(4);
			}
		} else {
			sharedFontPath = (conf->bootstrapOnFlashcard || conf->b4dsMode) ? "fat:/_nds/nds-bootstrap/TWLFontTable.dat" : "sd:/_nds/nds-bootstrap/TWLFontTable.dat";
			if (access(sharedFontPath.c_str(), F_OK) == 0) {
				conf->valueBits3 |= BIT(3);
			}
		}
	}

	bool useTwlCfg = (dsiFeatures() && (*(u8*)0x02000400 != 0) && (*(u8*)0x02000401 == 0) && (*(u8*)0x02000402 == 0) && (*(u8*)0x02000404 == 0) && (*(u8*)0x02000448 != 0));
	bool nandMounted = false;
	bool softResetIdFromTwlCfg = false;
	if (!useTwlCfg && !conf->b4dsMode && isDSiMode() && conf->sdFound && conf->consoleModel < 2) {
		bool sdNandFound = (conf->sdNand && access("sd:/shared1/TWLCFG0.dat", F_OK) == 0 && access("sd:/sys/HWINFO_N.dat", F_OK) == 0 && REG_SCFG_EXT7 == 0);
		if (!sdNandFound) {
			nandMounted = fatMountSimple("nand", &io_dsi_nand);
		}

		if (nandMounted || sdNandFound) {
			FILE* twlCfgFile = fopen(nandMounted ? "nand:/shared1/TWLCFG0.dat" : "sd:/shared1/TWLCFG0.dat", "rb");
			fseek(twlCfgFile, 0x88, SEEK_SET);
			fread((void*)0x02000400, 1, 0x128, twlCfgFile);
			fclose(twlCfgFile);

			if (isDSiMode() && !nandMounted) {
				nandMounted = fatMountSimple("nand", &io_dsi_nand);
				if (nandMounted) {
					twlCfgFile = fopen("nand:/shared1/TWLCFG0.dat", "rb");
					fseek(twlCfgFile, 0x88, SEEK_SET);
					fread((void*)0x02000400, 1, 0x128, twlCfgFile);
					fclose(twlCfgFile);
				}
			}

			// WiFi RAM data
			u8* twlCfg = (u8*)0x02000400;
			readFirmware(0x1FD, twlCfg+0x1E0, 1); // WlFirm Type (1=DWM-W015, 2=W024, 3=W028)
			u32 wlFirmVars = 0x500400;
			u32 wlFirmBase = 0x500000;
			u32 wlFirmSize = 0x02E000;
			if (twlCfg[0x1E0] == 2 || twlCfg[0x1E0] == 3) {
				wlFirmVars = 0x520000;
				wlFirmBase = 0x520000;
				wlFirmSize = 0x020000;
			}
			toncset32(twlCfg+0x1E4, wlFirmVars, 1); // WlFirm RAM vars
			toncset32(twlCfg+0x1E8, wlFirmBase, 1); // WlFirm RAM base
			toncset32(twlCfg+0x1EC, wlFirmSize, 1); // WlFirm RAM size
			twlCfgFile = fopen(nandMounted ? "nand:/sys/HWINFO_N.dat" : "sd:/sys/HWINFO_N.dat", "rb");
			fseek(twlCfgFile, 0x88, SEEK_SET);
			fread((void*)0x02000600, 1, 0x14, twlCfgFile);
			fclose(twlCfgFile);

			useTwlCfg = true;
		}
	}
	if (REG_SCFG_EXT7 == 0 && useTwlCfg && !conf->b4dsMode && isDSiMode() && conf->sdFound && conf->consoleModel < 2) {
		softResetIdFromTwlCfg = true;
	}

	// Get region
	u8 twlCfgCountry = (useTwlCfg ? *(u8*)0x02000405 : 0);
	u8 newRegion = 0;
	if ((conf->useRomRegion || (conf->region == -1 && twlCfgCountry == 0)) && romTid[3] != 'A' && romTid[3] != 'O') {
		// Determine region by TID
		if (romTid[3] == 'J') {
			newRegion = 0;
		} else if (romTid[3] == 'E' || romTid[3] == 'T') {
			newRegion = 1;
		} else if (romTid[3] == 'P' || romTid[3] == 'V') {
			newRegion = 2;
		} else if (romTid[3] == 'U') {
			newRegion = 3;
		} else if (romTid[3] == 'C') {
			newRegion = 4;
		} else if (romTid[3] == 'K') {
			newRegion = 5;
		}
	} else if (conf->region == -1) {
		if (twlCfgCountry != 0) {
			// Determine region by country
			if (twlCfgCountry == 0x01) {
				newRegion = 0;	// Japan
			} else if (twlCfgCountry == 0xA0) {
				newRegion = 4;	// China
			} else if (twlCfgCountry == 0x88) {
				newRegion = 5;	// Korea
			} else if (twlCfgCountry == 0x41 || twlCfgCountry == 0x5F) {
				newRegion = 3;	// Australia
			} else if ((twlCfgCountry >= 0x08 && twlCfgCountry <= 0x34) || twlCfgCountry == 0x99 || twlCfgCountry == 0xA8) {
				newRegion = 1;	// USA
			} else if (twlCfgCountry >= 0x40 && twlCfgCountry <= 0x70) {
				newRegion = 2;	// Europe
			}
		} else {
			// Determine region by language
			const int language = (conf->language >= 0 && conf->language <= 7) ? conf->language : PersonalData->language;
			if (language == 0) {
				newRegion = 0;	// Japan
			} else if (language == 6) {
				newRegion = 4;	// China
			} else if (language == 7) {
				newRegion = 5;	// Korea
			} else if (language == 1) {
				newRegion = 1;	// USA
			} else if (language >= 2 && language <= 5) {
				newRegion = 2;	// Europe
			}
		}
	} else {
		newRegion = conf->region;
	}

	conf->cacheBlockSize = (memcmp(romTid, "B3R", 3) == 0) ? 0x8000 : 0x4000;

	const bool displayEsrb = (newRegion == 1 && memcmp(romTid, "UBR", 3) != 0 && memcmp(romTid, "HND", 3) != 0 && memcmp(romTid, "HNE", 3) != 0);

	if (dsiFeatures() && !conf->b4dsMode) {
		if (!isDSiMode()) {
			toncset((u32*)0x02400000, 0, 0x300000); // Clear leftover garbage data
		}

		dsiEnhancedMbk = (isDSiMode() && *(u32*)0x02FFE1A0 == 0x00403000 && ((REG_SCFG_EXT7 == 0) || (strncmp((const char*)0x04FFFA00, "no$gba", 6) == 0)));
		bool twlDonor = true;

		// Load donor ROM's arm7 binary, if needed
		if (conf->useSdk20Donor) {
			donorNdsFile = fopen(conf->donor20Path, "rb");
			twlDonor = false;
		} else if (REG_SCFG_EXT7 == 0
				&& (conf->dsiMode > 0 || conf->isDSiWare) && (a7mbk6 == (dsiEnhancedMbk ? 0x080037C0 : 0x00403000) || (romTid[0] == 'H' && ndsArm7Size < 0xC000 && ndsArm7idst == 0x02E80000 && (REG_MBK9 & 0x00FFFFFF) != 0x00FFFF0F))) {
			if (romTid[0] == 'H' && ndsArm7Size < 0xC000 && ndsArm7idst == 0x02E80000) {
				if (!nandMounted && strncmp((dsiEnhancedMbk ? conf->donorTwl0Path : conf->donorTwlOnly0Path), "nand:", 5) == 0) {
					fatMountSimple("nand", &io_dsi_nand);
				}
				donorNdsFile = fopen(dsiEnhancedMbk ? conf->donorTwl0Path : conf->donorTwlOnly0Path, "rb"); // System titles can only use an SDK 5.0 donor ROM
			} else if (strncmp(romTid, "KCX", 3) == 0 && dsiEnhancedMbk) {
				// Set cloneboot/multiboot SRL file as Donor ROM
				if (romFSInit(conf->ndsPath)) {
					donorNdsFile = fopen(multibootSrl, "rb");
				}
			} else {
				const bool sdk50 = (
				   ( dsiEnhancedMbk && ndsArm7Size == 0x1511C)
				|| ( dsiEnhancedMbk && ndsArm7Size == 0x26CC8)
				|| ( dsiEnhancedMbk && ndsArm7Size == 0x28E54)
				|| (!dsiEnhancedMbk && ndsArm7Size == 0x29EE8)
				);
				if (!nandMounted && strncmp((sdk50 ? (dsiEnhancedMbk ? conf->donorTwl0Path : conf->donorTwlOnly0Path) : (dsiEnhancedMbk ? conf->donorTwlPath : conf->donorTwlOnlyPath)), "nand:", 5) == 0) {
					nandMounted = fatMountSimple("nand", &io_dsi_nand);
				}
				donorNdsFile = fopen(sdk50 ? (dsiEnhancedMbk ? conf->donorTwl0Path : conf->donorTwlOnly0Path) : (dsiEnhancedMbk ? conf->donorTwlPath : conf->donorTwlOnlyPath), "rb");
				if (!donorNdsFile) {
					if (!nandMounted && (strncmp((sdk50 ? (dsiEnhancedMbk ? conf->donorTwlPath : conf->donorTwlOnlyPath) : (dsiEnhancedMbk ? conf->donorTwl0Path : conf->donorTwlOnly0Path)), "nand:", 5) == 0)) {
						nandMounted = fatMountSimple("nand", &io_dsi_nand);
					}
					donorNdsFile = fopen(sdk50 ? (dsiEnhancedMbk ? conf->donorTwlPath : conf->donorTwlOnlyPath) : (dsiEnhancedMbk ? conf->donorTwl0Path : conf->donorTwlOnly0Path), "rb");
				}
			}
		}

		if (donorNdsFile && !donorGood(donorNdsFile, twlDonor, ndsArm7idst)) {	// (as if there were none)
			fclose(donorNdsFile);
			donorNdsFile = NULL;
		}
		if (donorNdsFile) {
			u32 donorArm7Offset = 0;
			u32 donorArm7Size = 0;
			fseek(donorNdsFile, 0x30, SEEK_SET);
			fread(&donorArm7Offset, sizeof(u32), 1, donorNdsFile);
			fseek(donorNdsFile, 0x3C, SEEK_SET);
			fread(&donorArm7Size, sizeof(u32), 1, donorNdsFile);
			if (conf->gameOnFlashcard || conf->saveRelocation || !twlDonor || (twlDonor && donorArm7Size != 0x28E54)) {
				*(u32*)DONOR_ROM_ARM7_SIZE_LOCATION = donorArm7Size;
				fseek(donorNdsFile, 0x1A0, SEEK_SET);
				fread((u32*)DONOR_ROM_MBK6_LOCATION, sizeof(u32), 1, donorNdsFile);
				if (twlDonor) {
					a7mbk6 = *(u32*)DONOR_ROM_MBK6_LOCATION;
				}
				fseek(donorNdsFile, 0x1D0, SEEK_SET);
				fread(&donorArm7iOffset, sizeof(u32), 1, donorNdsFile);
				fseek(donorNdsFile, 0x1D4, SEEK_SET);
				fread((u32*)DONOR_ROM_DEVICE_LIST_LOCATION, sizeof(u32), 1, donorNdsFile);
				fseek(donorNdsFile, 0x1DC, SEEK_SET);
				fread((u32*)DONOR_ROM_ARM7I_SIZE_LOCATION, sizeof(u32), 1, donorNdsFile);
				fseek(donorNdsFile, 0x22C, SEEK_SET);
				fread(&donorModcrypt2len, sizeof(u32), 1, donorNdsFile);
				fseek(donorNdsFile, donorArm7Offset, SEEK_SET);
				fread((u8*)DONOR_ROM_ARM7_LOCATION, 1, *(u32*)DONOR_ROM_ARM7_SIZE_LOCATION, donorNdsFile);
				donorLoaded = true;
			} else {
				fclose(donorNdsFile);
			}
		}
	}

	if (dsiFeatures() && !conf->b4dsMode) {
		toncset((u32*)0x02E80000, 0, 0x800); // Clear nds-bootstrap arm7i binary from RAM
		if ((conf->dsiMode > 0 && unitCode > 0) || conf->isDSiWare) {
			uint8_t *target = (uint8_t *)TARGETBUFFERHEADER ;
			fseek(ndsFile, 0, SEEK_SET);
			fread(target, 1, 0x1000, ndsFile);

			/*if (conf->dsiMode > 0 && unitCode > 0 && !conf->isDSiWare) {
				load_game_conf(conf, conf->sdFound ? "sd:/_nds/nds-bootstrap.ini" : "fat:/_nds/nds-bootstrap.ini", (char*)romTid);

				if (std::string(conf->cleanDonorPath) != std::string(conf->ndsPath) && strlen(conf->cleanDonorPath) > 8) {
					fclose(ndsFile);
					FILE* ndsFile = fopen(conf->cleanDonorPath, "rb");
					if (ndsFile) {
						fseek(ndsFile, 0x1C0, SEEK_SET);
						fread(&ndsArm9isrc, sizeof(u32), 1, ndsFile);
						fseek(ndsFile, 0x1C8, SEEK_SET);
						fread(&ndsArm9idst, sizeof(u32), 1, ndsFile);
						fseek(ndsFile, 0x1CC, SEEK_SET);
						fread(&ndsArm9ilen, sizeof(u32), 1, ndsFile);
						fseek(ndsFile, 0x1D0, SEEK_SET);
						fread(&ndsArm7isrc, sizeof(u32), 1, ndsFile);
						fseek(ndsFile, 0x1D8, SEEK_SET);
						fread(&ndsArm7idst, sizeof(u32), 1, ndsFile);
						fseek(ndsFile, 0x1DC, SEEK_SET);
						fread(&ndsArm7ilen, sizeof(u32), 1, ndsFile);
						fseek(ndsFile, 0x224, SEEK_SET);
						fread(&modcrypt1len, sizeof(u32), 1, ndsFile);
						fseek(ndsFile, 0x22C, SEEK_SET);
						fread(&modcrypt2len, sizeof(u32), 1, ndsFile);

						fseek(ndsFile, 0, SEEK_SET);
						fread(target, 1, 0x180, ndsFile);
					}
				}
			}*/

			if (ndsArm9Offset >= 0x02400000) {
				fseek(ndsFile, ndsArm9BinOffset, SEEK_SET);
				fread((u32*)ndsArm9Offset, 1, ndsArm9ilen, ndsFile);
			}
			if (ndsArm9ilen) {
				fseek(ndsFile, ndsArm9isrc, SEEK_SET);
				fread((u32*)ndsArm9idst, 1, ndsArm9ilen, ndsFile);
			}
			if (donorLoaded) {
				if (*(u32*)DONOR_ROM_ARM7I_SIZE_LOCATION) {
					fseek(donorNdsFile, donorArm7iOffset, SEEK_SET);
					fread((u32*)ndsArm7idst, 1, *(u32*)DONOR_ROM_ARM7I_SIZE_LOCATION, donorNdsFile);
				}
			} else {
				if (ndsArm7ilen) {
					fseek(ndsFile, ndsArm7isrc, SEEK_SET);
					fread((u32*)ndsArm7idst, 1, ndsArm7ilen, ndsFile);
				}
			}

			if (target[0x1C] & 2)
			{
				u8 key[16] = {0} ;
				u8 keyp[16] = {0} ;
				if ((target[0x1C] & 4) || (target[0x1BF] & 0x80))
				{
					// Debug Key
					tonccpy(key, target, 16) ;
				} else
				{
					//Retail key
					char modcrypt_shared_key[8] = {'N','i','n','t','e','n','d','o'};
					tonccpy(keyp, modcrypt_shared_key, 8) ;
					for (int i=0;i<4;i++)
					{
						keyp[8+i] = target[0x0c+i] ;
						keyp[15-i] = target[0x0c+i] ;
					}
					tonccpy(key, target+0x350, 16) ;
					
					u128_xor(key, keyp);
					u128_add(key, DSi_KEY_MAGIC);
					u128_lrot(key, 42) ;
				}

				dsi_context ctx;
				dsi_set_key(&ctx, key);
				dsi_set_ctr(&ctx, &target[0x300]);
				if (modcrypt1len)
				{
					decrypt_modcrypt_area(&ctx, (u8*)((modcrypt1off == ndsArm9BinOffset) ? ndsArm9Offset : ndsArm9idst), modcrypt1len);
				}

				dsi_set_key(&ctx, key);
				dsi_set_ctr(&ctx, &target[0x314]);
				if (modcrypt2len && !donorLoaded)
				{
					decrypt_modcrypt_area(&ctx, (u8*)ndsArm7idst, modcrypt2len);
				}
			}
			if (donorLoaded && donorModcrypt2len) {
				fseek(donorNdsFile, 0, SEEK_SET);
				fread(target, 1, 0x1000, donorNdsFile);

				if (target[0x1C] & 2)
				{
					u8 key[16] = {0} ;
					u8 keyp[16] = {0} ;
					if ((target[0x1C] & 4) || (target[0x1BF] & 0x80))
					{
						// Debug Key
						tonccpy(key, target, 16) ;
					} else
					{
						//Retail key
						char modcrypt_shared_key[8] = {'N','i','n','t','e','n','d','o'};
						tonccpy(keyp, modcrypt_shared_key, 8) ;
						for (int i=0;i<4;i++)
						{
							keyp[8+i] = target[0x0c+i] ;
							keyp[15-i] = target[0x0c+i] ;
						}
						tonccpy(key, target+0x350, 16) ;
						
						u128_xor(key, keyp);
						u128_add(key, DSi_KEY_MAGIC);
						u128_lrot(key, 42) ;
					}

					dsi_context ctx;
					dsi_set_key(&ctx, key);
					dsi_set_ctr(&ctx, &target[0x314]);
					//if (donorModcrypt2len)
					//{
						decrypt_modcrypt_area(&ctx, (u8*)ndsArm7idst, donorModcrypt2len);
					//}
				}
			}
		}
		fclose(ndsFile);
		fclose(donorNdsFile);

		if (!conf->bootstrapOnFlashcard && !conf->gameOnFlashcard && !conf->saveOnFlashcard && !(conf->valueBits4 & BIT(6))) {
			// An infrared game talks to its own card in the slot, which takes 65 pictures to wake up. The console knows at once that
			// nothing is in there, and the slot is then switched off below just the same.
			const bool nothingIn = isDSiMode() && (REG_SCFG_MC & BIT(0));
			if ((romTid[0] != 'I' || nothingIn) && (memcmp(romTid, "UZP", 3) != 0 || nothingIn) && memcmp(romTid, "HND", 3) != 0 && memcmp(romTid, "UEI", 3) != 0) {
				disableSlot1();
			} else {
				// Initialize card and read header, HGSS IR doesn't work if you don't read the full header
				sysSetCardOwner(BUS_OWNER_ARM9); // Allow arm9 to access NDS cart
				if (isDSiMode()) {
					// Reset card slot
					disableSlot1();
					for(int i = 0; i < 25; i++) { swiWaitForVBlank(); }
					enableSlot1();
					for(int i = 0; i < 15; i++) { swiWaitForVBlank(); }

					// Dummy command sent after card reset
					cardParamCommand (CARD_CMD_DUMMY, 0,
						CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
						NULL, 0);
				}

				REG_ROMCTRL = 0;
				REG_AUXSPICNT = 0;
				for(int i = 0; i < 25; i++) { swiWaitForVBlank(); }
				REG_AUXSPICNT = CARD_CR1_ENABLE | CARD_CR1_IRQ;
				REG_ROMCTRL = CARD_nRESET | CARD_SEC_SEED;
				while(REG_ROMCTRL & CARD_BUSY);
				cardReset();
				while(REG_ROMCTRL & CARD_BUSY);

				u32 iCardId = cardReadID(CARD_CLK_SLOW);
				while(REG_ROMCTRL & CARD_BUSY);

				bool normalChip = (iCardId & BIT(31)) != 0; // ROM chip ID MSB

				// Read the header
				char headerData[0x1000];
				cardParamCommand (CARD_CMD_HEADER_READ, 0,
					CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
					(u32 *)headerData, 0x200 / sizeof(u32));

				if ((headerData[0x12] != 0) || (headerData[0x1BF] != 0)) {
					// Extended header found
					if(normalChip) {
						for(int i = 0; i < 8; i++) {
							cardParamCommand (CARD_CMD_HEADER_READ, i * 0x200,
								CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
								(u32 *)headerData + i * 0x200 / sizeof(u32), 0x200 / sizeof(u32));
						}
					} else {
						cardParamCommand (CARD_CMD_HEADER_READ, 0,
							CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(4) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
							(u32 *)headerData, 0x1000 / sizeof(u32));
					}
				}

				sysSetCardOwner(BUS_OWNER_ARM7);

				// Leave Slot-1 enabled for IR cartridges, Battle & Get: Pokémon Typing DS, DS Download Play, and Hoshizora Navi (Direction Sensing Card)
				conf->specialCard = (headerData[0xC] == 'I' || memcmp(headerData + 0xC, "UZP", 3) == 0 || memcmp(romTid, "HND", 3) == 0 || memcmp(romTid, "UEI", 3) == 0);
				if (conf->specialCard) {
					conf->valueBits2 |= BIT(4);
				} else {
					disableSlot1();
				}
			}
		}

		u32 srBackendId[2] = {0};
		u32 srFrontendId[2] = {0};
		// Load srBackendId
		if (conf->bootstrapOnFlashcard) {
			srBackendId[0] = srFrontendId[0] = 0;
			srBackendId[1] = srFrontendId[1] = 0x00030000;
		} else if (softResetIdFromTwlCfg) {
			srBackendId[0] = srFrontendId[0] = *(u32*)0x02000428;
			srBackendId[1] = srFrontendId[1] = *(u32*)0x0200042C;
		} else {
			cebin = fopen("sd:/_nds/nds-bootstrap/srBackendId.bin", "rb");
			if (cebin) {
				fread(&srBackendId, sizeof(u32), 2, cebin);
				fclose(cebin);
			}
			cebin = fopen("sd:/_nds/nds-bootstrap/srFrontendId.bin", "rb");
			if (cebin) {
				fread(&srFrontendId, sizeof(u32), 2, cebin);
				fclose(cebin);
			}
		}

		if (isDSiMode() && unitCode > 0 && !(conf->valueBits4 & BIT(0))) {
			const bool sdNandFound = conf->sdNand && (access(conf->gameOnFlashcard ? "fat:/shared1" : "sd:/shared1", F_OK) == 0);
			const bool sdPhotoFound = conf->sdNand && (access(conf->gameOnFlashcard ? "fat:/photo" : "sd:/photo", F_OK) == 0);
			// A title in its own folder has everything on one volume, as from the System Menu. (It goes through the card's whole
			// table once for each volume it opens: with its data on another one it starts twice as late.)
			const bool asTitle = sdNandFound && inTitleFolder(conf->ndsPath);
			const char* const volume = asTitle ? "nand" : "sdmc";

			// Load device list
			addTwlDevice('A', (u8)(sdNandFound ? 0 : 0x81), 0x06, "nand", "/");
			if (!sdNandFound && !sdPhotoFound) {
				addTwlDevice('B', 0xA1, 0x06, "nand2", "/");
			} else {
				addTwlDevice('I', 0, 0x06, "sdmc", "/");
			}
			addTwlDevice('D', (u8)(sdNandFound ? 0x10 : 0x11), 0x04, "shared1", "nand:/shared1");
			addTwlDevice('E', (u8)(sdNandFound ? 0x10 : 0x11), 0x06, "shared2", "nand:/shared2");
			addTwlDevice('F', (u8)((sdNandFound || sdPhotoFound) ? 0x10 : 0x31), 0x06, "photo", ((sdNandFound || sdPhotoFound) ? "sdmc:/photo" : "nand2:/photo"));
			if (!sdNandFound && !sdPhotoFound) {
				addTwlDevice('I', 0, 0x06, "sdmc", "/");
			}
			if (conf->saveOnFlashcard == conf->gameOnFlashcard) {
				if (strlen(conf->prvPath) < 62 && prvSize > 0) {
					const char driveLetter = 'G';
					if (strncasecmp(conf->prvPath, "sd:", 3) != 0 && strncasecmp(conf->prvPath, "fat:", 4) != 0) {
						const bool isSdmc = (strncasecmp(conf->prvPath, "sdmc:", 5) == 0);
						addTwlDevice(driveLetter, (u8)((sdNandFound || isSdmc) ? 0x08 : 0x09), 0x06, "dataPrv", conf->prvPath);
					} else {
						char twlPath[64];
						sprintf(twlPath, "%s%s", volume, conf->prvPath+(conf->saveOnFlashcard ? 3 : 2));

						addTwlDevice(driveLetter, 0x08, 0x06, "dataPrv", twlPath);
					}
				}
				if (strlen(conf->savPath) < 62 && pubSize > 0) {
					const char driveLetter = 'H';
					if (strncasecmp(conf->savPath, "sd:", 3) != 0 && strncasecmp(conf->savPath, "fat:", 4) != 0) {
						const bool isSdmc = (strncasecmp(conf->savPath, "sdmc:", 5) == 0);
						addTwlDevice(driveLetter, (u8)((sdNandFound || isSdmc) ? 0x08 : 0x09), 0x06, "dataPub", conf->savPath);
					} else {
						char twlPath[64];
						sprintf(twlPath, "%s%s", volume, conf->savPath+(conf->saveOnFlashcard ? 3 : 2));

						addTwlDevice(driveLetter, 0x08, 0x06, "dataPub", twlPath);
					}
				}
				const int bnrPathLen = strlen(conf->bnrPath);
				if (bnrPathLen > 3 && bnrPathLen < 62 && (dsiFlags & BIT(2))) {
					sprintf(conf->bannerSavPath, "%s%s", volume, conf->bnrPath+(conf->saveOnFlashcard ? 3 : 2));
				}
			}

			tonccpy((char*)(conf->gameOnFlashcard ? 0x02EFF3C1 : 0x02EFF3C2), conf->appPath, strnlen(conf->appPath, 0x3D));	// (there are 0x40 bytes for it)
			tonccpy((char*)0x02EFF3C0, sdmcText, 4);
			if (asTitle) {
				tonccpy((char*)0x02EFF3C0, "nand", 4);	// as the System Menu says it
				for (char* c = (char*)0x02EFF3C4; *c; c++) toncset(c, tolower(*c), 1);
				tellSystemVersion();
			}
		}

		if (REG_SCFG_EXT7 == 0) {
			if (conf->gameOnFlashcard && !conf->sdFound) {
				// MBK and WRAM are inaccessible, but DSi titles and cardEngine seem to access those fine?
				conf->dsiWramAccess = (memcmp(romTid, "VDE", 3) != 0); // Fossil Fighters: Champions
			} else {
				u32 wordBak = *(vu32*)0x03700000;
				*(vu32*)0x03700000 = 0x414C5253;
				conf->dsiWramAccess = *(vu32*)0x03700000 == 0x414C5253;
				*(vu32*)0x03700000 = wordBak;
			}
		} else {
			conf->dsiWramAccess = true;
		}
		if (conf->dsiWramAccess) {
			conf->valueBits2 |= BIT(5);
			u32 wordBak = *(vu32*)0x03700000;
			*(vu32*)0x03700000 = 0x414C5253;
			if (*(vu32*)0x03700000 == 0x414C5253 && *(vu32*)0x03708000 == 0x414C5253) {
				conf->valueBits3 |= BIT(6); // DSi WRAM is mirrored by 32KB
			}
			*(vu32*)0x03700000 = wordBak;
		}
		if (isDSiMode() && conf->consoleModel < 2 && access("sd:/hiya.dsi", F_OK) == 0 && access("sd:/shared1/TWLCFG0.dat", F_OK) == 0 && access("sd:/sys/HWINFO_N.dat", F_OK) == 0 && REG_SCFG_EXT7 != 0) {
			FILE* twlCfgFile = fopen("sd:/shared1/TWLCFG0.dat", "rb");
			fseek(twlCfgFile, 0x88, SEEK_SET);
			fread((void*)0x02000400, 1, 0x128, twlCfgFile);
			fclose(twlCfgFile);
		}

		if (!conf->isDSiWare || (conf->valueBits4 & BIT(0))) {
			// Load external cheat engine binary
			loadCardEngineBinary("nitro:/cardenginei_arm7_cheat.bin", (u8*)CHEAT_ENGINE_BUFFERED_LOCATION);

			cardengineArm7* ce7 = (cardengineArm7*)CARDENGINEI_ARM7_BUFFERED_LOCATION;

			// Fix issues related to card read timing for these games
			const bool altReadMethod =
			(
				(strncmp(romTid, "KAD", 3) == 0 && conf->saveOnFlashcard) // Art Style: BASE 10 (Fixes soft-lock when saving)
			 || strncmp(romTid, "ADA", 3) == 0 // Pokémon Gen 4 (Fixes random freezing)
			 || strncmp(romTid, "APA", 3) == 0
			 || strncmp(romTid, "CPU", 3) == 0
			 || strncmp(romTid, "IPK", 3) == 0
			 || strncmp(romTid, "IPG", 3) == 0
			 || strncmp(romTid, "IRB", 3) == 0 // Pokémon Gen 5 (Fixes random freezing)
			 || strncmp(romTid, "IRA", 3) == 0
			 || strncmp(romTid, "IRE", 3) == 0
			 || strncmp(romTid, "IRD", 3) == 0
			 || strncmp(romTid, "YBS", 3) == 0 // Soma Bringer (Fixes timing issues related to card read DMA)
			 || strncmp(romTid, "ASC", 3) == 0 // Sonic Rush (Fixes slowdown in some areas)
			);
			if (altReadMethod) {
				conf->valueBits3 |= BIT(7);
			}

			if ((unitCode > 0 && conf->dsiMode) || conf->isDSiWare) {
				const bool binary3 = (REG_SCFG_EXT7 == 0 ? !dsiEnhancedMbk : (a7mbk6 != 0x00403000));

				// Load SDK5 ce7 binary
				rc = loadCardEngineBinary(
					binary3 ? "nitro:/cardenginei_arm7_twlsdk3.lz77" : "nitro:/cardenginei_arm7_twlsdk.lz77",
					(u8*)ce7
				);
				if (rc == 0) {
					for (int i = 0; i < 2; i++) {
						ce7->srBackendId[i] = srBackendId[i];
						ce7->srFrontendId[i] = srFrontendId[i];
					}

					u8* returnLoc = (u8*)LOADER_RETURN_SDK5_LOCATION;
					toncset(returnLoc, 0, 256); // as below
					if (REG_SCFG_EXT7 != 0 && !(conf->valueBits2 & BIT(6))) {
						tonccpy(returnLoc+2, conf->quitPath, strnlen(conf->quitPath, 256-3));
						tonccpy(returnLoc, sdmcText, 4);
						#ifdef HOME_THEMED
						if (conf->consoleModel == 0 && conf->sdFound && !conf->gameOnFlashcard && !conf->b4dsMode) {
							if (conf->isDSiWare) homeBackPrepare((char*)returnLoc, conf->menuGround);
							else homeRestartPrepare((char*)returnLoc, conf->ndsPath, conf->menuGround);
						}
						#endif
					}
				}

				if (conf->gameOnFlashcard && altReadMethod) {
					// Load SDK5 DLDI ce9 binary
					loadCardEngineBinary(
						binary3 ? "nitro:/cardenginei_arm9_twlsdk3_dldi.lz77" : "nitro:/cardenginei_arm9_twlsdk_dldi.lz77",
						(u8*)CARDENGINEI_ARM9_SDK5_BUFFERED_LOCATION
					);
				} else {
					// Load SDK5 ce9 binary
					loadCardEngineBinary(
						binary3 ? "nitro:/cardenginei_arm9_twlsdk3.lz77" : "nitro:/cardenginei_arm9_twlsdk.lz77",
						(u8*)CARDENGINEI_ARM9_SDK5_BUFFERED_LOCATION
					);
				}
			} else {
				// Load ce7 binary
				rc = loadCardEngineBinary(
					dsiEnhancedMbk ? "nitro:/cardenginei_arm7_alt.lz77" : "nitro:/cardenginei_arm7.lz77",
					(u8*)ce7
				);
				if (rc == 0) {
					for (int i = 0; i < 2; i++) {
						ce7->srBackendId[i] = srBackendId[i];
						ce7->srFrontendId[i] = srFrontendId[i];
					}

					u8* returnLoc = (u8*)LOADER_RETURN_LOCATION;
					toncset(returnLoc, 0, 256); // the path, and what homeLaunchPrepare may put behind it (home_close.h)
					if (REG_SCFG_EXT7 != 0 && !(conf->valueBits2 & BIT(6))) {
						tonccpy(returnLoc+2, conf->quitPath, strnlen(conf->quitPath, 256-3));
						tonccpy(returnLoc, sdmcText, 4);
					}
				}

				const bool gsdd = (memcmp(romTid, "BO5", 3) == 0) && !(conf->valueBits4 & BIT(6));	// (that engine is for its overlays in a file)

				// Load DLDI ce9 binary
				loadCardEngineBinary(
					conf->gameOnFlashcard && altReadMethod
				?	(gsdd ? "nitro:/cardenginei_arm9_gsdd_dldi.lz77" : "nitro:/cardenginei_arm9_dldi.lz77")
				:	(gsdd ? "nitro:/cardenginei_arm9_gsdd.lz77" : "nitro:/cardenginei_arm9.lz77")
				, (u8*)CARDENGINEI_ARM9_BUFFERED_LOCATION);
			}

			bool found = (access(pageFilePath.c_str(), F_OK) == 0);
			if (!found) {
				myConsoleDemoInit();
				iprintf("Preparing the SD card.\nThis is done only once.\n");
				iprintf("Please wait...\n");
			}

			if (!ownFile(pageFilePath.c_str(), twlPageFileSize)) notMade(conf, pageFilePath.c_str());

			if (!found) {
				consoleClear();
			}

			// Load touch fix for SM64DS (U) v1.0
			cebin = fopen("nitro:/arm7fix.bin", "rb");
			if (cebin) {
				fread((u8*)ARM7_FIX_BUFFERED_LOCATION, 1, 0x140, cebin);
			}
			fclose(cebin);

			const int language = (conf->language >= 0 && conf->language <= 7) ? conf->language : PersonalData->language;
			char path[256];
			sprintf(path, "nitro:/preLoadSettings%s-%s.pck", conf->consoleModel > 0 ? "3DS" : "DSi", getLangString(language));

			const bool cardInSlot = conf->valueBits4 & BIT(6);	// its game reads the card itself, and in its file there is only what is needed for the start
			bool preLoadRes = cardInSlot || loadPreLoadSettings(conf, path, romTid, headerCRC);
			if (!preLoadRes && language != 1) {
				sprintf(path, "nitro:/preLoadSettings%s-%s.pck", conf->consoleModel > 0 ? "3DS" : "DSi", getLangString(1));
				preLoadRes = loadPreLoadSettings(conf, path, romTid, headerCRC);
			}
			if (!preLoadRes) {
				sprintf(path, "nitro:/preLoadSettings%s.pck", conf->consoleModel > 0 ? "3DS" : "DSi");
				preLoadRes = loadPreLoadSettings(conf, path, romTid, headerCRC);
			}
			if (!preLoadRes) {
				// Set NitroFS pre-load, in case if full ROM pre-load fails
				conf->dataToPreloadAddr[0] = ndsArm7BinOffset+ndsArm7Size;
				conf->dataToPreloadSize[0] = ((internalRomSize < conf->dataToPreloadAddr[0] || internalRomSize > conf->romSize) ? conf->romSize : internalRomSize)-conf->dataToPreloadAddr[0];
				// conf->dataToPreloadFrame = 0;
			}
			if (!cardInSlot) loadAsyncLoadSettings(conf, romTid, headerCRC);
		} else {
			const bool binary3 = (REG_SCFG_EXT7 == 0 ? !dsiEnhancedMbk : (a7mbk6 != 0x00403000));

			cardengineArm7* ce7 = (cardengineArm7*)CARDENGINEI_ARM7_BUFFERED_LOCATION;

			// Load ce7 binary
			rc = loadCardEngineBinary(
				binary3 ? "nitro:/cardenginei_arm7_dsiware3.lz77" : "nitro:/cardenginei_arm7_dsiware.lz77",
				(u8*)ce7
			);
			if (rc == 0) {
				for (int i = 0; i < 2; i++) {
					ce7->srBackendId[i] = srBackendId[i];
					ce7->srFrontendId[i] = srFrontendId[i];
				}

				u8* returnLoc = (u8*)LOADER_RETURN_DSIWARE_LOCATION;
				toncset(returnLoc, 0, 256); // as above
				if (REG_SCFG_EXT7 != 0 && !(conf->valueBits2 & BIT(6))) {
					tonccpy(returnLoc+2, conf->quitPath, strnlen(conf->quitPath, 256-3));
					tonccpy(returnLoc, sdmcText, 4);
					#ifdef HOME_THEMED
					if (conf->consoleModel == 0 && conf->sdFound && !conf->gameOnFlashcard && !conf->b4dsMode) {
						homeBackPrepare((char*)returnLoc, conf->menuGround);
					}
					#endif
				}
			}

			// Load external cheat engine binary
			loadCardEngineBinary("nitro:/cardenginei_arm7_cheat.bin", (u8*)CHEAT_ENGINE_BUFFERED_LOCATION);

			// Load ce9 binary
			loadCardEngineBinary(
				binary3 ? "nitro:/cardenginei_arm9_dsiware3.lz77" : "nitro:/cardenginei_arm9_dsiware.lz77",
				(u8*)CARDENGINEI_ARM9_BUFFERED_LOCATION
			);

			bool found = (access(pageFilePath.c_str(), F_OK) == 0);
			if (!found) {
				myConsoleDemoInit();
				iprintf("Preparing the SD card.\nThis is done only once.\n");
				iprintf("Please wait...\n");
			}

			if (!ownFile(pageFilePath.c_str(), twlPageFileSize)) notMade(conf, pageFilePath.c_str());

			if (!found) {
				consoleClear();
			}
		}

		if (colorTable) {
			loadCardEngineBinary("nitro:/cardenginei_arm9_colorlut.bin", (u8*)CARDENGINEI_ARM9_CLUT_BUFFERED_LOCATION);

			if (invertedColors || noWhiteFade) {
				for (unsigned int i = 0; i < sizeof(colorLutMasterBrightBlacklist)/sizeof(colorLutMasterBrightBlacklist[0]); i++) {
					if (memcmp(romTid, colorLutMasterBrightBlacklist[i], 3) == 0) {
						// Found match
						invertedColors = false;
						noWhiteFade = false;

						if (conf->phatColors) {
							tonccpy(VRAM_E, (u16*)COLOR_LUT_BUFFERED_LOCATION, 0x10000); // Restore phat colors with no existing LUT applied
						} else colorTable = false;

						break;
					}
				}
			}
		}

		if (colorTable) {
			// TODO: If the list gets large enough, switch to bsearch().
			for (unsigned int i = 0; i < sizeof(colorLutBlacklist)/sizeof(colorLutBlacklist[0]); i++) {
				if (memcmp(romTid, colorLutBlacklist[i], 3) == 0) {
					// Found match
					colorTable = false;
					break;
				}
			}
		}

		if (colorTable) {
			u32 flags = 0;
			if (invertedColors) {
				flags |= BIT(0);
			} else if (noWhiteFade) {
				flags |= BIT(1);
			}

			// TODO: If the list gets large enough, switch to bsearch().
			for (unsigned int i = 0; i < sizeof(colorLutVCountBlacklist)/sizeof(colorLutVCountBlacklist[0]); i++) {
				if (memcmp(romTid, colorLutVCountBlacklist[i], 3) == 0) {
					// Found match
					flags |= BIT(2);
					break;
				}
			}

			if (conf->boostCpu || (unitCode > 0 && conf->dsiMode) || conf->isDSiWare) {
				flags |= BIT(3);
			}

			*(u32*)(CARDENGINEI_ARM9_CLUT_BUFFERED_LOCATION+4) = flags;
		}

		// Load in-game menu ce9 binary
		rc = loadCardEngineBinary("nitro:/cardenginei_arm9_igm.lz77", (u8*)igmText);
		if (rc == 0) {
			getIgmStrings(conf, false);

			screenshotPath = "sd:/_nds/nds-bootstrap/screenshots.tar";
			if (conf->bootstrapOnFlashcard) {
				screenshotPath = "fat:/_nds/nds-bootstrap/screenshots.tar";
			}

			screenshotsThere();

			cebin = ownOpen(pageFilePath.c_str(), "r+");
			if (!cebin) notMade(conf, pageFilePath.c_str());
			if (colorTable) {
				u16* igmPals = (u16*)igmText;
				igmPals += IGM_PALS/2;
				for (int i = 0; i < 8; i++) {
					igmPals[i] = VRAM_E[igmPals[i] % 0x8000];
				}
			}
			#ifdef SUSPEND_HOME_EXPERIMENT
			setHomeTitle(igmText, conf->ndsPath);
			#endif
			#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO
			setHomeCatalogue(igmText, isDSiMode() && conf->consoleModel < 2 &&
				conf->sdFound && !conf->gameOnFlashcard && !conf->b4dsMode &&
				!conf->isDSiWare && unitCode == 0);
			#endif
			#ifdef HOME_THEMED
			homeLaunchPrepare(conf, (u8*)igmText, isDSiMode() && conf->consoleModel == 0 &&
				conf->sdFound && !conf->gameOnFlashcard && !conf->b4dsMode &&
				!conf->isDSiWare && unitCode == 0);
			#endif
			#ifdef HOME_GUEST
			extern void homeGuestLocate(configuration* conf, const char* romTid);
			#ifdef HOME_KEEPER
			extern void homeKeeperLocate(configuration* conf);
			homeKeeperLocate(conf); // Home's resident part for a program that owns all of main memory, and its supervisor for any
			#endif
			if (conf->isDSiWare || conf->dsiMode == 2 || (conf->dsiMode && unitCode > 0)) {
				// In DSi mode the second program puts no Home in place (homeResidentEligible): nothing to look for or to check
				conf->homeGuestCluster = conf->homeGuestBytes = conf->homeWarmCluster = conf->homeWarmBytes = conf->homePiecesCluster = conf->homePiecesBytes = 0;
				conf->homeSettingsCluster = conf->homeTraceCluster = conf->homeTraceNext = 0;
				#ifdef HOME_KEEPER
				if (conf->homeKeeperBytes) homeGuestLocate(conf, NULL); // but the resident part brings it in at a visit
				#endif
			} else {
				homeGuestLocate(conf, romTid); // guest Home: the guest image for the arena, if on the card
			}
			#endif
			fwrite((u8*)igmText, 1, 0xA000, cebin);
			fclose(cebin);
			toncset((u8*)igmText, 0, 0xA000);
		}

		// Load DS blowfish
		cebin = fopen("nitro:/encr_data.bin", "rb");
		if (cebin) {
			fread((void*)BLOWFISH_LOCATION, 1, 0x1048, cebin);
		}
		fclose(cebin);

		if (!isDSiMode() && unitCode>0 && (conf->dsiMode || conf->isDSiWare) && strncmp(romTid, "V2G", 3) != 0) {
			// Load DSi ARM9 BIOS
			const u32 relocAddr9 = 0x02F70000;
			cebin = fopen(conf->bootstrapOnFlashcard ? "fat:/_nds/bios9i.bin" : "sd:/_nds/bios9i.bin", "rb");
			if (!cebin) {
				cebin = fopen(conf->bootstrapOnFlashcard ? "fat:/_nds/bios9i_part1.bin" : "sd:/_nds/bios9i_part1.bin", "rb");
			}
			if (!cebin) {
				cebin = fopen(conf->bootstrapOnFlashcard ? "sd:/_nds/bios9i.bin" : "fat:/_nds/bios9i.bin", "rb");
			}
			if (!cebin) {
				cebin = fopen(conf->bootstrapOnFlashcard ? "sd:/_nds/bios9i_part1.bin" : "fat:/_nds/bios9i_part1.bin", "rb");
			}
			if (cebin) {
				fread((u32*)relocAddr9, 1, 0x8000, cebin);

				u16 biosAddrs[12] = {0x00CC, 0x3264, 0x3268, 0x326C, 0x33E0, 0x42C0, 0x4B88, 0x4B90, 0x4B9C, 0x4BA0, 0x4E1C, 0x4F18};
				// Relocate addresses
				for (int i = 0; i < 12; i++) {
					*(u32*)(relocAddr9+biosAddrs[i]) -= 0xFFFF0000;
					*(u32*)(relocAddr9+biosAddrs[i]) += relocAddr9;
				}
			}
			fclose(cebin);

			// Load DSi ARM7 BIOS
			const u32 relocAddr7 = relocAddr9+0x8000;
			cebin = fopen(conf->bootstrapOnFlashcard ? "fat:/_nds/bios7i.bin" : "sd:/_nds/bios7i.bin", "rb");
			if (!cebin) {
				cebin = fopen(conf->bootstrapOnFlashcard ? "fat:/_nds/bios7i_part1.bin" : "sd:/_nds/bios7i_part1.bin", "rb");
			}
			if (!cebin) {
				cebin = fopen(conf->bootstrapOnFlashcard ? "sd:/_nds/bios7i.bin" : "fat:/_nds/bios7i.bin", "rb");
			}
			if (!cebin) {
				cebin = fopen(conf->bootstrapOnFlashcard ? "sd:/_nds/bios7i_part1.bin" : "fat:/_nds/bios7i_part1.bin", "rb");
			}
			if (cebin) {
				fread((u8*)relocAddr7, 1, 0x8000, cebin);

				// Relocate address
				*(u32*)(relocAddr7+0x58A8) += relocAddr7;
			}
			fclose(cebin);
		}

		if (conf->gameOnFlashcard) {
			wideCheatFilePath = "fat:/_nds/nds-bootstrap/wideCheatData.bin";
			cheatFilePath = "fat:/_nds/nds-bootstrap/cheatData.bin";
		} else {
			wideCheatFilePath = "sd:/_nds/nds-bootstrap/wideCheatData.bin";
			cheatFilePath = "sd:/_nds/nds-bootstrap/cheatData.bin";
		}

		conf->saveSize = getFileSize(conf->savPath);
		// conf->gbaRomSize = getFileSize(conf->gbaPath);
		// conf->gbaSaveSize = getFileSize(conf->gbaSavPath);
		conf->wideCheatSize = getFileSize(wideCheatFilePath.c_str());
		// conf->apPatchSize = getFileSize(conf->apPatchPath);
		conf->cheatSize = getFileSize(cheatFilePath.c_str());

		//bool wideCheatFound = (access(wideCheatFilePath.c_str(), F_OK) == 0);

		FILE* bootstrapImages = fopen("nitro:/bootloader_images.lz77", "rb");
		if (bootstrapImages) {
			unpackFile(bootstrapImages, (u8*)IMAGES_LOCATION);
			fclose(bootstrapImages);

			bootstrapImages = fopen("nitro:/esrbOnlineNotice.lz77", "rb");
			if (bootstrapImages) {
				unpackFile(bootstrapImages, (u8*)IMAGES_LOCATION+0x30000);
				fclose(bootstrapImages);
			}

			// Convert BMP16 images to BMP8 for bottom screen
			u16* palLocation = (u16*)lz77ImageBuffer;
			u8* buffer8 = lz77ImageBuffer+0x200;
			toncset16(palLocation, 0, 256);
			u16* buffer = (u16*)IMAGES_LOCATION;
			int p = 0;
			for (int i = 0; i < ((256*192)*2)+(256*40); i++) {
				if (i == 0 || buffer[i] != buffer[i-1]) { // the same colour again has the same place
					for (p = 0; p < 256; p++) {
						if (palLocation[p] == 0) {
							palLocation[p] = buffer[i];
							break;
						} else if (palLocation[p] == buffer[i]) {
							break;
						}
					}
				}
				buffer8[i] = p;
			}
			if (colorTable) {
				for (int i = 0; i < 256; i++) {
					palLocation[i] = VRAM_E[palLocation[i] % 0x8000] | BIT(15);
				}
			}
			toncset16((u8*)IMAGES_LOCATION, 0, ((256*192)*2)+(256*40));
			tonccpy((u8*)IMAGES_LOCATION+0x18000, lz77ImageBuffer, 0x200+((256*192)*2)+(256*40));
		}
		fclose(bootstrapImages);

		if (displayEsrb) {
			// Read ESRB rating and descriptor(s) for current title
			bootstrapImages = fopen(conf->bootstrapOnFlashcard ? "fat:/_nds/nds-bootstrap/esrb.bin" : "sd:/_nds/nds-bootstrap/esrb.bin", "rb");
			if (bootstrapImages) {
				// Read width & height
				/*fseek(bootstrapImages, 0x12, SEEK_SET);
				u32 width, height;
				fread(&width, 1, sizeof(width), bootstrapImages);
				fread(&height, 1, sizeof(height), bootstrapImages);

				if (width > 256 || height > 192) {
					fclose(bootstrapImages);
					return false;
				}

				fseek(bootstrapImages, 0xE, SEEK_SET);
				u8 headerSize = fgetc(bootstrapImages);
				bool rgb565 = false;
				if(headerSize == 0x38) {
					// Check the upper byte green mask for if it's got 5 or 6 bits
					fseek(bootstrapImages, 0x2C, SEEK_CUR);
					rgb565 = fgetc(bootstrapImages) == 0x07;
					fseek(bootstrapImages, headerSize - 0x2E, SEEK_CUR);
				} else {
					fseek(bootstrapImages, headerSize - 1, SEEK_CUR);
				}
				u16 *bmpImageBuffer = new u16[width * height];
				fread(bmpImageBuffer, 2, width * height, bootstrapImages);
				u16 *dst = (u16*)IMAGES_LOCATION + ((191 - ((192 - height) / 2)) * 256) + (256 - width) / 2;
				u16 *src = bmpImageBuffer;
				for (uint y = 0; y < height; y++, dst -= 256) {
					for (uint x = 0; x < width; x++) {
						u16 val = *(src++);
						*(dst + x) = ((val >> (rgb565 ? 11 : 10)) & 0x1F) | ((val >> (rgb565 ? 1 : 0)) & (0x1F << 5)) | (val & 0x1F) << 10 | BIT(15);
					}
				}

				delete[] bmpImageBuffer;*/
				waitSceneStop(); // the second program shows the rating
				fread((u16*)IMAGES_LOCATION, 1, 0x18000, bootstrapImages);
				if (colorTable) {
					u16* buffer = (u16*)IMAGES_LOCATION;
					const int start = (*(u32*)IMAGES_LOCATION == 0x494C4E4F) ? 2 : 0; // Skip online notice flag
					for (int i = start; i < 256*192; i++) {
						buffer[i] = VRAM_E[buffer[i] % 0x8000] | BIT(15);
					}
				}
			} else {
				toncset16((u16*)IMAGES_LOCATION, 0, 256*192);
			}
			fclose(bootstrapImages);
		} else {
			toncset16((u16*)IMAGES_LOCATION, 0, 256*192);
		}

		if (colorTable) {
			*(u32*)(COLOR_LUT_BUFFERED_LOCATION-4) = 0x54554C63; // 'cLUT'
			tonccpy((u16*)COLOR_LUT_BUFFERED_LOCATION, VRAM_E, 0x10000);
		}
	} else {
		if (accessControl & BIT(4)) {
			uint8_t *target = new uint8_t[0x1000];
			fseek(ndsFile, 0, SEEK_SET);
			fread(target, 1, 0x1000, ndsFile);

			if (ndsArm9ilen && ndsArm9ilen <= 0x7000) {
				fseek(ndsFile, ndsArm9isrc, SEEK_SET);
				fread((u32*)0x023B8000, 1, ndsArm9ilen, ndsFile);
			}

			if ((target[0x1C] & 2) && ndsArm9ilen <= 0x7000)
			{
				u8 key[16] = {0} ;
				u8 keyp[16] = {0} ;
				if ((target[0x1C] & 4) || (target[0x1BF] & 0x80))
				{
					// Debug Key
					tonccpy(key, target, 16) ;
				} else
				{
					//Retail key
					char modcrypt_shared_key[8] = {'N','i','n','t','e','n','d','o'};
					tonccpy(keyp, modcrypt_shared_key, 8) ;
					for (int i=0;i<4;i++)
					{
						keyp[8+i] = target[0x0c+i] ;
						keyp[15-i] = target[0x0c+i] ;
					}
					tonccpy(key, target+0x350, 16) ;
					
					u128_xor(key, keyp);
					u128_add(key, DSi_KEY_MAGIC);
					u128_lrot(key, 42) ;
				}

				dsi_context ctx;
				dsi_set_key(&ctx, key);
				dsi_set_ctr(&ctx, &target[0x300]);
				if (modcrypt1len)
				{
					decrypt_modcrypt_area(&ctx, (u8*)0x023B8000, modcrypt1len);
				}
			}

			delete[] target;
		}
		fclose(ndsFile);
		fclose(donorNdsFile);

		if (dsiFeatures() && (strncmp(conf->donor20Path, "fat", 3) != 0 || strncmp(conf->donor5Path, "fat", 3) != 0 || strncmp(conf->donorTwl0Path, "fat", 3) != 0 || strncmp(conf->donorTwlPath, "fat", 3) != 0)) {
			easysave::ini config_file_b4ds("fat:/_nds/nds-bootstrap.ini");

			// SDK2.0 Donor NDS path
			conf->donor20Path = strdup(config_file_b4ds.fetch("NDS-BOOTSTRAP", "DONOR20_NDS_PATH").c_str());

			// SDK5.x (NTR) Donor NDS path
			conf->donor5Path = strdup(config_file_b4ds.fetch("NDS-BOOTSTRAP", "DONOR5_NDS_PATH").c_str());

			// SDK5.0 (TWL) DSi-Enhanced Donor NDS path
			conf->donorTwl0Path = strdup(config_file_b4ds.fetch("NDS-BOOTSTRAP", "DONORTWL0_NDS_PATH").c_str());

			// SDK5.x (TWL) DSi-Enhanced Donor NDS path
			conf->donorTwlPath = strdup(config_file_b4ds.fetch("NDS-BOOTSTRAP", "DONORTWL_NDS_PATH").c_str());
		}

		conf->donorFileSize = getFileSize("fat:/_nds/nds-bootstrap/b4dsTwlDonor.bin");

		// Load external cheat engine binary
		loadCardEngineBinary("nitro:/cardenginei_arm7_cheat.bin", (u8*)CHEAT_ENGINE_LOCATION_B4DS_BUFFERED);

		// Load ce7 binary
		if (strncmp(romTid, "KWY", 3) == 0 // Mighty Milky Way
		||	strncmp(romTid, "KS3", 3) == 0 // Shantae: Risky's Revenge
		) {
			loadCardEngineBinary("nitro:/cardengine_arm7_music.bin", (u8*)CARDENGINE_ARM7_LOCATION_BUFFERED);
		} else {
			loadCardEngineBinary((strcmp(io_dldi_data->friendlyName, "Ace3DS+") == 0) ? "nitro:/cardengine_arm7_ace3dsp.bin" : "nitro:/cardengine_arm7.bin", (u8*)CARDENGINE_ARM7_LOCATION_BUFFERED);
		}

		bool found = (access(pageFilePath.c_str(), F_OK) == 0);
		if (!found) {
			myConsoleDemoInit();
			iprintf("Preparing the SD card.\nThis is done only once.\n");
			iprintf("Please wait...\n");
		}

		if (!ownFile(pageFilePath.c_str(), ntrPageFileSize)) notMade(conf, pageFilePath.c_str());

		if (!found) {
			consoleClear();
		}

		if (conf->b4dsMode == 0) {
			*(vu32*)(0x02800000) = 0x314D454D;
			*(vu32*)(0x02C00000) = 0x324D454D;
		}

		b4dsDebugRam = (conf->b4dsMode == 2 || (*(vu32*)(0x02800000) == 0x314D454D && *(vu32*)(0x02C00000) == 0x324D454D));

		const bool allocSlot2Ram = (
			strncmp(romTid, "KDQ", 3) == 0 // Dragon Quest Wars
		);

		loadPreLoadSettings(conf, "nitro:/preLoadSettingsMEP.pck", romTid, headerCRC);
		if (conf->dataToPreloadAddr[0] == 0 && !allocSlot2Ram) {
			// Set NitroFS pre-load, in case if full ROM pre-load fails
			conf->dataToPreloadAddr[0] = ndsArm7BinOffset+ndsArm7Size;
			conf->dataToPreloadSize[0] = ((internalRomSize < conf->dataToPreloadAddr[0] || internalRomSize > conf->romSize) ? conf->romSize : internalRomSize)-conf->dataToPreloadAddr[0];
			// conf->dataToPreloadFrame = 0;
		}

		// Load in-game menu ce9 binary
		rc = loadCardEngineBinary(
			b4dsDebugRam ? "nitro:/cardengine_arm9_igm_extmem.lz77" : "nitro:/cardengine_arm9_igm.lz77",
			b4dsDebugRam ? (u8*)INGAME_MENU_LOCATION_B4DS_EXTMEM : (u8*)INGAME_MENU_LOCATION_B4DS
		);
		if (rc == 0) {
			igmText = (struct IgmText *)(b4dsDebugRam ? INGAME_MENU_LOCATION_B4DS_EXTMEM : INGAME_MENU_LOCATION_B4DS);

			getIgmStrings(conf, true);

			screenshotPath = "fat:/_nds/nds-bootstrap/screenshots.tar";

			screenshotsThere();

			cebin = ownOpen(pageFilePath.c_str(), "r+");
			if (!cebin) notMade(conf, pageFilePath.c_str());
			fwrite((u8*)igmText, 1, 0xA000, cebin);
			fclose(cebin);
			toncset((u8*)igmText, 0, 0xA000);
		}

		if (accessControl & BIT(4)) {
			romFSInited = (romFSInit(conf->ndsPath));
			startMultibootSrl = (strncmp(romTid, "KCX", 3) == 0 || strncmp(romTid, "KNK", 3) == 0);
		}

		const char* donorNdsPath = "";
		bool standaloneDonor = false;
		if (!donorInsideNds) {
			if (a7mbk6 == 0x080037C0) {
				if (!b4dsDebugRam) {
					conf->useSdk5DonorAlt = ( // Use alternate ARM7 donor in order for below games to use more of the main RAM
						strncmp(romTid, "KII", 3) == 0 // 101 Pinball World
					||	strncmp(romTid, "KAT", 3) == 0 // AiRace: Tunnel
					||	strncmp(romTid, "K2Z", 3) == 0 // G.G Series: Altered Weapon
					||	strncmp(romTid, "KSR", 3) == 0 // Aura-Aura Climber
					||	strcmp(romTid, "KBEV") == 0 // Bejeweled Twist (Europe, Australia)
					||	strncmp(romTid, "K9G", 3) == 0 // Big Bass Arcade
					||	strncmp(romTid, "KUG", 3) == 0 // G.G Series: Drift Circuit 2
					||	strncmp(romTid, "KEI", 3) == 0 // Electroplankton: Beatnes
					||	strncmp(romTid, "KEG", 3) == 0 // Electroplankton: Lumiloop
					||	strncmp(romTid, "KEA", 3) == 0 // Electroplankton: Trapy
					||	strncmp(romTid, "KFO", 3) == 0 // Frenzic
					||	strncmp(romTid, "KY3", 3) == 0 // Kuniya Burete Sanga Ari: Hills and Rivers Remain
					||	strncmp(romTid, "K5M", 3) == 0 // G.G Series: The Last Knight
					||	strncmp(romTid, "KPT", 3) == 0 // Link 'n' Launch
					||	strncmp(romTid, "KNP", 3) == 0 // Need for Speed: Nitro-X
					||	strncmp(romTid, "K9K", 3) == 0 // Nintendoji
					||	strncmp(romTid, "K6T", 3) == 0 // Orion's Odyssey
					||	strncmp(romTid, "KPS", 3) == 0 // Phantasy Star 0 Mini
					||	strncmp(romTid, "KHR", 3) == 0 // Picture Perfect: Pocket Stylist
					||	strncmp(romTid, "KUO", 3) == 0 // Puzzler World XL
					|| ((strncmp(romTid, "KS3", 3) == 0) && (headerCRC == 0x57FE || headerCRC == 0x2BFA)) // Shantae: Risky's Revenge (Non-proto builds and clean ROMs)
					||	strncmp(romTid, "KZU", 3) == 0 // Tales to Enjoy!: Little Red Riding Hood
					||	strncmp(romTid, "KZV", 3) == 0 // Tales to Enjoy!: Puss in Boots
					||	strncmp(romTid, "KZ7", 3) == 0 // Tales to Enjoy!: The Three Little Pigs
					||	strncmp(romTid, "KZ8", 3) == 0 // Tales to Enjoy!: The Ugly Duckling
					);
				} /* else {
					conf->useSdk5DonorAlt = ( // Use alternate ARM7 donor in order for below games to use more of the main RAM
						strncmp(romTid, "KHB", 3) == 0 // Happy Birthday Mart
					);
				} */
				if (!conf->useSdk5DonorAlt && io_dldi_data->driverSize >= 0x0E) {
					conf->useSdk5DonorAlt = ( // Do not use alternate ARM7 donor for games with wireless features and/or made with debugger SDK
						strncmp(romTid, "K7A", 3) != 0 // 4 Elements
					&&	strncmp(romTid, "K45", 3) != 0 // 40-in-1: Explosive Megamix
					&&	strncmp(romTid, "KV3", 3) != 0 // Anonymous Notes 3: From The Abyss
					&&	strncmp(romTid, "KV4", 3) != 0 // Anonymous Notes 4: From The Abyss
					&&	strncmp(romTid, "KAZ", 3) != 0 // ARC Style: Soccer!
					&&	strncmp(romTid, "K7B", 3) != 0 // Around the World in 80 Days
					&&	strncmp(romTid, "KVU", 3) != 0 // ATV Fever
					&&	strncmp(romTid, "K9U", 3) != 0 // ATV Quad Kings
					&&	strncmp(romTid, "KBE", 3) != 0 // Bejeweled Twist
					&&	strncmp(romTid, "KBB", 3) != 0 // Bomberman Blitz
					&&	strncmp(romTid, "K2J", 3) != 0 // Cake Ninja
					&&	strncmp(romTid, "K2N", 3) != 0 // Cake Ninja 2
					&&	strncmp(romTid, "KQL", 3) != 0 // Chuukara! Dairoujou
					&&	strncmp(romTid, "KVL", 3) != 0 // Clash of Elementalists
					&&	strncmp(romTid, "KZG", 3) != 0 // Crazy Golf
					&&	strncmp(romTid, "KF3", 3) != 0 // Dairojo! Samurai Defenders
					&&	strncmp(romTid, "K6B", 3) != 0 // Deep Sea Creatures
					&&	strncmp(romTid, "KIF", 3) != 0 // Drift Street International
					&&	strncmp(romTid, "B88", 3) != 0 // DS WiFi Settings
					&&	strncmp(romTid, "K42", 3) != 0 // Elite Forces: Unit 77
					&&	strncmp(romTid, "Z2E", 3) != 0 // Famicom Wars DS: Ushinawareta Hikari
					&&	strncmp(romTid, "DMF", 3) != 0 // Foto Showdown
					&&	strncmp(romTid, "K6J", 3) != 0 // Fuuu! Dairoujou Kai
					&&	strncmp(romTid, "KGK", 3) != 0 // Glory Days: Tactical Defense
					&&	strncmp(romTid, "KKF", 3) != 0 // Go Fetch! 2
					&&	strncmp(romTid, "KHO", 3) != 0 // Handy Hockey
					&&	strncmp(romTid, "KHM", 3) != 0 // Handy Mahjong
					&&	strncmp(romTid, "K6S", 3) != 0 // Heathcliff: Spot On
					&&	strncmp(romTid, "KHL", 3) != 0 // Hell's Kitchen VS
					&&	strncmp(romTid, "KTX", 3) != 0 // High Stakes Texas Hold'em
					&&	strncmp(romTid, "K3J", 3) != 0 // iSpot Japan
					&&	strncmp(romTid, "KIK", 3) != 0 // Ivy the Kiwi? mini
					&&	strncmp(romTid, "K9B", 3) != 0 // Jazzy Billiards
					&&	strncmp(romTid, "KD3", 3) != 0 // Jinia Supasonaru: Eiwa Rakubiki Jiten
					&&	strncmp(romTid, "KD5", 3) != 0 // Jinia Supasonaru: Waei Rakubiki Jiten
					// &&	strncmp(romTid, "K69", 3) != 0 // Katamukusho
					// &&	strncmp(romTid, "KVF", 3) != 0 // Kuizu Ongaku Nojika
					&&	strncmp(romTid, "KQ9", 3) != 0 // The Legend of Zelda: Four Swords: Anniversary Edition
					&&	strncmp(romTid, "KJO", 3) != 0 // Magnetic Joe
					&&	strncmp(romTid, "KD4", 3) != 0 // Meikyou Kokugo: Rakubiki Jiten
					&&	strncmp(romTid, "K7Z", 3) != 0 && strncmp(romTid, "K9R", 3) != 0 // My Aquarium: Seven Oceans
					&&	strncmp(romTid, "KMR", 3) != 0 // My Farm
					&&	strncmp(romTid, "KMV", 3) != 0 // My Exotic Farm
					&&	strncmp(romTid, "KL3", 3) != 0 // My Asian Farm
					&&	strncmp(romTid, "KL4", 3) != 0 // My Australian Farm
					&&	strncmp(romTid, "KSU", 3) != 0 // Number Battle
					&&	strncmp(romTid, "KUS", 3) != 0 // Paul's Shooting Adventure 2
					&&	strncmp(romTid, "DHS", 3) != 0 // Picture Perfect Hair Salon
					&&	strncmp(romTid, "KE3", 3) != 0 // PictureBook Games: The Royal Bluff
					&&	strncmp(romTid, "KPM", 3) != 0 // Pomjong
					&&	strncmp(romTid, "KLR", 3) != 0 // Puffins: Let's Race!
					&&	strncmp(romTid, "KKE", 3) != 0 // Puzzle Fever (USA)
					&&	strncmp(romTid, "K5V", 3) != 0 // Puzzle Fever (Europe)
					&&	strncmp(romTid, "KLX", 3) != 0 // Redau Shirizu: Gunjin Shougi
					&&	strncmp(romTid, "KG4", 3) != 0 // Saikyou Ginsei Shougi
					&&	strncmp(romTid, "KRW", 3) != 0 // Sea Battle
					&&  strncmp(romTid, "KS3", 3) != 0 // Shantae: Risky's Revenge (Proto builds and non-clean ROMs)
					&&	strncmp(romTid, "KTE", 3) != 0 // Tetris Party Live
					&&	strncmp(romTid, "KTW", 3) != 0 // Thorium Wars
					&&	strncmp(romTid, "K72", 3) != 0 // True Swing Golf Express
					&&	strncmp(romTid, "KTI", 3) != 0 // Turn: The Lost Artifact
					&&	strncmp(romTid, "KUB", 3) != 0 // Ubongo
					&&	strncmp(romTid, "K7K", 3) != 0 // Zombie Blaster
					);
				}

				if (access("fat:/_nds/nds-bootstrap/b4dsTwlDonor.bin", F_OK) == 0) {
					donorNdsPath = "fat:/_nds/nds-bootstrap/b4dsTwlDonor.bin";
					standaloneDonor = true;
				} else if (conf->useSdk5DonorAlt && access(conf->donor5PathAlt, F_OK) == 0) {
					donorNdsPath = conf->donor5PathAlt;
				}
				if (strlen(donorNdsPath) <= 5) {
					if (access(conf->donorTwlPath, F_OK) == 0) {
						donorNdsPath = conf->donorTwlPath;
					} else if (access(conf->donorTwl0Path, F_OK) == 0) {
						donorNdsPath = conf->donorTwl0Path;
					} else if (access(conf->donor5Path, F_OK) == 0) {
						donorNdsPath = conf->donor5Path;
					} else if (!conf->donor5PathAlt && access(conf->donor5PathAlt, F_OK) == 0) {
						donorNdsPath = conf->donor5PathAlt;
					}
				}
			} else if (conf->useSdk20Donor) {
				if (access(conf->donor20Path, F_OK) == 0) {
					donorNdsPath = conf->donor20Path;
				}
			}
		}

		const bool gsdd = (memcmp(romTid, "BO5", 3) == 0);
		const bool foto = (strncmp(romTid, "DMF", 3) == 0 || strncmp(romTid, "DSY", 3) == 0 || strncmp(romTid, "KSY", 3) == 0);

		// Load ce9 binary
		if (b4dsDebugRam) {
			if (!startMultibootSrl && ((accessControl & BIT(4)) || (a7mbk6 == 0x080037C0 && ndsArm9Offset >= 0x02004000))) {
				if (foto) {
					loadCardEngineBinary("nitro:/cardengine_arm9_extmem_foto.lz77", (u8*)CARDENGINE_ARM9_LOCATION_BUFFERED);
				} else {
					loadCardEngineBinary(
						ndsArm9Offset >= 0x02004000 ? "nitro:/cardengine_arm9_extmem_start.lz77" : "nitro:/cardengine_arm9_extmem.lz77",
						(u8*)CARDENGINE_ARM9_LOCATION_BUFFERED
					);
				}
			} else if (gsdd) {
				loadCardEngineBinary("nitro:/cardengine_arm9_extmem_gsdd.lz77", (u8*)CARDENGINE_ARM9_LOCATION_BUFFERED);
			} else {
				loadCardEngineBinary("nitro:/cardengine_arm9_extmem.lz77", (u8*)CARDENGINE_ARM9_LOCATION_BUFFERED);
			}
		} else if (!startMultibootSrl && ((accessControl & BIT(4)) || (a7mbk6 == 0x080037C0 && ndsArm9Offset >= 0x02004000)
				 || strncmp(romTid, "AP2", 3) == 0 // Metroid Prime Pinball
				 || strncmp(romTid, "VSO", 3) == 0 // Sonic Classic Collection
		)) {
			if (foto) {
				loadCardEngineBinary("nitro:/cardengine_arm9_start_foto.lz77", (u8*)CARDENGINE_ARM9_LOCATION_BUFFERED);
			} else {
				loadCardEngineBinary(
					ndsArm9Offset >= 0x02004000 ? "nitro:/cardengine_arm9_start.lz77" : (io_dldi_data->driverSize >= 0x0E) ? "nitro:/cardengine_arm9_32.lz77" : "nitro:/cardengine_arm9.lz77",
					(u8*)CARDENGINE_ARM9_LOCATION_BUFFERED
				);

				if (allocSlot2Ram) {
					loadCardEngineBinary("nitro:/cardengine_arm9_slot2heap.bin", (u8*)CARDENGINE_ARM9_SLOT2HEAP_LOCATION_BUFFERED);
					if (*(u16*)0x020000C0 == 0x5A45) {
						*(u32*)(CARDENGINE_ARM9_SLOT2HEAP_LOCATION_BUFFERED+0x8) = 0x08800000;
					}
				}
			}
		} else {
			const char* ce9path = gsdd ? "nitro:/cardengine_arm9_alt_gsdd.lz77" : "nitro:/cardengine_arm9_alt.lz77";
			if (romFSInited && donorInsideNds) {
				donorNdsPath = multibootSrl;
			}
			FILE* ndsFile = (strlen(donorNdsPath) > 5) ? fopen(donorNdsPath, "rb") : fopen(conf->ndsPath, "rb");
			if (ndsFile) {
				u32 ndsArm7Offset = 0;
				u32 ndsArm7Size = 0;

				if (standaloneDonor) {
					ndsArm7Size = conf->donorFileSize;
				} else {
					fseek(ndsFile, 0x30, SEEK_SET);
					fread(&ndsArm7Offset, sizeof(u32), 1, ndsFile);
					fseek(ndsFile, 0x3C, SEEK_SET);
					fread(&ndsArm7Size, sizeof(u32), 1, ndsFile);
				}

				if ((memcmp(romTid, "ADM", 3) == 0) && ndsArm7Size == 0x28ADC) {
					ndsArm7Size -= 0xE4; // Fix for AC:WW - Singleplayer Nookingtons
				}

				u32 arm7allocOffset = 0;

				for (int i = 0; i < 0x80; i += 4) {
					fseek(ndsFile, (ndsArm7Offset+(ndsArm7Size-0x80))+i, SEEK_SET);
					fread(&arm7allocOffset, sizeof(u32), 1, ndsFile);
					if (arm7allocOffset == 0x027C0000 || arm7allocOffset == 0x027E0000 || arm7allocOffset == 0x02FE0000) {
						break;
					}
				}

				if (arm7allocOffset != 0x027C0000) {
					// Not SDK 2.0
					u32 arm7alloc1 = 0;
					u32 arm7alloc2 = 0;

					fseek(ndsFile, (ndsArm7Offset+ndsArm7Size)-4, SEEK_SET);
					fread(&arm7alloc2, sizeof(u32), 1, ndsFile);
					fseek(ndsFile, (ndsArm7Offset+ndsArm7Size)-8, SEEK_SET);
					fread(&arm7alloc1, sizeof(u32), 1, ndsFile);
					if ((arm7alloc1 > 0x02FE0000 && arm7alloc1 < 0x03000000) || (arm7alloc1 > 0x06000000 && arm7alloc1 < 0x06020000)) {
						// TWL binary found
						fseek(ndsFile, (ndsArm7Offset+ndsArm7Size)-0xC, SEEK_SET);
						fread(&arm7alloc1, sizeof(u32), 1, ndsFile);
					}

					if ((arm7alloc1+arm7alloc2) > 0x1A800) {
						ce9path = (unitCode > 0 && ndsArm9Offset >= 0x02004000) ? "nitro:/cardengine_arm9_start.lz77" : (io_dldi_data->driverSize >= 0x0E) ? "nitro:/cardengine_arm9_32.lz77" : "nitro:/cardengine_arm9.lz77";
					} else if ((arm7alloc1+arm7alloc2) > 0x19C00) {
						ce9path = "nitro:/cardengine_arm9_alt2.lz77";
					}
				} else if (io_dldi_data->driverSize >= 0x0E) {
					ce9path = "nitro:/cardengine_arm9_alt3.lz77";
				}

				fclose(ndsFile);
			}
			loadCardEngineBinary(ce9path, (u8*)CARDENGINE_ARM9_LOCATION_BUFFERED);
		}

		cebin = fopen("nitro:/cardengine_arm9_dldipatcher.bin", "rb");
		conf->dldiPatchBinaryOffset = offsetOfOpenedNitroFile;
		fclose(cebin);

		// Load DS blowfish
		cebin = fopen("nitro:/encr_data.bin", "rb");
		if (cebin) {
			fread((void*)BLOWFISH_LOCATION_B4DS, 1, 0x1048, cebin);
		}
		fclose(cebin);

		cheatFilePath = "fat:/_nds/nds-bootstrap/cheatData.bin";

		conf->saveSize = getFileSize(conf->savPath);
		// conf->apPatchSize = getFileSize(conf->apPatchPath);
		conf->cheatSize = getFileSize(cheatFilePath.c_str());

		FILE* bootstrapImages = fopen("nitro:/bootloader_images.lz77", "rb");
		if (bootstrapImages) {
			unpackFile(bootstrapImages, (u8*)IMAGES_LOCATION);
			fclose(bootstrapImages);

			bootstrapImages = fopen("nitro:/esrbOnlineNotice.lz77", "rb");
			if (bootstrapImages) {
				unpackFile(bootstrapImages, (u8*)IMAGES_LOCATION+0x30000);
				fclose(bootstrapImages);
			}

			// Convert BMP16 images to BMP8 for bottom screen
			u16* palLocation = (u16*)lz77ImageBuffer;
			u8* buffer8 = lz77ImageBuffer+0x200;
			toncset16(palLocation, 0, 256);
			u16* buffer = (u16*)IMAGES_LOCATION;
			for (int i = 0; i < ((256*192)*2)+(256*40); i++) {
				int p = 0;
				for (p = 0; p < 256; p++) {
					if (palLocation[p] == 0) {
						palLocation[p] = buffer[i];
						break;
					} else if (palLocation[p] == buffer[i]) {
						break;
					}
				}
				buffer8[i] = p;
			}
			toncset16((u8*)IMAGES_LOCATION, 0, ((256*192)*2)+(256*40));
			tonccpy((u8*)IMAGES_LOCATION+0x18000, lz77ImageBuffer, 0x200+((256*192)*2)+(256*40));
		}

		if (displayEsrb) {
			// Read ESRB rating and descriptor(s) for current title
			bootstrapImages = fopen(conf->bootstrapOnFlashcard ? "fat:/_nds/nds-bootstrap/esrb.bin" : "sd:/_nds/nds-bootstrap/esrb.bin", "rb");
			if (bootstrapImages) {
				// Read width & height
				/*fseek(bootstrapImages, 0x12, SEEK_SET);
				u32 width, height;
				fread(&width, 1, sizeof(width), bootstrapImages);
				fread(&height, 1, sizeof(height), bootstrapImages);

				if (width > 256 || height > 192) {
					fclose(bootstrapImages);
					return false;
				}

				fseek(bootstrapImages, 0xE, SEEK_SET);
				u8 headerSize = fgetc(bootstrapImages);
				bool rgb565 = false;
				if(headerSize == 0x38) {
					// Check the upper byte green mask for if it's got 5 or 6 bits
					fseek(bootstrapImages, 0x2C, SEEK_CUR);
					rgb565 = fgetc(bootstrapImages) == 0x07;
					fseek(bootstrapImages, headerSize - 0x2E, SEEK_CUR);
				} else {
					fseek(bootstrapImages, headerSize - 1, SEEK_CUR);
				}
				u16 *bmpImageBuffer = new u16[width * height];
				fread(bmpImageBuffer, 2, width * height, bootstrapImages);
				u16 *dst = (u16*)IMAGES_LOCATION + ((191 - ((192 - height) / 2)) * 256) + (256 - width) / 2;
				u16 *src = bmpImageBuffer;
				for (uint y = 0; y < height; y++, dst -= 256) {
					for (uint x = 0; x < width; x++) {
						u16 val = *(src++);
						*(dst + x) = ((val >> (rgb565 ? 11 : 10)) & 0x1F) | ((val >> (rgb565 ? 1 : 0)) & (0x1F << 5)) | (val & 0x1F) << 10 | BIT(15);
					}
				}

				delete[] bmpImageBuffer;*/
				fread((u16*)IMAGES_LOCATION, 1, 0x18000, bootstrapImages);
			} else {
				toncset16((u16*)IMAGES_LOCATION, 0, 256*192);
			}
			fclose(bootstrapImages);
		} else {
			toncset16((u16*)IMAGES_LOCATION, 0, 256*192);
		}

		if (foto) {
			sprintf(patchOffsetCacheFilePath, "fat:/_nds/nds-bootstrap/dsiCamera/%s-%04X.bin", romTid, headerCRC);
			if (access(patchOffsetCacheFilePath, F_OK) != 0) {
				sprintf(patchOffsetCacheFilePath, "fat:/_nds/nds-bootstrap/dsiCamera/%s.bin", romTid);
			}
			if (access(patchOffsetCacheFilePath, F_OK) != 0) {
				sprintf(patchOffsetCacheFilePath, "fat:/_nds/nds-bootstrap/dsiCamera/default.bin");
			}
		} else {
			sprintf(patchOffsetCacheFilePath, "fat:/_nds/nds-bootstrap/musicPacks/%s-%04X.pck", romTid, headerCRC);
		}

		musicsFilePath = patchOffsetCacheFilePath;
		conf->musicsSize = getFileSize(patchOffsetCacheFilePath);
	}

	conf->loaderType = 0;
	if (accessControl & BIT(4)) {
		bool loaderSet = false;

		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(dsiWareForBootloader1)/sizeof(dsiWareForBootloader1[0]); i++) {
			if (memcmp(romTid, dsiWareForBootloader1[i], 3) == 0) {
				// Found match
				loaderSet = true;
				break;
			}
		}
		if (!loaderSet) {
			for (unsigned int i = 0; i < sizeof(dsiWareForBootloader3)/sizeof(dsiWareForBootloader3[0]); i++) {
				if (memcmp(romTid, dsiWareForBootloader3[i], 3) == 0) {
					// Found match
					conf->loaderType = 2;
					loaderSet = true;
					break;
				}
			}
		}

		if (!isDSiMode() || (conf->valueBits4 & BIT(0))) {
			loadDSi2DSSavePatch(conf, bootstrapPath, romTid, romVersion, headerCRC);
		}
	} else {
		if (!(conf->valueBits4 & BIT(6))) loadApFix(conf, bootstrapPath, romTid, headerCRC);	// (what a game asks its real card is answered rightly)
		// loadApFixPostCardRead(conf, bootstrapPath, romTid, headerCRC);
	}
	loadMobiclipOffsets(conf, bootstrapPath, romTid, romVersion, headerCRC);

	if (conf->loaderType < 2 && (strcmp(romTid, "NTRJ") == 0) && (headerCRC == 0x9B41 || headerCRC == 0x69D6)) { // Use bootloader2 for Shantae: Risky's Revenge (USA) (Review Build)
		conf->loaderType = 2;
	}

	srParamsFilePath = "sd:/_nds/nds-bootstrap/softResetParams.bin";
#ifdef HOME_HOP
	if (hopPlace) {
		srParamsFilePath = HOP_RESET_PATH;
		srParamsFilePath[srParamsFilePath.size() - HOP_DIGIT] = '0' + hopPlace;
	}
#endif
	if (conf->gameOnFlashcard) {
		srParamsFilePath = "fat:/_nds/nds-bootstrap/softResetParams.bin";
	}
	
	if (getFileSize(srParamsFilePath.c_str()) < 0x50) {
		const u32 buffer[0x50/4] = {0xFFFFFFFF};	// written whole: a file lengthened by a seek keeps what the card held there

		if (!ownNew(srParamsFilePath.c_str(), buffer, sizeof(buffer))) goesWithout(conf, srParamsFilePath);
	}

	conf->donorFileOffset = 0;

	if (romFSInited && (!dsiFeatures() || conf->b4dsMode)) {
		if (!b4dsDebugRam && (strncmp(romTid, "KAA", 3) == 0)) {
			// Decompress sdat file for Art Style: Aquia
			if (getFileSize("rom:/sound_data.sdat")) {
				u8 sdatSize0[4];
				FILE* sdatFile = fopen("rom:/sound_data.sdat", "rb");
				fread(sdatSize0, 1, 4, sdatFile);
				const u32 sdatSize = LZ77_GetLength(sdatSize0);

				u32 bssEnd = 0;
				ndsFile = fopen(conf->ndsPath, "rb");
				fseek(ndsFile, ndsArm9BinOffset+0xFB8, SEEK_SET);
				fread(&bssEnd, sizeof(u32), 1, ndsFile);
				fclose(ndsFile);

				if (bssEnd+sdatSize < 0x02280000) {
					*(u32*)(bssEnd-4) = sdatSize;
					u8* sdat = (u8*)bssEnd;
					LZX_DecodeFromFile(sdat, sdatFile, sdatSize);
				}
				fclose(sdatFile);
			}
		} else if (!b4dsDebugRam && expansionPakFound && (strncmp(romTid, "KAV", 3) == 0)) {
			// Load overlay 1 for DIGIDRIVE + Sound data from multiboot SRL
			sysSetCartOwner(BUS_OWNER_ARM9); // Allow arm9 to access GBA ROM

			const u32 mepAddr = (*(u16*)0x020000C0 == 0x5A45) ? 0x08000000 : 0x09000000;

			u32 overlayOffset = 0x021BC7A0;
			u32 sdatOffsetMB = 0x11D040;
			u32 sdatSizeMB = 0x87540;
			u32 sdatSize = 0x44C2C0;
			switch (romTid[3]) {
				case 'V':
					sdatSize = 0x44CD80;
					break;
				case 'J':
					overlayOffset = 0x021BBB20;
					sdatOffsetMB = 0x11CCC0;
					sdatSizeMB = 0x7C2C0;
					sdatSize = 0x44F880;
					break;
			}
			u32 ndsArm9Size = 0;
			u32 overlayStart = 0;
			u32 overlayEnd = 0;

			// Load ARM9 binary from multiboot SRL
			FILE* ndsFile = fopen(multibootSrl, "rb");

			fseek(ndsFile, 0x20, SEEK_SET);
			fread(&ndsArm9BinOffset, sizeof(u32), 1, ndsFile);
			fseek(ndsFile, 0x2C, SEEK_SET);
			fread(&ndsArm9Size, sizeof(u32), 1, ndsFile);

			fseek(ndsFile, ndsArm9BinOffset, SEEK_SET);
			if (io_dldi_data->ioInterface.features & FEATURE_SLOT_GBA) {
				u32 pos = 0;
				u32 currentLen = ndsArm9Size;
				while (currentLen > 0) {
					const u16 readLen = currentLen > sizeof_lz77ImageBuffer ? sizeof_lz77ImageBuffer : currentLen;
					s2RamAccess(false);
					fread(lz77ImageBuffer, 1, readLen, ndsFile);
					s2RamAccess(true);
					tonccpy((u8*)mepAddr+pos, lz77ImageBuffer, readLen);
					pos += readLen;
					currentLen -= readLen;
				}
				s2RamAccess(false);
			} else {
				fread((void*)mepAddr, 1, ndsArm9Size, ndsFile);
			}

			fclose(ndsFile);

			s2RamAccess(true);
			decompressLZ77Backwards((u8*)mepAddr+0x4000, ndsArm9Size-0x4000);
			tonccpy((u8*)overlayOffset+0x18E0, (u8*)mepAddr+sdatOffsetMB, sdatSizeMB); // Grab sound data from ARM9 binary
			s2RamAccess(false);

			// Load overlay
			ndsFile = fopen(conf->ndsPath, "rb");

			fseek(ndsFile, 0x48, SEEK_SET);
			fread(&fatAddr, sizeof(u32), 1, ndsFile);
			fseek(ndsFile, fatAddr+8, SEEK_SET);
			fread(&overlayStart, sizeof(u32), 1, ndsFile);
			fread(&overlayEnd, sizeof(u32), 1, ndsFile);
			const u32 overlaySize = overlayEnd - overlayStart;

			fseek(ndsFile, overlayStart, SEEK_SET);
			if (io_dldi_data->ioInterface.features & FEATURE_SLOT_GBA) {
				u32 pos = 0;
				u32 currentLen = overlaySize;
				while (currentLen > 0) {
					const u16 readLen = currentLen > sizeof_lz77ImageBuffer ? sizeof_lz77ImageBuffer : currentLen;
					s2RamAccess(false);
					fread(lz77ImageBuffer, 1, readLen, ndsFile);
					s2RamAccess(true);
					tonccpy((u8*)mepAddr+pos, lz77ImageBuffer, readLen);
					pos += readLen;
					currentLen -= readLen;
				}
				s2RamAccess(false);
			} else {
				fread((void*)mepAddr, 1, overlaySize, ndsFile);
			}

			fclose(ndsFile);

			s2RamAccess(true);
			const u32 len = decompressLZ77Backwards((u8*)mepAddr, overlaySize);
			tonccpy((u8*)overlayOffset, (u8*)mepAddr, 0x18E0); // Load the overlay, but skip it's sound data
			tonccpy((u8*)overlayOffset+0x18E0+sdatSize, (u8*)mepAddr+0x18E0+sdatSize, len-(0x18E0+sdatSize)); // Overwrites a sample used in music (which will be disabled anyway)
			s2RamAccess(false);

			if (io_dldi_data->ioInterface.features & FEATURE_SLOT_NDS) {
				sysSetCartOwner(BUS_OWNER_ARM7);
			}

			*(u32*)((romTid[3] == 'J') ? 0x021BBFD4 : 0x021BCC54) = 0xE8BD80F8; // ldmfd sp!, {r3-r7,pc} (Disable music)
		} else if (!b4dsDebugRam && (strncmp(romTid, "KEG", 3) == 0)) {
			// Convert stereo title intro music to mono in Electroplankton: Lumiloop
			const u32 sdatSize = getFileSize("rom:/sound_data_hw.sdat");
			if (sdatSize == 0x183300) {
				u32 bssEnd = 0;
				ndsFile = fopen(conf->ndsPath, "rb");
				fseek(ndsFile, ndsArm9BinOffset+((romTid[3] == 'J') ? 0xFC0 : 0xFD0), SEEK_SET);
				fread(&bssEnd, sizeof(u32), 1, ndsFile);
				fclose(ndsFile);

				if (bssEnd+sdatSize < 0x02280000) {
					u32 offset = 0;
					FILE* sdatFile = fopen("rom:/sound_data_hw.sdat", "rb");
					fseek(sdatFile, 0xA80+0x58, SEEK_SET);
					fread(&offset, 1, 4, sdatFile);

					if (offset == 0x609D8) {
						fseek(sdatFile, 0, SEEK_SET);

						fread((u8*)bssEnd, 1, 0xA80+0x354D4, sdatFile);
						u8* ssar = (u8*)bssEnd+0x4A0;
						toncset(ssar+0xA7, 0, 1); // Play left-channel sound on right-side speaker as well
						u8* swar = (u8*)bssEnd+0xA80;
						toncset32(swar+0x354D4, 0x56220002, 1); // Replace
						toncset32(swar+0x354D8, 0x000102F7, 1); // right-channel
						toncset32(swar+0x354DC, 0x000000E2, 1); // sound with
						toncset32(swar+0x354E0, 0x000F0000, 1); // blank sound
						toncset(swar+0x354E4, 0, 0x388);        // to reduce RAM usage
						fseek(sdatFile, 0xA80+0x609D8, SEEK_SET);
						fread(swar+0x3586C, 1, 0x121EA8, sdatFile);

						FILE* header = fopen("nitro:/dsi2dsFileMods/lumiloopSwarHeader.bin", "rb");
						fread(swar, 1, 0xD8, header);
						fclose(header);

						*(u32*)(bssEnd-4) = 0xA80+0x157714; // New sdat size
					}
					fclose(sdatFile);
				}
			}
		} else if (donorInsideNds) {
			// Set cloneboot/multiboot SRL file either to boot instead, or as Donor ROM
			FILE* ndsFile = fopen(multibootSrl, "rb");
			if (ndsFile) {
				conf->donorFileOffset = offsetOfOpenedNitroFile;
			}
			if (startMultibootSrl) {
				FILE* pageFile = fopen(pageFilePath.c_str(), "rb+");
				if (ndsFile && pageFile) {
					FILE* srParamsFile = ownOpen(srParamsFilePath.c_str(), "rb+");
					if (srParamsFile) {
						fseek(srParamsFile, 0xC, SEEK_SET);
						fwrite(&offsetOfOpenedNitroFile, sizeof(u32), 1, srParamsFile);
						fclose(srParamsFile);
					}
				}
			}
			fclose(ndsFile);
		}
	}

	u32 srlAddr = 0;
	bool srlFromPageFile = false;

	if (FILE* srParamsFile = fopen(srParamsFilePath.c_str(), "rb")) {
		u32 buffer = 0;
		fseek(srParamsFile, 8, SEEK_SET);
		fread(&buffer, sizeof(u32), 1, srParamsFile);
		//fseek(srParamsFile, 0xC, SEEK_SET);
		fread(&srlAddr, sizeof(u32), 1, srParamsFile);
		fclose(srParamsFile);
		srlFromPageFile = (buffer == 0x44414F4C); // 'LOAD'
	}

	if (srlFromPageFile) {
		if (FILE* pageFile = fopen(pageFilePath.c_str(), "rb")) {
			fseek(pageFile, 0x2BFE0C, SEEK_SET);
			fread(&romTid, 1, 4, pageFile);
			fseek(pageFile, 0x2BFF5E, SEEK_SET);
			fread(&headerCRC, sizeof(u16), 1, pageFile);
			fclose(pageFile);
		}
	} else if (srlAddr > 0) {
		if (FILE* ndsFile = fopen(conf->ndsPath, "rb")) {
			fseek(ndsFile, srlAddr+0xC, SEEK_SET);
			fread(&romTid, 1, 4, ndsFile);
			fseek(ndsFile, srlAddr+0x15E, SEEK_SET);
			fread(&headerCRC, sizeof(u16), 1, ndsFile);
			fclose(ndsFile);
		}
	}

	sprintf(patchOffsetCacheFilePath, "%s:/_nds/nds-bootstrap/patchOffsetCache/%s-%04X.bin", conf->gameOnFlashcard ? "fat" : "sd", romTid, headerCRC);

	if (getFileSize(patchOffsetCacheFilePath) < 0x200) {
		const char buffer[0x200] = {0};

		if (!ownNew(patchOffsetCacheFilePath, buffer, sizeof(buffer))) {	// what is found is not kept
			std::string path = patchOffsetCacheFilePath;
			goesWithout(conf, path);
			patchOffsetCacheFilePath[0] = 0;
		}
	}

	// Create RAM dump binary
	createRamDumpBin(conf);

	// Create AP-fixed overlay binary
	createApFixOverlayBin(conf, romTid);
	cardRoomLeft();

	if ((!dsiFeatures() || conf->b4dsMode) || (conf->valueBits4 & BIT(0)) || !conf->isDSiWare) {
		// Update modified date
		FILE *savFile = fopen(conf->savPath, "r+");
		if (savFile) {
			u8 buffer;
			if (fread(&buffer, 1, 1, savFile) == 1 && fseek(savFile, 0, SEEK_SET) == 0) {	// its own first byte, or none
				fwrite(&buffer, 1, 1, savFile);
			}
			fclose(savFile);
		}
	}

	return 0;
}

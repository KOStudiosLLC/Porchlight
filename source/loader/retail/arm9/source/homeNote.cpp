/* homeNote.cpp - HOME_HOP=1, a TRIAL: a game that waits is started again in the way it was handed on the first time (common/include/home_hop.h HopStart).
 * The ordinary way through this program unpacks, looks up and writes some ninety refreshes long what comes out the same each time. Made at every start of a
 * game that has a place, just before the second program begins; taken only if every file it names still lies where it lay, as long as it was, with the same
 * settings and the same programs. No guess: whatever differs, the start goes the ordinary way. */
#ifdef HOME_HOP
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "configuration.h"
#include "locations.h"
#include "load_crt0.h"
#include "tonccpy.h"
#include "myDSiMode.h"
#include "waitScene.h"
#include "homeGuestAbi.h"
#include "home_settings_store.h"
#include "home_trace.h"
#include "home_hop.h"
#include "home_close.h"
#include "../../waitscene/waitscene.h"

extern char patchOffsetCacheFilePath[64];
extern std::string wideCheatFilePath, cheatFilePath, ramDumpPath, srParamsFilePath, screenshotPath, apFixOverlaysPath, musicsFilePath, pageFilePath, sharedFontPath;
extern std::string homePackPath;
extern bool colorTable;
extern "C" void *loaderBin;
extern int hopPlace;
extern unsigned hopSoftware[2];
extern std::string startIni;

static HopStart note __attribute__((aligned(32)));
static HopKept kept __attribute__((aligned(32)));
static u32 why[2];                                            /* for whoever reads the card: why this start left no note (rest[0]), why it did not take the earlier one (rest[1]) */

static u32 sumOf(const void *from, u32 bytes, u32 s = 2166136261u) {
	for (const u32 *p = (const u32 *)from, *end = p + bytes / 4; p < end; ++p) { s = (s ^ *p) * 16777619u; s = s << 5 | s >> 27; }
	return s;
}
static u32 noteSum(void) { return sumOf(note.software, sizeof note - offsetof(HopStart, software)); }
/* The settings as they lie on the card, whole, but for the colour that only a program which owns all memory needs (home_close.h HOME_PLAIN_KEY): the menu's page says it, and a game that
 * goes on has its own header's */
static bool iniSum(u32 is[2]) {
	static u32 text[2048];
	const int fd = open(startIni.c_str(), O_RDONLY);
	if (fd < 0) return false;
	memset(text, 0, sizeof text);
	const int n = read(fd, text, sizeof text);
	close(fd);
	if (n <= 0 || n >= (int)sizeof text) return false;
	char *const line = strstr((char *)text, HOME_PLAIN_KEY), *const end = line ? strchr(line, '\n') : NULL;
	if (end) {
		const size_t rest = strlen(end);
		memmove(line, end, rest);
		memset(line + rest, 0, end - line);
	}
	is[0] = sumOf(text, sizeof text); is[1] = strlen((char *)text);
	return true;
}
/* What is the same for every game: the second program, the card engines, the cheat engine, the keys. Behind the last lies the way back to the menu, a game's own */
static const u32 size[HOP_KEPT_PIECES] = { HOP_LOADER_BYTES, 0x800, 0x3000, LOADER_RETURN_LOCATION - BLOWFISH_LOCATION };
static const u32 to[HOP_KEPT_PIECES] = { 0, CHEAT_ENGINE_BUFFERED_LOCATION, CARDENGINEI_ARM9_BUFFERED_LOCATION, BLOWFISH_LOCATION };
static u32 toOf(u32 i) { return i ? to[i] : (u32)loaderBin; }
/* Before they are loaded: what lies between them is not a game's own either, and the engines' variables lie behind their files: they count on zeros */
void homeNoteClear(void) { for (u32 i = 1; i < HOP_KEPT_PIECES; ++i) toncset((void *)to[i], 0, size[i]); }
static void pieces(void) {
	for (u32 i = 0, at = 1; i < HOP_KEPT_PIECES; at += (size[i++] + 511) / 512) kept.piece[i] = { toOf(i), size[i], at, 0 };
}
static bool all(int fd, bool write_, u32 sector, void *p, u32 bytes) {
	return lseek(fd, sector * 512, SEEK_SET) == (off_t)(sector * 512) && (write_ ? write(fd, p, bytes) : read(fd, p, bytes)) == (int)bytes;
}
/* Every word of the header that is a file's first cluster, and which file that is */
struct Its { u16 at; const char *path; };
static unsigned files(const configuration *conf, Its its[HOP_START_FILES]) {
	const Its all[] = {
#define C(word) (u16)offsetof(loadCrt0, word)
		{ C(storedFileCluster), conf->ndsPath }, { C(saveFileCluster), conf->savPath }, { C(quitFileCluster), conf->quitPath }, { C(wideCheatFileCluster), wideCheatFilePath.c_str() },
		{ C(apPatchFileCluster), conf->apPatchSize ? conf->apPatchPath : "" }, { C(cheatFileCluster), cheatFilePath.c_str() }, { C(patchOffsetCacheFileCluster), patchOffsetCacheFilePath },
		{ C(ramDumpCluster), ramDumpPath.c_str() }, { C(srParamsFileCluster), srParamsFilePath.c_str() }, { C(screenshotCluster), screenshotPath.c_str() }, { C(apFixOverlaysCluster), apFixOverlaysPath.c_str() },
		{ C(musicCluster), musicsFilePath.c_str() }, { C(pageFileCluster), pageFilePath.c_str() }, { C(manualCluster), conf->manualPath }, { C(sharedFontCluster), sharedFontPath.c_str() },
		{ C(homePackCluster), homePackPath.c_str() }, { C(homeGuestCluster), HGA_GUEST_FILE }, { C(homeWarmCluster), HGA_WARM_FILE }, { C(homePiecesCluster), HGA_PIECES_FILE }, { C(homeSettingsCluster), HGS_STORE_FILE },
		{ C(homeTraceCluster), HGT_FILE }, { C(waitFileCluster), WAIT_FILE }, { C(hopCodeCluster), HOP_CODE_FILE }, { C(ramDumpFolder), "sd:/_nds/nds-bootstrap" },
		{ C(donorFileCluster), "" }, { C(apPatchPostCardReadFileCluster), "" }, { C(dsi2dsSavePatchFileCluster), "" },      /* never in a DS game on a DSi, or none of ours */
#undef C
	};
	static_assert(sizeof all / sizeof *all <= HOP_START_FILES, "room for each");
	memcpy(its, all, sizeof all);
	return sizeof all / sizeof *all;
}
/* cluster 0 in the header may be a file that is there and is not used: then nothing of it matters but that. One that is not there must not be there later either */
static bool noteFiles(const configuration *conf) {
	Its its[HOP_START_FILES];
	const unsigned n = files(conf, its);
	u32 text = 0;
	for (unsigned i = 0; i < n; ++i) {
		HopStartFile &f = note.file[i];
		struct stat st;
		const char *path = its[i].path ? its[i].path : "";
		f = { its[i].at, 0, *(u32 *)(note.header + its[i].at), 0 };
		if (*path && stat(path, &st) == 0) { if (f.cluster && st.st_ino != f.cluster) return false; f.bytes = f.cluster || !st.st_size ? st.st_size : ~0u; }
		else if (f.cluster) return false;
		const u32 bytes = strlen(path) + 1;
		if (i < 2) f.path = i ? HOP_START_SAVE : HOP_START_GAME;
		else {
			if (text + bytes > sizeof note.text) return false;
			f.path = text;
			memcpy(note.text + text, path, bytes);
			text += bytes;
		}
	}
	note.files = n;
	return true;
}
static bool filesAsNoted(const configuration *conf, FILE *game) {
	struct stat on;
	if (stat("sd:/_nds/nds-bootstrap/cheatData.bin", &on) == 0 && on.st_size > 4) return false;     /* cheats are on now */
	for (unsigned i = 0; i < note.files && i < HOP_START_FILES; ++i) {
		const HopStartFile &f = note.file[i];
		const char *path = f.path == HOP_START_GAME ? conf->ndsPath : f.path == HOP_START_SAVE ? conf->savPath : f.path < sizeof note.text ? note.text + f.path : "";
		struct stat st;
		if (f.bytes == ~0u || (!*path && !f.cluster)) continue;
		const bool there = (f.path == HOP_START_GAME ? fstat(fileno(game), &st) : stat(path, &st)) == 0;
		if (f.cluster ? !there || st.st_ino != f.cluster || (!S_ISDIR(st.st_mode) && (u32)st.st_size != f.bytes) : there && st.st_size) return false;
	}
	return note.files >= 22;
}
static int placeOpen(int how) {
	static char path[] = HOP_SPOT_PATH;
	path[sizeof path - 1 - HOP_DIGIT] = '0' + hopPlace;
	return open(path, how);
}
/* The parts that are the same for every game, on the card once. True: they are there, the very ones of this start. */
static bool keep(void) {
	pieces();
	for (u32 i = 0; i < HOP_KEPT_PIECES; ++i) kept.piece[i].sum = sumOf((void *)kept.piece[i].to, kept.piece[i].bytes);
	kept.magic = HOP_START_MAGIC;
	memcpy(kept.software, hopSoftware, sizeof kept.software);
	kept.sum = sumOf(kept.piece, sizeof kept.piece, sumOf(kept.software, sizeof kept.software));
	static HopKept there;
	int fd = open(HOP_KEPT_PATH, O_RDWR);
	if (fd >= 0 && all(fd, false, 0, &there, 512) && there.magic == HOP_START_MAGIC && !memcmp(there.software, hopSoftware, sizeof there.software)) {
		close(fd);
		return there.sum == kept.sum;                          /* (else this game's are others: it has no note) */
	}
	if (fd < 0) fd = open(HOP_KEPT_PATH, O_RDWR | O_CREAT, 0666);
	if (fd < 0) return false;
	memset(&there, 0, sizeof there);
	bool ok = all(fd, true, 0, &there, 512);                   /* it says nothing until all of it is there */
	for (u32 i = 0; ok && i < HOP_KEPT_PIECES; ++i) ok = all(fd, true, kept.piece[i].sector, (void *)kept.piece[i].to, kept.piece[i].bytes);
	ok = ok && fsync(fd) == 0 && all(fd, true, 0, &kept, 512);
	if (close(fd)) ok = false;
	return ok;
}
/* This start as it is handed on: loader is the second program with its header filled. Whatever is not to be repeated leaves no note, and none of an earlier one. */
extern "C" void homeNoteMake(const configuration *conf, loadCrt0 *loader, u32 headerBytes) {
	if (!hopPlace) return;
	memset(&note, 0, sizeof note);
	why[0] = headerBytes > HOP_START_BYTES ? 1 : conf->loaderType ? 2 : colorTable ? 3 : conf->cheatSize > 4 || conf->wideCheatSize ? 4 /* (a file of 4 bytes: none is on) */
		: conf->isDSiWare || conf->gameOnFlashcard || conf->saveOnFlashcard || conf->bootstrapOnFlashcard ? 5 : conf->logging || conf->debug ? 6 : (conf->valueBits4 & BIT(2)) ? 7 : !waitSceneOn() ? 8 : 0;
	bool ok = !why[0];
	if (ok) {
		memcpy(note.header, loader, headerBytes);
		memset(loader, 0, headerBytes);                        /* a game's own: not in what all have in common */
		ok = keep(); if (!ok) why[0] = 9;
		memcpy(loader, note.header, headerBytes);
		memcpy(note.back, (void *)LOADER_RETURN_LOCATION, sizeof note.back);
	}
	if (ok && !noteFiles(conf)) { ok = false; why[0] = 10; }
	if (ok && !iniSum(note.ini)) { ok = false; why[0] = 11; }
	if (ok) {
		memcpy(note.software, hopSoftware, sizeof note.software);
		note.kept = kept.sum; note.scfg = REG_SCFG_ROM; note.headerBytes = headerBytes;
		note.rest[1] = why[1];
		note.sum = noteSum();
		note.magic = HOP_START_MAGIC;
	} else {
		memset(&note, 0, sizeof note);
		note.rest[0] = why[0]; note.rest[1] = why[1];
	}
	const int fd = placeOpen(O_RDWR);
	if (fd < 0) return;
	all(fd, true, HOP_START, &note, sizeof note);
	close(fd);
}
/* The game in this place goes on, and is handed on as it was. False: the ordinary way (nothing that matters to it has been changed). */
bool homeNoteTake(const configuration *conf, FILE *game) {
	if (!hopPlace || conf->loaderType || colorTable || !waitSceneOn()) return false;
	const int fd = placeOpen(O_RDONLY);
	if (fd < 0) return false;
	const bool read_ = all(fd, false, HOP_START, &note, sizeof note);
	close(fd);
	u32 ini[2];
	why[1] = !read_ ? 1 : note.magic != HOP_START_MAGIC || note.sum != noteSum() ? 2 : memcmp(note.software, hopSoftware, sizeof note.software) ? 3 : note.scfg != REG_SCFG_ROM ? 4
		: !iniSum(ini) || memcmp(ini, note.ini, sizeof ini) ? 5 : ((const loadCrt0 *)note.header)->ndsBootstrapCluster != conf->ndsBootstrapCluster ? 6 : !filesAsNoted(conf, game) ? 7 : 0;
	if (why[1]) return false;
	why[1] = 8;
	const int file = open(HOP_KEPT_PATH, O_RDONLY);
	if (file < 0) return false;
	bool ok = all(file, false, 0, &kept, 512) && kept.magic == HOP_START_MAGIC && kept.sum == note.kept;
	static HopKept is;
	if (ok) {
		is = kept;
		pieces();
		for (u32 i = 0; ok && i < HOP_KEPT_PIECES; ++i) ok = kept.piece[i].to == is.piece[i].to && kept.piece[i].bytes == is.piece[i].bytes && kept.piece[i].sector == is.piece[i].sector
			&& all(file, false, is.piece[i].sector, (void *)is.piece[i].to, is.piece[i].bytes) && sumOf((void *)is.piece[i].to, is.piece[i].bytes) == is.piece[i].sum;
	}
	close(file);
	if (!ok) return false;
	loadCrt0 *h = (loadCrt0 *)loaderBin;
	tonccpy(h, note.header, note.headerBytes);
	tonccpy((void *)LOADER_RETURN_LOCATION, note.back, sizeof note.back);
	*(u32 *)IMAGES_LOCATION = 0;                               /* no word of the rating's */
	h->homeTraceCluster = h->homeTraceNext = 0;                /* this start's own line in the visit book: the place brings the book's last page along */
	h->valueBits4 = (h->valueBits4 & ~(BIT(2) | BIT(4) | BIT(5))) | BIT(7) | waitSceneWanted();
	return true;
}
#endif

// A game that waits goes on when it is started (the loader's homePlace.c and homehop/source/hop7.c goOn). Will it? The very same rule as there, asked before the
// start, for only this menu can say a word about it: its save, its other files, its place and the programs it was started with are all as it left them.
#ifndef HOME_GUEST
#include "common/homePlaces.h"
#include "common/homeNotes.h"
#include <cerrno>
#include "graphics/launchStill.h"
#include <nds.h>
#include <nds/disc_io.h>
#include <sys/iosupport.h>
#include "common/systemdetails.h"
#include "common/logging.h"

extern const DISC_INTERFACE __my_io_dsisd;
static uint32_t ruleFat[128] __attribute__((aligned(32)));
static bool ruleRead(uint32_t sector, void *to, uint32_t bytes) { return __my_io_dsisd.readSectors(sector, bytes >> 9, to); }
static void ruleFlush() { cardStoreOut(); }
#include "common/hoprule.h"
// FatFs's own note after which cluster it looks for the next free one, in the library's memory (libfat.a: libdvm over FatFs R0.14b; read in mount_volume's machine code).
// Its volume begins 12 bytes into the device's data: +0 the device, +4 the type (3: FAT32), +12 sectors a cluster, +20 that note, +24 how many are free, +32 clusters
// and two. Only if all around it says what the card says; else nothing is made, and the log says so.
static uint32_t *ruleNext(uint32_t next, uint32_t free, uint32_t clusters) {
	const devoptab_t *d = GetDeviceOpTab("sd:");
	if (!d || !d->name || strcmp(d->name, "sd") || !d->deviceData) return nullptr;
	uint8_t *const v = (uint8_t *)d->deviceData + 12;
	uint32_t *const w = (uint32_t *)v;
	if (w[0] == (uint32_t)d->deviceData && v[4] == 3 && *(uint16_t *)(v + 12) == clusterSectors && w[5] == next && w[6] == free && w[8] == clusters) return &w[5];
	logPrint("places: the library's volume is not as expected: %lx type %u, %u a cluster (%lu), next %lu (%lu), free %lu (%lu), %lu (%lu)\n", w[0], v[4], *(uint16_t *)(v + 12),
		(uint32_t)clusterSectors, w[5], next, w[6], free, w[8], clusters);
	return nullptr;
}
// It is another one now: with the next file that is written it goes to the card as well (+7: its second sector is to be written), for Home, which starts from there.
static void ruleNextNew(uint32_t *next) { uint8_t *const due = (uint8_t *)next - 13; if (!*due) *due = 1; }
#include "common/homePlacesMake.h"
#include "common/homeRuleSteps.h"
#include "graphics/lowerPicture.h"

#define HOME_FILE "sd:/_nds/nds-bootstrap/home/guest.hgi"
// The loader's homeSoftware (homeGuestLocate.cpp): length and time of the two files
static bool software(const char *loader, uint32_t is[2]) {
	const char *const file[2] = { loader, HOME_FILE };
	struct stat info;
	for (int i = 0; i < 2; i++) {
		if (stat(file[i], &info)) return false;
		is[i] = ((unsigned)info.st_size * 0x9E3779B1u) ^ (unsigned)info.st_mtime;
	}
	return true;
}

// Those that were closed over a program whose loader could not empty their places (homeNotes.h shutPlace): now, before anybody looks at a place.
static void placesNoted() {
	static bool done;
	if (done) return;
	done = true;
	if (!HomeNotes::waiting()) return;
	char place[] = HOP_SPOT_PATH;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		HopHead h;
		if (FILE *f = fopen(place, "r+b")) {
			if (fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && h.state == HOP_WAITS && HomeNotes::shutPlace(k + 1, h.turn, h.left)) homePlaceClear(f);
			fclose(f);
		}
	}
}

// The place in which this game waits, with this save, open; its head and its paths.
static unsigned placeNumber;               // which one that was
static FILE *placeOf(const std::string &game, const std::string &save, HopHead &h, HopPaths &paths) {
	placesNoted();
	char place[] = HOP_SPOT_PATH;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		FILE *f = fopen(place, "r+b");
		if (!f) continue;
		if (homePlaceIs(f, h, game, HOP_WAITS) && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0 && fread(&paths, 1, sizeof paths, f) == sizeof paths
			&& !strncasecmp(paths.save, save.c_str(), HOP_PATH_BYTES)) { placeNumber = k + 1; return f; }
		fclose(f);
	}
	return nullptr;
}

// The place with that number, to read from; and whether this game's has a picture (graphics/launchStill.h).
FILE *homePlaceFile(unsigned number) {
	char place[] = HOP_SPOT_PATH;
	place[sizeof place - 1 - HOP_DIGIT] = '0' + number;
	return number - 1 < HOP_SPOTS ? fopen(place, "r+b") : nullptr;      // (written by homeWaitsAhead alone)
}
// Asked ahead: the answer yes, for this one game, save and loader. At the start the place, the save and the game are only looked at from outside then: the place still
// waits with the same seal, and the two files have the length and the time they had. Whatever else is found, now or then, the whole question is asked.
namespace {
struct Asked {
	unsigned number; std::string game, save, loader;
	int at;                                // 0 the place, 1 what made it, 2 its two files, 3 the rule, 100 done
	bool yes;
	unsigned picture;
	HopHead h; HopPaths paths; HopOthers others;
	uint32_t table[HOP_TABLE_WORDS];
	struct stat is[2];
	RuleSteps rule;
} *asked;
bool askedFor(const std::string &game, const std::string &save) { return asked && !strcasecmp(asked->game.c_str(), game.c_str()) && !strcasecmp(asked->save.c_str(), save.c_str()); }
bool seen(const std::string &path, struct stat &st) { st = {}; return stat(path.c_str(), &st) == 0 || errno == ENOENT; }      // (a game without a save has none)
bool sameFile(const struct stat &a, const struct stat &b) { return a.st_size == b.st_size && a.st_mtime == b.st_mtime; }
unsigned pictureOf(FILE *f, const HopHead &h, unsigned number) {
	uint32_t beside = 0;
	return h.left && fseek(f, (HOP_PICTURES + 55) * 512, SEEK_SET) == 0 && fread(&beside, 1, sizeof beside, f) == sizeof beside && beside & 1 ? number | (beside & 0xFF) << 8 : 0;
}
bool askedStep(Asked &a) {
	if (a.at == 0) {
		FILE *f = homePlaceFile(a.number);
		const bool ok = f && homePlaceIs(f, a.h, a.game, HOP_WAITS) && !a.h.refused && a.h.done == HOP_SECTORS
			&& fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0 && fread(&a.paths, 1, sizeof a.paths, f) == sizeof a.paths && !strncasecmp(a.paths.save, a.save.c_str(), HOP_PATH_BYTES)
			&& fseek(f, HOP_AT_TABLE * 512, SEEK_SET) == 0 && fread(a.table, 1, sizeof a.table, f) == sizeof a.table
			&& fseek(f, HOP_AT_OTHERS * 512, SEEK_SET) == 0 && fread(&a.others, 1, sizeof a.others, f) == sizeof a.others;
		if (ok) a.picture = pictureOf(f, a.h, a.number);
		if (f) fclose(f);
		a.at = 1;
		return ok;
	}
	if (a.at == 1) {
		uint32_t is[2], seal[2];
		sealOf(seal, a.table, &a.paths, &a.others, a.h.done);
		a.at = 2;
		return sameWords(seal, a.h.seal, 2) && software(a.loader.c_str(), is) && sameWords(a.h.software, is, 2);
	}
	if (a.at == 2) {
		cardStoreOut();
		a.rule.begin(&a.h, &a.paths, &a.others);
		a.at = 3;
		return seen(a.save, a.is[0]) && seen(a.game, a.is[1]);
	}
	const int is = a.rule.step();
	if (is == RuleSteps::Yes) { a.at = 100; a.yes = true; }
	return is != RuleSteps::No;
}
// Still so? The picture may have got its lower half since.
bool askedHolds(const char *loader) {
	if (!asked->yes || asked->loader != loader) return false;
	struct stat now[2];
	HopHead h;
	FILE *f = homePlaceFile(asked->number);
	const bool ok = f && homePlaceIs(f, h, asked->game, HOP_WAITS) && !h.refused && sameWords(h.seal, asked->h.seal, 2);
	if (ok) asked->picture = pictureOf(f, h, asked->number);
	if (f) fclose(f);
	return ok && seen(asked->save, now[0]) && seen(asked->game, now[1]) && sameFile(now[0], asked->is[0]) && sameFile(now[1], asked->is[1]);
}
}
bool homeWaitsCheckAhead(unsigned number, const std::string &game, const std::string &save, const char *loader) {
	if (!number) { delete asked; asked = nullptr; return false; }
	if (!asked || asked->number != number || !askedFor(game, save) || asked->loader != loader) {
		delete asked;
		if (!(asked = new(std::nothrow) Asked())) return false;
		asked->number = number; asked->game = game; asked->save = save; asked->loader = loader;
	}
	if (asked->at == 100) return false;
	if (!askedStep(*asked)) asked->at = 100;
	return true;
}
unsigned homeWaitsPicture(const std::string &game, const std::string &save) {
	if (askedFor(game, save) && asked->yes) return asked->picture;      // (homeWaits has just looked whether it holds)
	static HopHead h;
	static HopPaths paths;
	uint32_t beside = 0;
	FILE *f = placeOf(game, save, h, paths);
	if (!f) return 0;
	if (!h.left || fseek(f, (HOP_PICTURES + 55) * 512, SEEK_SET) || fread(&beside, 1, sizeof beside, f) != sizeof beside || !(beside & 1)) beside = 0;
	const unsigned number = placeNumber;
	fclose(f);
	return beside ? number | (beside & 0xFF) << 8 : 0;
}

HomeWaits homeWaits(const std::string &game, const std::string &save, const char *loader) {
	static HopHead h;
	static HopPaths paths;
	static HopOthers others;
	static uint32_t table[HOP_TABLE_WORDS];
	if (askedFor(game, save)) {
		if (askedHolds(loader)) return HomeWaits::GoesOn;
		asked->yes = false; asked->at = 100;
	}
	FILE *f = placeOf(game, save, h, paths);
	if (!f) return HomeWaits::No;
	uint32_t is[2], seal[2], no = HOP_NO_CARD;
	if (h.refused) no = HOP_NO_BUILD;   // the start itself, or Home, has looked already
	else if (!software(loader, is) || !sameWords(h.software, is, 2)) no = HOP_NO_BUILD;
	else if (fseek(f, HOP_AT_TABLE * 512, SEEK_SET) == 0 && fread(table, 1, sizeof table, f) == sizeof table
		&& fseek(f, HOP_AT_OTHERS * 512, SEEK_SET) == 0 && fread(&others, 1, sizeof others, f) == sizeof others) {
		sealOf(seal, table, &paths, &others, h.done);
		no = h.done != HOP_SECTORS || !sameWords(seal, h.seal, 2) ? HOP_NO_WHOLE : ruleCome(&h, &paths);
		if (!no) no = othersCome(&h, &others);
	}
	fclose(f);
	return ruleGone(no) ? HomeWaits::Lost : HomeWaits::GoesOn;   // (a card that could not be read says nothing: the start itself will see)
}

// Where a place begins on the card, 0: not to be said. (It is one piece: the menu makes it so.)
unsigned homePlaceSector(const char *path) {
	HopEntry e;
	return volumeRead() && atPath(path, &e) && e.bytes == HOP_PLACE_SECTORS * 512 ? sectorOf(e.cluster) : 0;
}

// The seven places themselves, made once: a little now and then (fileBrowse.cpp). True: this pass was used.
static bool placesDone;
bool homePlacesMake() {
	if (placesDone && roomKnown) return false;
	const unsigned from = REG_VCOUNT;                // several cheap steps in one go, until 1.5 ms are over; 4.5 while it only reads
	do { if (!roomStep()) placesSearch = true; else { placesSearch = false; placesDone = placesMakeStep(); } } while (!placesDone && (REG_VCOUNT + 263u - from) % 263u < (placesSearch ? 72u : 24u));
	return true;
}
// Before the first file of a game's start: that may come before a quiet moment has been. A few calls are enough where a long stretch lies at the end of the card.
void homeRoomSoon() { for (unsigned i = 0; i < 16 && !roomStep(); i++) { } }
// Are they still to be made on this card? The last file made says no, one lookup a start of the menu.
bool homePlacesLack() {
	static char last[] = HOP_SPOT_PATH;
	static int lack = -1;
	struct stat st;
	last[sizeof last - 1 - HOP_DIGIT] = '0' + HOP_SPOTS;
	if (lack < 0) lack = access(HOP_CODE_FILE, F_OK) == 0 && (stat(last, &st) || st.st_size != (off_t)PLACE_BYTES);
	return (lack && !placesDone) || !roomKnown;
}

// The games that wait, by their paths, as this menu found them: one place a call, in a pass that has nothing else to do, so that A knows at once which start this
// is going to be. A game that is no longer among them is only looked at in vain; none can come to them while the menu is up.
struct WaitsOne { std::string game, save; unsigned number, left; };
static std::vector<WaitsOne> waitsList;
static unsigned waitsLooked;
#if QUICK_SWAP
// Each waiting place has one identity throughout this menu visit. The row
// can still be painting the previous print when the next one is selected.
struct WaitingPrint { u16 *small; u32 stamp; bool checked; };
static WaitingPrint prints[HOP_SPOTS];
uint32_t navPrintStamp(const u16 *small) {
    for (const auto &p : prints) if (p.small == small) return p.stamp;
    return 0;
}
const u16 *homeRowPrint(unsigned number) {
    if (number - 1 >= HOP_SPOTS) return nullptr;
    WaitingPrint &p = prints[number - 1];
    if (p.checked) return p.small;
    for (const auto &w : waitsList) if (w.number == number) p.stamp = w.left;
    if (!p.stamp) { p.checked = true; return nullptr; }
    FILE *f = homePlaceFile(number); if (!f) return nullptr;
    u32 flags = 0;
    if (!fseek(f, (HOP_PICTURES + 55) * 512, SEEK_SET) && fread(&flags, 4, 1, f) == 1) {
        if ((flags & 9) != 1) p.checked = true;
        else if (!fseek(f, HOP_PICTURES * 512, SEEK_SET)) {
            u16 *dots = new (std::nothrow) u16[128 * 96];
            if (dots && fread(dots, 2, 128 * 96, f) == 128 * 96) { p.small = dots; p.checked = true; }
            else delete[] dots;
        }
    }
    fclose(f); return p.small;
}
#endif
// Made with a loader and a Home that are on the card no more (an update in between)? Nothing can ever go on with it: its place is given back, so that no tile and no
// choice says "Resume" of it, and its start says nothing of it either. Never on a card that was not read: both of the files there now must have been seen.
static bool waitsOutdated(const HopHead &h) {
	uint32_t is[2]; unsigned read = 0;
	for (const char *loader : {"sd:/_nds/nds-bootstrap-nightly.nds", "sd:/_nds/nds-bootstrap-release.nds"}) {
		if (!software(loader, is)) continue;
		if (sameWords(h.software, is, 2)) return false;
		++read;
	}
	return read == 2;
}
bool homeWaitsAhead() {
	if (waitsLooked >= HOP_SPOTS) return false;
	placesNoted();
	HopHead h;
	HopPaths p;
	if (FILE *f = homePlaceFile(++waitsLooked)) {
		const bool waits = fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && h.state == HOP_WAITS;
		if (waits && waitsOutdated(h)) homePlaceClear(f);
		else if (waits && !h.refused && h.done == HOP_SECTORS && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0
			&& fread(&p, 1, sizeof p, f) == sizeof p && memchr(p.game, 0, sizeof p.game) && memchr(p.save, 0, sizeof p.save)) waitsList.push_back({p.game, p.save, waitsLooked, h.left});
		fclose(f);
	}
	return true;
}
// The lower screen of those whose main engine is above, beside their upper one (home_hop.h HOP_PICTURES +248, bit 1 of +55), painted out of their memory in small
// steps while the menu rests (graphics/lowerPicture.h): the start shows it then (launchStill.cpp). Said to be there last of all. True: this pass was used.
namespace {
struct Painting { LowerMemory memory; LowerPicture lower; FILE *file; unsigned written; } *painting;
unsigned paintLooked;
bool paintDone;
bool paintCard(void *of, uint32_t at, void *to, uint32_t bytes) { return fseek((FILE *)of, at, SEEK_SET) == 0 && fread(to, 1, bytes, (FILE *)of) == bytes; }
void paintAway() { fclose(painting->file); delete painting; painting = nullptr; }
}
bool homeWaitsPaints() { return waitsLooked >= HOP_SPOTS && !paintDone; }
void homeWaitsPaintEnd() { if (painting) { paintAway(); --paintLooked; } }      // (that one again when the menu rests again)
unsigned homePlacesEvery() { return painting ? painting->written ? 12 : 3 : placesSearch ? 3 : 12; }
bool homeWaitsPaint() {
	if (!homeWaitsPaints()) return false;
	if (!painting) {
		if (paintLooked >= HOP_SPOTS || waitsList.empty()) { paintDone = true; return false; }
		char place[] = HOP_SPOT_PATH;
		place[sizeof place - 1 - HOP_DIGIT] = '1' + paintLooked++;
		FILE *f = fopen(place, "r+b");
		if (!f) return true;
		setvbuf(f, nullptr, _IONBF, 0);
		static HopHead h;
		uint32_t beside = 0;
		if (fread(&h, 1, sizeof h, f) != sizeof h || h.magic != HOP_HEAD_MAGIC || h.state != HOP_WAITS || !h.left || fseek(f, (HOP_PICTURES + 55) * 512, SEEK_SET)
			|| fread(&beside, 1, sizeof beside, f) != sizeof beside || (beside & 7) != 5 || !(painting = new(std::nothrow) Painting)) { fclose(f); return true; }
		void *const spare = malloc(16 * 1024);                      // it has 0.4 MB for some seconds, of the 0.87 that a resting menu has left; a key ends it (fileBrowse.cpp)
		free(spare);
		if (!spare) { fclose(f); delete painting; painting = nullptr; paintDone = true; return true; }
		painting->file = f; painting->written = 0; painting->memory.card = paintCard; painting->memory.of = f;
		painting->lower.begin();
		if (fseek(f, HOP_AT_TABLE * 512, SEEK_SET) || fread(painting->memory.table, 1, sizeof painting->memory.table, f) != sizeof painting->memory.table) paintAway();
		return true;
	}
	Painting &p = *painting;
	if (!p.written) {
		const int more = p.lower.step(LowerMemory::read, &p.memory);
		if (more < 0) paintAway();
		if (more) return true;
		for (uint16_t &dot : p.lower.picture) dot |= 0x8000;
	}
	constexpr unsigned Some = 12 * 512;
	const bool there = p.written < sizeof p.lower.picture;
	bool ok;
	if (there) {
		ok = fseek(p.file, (HOP_PICTURES + 248) * 512 + p.written, SEEK_SET) == 0 && fwrite((const uint8_t *)p.lower.picture + p.written, 1, Some, p.file) == Some;
		p.written += Some;
	} else {
		uint32_t beside[128];
		cardStoreOut();
		ok = fseek(p.file, (HOP_PICTURES + 55) * 512, SEEK_SET) == 0 && fread(beside, 1, sizeof beside, p.file) == sizeof beside;
		beside[0] |= 2;
		launchStillAheadDrop();
		ok = ok && fseek(p.file, (HOP_PICTURES + 55) * 512, SEEK_SET) == 0 && fwrite(beside, 1, sizeof beside, p.file) == sizeof beside;
	}
	if (!ok || !there) paintAway();
	return true;
}
// The same without the card: as far as they are known by now. And one that was closed is not among them any more.
unsigned homeWaitsNumber(const std::string &game) {
    unsigned first = 0;
    for (const WaitsOne &one : waitsList) if (!strcasecmp(one.game.c_str(), game.c_str())) {
        if (!first) { first = one.number; continue; }
        // Selection and the Close prompt must resolve the same save. The
        // usual single-slot case needs no file or settings lookup.
        extern std::string savePathFor(const std::string &, const std::string &);
        const size_t cut = game.rfind('/') + 1;
        const std::string save = savePathFor(game.substr(0, cut), game.substr(cut));
        for (const auto &g : waitsList) if (!strcasecmp(g.game.c_str(), game.c_str()) &&
            !strcasecmp(g.save.c_str(), save.c_str())) return g.number;
        break;
    }
    return first;
}
bool homeWaitsAny() { return !waitsList.empty(); }
// Is no place left for one more? As in Home: so many files less one may be open, and with fewer than three nothing waits at all.
bool homeWaitsFull() {
	while (homeWaitsAhead()) { }
	unsigned files = 0;
	char place[] = HOP_SPOT_PATH;
	struct stat st;
	if (waitsList.size() >= 2) for (unsigned k = 0; k < HOP_SPOTS; k++) { place[sizeof place - 1 - HOP_DIGIT] = '1' + k; files += stat(place, &st) == 0 && st.st_size == (off_t)PLACE_BYTES; }
	return files >= 3 && waitsList.size() + 1 >= files;
}
bool homeWaitsKnown(const std::string &game) { return homeWaitsNumber(game); }
void homeWaitsForget(const std::string &game, unsigned number) {
	for (auto it = waitsList.begin(); it != waitsList.end(); ++it) if ((!number || it->number == number) && !strcasecmp(it->game.c_str(), game.c_str())) { launchStillAheadDrop(); waitsList.erase(it); return; }
}
bool homeWaitsHere(const std::string &game) {
	while (homeWaitsAhead()) { }
	return homeWaitsNumber(game);
}

void homeWaitsNoMore(const std::string &game, const std::string &save) {
	for (const auto &one : waitsList) if (!strcasecmp(one.game.c_str(), game.c_str()) && !strcasecmp(one.save.c_str(), save.c_str())) { homeWaitsForget(game, one.number); break; }
	if (asked) { delete asked; asked = nullptr; }
	HopHead h;
	HopPaths paths;
	if (FILE *f = placeOf(game, save, h, paths)) { homePlaceClear(f); fclose(f); }
}
#endif

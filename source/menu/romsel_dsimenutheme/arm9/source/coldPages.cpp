// Cold pages: the loader. coldPages.h has the rules.
//
// Page file, written by tools/cold-pages/pack-cold-pages.py (little-endian):
//    0  "COLDPG1\0"
//    8  u32 address the page runs at    must equal this build's link
//   12  u32 payload bytes               must equal this build's link
//   16  u32 Adler-32 of the payload     checked once the last byte is in
//   20  u32 link fingerprint            must equal this build's link: a page
//                                       file from another build is refused
//   24  u32 0, u32 0
//   32  payload
#include "coldPages.h"
#include "homeGuest/homeClosed.h"
#include "tilePages.h"
#include "coldFiles.h"
#ifdef COLD_TILES
#include "navInput.h"
#include "gamePreview.h"
#include "gameSfx.h"
#include "cardRun.h"
#include "homeGuestAbi.h"
extern volatile u32 vblankCount;
#endif

#include <nds.h>
#include <calico/arm/cache.h>
#include <stdio.h>
#include <string.h>

void navLogNote(const char *text);   // navCatalogue.cpp: one line in preview.log

extern "C" {
// Linker symbols from arm9/cold_pages_*.ld: where each page runs, and the
// link's fingerprint.
extern u8 __coldpage_pgs_start[], __coldpage_pgs_end[];
extern u8 __coldpage_overview_start[], __coldpage_overview_end[];
extern u8 __coldpage_ownbox_start[], __coldpage_ownbox_end[];
#ifndef HOME_GUEST
extern u8 __coldpage_start_start[], __coldpage_start_end[];
#endif
#ifdef HOME_GUEST_HW
extern u8 __coldpage_whole_start[], __coldpage_whole_end[];
#endif
extern u8 __cold_fingerprint[];
#if defined(HOME_GUEST) && HOME_WRITES
extern u8 __coldpage_files_start[], __coldpage_files_end[];
#endif
#ifdef COLD_TILES
extern u8 __coldpage_tiles_start[], __coldpage_tiles_end[], __coldpage_dsi_start[], __coldpage_dsi_end[], __coldpage_lid_start[], __coldpage_lid_end[];
extern u8 __coldpage_cheats_start[], __coldpage_cheats_end[], __coldpage_folder_start[], __coldpage_folder_end[];
extern u8 __coldpage_today_start[], __coldpage_today_end[], __coldpage_list_start[], __coldpage_list_end[], __coldpage_shelf_start[], __coldpage_shelf_end[],
	__coldpage_cover_start[], __coldpage_cover_end[], __coldpage_large_start[], __coldpage_large_end[], __coldpage_scene_start[], __coldpage_scene_end[],
	__coldpage_choice_start[], __coldpage_choice_end[],
	__coldpage_settings_start[], __coldpage_settings_end[], __coldpage_look_start[], __coldpage_look_end[];
#endif
}

#ifdef HOME_GUEST
#define COLD_PAGE_DIR "nitro:/guest/cold/"
#else
#define COLD_PAGE_DIR "nitro:/cold/"
#endif

namespace {

constexpr u32 kHeaderBytes = 32;
// One chunk per quiet pass: 4 KB, one libfat page. The test DSi measured a 4 KB read
// at 3.9 ms including the first seek (32 KB 8.9 ms), and a quiet pass has no
// animation for it to hold up. Only passes no other reader used get a chunk.
constexpr u32 kChunkBytes = 4 * 1024;
#ifdef COLD_TILES
// Home has 210 KB to read before the first key that wants them, and reads them straight to their place: 16 KB are one request, 6 ms by the same measure.
constexpr u32 kQuietBytes = 16 * 1024, kRequestBytes = 128 * 1024;
#else
constexpr u32 kQuietBytes = kChunkBytes, kRequestBytes = kChunkBytes;
#endif
// Thumb "B<cond>" with cond 1110 is undefined on the ARM946E-S: a page that is
// not loaded yet is 0xDEFE in every halfword.
constexpr u16 kTrap = 0xDEFE;

struct PageInfo {
	const char *name;
	const char *file;
	u8 *start;
	u8 *end;
};

const PageInfo kPages[ColdPageAll] = {
	{"pgs", COLD_PAGE_DIR "pgs.bin", __coldpage_pgs_start, __coldpage_pgs_end},
	{"overview", COLD_PAGE_DIR "overview.bin", __coldpage_overview_start, __coldpage_overview_end},
	{"ownbox", COLD_PAGE_DIR "ownbox.bin", __coldpage_ownbox_start, __coldpage_ownbox_end},
#ifdef COLD_TILES
	{"shelf", COLD_PAGE_DIR "shelf.bin", __coldpage_shelf_start, __coldpage_shelf_end},
	{"tiles", COLD_PAGE_DIR "tiles.bin", __coldpage_tiles_start, __coldpage_tiles_end},
#else
	{},
	{},
#endif
#ifdef HOME_GUEST_HW
	{"whole", COLD_PAGE_DIR "whole.bin", __coldpage_whole_start, __coldpage_whole_end},
#endif
#if defined(HOME_GUEST) && HOME_WRITES
	{"files", COLD_PAGE_DIR "files.bin", __coldpage_files_start, __coldpage_files_end},
#else
	{},
#endif
#ifdef COLD_TILES
	{"dsi", COLD_PAGE_DIR "dsi.bin", __coldpage_dsi_start, __coldpage_dsi_end},
	{"lid", COLD_PAGE_DIR "lid.bin", __coldpage_lid_start, __coldpage_lid_end},
	{"cheats", COLD_PAGE_DIR "cheats.bin", __coldpage_cheats_start, __coldpage_cheats_end},
	{"folder", COLD_PAGE_DIR "folder.bin", __coldpage_folder_start, __coldpage_folder_end},
	{"today", COLD_PAGE_DIR "today.bin", __coldpage_today_start, __coldpage_today_end},
	{"list", COLD_PAGE_DIR "list.bin", __coldpage_list_start, __coldpage_list_end},
	{"cover", COLD_PAGE_DIR "cover.bin", __coldpage_cover_start, __coldpage_cover_end},
	{"large", COLD_PAGE_DIR "large.bin", __coldpage_large_start, __coldpage_large_end},
	{"scene", COLD_PAGE_DIR "scene.bin", __coldpage_scene_start, __coldpage_scene_end},
	{"settings", COLD_PAGE_DIR "settings.bin", __coldpage_settings_start, __coldpage_settings_end},
	{"choice", COLD_PAGE_DIR "choice.bin", __coldpage_choice_start, __coldpage_choice_end},      // (empty without quick swap)
	{"look", COLD_PAGE_DIR "look.bin", __coldpage_look_start, __coldpage_look_end},
#endif
#ifndef HOME_GUEST
	{}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {},
	{"start", COLD_PAGE_DIR "start.bin", __coldpage_start_start, __coldpage_start_end},
#endif
};
#ifndef HOME_GUEST
static_assert(ColdPageStart == ColdPageDsi + 12, "the table above has twelve empty lines before the start page");
#endif

enum PageState : u8 { PageIdle, PageLoading, PageReady, PageFailed , PageLent };

struct PageRun {
	PageState state;
	u32 loaded;
	u32 adler;       // running Adler-32 of the bytes read so far; of a copy the words added up
	u32 expected;    // from the file header; of a copy from its table
	FILE *f;
#ifdef COLD_TILES
	const u8 *held;  // it comes from the copy in memory, not from the card
	bool card;       // that copy was not whole: this read is the card's
#endif
};

PageRun s_run[ColdPageAll];
u32 s_misses = 0;
u32 s_failures = 0;

#ifdef HOME_GUEST_HW
bool pageMine(int p) { return p != ColdPageWhole || HomeClosed::active(); }
#else
constexpr bool pageMine(int) { return true; }
#endif
u32 pageBytes(int p) { return (u32)(kPages[p].end - kPages[p].start); }

void syncCaches(int p) {
	armDCacheFlush(kPages[p].start, pageBytes(p));
	armICacheInvalidate(kPages[p].start, pageBytes(p));
}

void trapFill(int p) {
	const u32 n = pageBytes(p) / 2;                    // (every page begins at a word)
	armFillMem32(kPages[p].start, kTrap * 0x10001u, n / 2 * 4);
	if (n & 1) ((u16 *)kPages[p].start)[n - 1] = kTrap;
	syncCaches(p);
}

// Rule 4: every page starts out as undefined instructions. A constructor, so
// it runs before main() and so before any gate (and, in Home, at every entry).
__attribute__((constructor)) void coldPagesTrapAll(void) {
	for (int p = 0; p < ColdPageCount; p++) if (pageMine(p) && pageBytes(p)) trapFill(p);
#ifdef COLD_TILES
	for (int p = ColdPageDsi; p < ColdPageAll; p++) if (pageBytes(p)) trapFill(p);
#endif
#ifndef HOME_GUEST
	trapFill(ColdPageStart);
#endif
}

// zlib's Adler-32, with the modulo taken once per chunk (4 KB < 5552, the
// largest run that cannot overflow). pack-cold-pages.py uses zlib.adler32.
u32 adler32(u32 adler, const u8 *data, u32 n) {
	u32 a = adler & 0xFFFF, b = adler >> 16;
	while (n) {
		u32 k = n < 5552 ? n : 5552;
		n -= k;
		while (k--) { a += *data++; b += a; }
		a %= 65521;
		b %= 65521;
	}
	return (b << 16) | a;
}

void note(const char *what, int p) {
#ifndef HOME_GUEST
	if (p == ColdPageStart) return;   // before the log and the settings are there
#endif
	char line[96];
	snprintf(line, sizeof(line), "cold page %s: %s (misses %lu, failures %lu)", kPages[p].name, what,
	         (unsigned long)s_misses, (unsigned long)s_failures);
	navLogNote(line);
}

void failPage(int p, const char *why) {
	PageRun &r = s_run[p];
	if (r.f) fclose(r.f);
	r.f = nullptr;
	r.state = PageFailed;
	s_failures++;
	trapFill(p);
	note(why, p);
}

u32 rd32(const u8 *b) { return b[0] | (b[1] << 8) | (b[2] << 16) | ((u32)b[3] << 24); }

#ifdef COLD_TILES
// What a key opens is in memory for the whole game: the loader has put pieces.bin there (homeGuestAbi.h 2a2; tools/home-guest/pack_pieces.py writes it).
// It says nothing about it, and a visit soon after the start may find only its first part: everything is looked at here, and what is not right comes from the card.
u32 pieceName(int p) {
	static const struct { u8 page; char name[5]; } names[] = {{ColdPageChoice, "chce"}, {ColdPageScene, "scen"}, {ColdPageSettings, "sett"},
		{ColdPageFolder, "fold"}, {ColdPageDsi, "dsi "}, {ColdPageCheats, "chea"}, {ColdPageToday, "toda"}};
	for (const auto &n : names) if (n.page == p) return rd32((const u8 *)n.name);
	return 0;
}
u32 wordSum(const void *data, u32 bytes) {
	u32 sum = 0;
	for (const u32 *w = (const u32 *)data, *end = w + bytes / 4; w < end;) sum += *w++;
	return sum;
}
bool pieceOpen(int p) {
	const u32 name = pieceName(p);
	const HomeGuestPieces *h = (const HomeGuestPieces *)HGA_PIECES_BASE;
	if (!name || h->magic != HGA_PIECES_MAGIC || h->version != HGA_PIECES_VERSION || h->guestCrc32 != ((const HomeGuestHeader *)HGA_GUEST_BASE)->imageCrc32
	    || !h->count || h->count > 32 || h->bytes > HGA_PIECES_BYTES || wordSum(h->piece, h->count * sizeof(HomeGuestPiece)) != h->tableSum) return false;
	for (const HomeGuestPiece *e = h->piece; e < h->piece + h->count; e++) {
		if (e->name != name) continue;
		if (e->at % 32 || e->bytes != pageBytes(p) || e->at > h->bytes || e->bytes > h->bytes - e->at) return false;
		PageRun &r = s_run[p];
		r.held = (const u8 *)h + e->at; r.expected = e->sum; r.adler = r.loaded = 0; r.state = PageLoading;
		return true;
	}
	return false;
}
#endif

// Open the file and check its header against this build's link.
bool openPage(int p) {
	PageRun &r = s_run[p];
#ifdef COLD_TILES
	r.held = nullptr;
	if (!r.card && pieceOpen(p)) return true;
	r.card = false;
#endif
	r.f = fopen(kPages[p].file, "rb");
	if (!r.f) { failPage(p, "file missing"); return false; }
#ifdef COLD_TILES
	setvbuf(r.f, nullptr, _IONBF, 0);
#endif
	u8 h[kHeaderBytes];
	if (fread(h, 1, kHeaderBytes, r.f) != kHeaderBytes || memcmp(h, "COLDPG1", 8) != 0
	    || rd32(h + 8) != (u32)kPages[p].start || rd32(h + 12) != pageBytes(p)
	    || rd32(h + 20) != (u32)__cold_fingerprint) {
		failPage(p, "file is from another build");
		return false;
	}
	r.expected = rd32(h + 16);
	r.adler = 1;
	r.loaded = 0;
	r.state = PageLoading;
	return true;
}

// Read up to `budget` more bytes of page p. The last chunk checks the sum and
// makes the bytes executable.
void stepPage(int p, u32 budget) {
	PageRun &r = s_run[p];
	[[maybe_unused]] const u32 asked = budget;
	if (r.state == PageIdle && !openPage(p)) return;
	if (r.state != PageLoading) return;
	const u32 total = pageBytes(p);
	while (budget && r.loaded < total) {
		u32 want = total - r.loaded;
		if (want > kRequestBytes && budget != 0xFFFFFFFF) want = kRequestBytes;   // who cannot go on without it takes it in one piece
		if (want > budget) want = budget;
#ifdef COLD_TILES
		if (const u32 over = r.held ? 0 : (kHeaderBytes + r.loaded + want) % 512; r.loaded + want < total && want > over) { want -= over; budget -= over; }      // on to the end of a sector: the next piece begins with whole ones
#endif
		u8 *dst = kPages[p].start + r.loaded;
#ifdef COLD_TILES
		if (r.held) {                               // all of it at once: 80 KB are quicker than one piece from the card
			memcpy(dst, r.held + r.loaded, total - r.loaded);
			r.adler = wordSum(kPages[p].start, total);
			r.loaded = total;
			break;
		}
#endif
		if (fread(dst, 1, want, r.f) != want) { failPage(p, "read failed"); return; }
		r.adler = adler32(r.adler, dst, want);
		r.loaded += want;
		budget -= want;
	}
	if (r.loaded < total) return;
#ifdef COLD_TILES
	if (r.held && r.adler != r.expected) {      // the loader was not through with it, or something wrote there
		r.card = true; r.state = PageIdle;
		return stepPage(p, asked);
	}
#endif
	if (r.f) fclose(r.f);
	r.f = nullptr;
	if (r.adler != r.expected) { failPage(p, "checksum mismatch"); return; }
	syncCaches(p);
	r.state = PageReady;
	note("ready", p);
}

}  // namespace

bool coldPageReady(ColdPage page) { return pageMine(page) && (s_run[page].state == PageReady || pageBytes(page) == 0); }

bool coldPageEnsure(ColdPage page) {
	if (!pageMine(page)) return false;
	if (page != ColdPageShelf && !coldPageEnsure(ColdPageShelf)) return false;      // what it shares with this one
	PageRun &r = s_run[page];
	if (r.state == PageReady || pageBytes(page) == 0) return true;
	if (r.state == PageFailed || r.state == PageLent) return false;
	s_misses++;
	stepPage(page, 0xFFFFFFFF);
	if (r.state == PageReady) note("MISS: the gate had to load it", page);
	return r.state == PageReady;
}

#ifndef HOME_GUEST
bool coldPageStart() {
	PageRun &r = s_run[ColdPageStart];
	// Twice: a card that fails one read must not be called damaged.
	for (int tries = 0; tries < 2 && r.state != PageReady; tries++) {
		r.state = PageIdle;
		stepPage(ColdPageStart, 0xFFFFFFFF);
	}
	return r.state == PageReady;
}
#endif

#ifdef COLD_TILES
static void idle(int p) {                                         // read anew when it is wanted; one that could not be read is tried again
	if (s_run[p].f) fclose(s_run[p].f);
	s_run[p].f = nullptr;
	s_run[p].state = PageIdle;
}
static bool overDsi(ColdPage p) { return kPages[p].end > kPages[ColdPageDsi].start; }      // of the second place's: it needs the end of it as well
static void subPlaceEmpty(int but = -1) { for (int p = ColdPageCheats; p <= ColdPageList; p++) if (p != but) idle(p); }
static bool s_listNear = false;
void coldListNear(bool near) { s_listNear = near; }
static ColdPage s_two = ColdPageScene;      // the one of the second place that the quiet passes read
bool coldPlaceTwoIs(ColdPage page) { return s_two == page; }
ColdPage coldPlaceTwoNow() { return s_two; }
SELDOM static void lidGoes() { if (s_run[ColdPageLid].state == PageReady) gameCaseLidEnds(); idle(ColdPageLid); }      // before the first byte of another one comes: its thread runs there
SELDOM bool coldLidStep(u32 bytes) {
	if (overDsi(s_two) || (s_run[ColdPageLid].state != PageIdle && s_run[ColdPageLid].state != PageLoading)) return false;
	idle(ColdPageDsi); stepPage(ColdPageLid, bytes);
	return true;
}
bool coldPlaceTwoStep(u32 bytes) {
	if (s_run[s_two].state != PageIdle && s_run[s_two].state != PageLoading) return false;
	stepPage(s_two, bytes);
	return true;
}
#endif

bool coldPageService(bool budget, bool still) {
	const u32 bytes = still ? kQuietBytes : kChunkBytes;
	if (!budget) return false;
	HomeClosed::open();   // poll only here, never in a constructor or in the display interrupt
	for (int i = 0; i < ColdPageCount; i++) {
		const int p = (i + ColdPageShelf) % ColdPageCount;      // where the wide tiles are, their pages are asked for first
		if (p != ColdPageShelf && !coldPageReady(ColdPageShelf)) return false;      // it could not be read: none of those that share with it
		const PageState s = s_run[p].state;
		if ((s == PageIdle || s == PageLoading) && pageMine(p) && pageBytes(p)) {
			stepPage(p, bytes);
			return true;
		}
	}
#ifdef COLD_TILES
	if (const PageState s = s_run[ColdPageList].state; s_listNear && (s == PageIdle || s == PageLoading)) {      // no page is open: the row itself asks
		if (s == PageIdle) subPlaceEmpty();
		stepPage(ColdPageList, bytes);
		return true;
	}
	if (!s_listNear && !TilePages::isOpen() && coldLidStep(bytes)) return true;
	if (coldPlaceTwoStep(bytes)) return true;
#endif
	return false;
}

#ifdef COLD_TILES
bool coldPageIs(ColdPage page) { return s_run[page].state == PageReady; }
bool coldPageInstead(ColdPage page) {
	if (s_run[page].state == PageReady) return true;
	if (s_run[page].state == PageLent) return false;
	if (page >= ColdPageCover) coldPlaceTwo(page);
	else if (page == ColdPageDsi) { if (overDsi(s_two)) coldPlaceTwo(ColdPageScene); lidGoes(); if (s_run[page].state == PageFailed) idle(page); }
	else { subPlaceEmpty(page); if (s_run[page].state == PageFailed) idle(page); }      // what has been read of it ahead counts
	stepPage(page, 0xFFFFFFFF);
	return s_run[page].state == PageReady;
}
void coldPageAhead(ColdPage page, u32 bytes) {
	if (s_run[page].state != PageIdle && s_run[page].state != PageLoading) return;
	subPlaceEmpty(page); stepPage(page, bytes);
}
ColdPage coldPlaceTwo(ColdPage page) {
	const ColdPage was = ColdPage(s_two);
	if (s_two != page) for (int p = ColdPageCover; p < ColdPageAll; p++) idle(p);      // before the first byte of the other one comes: the vertical blank asks as well
	if (s_two != page && overDsi(page)) { lidGoes(); idle(ColdPageDsi); }
	if (s_run[page].state == PageFailed) idle(page);     // a read that failed is tried again at the next press
	s_two = page;
	return was;
}
void coldPlaceTwoRests() {
	static u32 at = 0;
	if (vblankCount - at < 3 || navInputPending() || gamePreviewBusy() || gameSfxPriming() || cardRunBusy()) return;
	if (s_run[s_two].state != PageIdle && s_run[s_two].state != PageLoading) return;
	stepPage(s_two, kChunkBytes); at = vblankCount;
}
static void tilesAre(PageState state) {
	for (const int p : {int(ColdPageTiles), int(ColdPageCheats), int(ColdPageFolder), int(ColdPageToday), int(ColdPageList)}) {
		if (s_run[p].f) fclose(s_run[p].f);
		s_run[p].f = nullptr;
		s_run[p].state = state;
	}
}
ColdTilesLoan::ColdTilesLoan(bool wanted) {
	if (!wanted || TilePages::isOpen() || s_run[ColdPageTiles].state == PageLent) return;
	tilesAre(PageLent);                                       // before the first byte of it is another's: the vertical blank asks as well
	at = __coldpage_tiles_start; bytes = __coldpage_files_start - __coldpage_tiles_start;
}
ColdTilesLoan::~ColdTilesLoan() {
	if (!at) return;
	tilesAre(PageIdle);
	while (!coldPageEnsure(ColdPageTiles)) {
		s_run[ColdPageTiles].state = PageIdle; if (s_run[ColdPageShelf].state == PageFailed) s_run[ColdPageShelf].state = PageIdle;
		swiWaitForVBlank();
	}      // there is no way back without it
}
#endif

#if defined(HOME_GUEST) && HOME_WRITES
static int s_filesHeld = 0;
bool coldFilesTake() {
	PageRun &r = s_run[ColdPageFiles];
	if (r.state != PageReady) {
		if (r.f) fclose(r.f);
		r.f = nullptr;
		r.state = PageIdle;            // a read that failed is tried again at the next door
		stepPage(ColdPageFiles, 0xFFFFFFFF);
	}
	if (r.state != PageReady) return false;
	s_filesHeld++;
	return true;
}
void coldFilesLeave() { s_filesHeld--; }
// The room of the pictures (gameCaseInteriorRaster.h). Whoever asks for it draws in it: the page is gone.
u8 *coldDrawingRoom() {
	if (s_filesHeld) return nullptr;
	s_run[ColdPageFiles].state = PageIdle;
	return __coldpage_files_start;
}
#endif

u32 coldPageMisses(void) { return s_misses; }
u32 coldPageFailures(void) { return s_failures; }

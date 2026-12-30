#include "navAhead.h"
#include "navCatalogue.h"
#include "navTrace.h"
#include "navLidDiag.h"

#include <malloc.h>
#include <nds.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <fcntl.h>
#include <memory>
#include <new>
#include <fat.h>
#include <vector>
#include <string>
#include "navLibrary.h"
#include "navRecent.h"
#include "navIconNames.h"
#include "navGameKey.h"
#include "navInput.h"
#include "cardRun.h"
#include "gameSfx.h"

#include "navRing.h"
#include "navListingCache.h"
#include "gamePreview.h"
#include "iconTitle.h"
#include "ndsheaderbanner.h"
#include "graphics/ThemeConfig.h"
#include "graphics/ThemeTextures.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"

extern volatile u32 vblankCount;

// devkitARM's ds_arm9_crt0.o sets this from the loader (fake_heap_end = r8 -
// 0xC000); the linker script's 0x02380000 never reaches it. It is the only
// honest source for how much heap there actually is.
extern "C" char *fake_heap_end;
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#endif

// ---------------------------------------------------------------------------
// The on-card records, mapped straight onto the resident buffer. Every u32 sits
// at a 4-aligned offset inside a 128-byte record and the buffer itself is
// 4-aligned, so this needs no unpacking step.
// ---------------------------------------------------------------------------
using NavCatHeader = NavCatalogueFormat::Header;
using NavCatEntry = NavCatalogueFormat::Entry;

namespace {

// --- state ---------------------------------------------------------------
bool inited = false;
bool enabled = false;
int tier = NavTierOff;
u32 freeHeap = 0;
u32 heapStartAddr = 0, heapEndAddr = 0;

// From v1.hdr
bool haveHdr = false;
u32 hdrMaxIdx = 0;
u32 hdrArtRec = 0;
u32 hdrMaxF0 = 0;
NavIconNames iconNames;   // what is in icons/ now

// The resident .idx for the current folder.
u8 *idxBuf = NULL;
u32 idxBufBytes = 0;
bool folderOpen = false;
const NavCatHeader *cat = NULL;
const NavCatEntry *catEntries = NULL;
char folderKey[64] = {0};
std::vector<std::string> collectionKeys;

// live listing index -> catalogue entry index, or -1
short entryMap[NAVCAT_MAX_ENTRIES];
// Live listing index -> "a folder with no custom icon", kept apart from
// entryMap on purpose: every existing reader of entryMap (the ring, the art
// swap, the preview's short rest, identity hashes) means a ROM record by it,
// and a folder must stay invisible to all of them.
bool entryFolderNoIcon[NAVCAT_MAX_ENTRIES];
int liveCount = 0;
int usableCount = 0;
int folderCount = 0;
int staleCount = 0;

// What opening each folder's catalogue found, for this run of the menu: that
// there is no .idx at all, or the real sizes of its three pools. Both are one
// or more lookups in cat/, which holds four files per folder, and cost 12 ms
// for a miss on a full card (v59e28: `cat miss roms_b07ca465`, 12.2 ms
// after the scan line). Nothing in the menu writes cat/ - the generator runs
// on a computer - and navCatalogueNoteChange() forgets all of it the moment
// anything under cat/ is written anyway. The key is the whole folder key, not
// a hash of it, so two folders can never share an answer.
enum { OpenMemoNone = 0, OpenMemoMiss, OpenMemoPools };
struct OpenMemo {
	char key[64];
	u8 state;
	u32 pool[3];
};
#define NAV_OPEN_MEMO_SLOTS 16
OpenMemo openMemo[NAV_OPEN_MEMO_SLOTS];
int openMemoNext = 0;
u32 openMemoHits = 0;

OpenMemo *openMemoFind(const char *key) {
	for (OpenMemo &m : openMemo)
		if (m.state != OpenMemoNone && strcmp(m.key, key) == 0) return &m;
	return NULL;
}

OpenMemo *openMemoSlot(const char *key) {
	OpenMemo *m = openMemoFind(key);
	if (!m) {
		m = &openMemo[openMemoNext];
		openMemoNext = (openMemoNext + 1) % NAV_OPEN_MEMO_SLOTS;
		memset(m, 0, sizeof(*m));
		// folderKey is at most 49 characters (40 + '_' + 8 hex); bounded anyway.
		for (size_t n = 0; key[n] && n + 1 < sizeof(m->key); ++n) m->key[n] = key[n];
	}
	return m;
}

u32 flagMismatches = 0;
u32 swapHits = 0, swapMisses = 0;
int lastSwapIdx = -1;

// Pending log lines. Composed where the fact is known, written where a card
// write is safe - never inside a measured span (round 15's lesson).
// 32 rather than 12: pass E holds L/R and flips twenty-plus times without ever
// giving the browse loop an idle iteration to flush on, and at 12 the identity
// lines - four per page - were lost after the third flip, which is exactly the
// run they exist for. +3 200 bytes of bss (32 x 160 against 12 x 160), which
// moves fake_heap_end down by the same amount: the tier probe logs free heap at
// boot, so the shift is visible rather than assumed, and 3.2KB against T3's
// ~7.5MB of pools out of ~13MB free cannot change which tier is chosen.
#define NAVLOG_LINES 32
#define NAVLOG_LEN 160
char logLine[NAVLOG_LINES][NAVLOG_LEN];
int logCount = 0, logHead = 0;
u32 logDropped = 0;
u32 lastLogVb = 0, lastWriteVb = 0, logSequence = 0, logTruncated = 0;
u32 logVb[NAVLOG_LINES], logTick[NAVLOG_LINES], logSeq[NAVLOG_LINES];
bool logHasWritten = false;

void navLog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void navLog(const char *fmt, ...) {
	if (!ms().navTrace && !ms().logging) return;
	++logSequence;
	if (logCount >= NAVLOG_LINES) {
        // Retain the newest context when a long modal cannot safely flush.
        logHead=(logHead+1)%NAVLOG_LINES; --logCount; ++logDropped;
    }
    const int slot=(logHead+logCount)%NAVLOG_LINES;
    logVb[slot]=vblankCount; logTick[slot]=navTicks(); logSeq[slot]=logSequence;
	va_list ap;
	va_start(ap, fmt);
	const int n = vsnprintf(logLine[slot], NAVLOG_LEN - 2, fmt, ap);
	va_end(ap);
	if (n < 0 || n >= NAVLOG_LEN - 2) ++logTruncated;
	int len = (n < 0 || n >= NAVLOG_LEN - 2) ? NAVLOG_LEN - 3 : n;
	logLine[slot][len] = '\r';
	logLine[slot][len + 1] = '\n';
	logLine[slot][len + 2] = 0;
	logCount++;
}

const char *catDir() { return sys().isRunFromSD() ? NAVCAT_DIR_SD : NAVCAT_DIR_FC; }

// --- folder key ----------------------------------------------------------
// sanitise(last component) + '_' + 8 hex of FNV-1a over the path from the first
// '/' onward, lowercased. Both sides compute the same string from the same
// bytes; see ds/tools/build_catalogue.py.
void folderKeyOf(char *cwd, char *out, u32 outLen) {   // cwd: a whole path, changed in place
	out[0] = 0;

	// Strip the device prefix ("sd:", "fat:") and any trailing slash.
	char *slash = strchr(cwd, '/');
	if (!slash) return;
	u32 n = strlen(slash);
	while (n > 1 && slash[n - 1] == '/') slash[--n] = 0;

	// Lowercase in place for the hash.
	for (u32 i = 0; i < n; i++)
		if (slash[i] >= 'A' && slash[i] <= 'Z') slash[i] = (char)(slash[i] + 32);
	const u32 h = navFnv1a(slash, n);

	const char *last = strrchr(slash, '/');
	last = last ? last + 1 : slash;

	u32 w = 0;
	for (u32 i = 0; last[i] && w < 40 && w + 10 < outLen; i++) {
		const char c = last[i];
		out[w++] = ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) ? c : '_';
	}
	snprintf(out + w, outLen - w, "_%08lx", (unsigned long)h);
}
void buildFolderKey(char *out, u32 outLen) {
	char cwd[PATH_MAX];
	out[0] = 0;
	if (getcwd(cwd, sizeof(cwd))) folderKeyOf(cwd, out, outLen);
}

#ifndef HOME_GUEST
// The .idx of the folder the row rests on, read before A asks for it: at the press it took two to four refreshes in which nothing
// upstairs moved. A piece a call. What is wrong with it is found where it is opened; one that is larger than Most is read there.
struct IndexAhead {
	static constexpr u32 Most = 64 * 1024, Piece = 8 * 1024;
	char key[64] = {0};
	std::unique_ptr<u8[]> bytes;
	u32 room = 0, size = 0, got = 0;
	int file = -1, pool = 0;
	enum { Idle, Opens, Reads, Checks, Pools, First, Whole, Given } state = Idle;   // Given: not to be had, or not wanted: the press reads as ever
	void closes() { if (file >= 0) close(file); file = -1; }
	void drop() { closes(); key[0] = 0; state = Idle; }
	void rests() { drop(); bytes.reset(); room = 0; }   // the row stands on a game: its memory is for the case and the manual
	bool gives() { closes(); state = Given; return true; }
	bool step(const char *which, const char *folder, std::string (*rests)(const char *)) {
		if (strcmp(key, which)) { drop(); snprintf(key, sizeof(key), "%s", which); state = Opens; pool = 0; size = got = 0; }
		if (state == Opens && openMemoFind(key) && openMemoFind(key)->state == OpenMemoMiss) state = Given;
		if (state == Idle || state >= Whole) return false;
		char path[320];
		if (state == Opens) {
			snprintf(path, sizeof(path), "%s/%s.idx", catDir(), key);
			struct stat st;
			if ((file = open(path, O_RDONLY)) < 0) { if (errno == ENOENT) openMemoSlot(key)->state = OpenMemoMiss; return gives(); }
			if (fstat(file, &st) != 0 || st.st_size <= NAVCAT_HDR_BYTES || (u32)st.st_size > std::min(Most, idxBufBytes)) return gives();
			size = st.st_size;
			if (room < size) {   // for the largest at once: grown folder by folder it left holes
				bytes.reset(); room = std::min(Most, idxBufBytes);
				bytes.reset(new (std::nothrow) u8[room]);
				if (!bytes) { room = 0; return gives(); }
			}
			state = Reads;
			return true;
		}
		if (state == Reads) {
			const int want = std::min(Piece, size - got);
			if (read(file, bytes.get() + got, want) != want) return gives();
			if ((got += want) < size) return true;
			closes(); state = Checks;
			return true;
		}
		const NavCatHeader *const h = (const NavCatHeader *)bytes.get();
		if (!NavCatalogueFormat::headerSane(h, size)) return gives();
		if (state == Checks) {   // its sum, of every byte: known before the press
			if (NavCatalogueFormat::crc32(bytes.get() + 48, size - 48) != h->crc32) return gives();
			state = Pools;
			return true;
		}
		// The game on which the row will rest: what the card has on record of it, or it is judged while the folder opens. The first
		// one in here is often another: the row has its own order, and its place from the last visit.
		if (state == First) {
			state = Whole;
			const NavCatEntry *const e = (const NavCatEntry *)(bytes.get() + h->tableOffset);
			const std::string name = rests ? rests(folder) : std::string();   // (Home asks without one)
			for (int i = 0; i < h->entryCount; ++i)
				if (!(e[i].flags & NAVCAT_E_ISDIR) && NavCatalogueFormat::entrySane(bytes.get(), &e[i], h)
				    && (name.empty() || name == (const char *)bytes.get() + e[i].nameOffset)) return !e[i].bnrRomType && navGameAhead(e[i].gameTid, e[i].headerCRC);
			return false;
		}
		// The sizes of its three pools, which the first visit asks for one by one.
		static const char *const ext[3] = {"art", "f0", "pr"};
		static u32 measured[3];
		if (OpenMemo *const m = openMemoFind(key); m && m->state == OpenMemoPools) { state = First; return true; }
		const u32 want[3] = {h->artBytes, h->f0Bytes, h->primeBytes};
		measured[pool] = 0;
		if (want[pool]) {
			struct stat st;
			snprintf(path, sizeof(path), "%s/%s.%s", catDir(), key, ext[pool]);
			if (stat(path, &st) == 0 && st.st_size > 0) measured[pool] = st.st_size;
		}
		if (++pool < 3) return true;
		OpenMemo *const m = openMemoSlot(key);
		m->state = OpenMemoPools;
		for (int i = 0; i < 3; i++) m->pool[i] = measured[i];
		state = First;
		return true;
	}
	const u8 *take(const char *which) const { return state >= Pools && state <= Whole && !strcmp(key, which) ? bytes.get() : nullptr; }
	// Into the place of the catalogue in use, whose memory is the next one's: changed over where both are of one size, else copied.
	bool into(const char *which, u8 *&to, u32 toBytes) {
		const u8 *const read = take(which);
		if (!read) return false;
		if (room == toBytes) { u8 *const was = to; to = bytes.release(); bytes.reset(was); drop(); }
		else memcpy(to, read, size);
		return true;
	}
} indexAhead;
#endif

// --- v1.hdr --------------------------------------------------------------
u32 hdrValue(const char *line, const char *key, int base) {
	const char *p = strstr(line, key);
	if (!p) return 0;
	p += strlen(key);
	return (u32)strtoul(p, NULL, base);
}

void readCatHdr() {
	char path[256];
	snprintf(path, sizeof(path), "%s/%s", catDir(), NAVCAT_HDR_NAME);
	FILE *f = fopen(path, "rb");
	if (!f) {
		navLog("nav: no catalogue (%s)", path);
		return;
	}
	char line[256] = {0};
	const size_t got = fread(line, 1, sizeof(line) - 1, f);
	fclose(f);
	line[got] = 0;
	if (strncmp(line, "TWLCAT1", 7) != 0) {
		navLog("nav: cat reject v1.hdr bad stamp");
		return;
	}
	hdrMaxIdx = hdrValue(line, "maxidx=", 10);
	hdrArtRec = hdrValue(line, "artrec=", 10);
	hdrMaxF0 = hdrValue(line, "maxf0=", 10);
	const u32 stride = hdrValue(line, "stride=", 10);

	if (hdrMaxIdx < NAVCAT_HDR_BYTES || hdrMaxIdx > 4u * 1024 * 1024 || stride != NAVCAT_ENTRY_BYTES
	    || (hdrArtRec != NAVCAT_ART_FIELD_BYTES && hdrArtRec != 2 * NAVCAT_ART_FIELD_BYTES)) {
		navLog("nav: cat reject v1.hdr maxidx %lu stride %lu artrec %lu", (unsigned long)hdrMaxIdx,
		       (unsigned long)stride, (unsigned long)hdrArtRec);
		return;
	}
	haveHdr = true;
}

// --- the names in icons/ --------------------------------------------------
// The catalogue records, per entry, that no custom icon existed when it was
// generated, so the two access() calls getGameInfo() makes in icons/ can be
// skipped. What is there NOW is read once at boot, by name: an entry whose
// name has turned up since goes back to the stock path, and only that entry.
// (v1.hdr's iconsstamp= was one sum over all names: a single new picture put
// all 232 games of a full card back on the stock path.)
void readIconNames() {
	char path[256];
	snprintf(path, sizeof(path), "%s:/_nds/TWiLightMenu/icons", sys().isRunFromSD() ? "sd" : "fat");
	iconNames.forget();
	errno = 0;
	DIR *d = opendir(path);
	if (!d && errno != ENOENT) return;
	iconNames.begin();
	if (!d) return;   // a card without the folder: no game has a picture of its own there
	struct dirent *e;
	while ((e = readdir(d)) != NULL)
		if (e->d_name[0] != '.') iconNames.add(e->d_name);
	closedir(d);
}

u32 navTierBytes(int t, u32 idxBytes, u32 artRec);

} // namespace

// Slot counts per tier, exactly as ds/tools/nav_ring_model.py models them.
// extern because a const at namespace scope has internal linkage in C++ and
// navRing.cpp allocates against these.
#ifdef HOME_GUEST_HW
// Home inside a game has 3.25 MB in all, and what a long visit asks for on top of the store - a case open in the
// hands, a clip, its sound - is served from the rest: the store never grows past the nearest entries (see the
// console's visit of 2026-12-21 that ended for want of memory). Nine covers are the +-4 of T1.
constexpr int MostTier = 1;
extern const int navTierArtSlots[4] = {7, 9, 21, 120};
#else
constexpr int MostTier = 3;
// 96: the ring looks 20 covers to each side. 120 left 235 KB of a DSi's memory for everything that comes later, in pieces,
// and a page drawn ahead (navSheetText.h) found no room.
extern const int navTierArtSlots[4] = {7, 11, 21, 96};
#endif
#ifndef HOME_GUEST
// What stays beside the covers' store on a DSi (navInit). A symbol of its own: the build's memory check reads it from the image
// (tools/cold-pages/check-memory-budget.py, menu_room).
extern const u32 navMenuReserveBytes __attribute__((used)) = (1600u + 64u + 256u) * 1024u;   // 256: the clips' first sounds, which nobody asked for, had them in the store; they stay free, not four covers more
#endif
extern const int navTierF0Slots[4] = {2, 3, 5, 8};

namespace {
u32 navTierBytes(int t, u32 idxBytes, u32 artRec) {
	if (t < 0 || t > 3) return 0;
	return idxBytes + (u32)navTierArtSlots[t] * artRec + (u32)navTierF0Slots[t] * NAVCAT_F0_SLOT_BYTES
	       + NAVCAT_F0_PACK_MAX + 4;
}
} // namespace

// ---------------------------------------------------------------------------
// Boot
// ---------------------------------------------------------------------------

bool navThemeFits(const ThemeConfig &theme) {
	const int bandY0 = (192 - NAVCAT_ART_H) / 2;
	const int bandY1 = bandY0 + NAVCAT_ART_H;
	const int fontH = 16;   // dateTimeFont height, comfortably over-stated
	for (const int y : {theme.dateRenderY(), theme.timeRenderY()}) if (y + fontH > bandY0 && y < bandY1) return false;
	return true;
}

void navInit(void) {
	if (inited) return;
	inited = true;
	for (int i = 0; i < NAVCAT_MAX_ENTRIES; i++) entryMap[i] = -1;

	navTraceInit();
	navInputAttachKeyTrace();

	if (!ms().navCatalogue || ms().theme != TWLSettings::EThemeDSi || ms().macroMode) {
		navLog("nav: catalogue off (NAV_CATALOGUE %d theme %d macro %d)", ms().navCatalogue, ms().theme,
		       ms().macroMode ? 1 : 0);
		return;
	}
	// SHOW_BOX_ART = 2 preloads a 1.76MB box-art cache of its own
	// (ThemeTextures.cpp:1891). Allocating both is what the heap cannot take, so
	// the catalogue refuses rather than fighting it.
#ifndef HOME_GUEST   // (Home has no such cache)
	if (ms().showBoxArt == 2) {
		navLog("nav: catalogue off, SHOW_BOX_ART = 2 owns the art cache");
		return;
	}
#endif

	// The heap ceiling is set by the LOADER, not the linker:
	// ds_arm9_crt0.o does fake_heap_end = r8 - 0xC000 with r8 inherited, and
	// universal/arm9/ds_arm9_twlm.mem's 0x02380000 is a red herring. Measure it.
	heapStartAddr = (u32)(uintptr_t)sbrk(0);
	heapEndAddr = (u32)(uintptr_t)fake_heap_end;
	freeHeap = (heapEndAddr > heapStartAddr) ? (heapEndAddr - heapStartAddr) : 0;

	readCatHdr();
	if (!haveHdr) {
		navTraceHeapProbe(heapStartAddr, heapEndAddr, freeHeap, NavTierOff, "no catalogue on the card");
		readIconNames();   // one look at the folder instead of two for every tile
		return;
	}

	// The band commit is only safe because the top-screen furniture that writes
	// VRAM directly rather than the shadow buffer - the clock and the date -
	// sits outside the art rect. That is a property of the THEME's ini, not of
	// the code: DateRenderY and TimeRenderY are both getInt() overridable. A
	// theme that moves them into rows 38..152 would have every cursor step
	// stamp a stale clock over the live one, so the catalogue stands down
	// instead, and says why.
	{
		if (!navThemeFits(tc())) {
			navLog("nav: catalogue off, the theme draws the clock at y %d or %d inside the art band", tc().dateRenderY(), tc().timeRenderY());
			navTraceHeapProbe(heapStartAddr, heapEndAddr, freeHeap, NavTierOff,
			                  "the theme's clock sits inside the art band");
			return;   // before anything has been allocated
		}
	}

	// The preview's own 482KB (gamePreview.cpp:1069-1072, :543, :548) is not
	// allocated yet at this point, so reserve it plus headroom before sizing.
#if defined(HOME_GUEST) && defined(NAV_AHEAD)
	const u32 reserve = 792u * 1024u;   // and what Home draws ahead of a press
#else
	// Beside the preview: the open case, the manual, the pages drawn ahead of a press and the faces they keep. With 600 KB a
	// heavy theme (Hollow Knight) stood at 22 KB in one piece, and then the menu ended for want of 80 (25 December). From the
	// row to the tightest place, a case opened the second time, it takes 620 KB: 1,200 left Yoshi 98 KB in one piece.
	// 1,600 left Relaxing Space 230 at a manual's second visit, 45 of them by luck: a store of whole covers leaves up to 57 KB
	// more than was asked for, by the theme's size. So 64 on top. The folder's room is not in it: that is taken before (navObjectPrepare()).
	const u32 reserve = isDSiMode() ? navMenuReserveBytes : 600u * 1024u;
#endif
	const u32 avail = (freeHeap > reserve) ? (freeHeap - reserve) : 0;

	tier = NavTierOff;
	int artSlots = 0;   // 0: the tier's own count
#ifdef HOME_GUEST
	// The guest's heap is a list of pieces, and a block comes whole from one
	// piece (hgHeap.c): "free" above is their sum and says nothing about one
	// block. So a count fits only when its blocks, asked in the order below
	// (the order navRingAlloc asks), would all be served, and the reserve is
	// still obtainable afterwards. Asking and failing is not a test: a block
	// that starts a higher piece loses the rest of the piece below for good.
	u32 planLeft = 0;
	for (int t = MostTier; t >= 0; t--) {
		const uint32_t plan[4] = {hdrMaxIdx, (u32)navTierArtSlots[t] * navRingArtSlotBytes(hdrArtRec),
		                          (u32)navTierF0Slots[t] * NAVCAT_F0_SLOT_BYTES,
		                          NAVCAT_F0_PACK_MAX + 4096u};
		uint32_t left = 0;
		if (navTierBytes(t, hdrMaxIdx, navRingArtSlotBytes(hdrArtRec)) <= avail && hgHeapPlanFits(plan, 4, &left) && left >= reserve) {
			tier = t; planLeft = left; break;
		}
	}
	navLog("nav: pieces: %lu obtainable after the pools", (unsigned long)planLeft);
#else
	for (int t = MostTier; t >= 0; t--) {
		const u32 one = navRingArtSlotBytes(hdrArtRec), all = navTierBytes(t, hdrMaxIdx, one);
		if (all <= avail) { tier = t; break; }
		// The largest store gives up covers one by one before it falls to a fifth of them. 64: 20 to each side, and not
		// one less than the manual's reader needs: its whole loan is 57 covers (gameCover.cpp, ArtworkLoan), and seven always stay.
		const u32 less = (all - avail + one - 1) / one;
		if (t == MostTier && navTierArtSlots[t] - 64 >= int(less)) { tier = t; artSlots = navTierArtSlots[t] - int(less); break; }
	}
#endif

	char why[80];
	if (tier == NavTierOff) {
		snprintf(why, sizeof(why), "free %lu - reserve %lu is under T0's %lu", (unsigned long)freeHeap,
		         (unsigned long)reserve, (unsigned long)navTierBytes(0, hdrMaxIdx, navRingArtSlotBytes(hdrArtRec)));
	} else {
		snprintf(why, sizeof(why), "%lu of %lu usable bytes", (unsigned long)navTierBytes(tier, hdrMaxIdx, navRingArtSlotBytes(hdrArtRec)),
		         (unsigned long)avail);
	}
	navTraceHeapProbe(heapStartAddr, heapEndAddr, freeHeap, tier, why);
	navLog("nav: tier T%d, free heap %lu, idx %lu, art slots %d, f0 %d", tier, (unsigned long)freeHeap,
	       (unsigned long)hdrMaxIdx, artSlots ? artSlots : tier >= 0 ? navTierArtSlots[tier] : 0, tier >= 0 ? navTierF0Slots[tier] : 0);
	if (tier == NavTierOff) return;

	idxBuf = new (std::nothrow) u8[hdrMaxIdx];
	if (!idxBuf) {
		navLog("nav: catalogue off, could not hold a %lu byte index", (unsigned long)hdrMaxIdx);
		tier = NavTierOff;
		return;
	}
	idxBufBytes = hdrMaxIdx;

	// One allocation per pool, once, never freed - the pattern
	// gamePreview.cpp:1068-1072 already uses, and for the same reason: no churn
	// as the cursor moves. A failure drops one tier and retries; a failure at T0
	// disables the whole feature and says so. Never a half-enabled feature.
	while (tier >= 0 && !navRingAlloc(tier, hdrArtRec, artSlots)) {
		navLog("nav: tier T%d would not allocate, dropping", tier);
		tier--; artSlots = 0;
	}
	if (tier < 0) {
		navLog("nav: catalogue off, no tier fits the heap that is actually free");
		delete[] idxBuf;
		idxBuf = NULL;
		idxBufBytes = 0;
		tier = NavTierOff;
		return;
	}
	enabled = true;

	readIconNames();
	navLog("nav: icons/ holds %u names", (unsigned)iconNames.count());

	// The trace's card probe (292 KiB of timed reads and a miss in the flat box-art folder) measures the card
	// once at boot. A visit over a held game is no boot: there it was 31 % of all card sectors read before the
	// first picture (emulator run v33: about 870 of 2,813), with the trace switched on in the settings.
#ifndef HOME_GUEST
	navTraceCardProbe();
#endif
}

#ifndef HOME_GUEST
namespace {
u32 usedBeside = 0;   // in use beside the store when the change began
bool changing = false;
u32 onePiece = 0;           // the largest free piece the menu has had beside a theme
void *laidAside = nullptr;  // that much, while a theme is loaded
extern "C" void *__real__malloc_r(struct _reent *, size_t);   // not counted when refused (navNoMemory.cpp): these are only tries
u32 besideStore() { return mallinfo().uordblks - navRingArtBytes(); }
}

bool navStoreBegin(u32 leaving) {
	if (!enabled) return true;
	if (navRingArtLent()) return false;
	changing = true;
	usedBeside = besideStore() - leaving;
	// The case, a manual and the clips each want one large piece: what a start leaves them is there again after a change.
	const NavFree there = navRingFreePieces();
	onePiece = std::min<u32>(std::max({onePiece, there.behindStore, there.elsewhere}), 1024 * 1024);
	return true;
}

bool navStoreGivesWay(void) {
	void *const p = laidAside;
	laidAside = nullptr;
	free(p);
	return p;
}

void navStoreFit(const u32 *pieces, int count) {
	if (!changing) return;
	// 255: as it stands. The large piece is laid aside while the theme settles, so that nothing of it comes to lie in there; for
	// that the store goes down to 64 (the window of 20 to each side, and the manual's loan), for the theme itself to 7.
	static const struct { u8 covers; bool aside; } steps[] = {{255, true}, {96, true}, {88, true}, {80, true}, {72, true}, {64, true},
	                                                          {64, false}, {48, false}, {32, false}, {16, false}, {7, false}};
	for (const auto &s : steps) {
		if (s.covers < navRingArtBytes() / navRingArtSlotBytes(hdrArtRec)) navRingArtResize(s.covers);
		if (s.aside && !(laidAside = __real__malloc_r(_REENT, onePiece))) continue;
		void *held[16];
		int n = 0;
		while (n < count && n < 16 && (held[n] = __real__malloc_r(_REENT, pieces[n] + 64))) ++n;
		const bool fits = n == count || n == 16;
		while (n) free(held[--n]);
		if (fits) return;
		navStoreGivesWay();
	}
}

void navStoreBack(u32 leaving) {
	if (!changing) return;
	changing = false;
	navStoreGivesWay();
	// `freeHeap` is what this start had above everything before its pools. What the new theme takes more, or less, comes off it:
	// so the sum below is the one of a start with this theme, and there and back is the old number again.
	freeHeap -= besideStore() - leaving - usedBeside;
	if (!leaving) navStoreGrow();
}

static bool owes = false;
bool navStoreLends(void) {
	if (!enabled || changing || navRingArtLent() || navRingArtBytes() / navRingArtSlotBytes(hdrArtRec) <= 64) return false;
	owes = navRingArtResize(64) == 64;     // the window of 20 to each side, and the manual's loan
	return owes;
}
bool navStoreOwes(void) { return owes && !navRingArtLent(); }

void navStoreGrow(void) {
	if (!enabled || navRingArtLent()) return;
	owes = false;
	const u32 reserve = isDSiMode() ? navMenuReserveBytes : 600u * 1024u, one = navRingArtSlotBytes(hdrArtRec);
	int covers = navTierArtSlots[tier];
	if (tier == MostTier) {
		const u32 avail = freeHeap > reserve && freeHeap < 0x80000000u ? freeHeap - reserve : 0, all = navTierBytes(tier, hdrMaxIdx, one);
		const int less = all > avail ? int((all - avail + one - 1) / one) : 0;
		covers = covers - 64 >= less ? covers - less : navTierArtSlots[MostTier - 1];
	}
	const NavFree there = navRingFreePieces();
	const int now = navRingArtBytes() / one;
	if (covers > now && there.elsewhere < onePiece) covers = std::min<int>(covers, now + (there.behindStore > onePiece ? (there.behindStore - onePiece) / one : 0));
	covers = navRingArtResize(covers);
	navLog("nav: another theme: %d covers, free as at a start %lu", covers, (unsigned long)freeHeap);
}
#endif

bool navEnabled(void) { return enabled; }
int navTier(void) { return tier; }
u32 navFreeHeap(void) { return freeHeap; }

// ---------------------------------------------------------------------------
// Opening a folder
// ---------------------------------------------------------------------------

void navCloseFolder(void) {
	// Slots are keyed by live listing index, which means something else in a
	// different folder. Everything goes.
	navRingDropAll();
	collectionKeys.clear();
	// cachedTitle[] points straight INTO idxBuf - that is the whole point, no
	// copy - and navOpenFolder refills idxBuf in place. Every one of those
	// pointers is about to mean something else, so drop them here rather than
	// letting titleUpdate walk a title that has been overwritten.
	for (int i = 0; i <= 40; i++) navSetCachedTitle(i, NULL);
	lastSwapIdx = -1;
	folderOpen = false;
	cat = NULL;
	catEntries = NULL;
	liveCount = usableCount = folderCount = staleCount = 0;
	for (int i = 0; i < NAVCAT_MAX_ENTRIES; i++) {
		entryMap[i] = -1;
		entryFolderNoIcon[i] = false;
	}
}

namespace {

const char *entryName(const NavCatEntry *e) { return (const char *)(idxBuf + e->nameOffset); }

} // namespace

bool navIndexAhead(const char *folder, std::string (*rests)(const char *folder)) {
#ifndef HOME_GUEST
	char path[PATH_MAX], key[64];
	if (!enabled || strlen(folder) >= sizeof(path)) return false;
	strcpy(path, folder);
	folderKeyOf(path, key, sizeof(key));
	return key[0] && indexAhead.step(key, folder, rests);
#else
	return false;
#endif
}

bool navIndexAheadHas(const char *folder, const char *name, u32 size) {
#ifndef HOME_GUEST
	char path[PATH_MAX], key[64];
	if (!enabled || strlen(folder) >= sizeof(path)) return false;
	strcpy(path, folder);
	folderKeyOf(path, key, sizeof(key));
	const u8 *const read = key[0] ? indexAhead.take(key) : nullptr;
	if (!read) return false;
	const NavCatHeader *const h = (const NavCatHeader *)read;
	const NavCatEntry *const e = (const NavCatEntry *)(read + h->tableOffset);
	const u32 hash = navFnv1aStr(name);
	for (int i = 0; i < h->entryCount; ++i)
		if (e[i].nameHash == hash && e[i].sizeLo == size && !(e[i].flags & NAVCAT_E_ISDIR)) return NavCatalogueFormat::entrySane(read, &e[i], h);
#endif
	return false;
}

void navIndexAheadRests() {
#ifndef HOME_GUEST
	indexAhead.rests();
#endif
}

bool navOpenFolder(const DirEntryView *entries, int count) {
	navCloseFolder();
	if (!enabled || !entries || !navCatalogueCountSupported(count)) return false;
	liveCount = count;

	navSpanBegin(NavSpanCatOpen);

	buildFolderKey(folderKey, sizeof(folderKey));
	char path[320];
	snprintf(path, sizeof(path), "%s/%s.idx", catDir(), folderKey);

	OpenMemo *memo = openMemoFind(folderKey);
	if (memo && memo->state == OpenMemoMiss) {
		++openMemoHits;
		navLog("nav: cat miss %s (remembered)", folderKey);
		navSpanEnd(NavSpanCatOpen);
		return false;
	}
	long fileBytes;
	bool checked = false;   // its sum has been worked out where it was read
#ifndef HOME_GUEST
	if (indexAhead.into(folderKey, idxBuf, idxBufBytes)) { fileBytes = indexAhead.size; checked = true; }
	else
#endif
	{
	FILE *f = fopen(path, "rb");
	if (!f) {
		openMemoSlot(folderKey)->state = OpenMemoMiss;
		navLog("nav: cat miss %s", folderKey);
		navSpanEnd(NavSpanCatOpen);
		return false;
	}
	fseek(f, 0, SEEK_END);
	fileBytes = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (fileBytes <= NAVCAT_HDR_BYTES || (u32)fileBytes > idxBufBytes) {
		navLog("nav: cat reject %s size %ld (buffer %lu)", folderKey, fileBytes, (unsigned long)idxBufBytes);
		fclose(f);
		navSpanEnd(NavSpanCatOpen);
		return false;
	}
	if (fread(idxBuf, 1, (size_t)fileBytes, f) != (size_t)fileBytes) {
		navLog("nav: cat reject %s short read", folderKey);
		fclose(f);
		navSpanEnd(NavSpanCatOpen);
		return false;
	}
	fclose(f);
	}

	const NavCatHeader *h = (const NavCatHeader *)idxBuf;
	if (!NavCatalogueFormat::headerSane(h, (u32)fileBytes)) {
		navLog("nav: cat reject %s header", folderKey);
		navSpanEnd(NavSpanCatOpen);
		return false;
	}
	const u32 crc = checked ? h->crc32 : NavCatalogueFormat::crc32(idxBuf + 48, (u32)fileBytes - 48);
	if (crc != h->crc32) {
		navLog("nav: cat reject %s crc %08lx want %08lx", folderKey, (unsigned long)crc, (unsigned long)h->crc32);
		navSpanEnd(NavSpanCatOpen);
		return false;
	}

	// The ring's art slots were sized from v1.hdr's artrec. A folder claiming a
	// different record size would have every job read a slot's worth of bytes
	// from a differently-strided pool - field B would be the NEXT entry's field
	// A, and the top screen would dither between two different covers.
	if (h->artRecordBytes != hdrArtRec) {
		navLog("nav: cat reject %s artrec %lu, v1.hdr says %lu", folderKey,
		       (unsigned long)h->artRecordBytes, (unsigned long)hdrArtRec);
		navSpanEnd(NavSpanCatOpen);
		return false;
	}

	cat = h;
	catEntries = (const NavCatEntry *)(idxBuf + h->tableOffset);

	// The directory stamp, over (name, size) of every live entry in listing
	// order. The FAT write timestamp is deliberately NOT in it - see the note in
	// ds/twilight_engineering.md; it is carried per entry and only counted.
	u32 stamp = 2166136261u;
	for (int i = 0; i < count; i++) {
		const char *n = entries[i].name ? entries[i].name : "";
		for (const char *p = n; *p; p++) { stamp ^= (u8)*p; stamp *= 16777619u; }
		stamp ^= 0; stamp *= 16777619u;
		const u32 sz = entries[i].fileSize;
		for (int b = 0; b < 4; b++) { stamp ^= (u8)(sz >> (b * 8)); stamp *= 16777619u; }
	}

	usableCount = staleCount = 0;
	u32 mtimeAgree = 0;
	// Why each entry was refused. Run 16 could not grade the catalogue path because
	// "stale 45 of 45" says the count and not the cause, and the six candidate gates below
	// are not distinguishable from the outside. One u16 each, printed with the open line.
	enum { WhyDotDot, WhyNoMatch, WhyInsane, WhySize, WhyDirFlag, WhyName, WhyIsDir, WhyIcon, WhyCount };
	u16 why[WhyCount] = {0};
	// A wildcard for the record's FAT timestamp, for emulator rigs only: melonDS's
	// folder-sync restamps every file with the image build time, so mtime can never agree
	// there. NOTHING else is relaxed - name hash, size, directory flag, strcmp, entrySane
	// and both CRCs are checked exactly as they always are - because mtime is the only
	// field the rig falsifies. Default 0; see ds/twilight_engineering.md for why the
	// shipped cards keep it that way.
	const bool ignoreMtime = (ms().navIgnoreMtime != 0);
	if (ignoreMtime) navLog("nav: mtime ignored (rig)");
	const bool inOrder = (stamp == h->dirStamp) && (h->entryCount == (u16)count);

	for (int i = 0; i < count; i++) {
		entryMap[i] = -1;
		const char *n = entries[i].name ? entries[i].name : "";
		if (!n[0] || (n[0] == '.' && n[1] == '.' && !n[2])) { why[WhyDotDot]++; staleCount++; continue; }
		const u32 nh = navFnv1aStr(n);

		int hit = -1;
		if (inOrder && i < (int)h->entryCount && catEntries[i].nameHash == nh) {
			hit = i;
		} else {
			for (int k = 0; k < (int)h->entryCount; k++) {
				if (catEntries[k].nameHash != nh) continue;
				if (catEntries[k].sizeLo != entries[i].fileSize) continue;
				hit = k;
				break;
			}
		}
		if (hit < 0) { why[WhyNoMatch]++; staleCount++; continue; }

		const NavCatEntry *e = &catEntries[hit];
		// Every one of these is a reason to fall back for THIS entry only.
		if (!NavCatalogueFormat::entrySane(idxBuf, e, h)) { why[WhyInsane]++; staleCount++; continue; }
		if (e->sizeLo != entries[i].fileSize) { why[WhySize]++; staleCount++; continue; }
		if (((e->flags & NAVCAT_E_ISDIR) != 0) != entries[i].isDirectory) { why[WhyDirFlag]++; staleCount++; continue; }
		// The hash agreeing is not the name agreeing, and the pool is only
		// trusted as far as a NUL inside it.
		const char *cn = entryName(e);
		const u32 room = h->iconPoolOffset - e->nameOffset;
		if (strnlen(cn, room) >= room || strcmp(cn, n) != 0) { why[WhyName]++; staleCount++; continue; }
		// Folders. Nothing of a folder's is ever read out of its record: the
		// folder art is the theme's, and a folder with a custom icon keeps the
		// stock path, which is the only case with a PNG quantiser in it. What
		// the record CAN vouch for is the negative the stock path spends two
		// access() probes in icons/ establishing - no <name>.bin, no
		// <name>.png - under the same check of the names there now the ROM
		// records' custom-icon claim uses. That is recorded apart from entryMap so no
		// reader of a ROM record ever sees a folder. (A folder's record may
		// even carry an ICON_STATIC block - E_FOLDERPREVIEW, the FIRST game's
		// icon for the folder tile - which is exactly why its icon is never
		// taken from here.)
		if (entries[i].isDirectory) {
			if (iconNames.mayHave(n) || (e->flags & (NAVCAT_E_CUSTOMICON_BIN | NAVCAT_E_CUSTOMICON_PNG))) {
				why[WhyIsDir]++;
				staleCount++;
				continue;
			}
			if (ignoreMtime || e->mtime == entries[i].fatTime) mtimeAgree++;
			entryFolderNoIcon[i] = true;
			folderCount++;
			continue;
		}
		// A custom icon means the stock path, whether it was there at
		// generation or has turned up since.
		if (iconNames.mayHave(n) || (e->flags & (NAVCAT_E_CUSTOMICON_BIN | NAVCAT_E_CUSTOMICON_PNG))) {
			why[WhyIcon]++;
			staleCount++;
			continue;
		}
		if (ignoreMtime || e->mtime == entries[i].fatTime) mtimeAgree++;

		entryMap[i] = (short)hit;
		usableCount++;
	}

	// The pools carry no checksum of their own, and every bound in entrySane()
	// is checked against the HEADER's byte counts rather than the files'. One
	// stat each is enough to catch a truncated or half-copied pool, and the
	// answer is to drop that POOL - the other keeps working and every entry
	// falls back for that one asset only.
	bool poolsKnownNote = false;
	{
		static const char *ext[2] = {"art", "f0"};   // the clips' first sounds (.pr) are not read
		const u32 want[2] = {h->artBytes, h->f0Bytes};
		// The measured sizes, from this run's earlier open of the same folder
		// when there was one. Only the answer is reused, never the verdict: the
		// comparison against this .idx's own byte counts runs every time.
		OpenMemo *pools = openMemoFind(folderKey);
		const bool poolsKnown = pools && pools->state == OpenMemoPools;
		if (poolsKnown) ++openMemoHits;
		poolsKnownNote = poolsKnown && (want[0] || want[1]);
		u32 measured[3] = {0, 0, 0};
		for (int i = 0; i < 2; i++) {
			if (!want[i]) { navRingDisablePool(i); continue; }
			u32 real = 0;
			if (poolsKnown) {
				real = pools->pool[i];
			} else {
				char pp[320];
				snprintf(pp, sizeof(pp), "%s/%s.%s", catDir(), folderKey, ext[i]);
				FILE *pf = fopen(pp, "rb");
				if (pf) {
					fseek(pf, 0, SEEK_END);
					const long n = ftell(pf);
					fclose(pf);
					if (n > 0) real = (u32)n;
				}
			}
			measured[i] = real;
			if (real != want[i]) {
				navRingDisablePool(i);
				navLog("nav: cat %s .%s is %lu bytes, index says %lu; that pool is off",
				       folderKey, ext[i], (unsigned long)real, (unsigned long)want[i]);
			}
		}
		if (!poolsKnown) {
			OpenMemo *m = openMemoSlot(folderKey);
			m->state = OpenMemoPools;
			for (int i = 0; i < 3; i++) m->pool[i] = measured[i];
		}
	}

	folderOpen = true;
	navSpanEnd(NavSpanCatOpen);
	// ok counts what the catalogue now answers for - ROM records it serves and
	// folders whose icon it knows is absent - so ok + stale is still the count.
	navLog("nav: cat %s %s ok %d stale %d of %d (mtime agree %lu%s, folders %d%s)", folderKey,
	       inOrder ? "in order" : "partial", usableCount + folderCount, staleCount, count,
	       (unsigned long)mtimeAgree, ignoreMtime ? ", ignored" : "", folderCount,
	       poolsKnownNote ? ", pools remembered" : "");
	// isdir now counts only folders that HAVE a custom icon file: those keep the stock path, which is where the
	// PNG quantiser lives. Any OTHER non-zero column is the answer to why an entry was
	// refused.
	if (staleCount)
		navLog("nav:   stale why: dotdot %u nomatch %u insane %u size %u dirflag %u name %u isdir %u icon %u",
		       (unsigned)why[WhyDotDot], (unsigned)why[WhyNoMatch], (unsigned)why[WhyInsane],
		       (unsigned)why[WhySize], (unsigned)why[WhyDirFlag], (unsigned)why[WhyName],
		       (unsigned)why[WhyIsDir], (unsigned)why[WhyIcon]);
	return usableCount > 0;
}

bool navOpenCollection(const char *const *paths, const DirEntryView *entries, int count) {
	if (!enabled || count <= 0 || count > NavRecent::Limit) { navCloseFolder(); return false; }
	// Cache only this bounded row. Switching back to it never reopens twenty
	// ROMs or indexes. A changed path/size list invalidates the snapshot.
	static std::string cachedIdentity;
	static std::vector<u8> cached;
	static std::vector<std::string> cachedKeys;
	static std::vector<short> cachedMap;
	std::string identity;
	for (int i = 0; i < count; ++i) {
		identity += paths[i]; identity += '\0';
		identity += std::to_string(entries[i].fileSize); identity += '\0';
		identity += std::to_string(entries[i].fatTime); identity += '\0';
	}
#if QUICK_SWAP && defined(HOME_GUEST)
	// The same games in another order (one went on to another of those that wait): nothing of them is new, only their places are.
	static std::vector<std::string> cachedEach;
	std::vector<std::string> each(count);
	for (int i = 0; i < count; ++i) each[i] = paths[i] + std::string(1, '\0') + std::to_string(entries[i].fileSize) + ' ' + std::to_string(entries[i].fatTime);
	if (!cached.empty() && identity != cachedIdentity && cachedEach.size() == each.size()) {
		std::vector<std::string> keys(count);
		std::vector<short> map(count, -1);
		bool all = true;
		for (int i = 0; all && i < count; ++i) {
			const auto was = std::find(cachedEach.begin(), cachedEach.end(), each[i]);
			all = was != cachedEach.end();
			if (all) { keys[i] = cachedKeys[was - cachedEach.begin()]; map[i] = cachedMap[was - cachedEach.begin()]; }
		}
		if (all) { cachedKeys.swap(keys); cachedMap.swap(map); cachedIdentity = identity; }
	}
	cachedEach.swap(each);
#endif
	if (cached.empty() || identity != cachedIdentity) {
		std::vector<NavCatEntry> records(count);
		std::vector<std::vector<u8>> titles(count), icons(count), names(count);
		std::vector<std::string> parents(count), keys(count);
		std::vector<short> map(count, -1);
		std::vector<bool> visited(count, false);
		for (int i = 0; i < count; ++i) {
			const std::string p = paths[i]; parents[i] = p.substr(0, p.rfind('/'));
		}
		NavCatHeader header{};
		for (int first = 0; first < count; ++first) {
			if (visited[first]) continue;
			NavGameLocation location(paths[first]);
			if (!location.valid()) continue;
			std::vector<DirEntryView> group;
			std::vector<int> indices;
			for (int i = first; i < count; ++i) if (parents[i] == parents[first]) {
				visited[i] = true; group.push_back(entries[i]); indices.push_back(i);
			}
			if (!navOpenFolder(group.data(), group.size())) continue;
			header = *cat;
			for (size_t g = 0; g < group.size(); ++g) {
				if (!navEntryServes(g)) continue;
				const int i = indices[g];
				records[i] = catEntries[entryMap[g]];
				const auto &e = records[i];
				keys[i] = folderKey; map[i] = i;
				const u8 *name = idxBuf + e.nameOffset;
				names[i].assign(name, name + strlen((const char *)name) + 1);
				if (e.titleOffset != NAVCAT_NO_OFFSET) {
					const u16 *t = (const u16 *)(idxBuf + e.titleOffset);
					u32 units = 0; while (t[units]) ++units; // entrySane verified the terminator.
					titles[i].assign(idxBuf + e.titleOffset, idxBuf + e.titleOffset + (units + 1) * 2);
				}
				if (e.iconOffset != NAVCAT_NO_OFFSET) {
					const int bytes = e.iconKind == NAVCAT_ICON_DSI ? NAVCAT_ICON_DSI_BYTES : NAVCAT_ICON_STATIC_BYTES;
					icons[i].assign(idxBuf + e.iconOffset, idxBuf + e.iconOffset + bytes);
				}
			}
		}
		std::vector<u8> data(NAVCAT_HDR_BYTES + count * NAVCAT_ENTRY_BYTES);
		auto append = [&data](const std::vector<u8> &bytes) -> u32 {
			if (bytes.empty()) return NAVCAT_NO_OFFSET;
			while (data.size() & 3) data.push_back(0);
			const u32 offset = data.size(); data.insert(data.end(), bytes.begin(), bytes.end()); return offset;
		};
		header.stringPoolOffset = data.size();
		for (int i = 0; i < count; ++i) {
			records[i].nameOffset = append(names[i]); records[i].titleOffset = append(titles[i]);
		}
		header.iconPoolOffset = data.size();
		for (int i = 0; i < count; ++i) records[i].iconOffset = append(icons[i]);
		header.tableOffset = NAVCAT_HDR_BYTES; header.entryCount = count; header.idxBytes = data.size();
		memcpy(data.data(), &header, sizeof(header));
		memcpy(data.data() + NAVCAT_HDR_BYTES, records.data(), count * sizeof(NavCatEntry));
		cached.swap(data); cachedKeys.swap(keys); cachedMap.swap(map); cachedIdentity = identity;
	}
	navCloseFolder();
	if (cached.size() > idxBufBytes) {
		u8 *larger = new (std::nothrow) u8[cached.size()];
		if (!larger) return false;
		delete[] idxBuf; idxBuf = larger; idxBufBytes = cached.size();
	}
	memcpy(idxBuf, cached.data(), cached.size());
	cat = (const NavCatHeader *)idxBuf;
	catEntries = (const NavCatEntry *)(idxBuf + NAVCAT_HDR_BYTES);
	liveCount = count; usableCount = 0; collectionKeys = cachedKeys;
	for (int i = 0; i < count; ++i) { entryMap[i] = cachedMap[i]; if (entryMap[i] >= 0) ++usableCount; }
	staleCount = count - usableCount; folderOpen = true;
	navLog("nav: Recent %d cached, %d fallback", usableCount, staleCount);
	return usableCount > 0;
}

bool navEntryUsable(int idx) {
	if (!folderOpen || idx < 0 || idx >= liveCount) return false;
	return entryMap[idx] >= 0;
}

// The Now Loading bar exists for the 0.6-1.1 second case. It has to be decided
// BEFORE the page is filled, so this is a cost estimate, not a certainty: every
// entry the catalogue cannot serve is one ROM opened or one folder icon PNG
// decoded, about 10ms each. Four of those is 40ms, which does not want a
// progress bar; the root listing's fifteen folder icons still do.
//
// Requiring EVERY entry would have been wrong in a way worth writing down: the
// ".." entry is a directory, directories deliberately keep the stock path, and
// every subfolder has one - so "all usable" would never once have been true.
// Will navFillGameInfo() actually take this entry? navEntryUsable() only says
// the record matched the card; these three are the reasons the fill then hands
// it back to getGameInfo anyway. Counting a usable-but-not-fillable entry as
// fast is how a page of forty ROM opens ends up with no progress bar.
bool navEntryFillable(int idx) {
	if (!navEntryUsable(idx)) return false;
	const NavCatEntry *e = &catEntries[entryMap[idx]];
	if (e->bnrRomType != 0) return false;
	if (e->flags & (NAVCAT_E_CUSTOMICON_BIN | NAVCAT_E_CUSTOMICON_PNG)) return false;
	if (e->iconOffset == NAVCAT_NO_OFFSET && !(e->flags & NAVCAT_E_CUSTOMICON_UNK)) return false;
	return true;
}

// The same question under the name the log uses: does the catalogue SERVE this
// slot, as opposed to merely having matched a record for it.
bool navEntryServes(int idx) { return navEntryFillable(idx); }

bool navIconKnownAbsent(const char *name) { return !iconNames.mayHave(name); }
bool navEntryFolderIconKnownAbsent(int idx) {
	if (!folderOpen || idx < 0 || idx >= liveCount) return false;
	return entryFolderNoIcon[idx];
}

bool navPageUsable(int first, int count) {
	if (!folderOpen || count <= 0) return false;
	int slow = 0;
	for (int i = first; i < first + count; i++)
		if (!navEntryFillable(i) && !navEntryFolderIconKnownAbsent(i) && ++slow > 4) return false;
	return true;
}

void navCatalogueNoteChange(const char *p) {
	// Folder keys and pool sizes. Anything under cat/, or a path nobody could
	// resolve, and none of it is trusted any more.
	static const char *const catDirs[2] = {"sd:/_nds/twilightmenu/cat/", "fat:/_nds/twilightmenu/cat/"};
	static const char *const iconDirs[2] = {"sd:/_nds/twilightmenu/icons/", "fat:/_nds/twilightmenu/icons/"};
	bool cat = !p, icons = !p;
	for (int i = 0; p && i < 2; i++) {
		if (strncmp(p, catDirs[i], strlen(catDirs[i])) == 0) cat = true;
		if (strncmp(p, iconDirs[i], strlen(iconDirs[i])) == 0) icons = true;
	}
	if (cat) {
#ifndef HOME_GUEST
		indexAhead.drop();
#endif
		bool any = false;
		for (OpenMemo &m : openMemo) {
			any = any || m.state != OpenMemoNone;
			m.state = OpenMemoNone;
		}
		if (any) navLog("nav: cat memo forgotten, %s", p ? "cat/ was written" : "a write went somewhere unknown");
	}
	// The folder icon verdicts getGameInfo() keeps in RAM describe icons/ as it
	// was; they go with any write there.
	if (icons) navFolderIconsForget();
	// A name written there joins the names that are asked for on the card; one
	// deleted there stays among them, which costs that entry two questions.
	if (icons) {
		if (p) iconNames.add(strrchr(p, '/') + 1);
		else iconNames.forget();
		// Including the folder already open: its claims were made before this.
		for (int i = 0; i < NAVCAT_MAX_ENTRIES; i++) entryFolderNoIcon[i] = false;
		folderCount = 0;
	}
}

// ---------------------------------------------------------------------------
// What the prefetch ring needs to know about an entry, and nothing more.
// ---------------------------------------------------------------------------
bool navEntryPools(int idx, NavPoolRef *out) {
	if (!out || !navEntryUsable(idx)) return false;
	const NavCatEntry *e = &catEntries[entryMap[idx]];
	out->artOffset = e->artOffset;
	out->f0Offset = e->f0Offset;
	out->f0Bytes = e->f0Bytes;
	out->primeOffset = e->primeOffset;
	out->primeBytes = e->primeBytes;
	return true;
}

const char *navFolderKeyStr(void) { return folderKey; }
const char *navEntryFolderKey(int idx) {
	return idx >= 0 && idx < (int)collectionKeys.size() ? collectionKeys[idx].c_str() : folderKey;
}
int navListingCount(void) { return liveCount; }
void navReorderListing(const int *order, int count) {
	navRingDropAll();
	lastSwapIdx = -1;
	if (!folderOpen || count != liveCount) return;
	const std::vector<short> map(entryMap, entryMap + count);
	const std::vector<bool> bare(entryFolderNoIcon, entryFolderNoIcon + count);
	for (int i = 0; i < count; ++i) { entryMap[i] = map[order[i]]; entryFolderNoIcon[i] = bare[order[i]]; }
	if ((int)collectionKeys.size() == count) {
		std::vector<std::string> keys(count);
		for (int i = 0; i < count; ++i) keys[i] = std::move(collectionKeys[order[i]]);
		collectionKeys.swap(keys);
	}
}

// ---------------------------------------------------------------------------
// Filling the browser's per-box state from the catalogue
// ---------------------------------------------------------------------------
bool navFillGameInfo(int idx, int num) {
	if (!navEntryUsable(idx) || num < 0 || num > 40) return false;
	const NavCatEntry *e = &catEntries[entryMap[idx]];
	// Only ROMs. Directories and every non-NDS type keep the stock path, which
	// is where their icons come from.
	if (e->bnrRomType != 0) return false;

	// Exactly the resets getGameInfo() opens with. Everything getGameInfo()
	// would then have computed from the ROM is computed below by the same code
	// it uses, over facts the catalogue carried instead of ones read off the
	// card - see navApplyRomFacts() in iconTitle.cpp. clearBannerSequence()
	// is that whole reset now: every current and previous animation field,
	// before any of the slot's pixels change (ports ce0b249df).
	clearBannerSequence(num);
	customIcon[num] = 0;
	navSetCachedTitle(num, NULL);

	sNDSBannerSlot &banner = bnriconTile[num];
	toncset(&banner, 0, sizeof(banner));
	banner.version = e->bannerVersion;

	NavRomFacts f;
	memset(&f, 0, sizeof(f));
	tonccpy(f.gameCode, e->gameTid, 4);
	tonccpy(f.gameTitle, e->gameTitle, 12);
	f.unitCode = e->unitCode;
	f.romversion = e->romVersion;
	f.headerCRC16 = e->headerCRC;
	f.a7mbk6 = e->a7mbk6;
	// isValid is the one decision whose inputs - arm9destination and
	// arm9executeAddress - the 128-byte record has no room for, and they only
	// ever appear as "is this address inside main RAM", which is one bit. The
	// generator stored that bit with the same expression, so feeding values
	// that reproduce it keeps navApplyRomFacts the single implementation rather
	// than overriding its output afterwards.
	const bool navValid = (e->flags & NAVCAT_E_ISVALID) != 0;
	f.arm9destination = navValid ? 0x02000000u : 0u;
	f.arm9executeAddress = navValid ? 0x02000000u : 0u;
	f.arm9binarySize = e->arm9binarySize;
	f.arm7binarySize = e->arm7binarySize;
	f.arm7executeAddress = e->arm7executeAddress;
	f.arm7destination = e->arm7destination;
	f.arm7idestination = e->arm7idestination;
	f.accessControl = e->accessControl;
	f.dsi_flags = e->dsi_flags;
	for (int i = 0; i < 4; i++) f.sig[i] = e->arm9StartSig[i];
	navApplyRomFacts(num, f);

	// The generator recomputed every ROM-only flag as well. A disagreement is a
	// generator bug, so count it: it is a free cross-check that needs no
	// console trace dump, and it is reported in preview.log.
	if (num < 40) {
		// isValid is excluded: it is an INPUT above, so comparing it here would
		// be comparing it with itself.
		u32 want = 0;
		if (isTwlm[num]) want |= NAVCAT_E_ISTWLM;
		if (isUnlaunch[num]) want |= NAVCAT_E_ISUNLAUNCH;
		if (isDSiWare[num]) want |= NAVCAT_E_ISDSIWARE;
		if (isHomebrew[num]) want |= NAVCAT_E_ISHOMEBREW;
		if (isModernHomebrew[num]) want |= NAVCAT_E_ISMODERNHB;
		if (bnrSysSettings[num]) want |= NAVCAT_E_BNRSYSSETTINGS;
		want |= (u32)bnrWirelessIcon[num] << NAVCAT_E_WIRELESS_SHIFT;
		const u32 mask = NAVCAT_E_ISTWLM | NAVCAT_E_ISUNLAUNCH | NAVCAT_E_ISDSIWARE
		                 | NAVCAT_E_ISHOMEBREW | NAVCAT_E_ISMODERNHB | NAVCAT_E_BNRSYSSETTINGS
		                 | (3u << NAVCAT_E_WIRELESS_SHIFT);
		if ((e->flags & mask) != (want & mask)) flagMismatches++;
	}

	if (e->flags & NAVCAT_E_CUSTOMICON_UNK) {
		// bannerOffset was 0, or the banner would not read: exactly the state
		// getGameInfo() leaves behind, and iconUpdate() draws the unknown icon.
		customIcon[num] = -1;
		return true;
	}

	// entrySane() has already proved that iconOffset is the sentinel for kind 2
	// and in range for kinds 0 and 1.
	const u8 *icon = (e->iconOffset == NAVCAT_NO_OFFSET) ? NULL : (idxBuf + e->iconOffset);
	if (!icon) {
		// The generator had a banner and declined to bake it - the dsi_flags
		// bit 2 banner-save path is the case that exists (iconTitle.cpp:625-677,
		// where a .bnr on the card REPLACES crc[3] and the whole DSi block).
		// No icon and no stated reason means: run getGameInfo for this entry.
		return false;
	}
	if (icon) {
		tonccpy(banner.icon, icon, 512);
		tonccpy(banner.palette, icon + 512, 32);
		if (e->iconKind == NAVCAT_ICON_DSI) {
			tonccpy(banner.dsi_icon, icon + 544, 4096);
			tonccpy(banner.dsi_palette, icon + 544 + 4096, 256);
			tonccpy(banner.dsi_seq, icon + 544 + 4096 + 256, 128);
		}
	}

	if (e->titleOffset != NAVCAT_NO_OFFSET)
		navSetCachedTitle(num, (const char16_t *)(idxBuf + e->titleOffset));

	// Same order as getGameInfo(): convert, then decide about the sequence.
	// An animated record animates straight from the catalogue. The generator
	// bakes a DSi block only when the ROM's own crc[3] matched it - the check
	// getGameInfo() makes (ds/tools/build_catalogue.py parse_rom) - and the
	// whole .idx, icon pool included, passed its CRC32 in navOpenFolder(), so
	// re-reading the ROM would repeat a check that already passed, at about
	// 20 ms an entry on the DSi.
	convertIconPalette(&banner);
	if (ms().animateDsiIcons && banner.version == NDS_BANNER_VER_DSi && e->iconKind == NAVCAT_ICON_DSI) {
		grabBannerSequence(num);
	} else {
		clearBannerSequence(num);
	}
	return true;
}

// ---------------------------------------------------------------------------
// The instant swap
// ---------------------------------------------------------------------------
// The commit ticket the instant swap is waiting on. File scope rather than
// function-static so navSwapPixelsPoll() can see it.
static u32 pixelSeq = 0;
static bool pixelArmed = false;
// Swaps that happened because the ring finished a fetch, not because a key was
// pressed. A cover the user is already looking at, arriving late.
static u32 lateSwaps = 0;

bool navArtReady(int idx) { return navRingArtField(idx, 0) != NULL; }

bool navArtKnownAbsent(int idx) {
	if (!navEntryUsable(idx)) return false;
	return catEntries[entryMap[idx]].artOffset == NAVCAT_NO_OFFSET;
}

bool navSwapTopScreen(int idx, bool fromMove) {
	if (!enabled || !folderOpen) return false;
	if (ms().theme != TWLSettings::EThemeDSi || ms().macroMode || !ms().showBoxArt) return false;
	if (gamePreviewOwnsTopScreen() || ThemeTextures::bgSubLocked()) return false;
	if (gamePreviewSuppressCover()) return false;

	navSpanBegin(NavSpanSwap);
	bool ok = false;
	if (ms().navInstantImage) {
		// Owner-facing variant: the video's own title frame is the instant
		// image instead of the cover. It costs a full-screen commit and 49,152
		// palette lookups rather than a 115-row band and two strided copies, and
		// five of this library's titles have no clip at all, so it is a
		// different menu rather than a faster one. Default off.
		const u8 *frame = navRingF0Frame(idx);
		const u16 *pal = navRingF0Palette(idx);
		if (frame && pal) ok = tex().drawTopImageFromIndices(frame, pal);
	}
	if (!ok) {
		const u16 *a = navRingArtField(idx, 0);
		if (a) {
			const u16 *b = navRingArtField(idx, 1);
			ok = tex().drawBoxArtFromCatalogue(a, b, cat->artWidth, cat->artHeight);
		}
	}
	navSpanEnd(NavSpanSwap);
	// Counted per SELECTION, not per call: updateBoxArt() asks again on every
	// browse-loop iteration until something draws, and counting those would
	// turn the miss rate into a loop-rate measurement.
	if (idx != lastSwapIdx) {
		lastSwapIdx = ok ? idx : -1;
		if (ok) swapHits++;
		else swapMisses++;
	}
	// Take a ticket on the commit that will carry these pixels - but ONLY when
	// the press is what called us. updateBoxArt() calls this too, on any browse
	// iteration, for a cover the ring has just finished fetching: that is a swap
	// the user waited for, arriving late, and mixing it into the same population
	// as the press-time hits would make `move -> pixels` a blend of two different
	// events while `move -> slide start` stayed hits-only. The two are counted
	// apart instead, and both are reported.
	if (ok) {
		if (fromMove) {
			pixelSeq = ThemeTextures::bgSubCommitSeqPending();
			pixelArmed = true;
		} else {
			lateSwaps++;
		}
	}
	return ok;
}

// Called from the slide loop and from the browse loop. Cheap: two loads and a
// compare until the commit lands, then once more to close the span.
// What the catalogue believes this slot IS, as one number: the four TID bytes
// and the title the box will show. After a move-app reorder the map is rebuilt
// from a listing that has changed under it, and the failure mode is not a
// crash - it is slot N quietly showing entry M's cover and title. A hash per
// slot makes that gradeable by diffing two log lines instead of by eye.
u32 navEntryIdentHash(int idx) {
	if (!folderOpen || idx < 0 || idx >= liveCount) return 0;
	const int hit = entryMap[idx];
	if (hit < 0) return 0;
	const NavCatEntry *e = &catEntries[hit];
	u32 h = 2166136261u;
	for (int i = 0; i < 4; i++) { h ^= (u8)e->gameTid[i]; h *= 16777619u; }
	if (e->titleOffset != NAVCAT_NO_OFFSET) {
		// entrySane() has already proved there is a u'\0' inside the buffer, so
		// this walk is bounded by the data and not by a guess.
		const u16 *t = (const u16 *)(idxBuf + e->titleOffset);
		const u32 room = (cat->idxBytes - e->titleOffset) / 2;
		for (u32 k = 0; k < room && t[k]; k++) {
			h ^= (u8)(t[k] & 0xFF); h *= 16777619u;
			h ^= (u8)(t[k] >> 8);   h *= 16777619u;
		}
	}
	return h ? h : 1;
}

void navSwapPixelsPoll(void) {
	if (!pixelArmed) return;
	// bgSubCommitSeqDone() and bgSubCommitVb() are two volatile u32s the ISR
	// writes as a pair and this reads as a pair, with no lock. The ISR can land
	// between them, and then the sequence is one commit older than the vblank -
	// which can only make the span read one LOW, never high, and only on the one
	// iteration in ~600 where the two coincide. Disabling interrupts around a
	// measurement would change the thing being measured, which is the worse
	// trade; the skew is named here instead so nobody rediscovers it as a bug.
	if ((s32)(ThemeTextures::bgSubCommitSeqDone() - pixelSeq) < 0) return;
	pixelArmed = false;
	navVbSpanEndAt(NavVbMoveToPixels, ThemeTextures::bgSubCommitVb());
}

// ---------------------------------------------------------------------------
// Preview assets
// ---------------------------------------------------------------------------
bool navF0Ready(int idx) { return navRingF0Frame(idx) != NULL; }
const u8 *navF0Frame(int idx) { return navRingF0Frame(idx); }
const u16 *navF0Palette(int idx) { return navRingF0Palette(idx); }

bool navF0KnownAbsent(int idx) {
	if (!navEntryUsable(idx)) return false;
	return catEntries[entryMap[idx]].f0Offset == NAVCAT_NO_OFFSET;
}

bool navPreviewKnownAbsent(int idx) {
	if (!navEntryUsable(idx)) return false;
	const NavCatEntry *e = &catEntries[entryMap[idx]];
	return e->f0Offset == NAVCAT_NO_OFFSET && !(e->flags & NAVCAT_E_HASSTILLS);
}

bool navShortRestOk(int idx) {
	if (!navEntryUsable(idx)) return false;
	if (navF0Ready(idx)) return true;
	const NavCatEntry *e = &catEntries[entryMap[idx]];
	// No clip AND no stills: StProbeVideo, StProbeStill and StProbePng all miss
	// in bucketed directories and nothing is read. A title WITH stills is a
	// different matter - StLoadFirst reads 96KB in 8KB chunks - so it keeps the
	// long rest until its assets are resident.
	return e->f0Offset == NAVCAT_NO_OFFSET && !(e->flags & NAVCAT_E_HASSTILLS);
}

u16 navF0Fps(int idx) {
	u16 fps = 0, frames = 0;
	return navRingF0Info(idx, &fps, &frames) ? fps : 0;
}

u16 navF0FrameCount(int idx) {
	u16 fps = 0, frames = 0;
	return navRingF0Info(idx, &fps, &frames) ? frames : 0;
}

// ---------------------------------------------------------------------------
// Log service. A card write, so it runs only on an iteration that is doing
// nothing else, and never inside a measured span.
// ---------------------------------------------------------------------------
// The de-band decision, made from the measurement rather than assumed.
// nav_design.md 5.1 budgets the whole vblank ISR at 4.0ms; committing a box-art
// band on every cursor step rather than once per preview release is what puts
// it at risk. Sustained overruns push the band onto alternate vblanks - still
// well inside moveCursor's 9-vblank slide - and it comes back off when the ISR
// settles. De-band is never dropped silently, and this runs whether or not
// anyone is logging.
void navIsrGuard(void) {
	// Only while the catalogue is actually committing bands. With
	// NAV_CATALOGUE = 0 nothing of ours is in the vblank ISR, so an ISR that is
	// over budget for some other reason is not ours to change - and the control
	// build has to behave exactly like round 16.
	if (!enabled) return;
	if (!ThemeTextures::bgSubCommitAlternate()) {
		if (navIsrOverBudget()) {
			navIsrFallbackApplied();
			ThemeTextures::setBgSubCommitAlternate(true);
			navLog("nav: the vblank ISR is over its 4000us budget; the top-screen band now commits on alternate vblanks");
		}
	} else if (navIsrUnderBudget()) {
		ThemeTextures::setBgSubCommitAlternate(false);
		navLog("nav: the vblank ISR is back inside budget; the top-screen band commits every vblank again");
	}
}

void navLogNote(const char *text) {
	if (text && text[0]) navLog("%s", text);
}

// Crash records (navCrashRecord.cpp): the newest `max` lines still waiting in
// RAM, oldest first, copied into out without their line ends. Runs inside the
// exception handler, so it only reads this file's ring: no call, no lock, no
// allocation. 0 when neither NAV_TRACE nor LOGGING is on (the ring is empty).
unsigned navLogCrashTail(char (*out)[96], unsigned max) {
	if (!out || logCount <= 0 || logCount > NAVLOG_LINES || logHead < 0 || logHead >= NAVLOG_LINES) return 0;
	const unsigned count = (unsigned)logCount < max ? (unsigned)logCount : max;
	for (unsigned i = 0; i < count; ++i) {
		const char *src = logLine[(logHead + logCount - count + i) % NAVLOG_LINES];
		unsigned n = 0;
		for (; n < 95 && src[n] && src[n] != '\r' && src[n] != '\n'; ++n) out[i][n] = src[n];
		out[i][n] = 0;
	}
	return count;
}

// The queue's event counter, for records kept apart from it (the lid ring,
// navLidDiag.h), so the two interleave by event= number on the card.
u32 navLogNextSequence(void) { return ++logSequence; }

// preview.log is only ever appended to - by navLogService() below and by
// previewLogOpen() in gamePreview.cpp - so without a cap it grows for the life
// of the card, and a reader over a link cannot read past 8 MB into it
// (DL_MAX_LOG_OFFSET). So once per boot, at the first open for append from
// either writer, a preview.log over 2 MiB becomes preview.old.log (replacing
// the previous one) and the append that follows starts a new preview.log.
// Both callers run on the main thread, inside their own card-access gating,
// immediately before their fopen(..., "ab"); nothing else renames the file.
// One try per boot whatever happens: an outcome is noted in the log, and a
// failure is left alone rather than retried on every append.
constexpr long long kPreviewLogCapBytes = 2LL * 1024 * 1024;
static bool previewLogCapChecked = false;

void previewLogCapOnce() {
	if (previewLogCapChecked) return;
	previewLogCapChecked = true;
	const bool sd = sys().isRunFromSD();
	const char *path = sd ? "sd:/_nds/TWiLightMenu/preview.log" : "fat:/_nds/TWiLightMenu/preview.log";
	const char *old = sd ? "sd:/_nds/TWiLightMenu/preview.old.log" : "fat:/_nds/TWiLightMenu/preview.old.log";
	struct stat st;
	if (stat(path, &st) != 0 || (long long)st.st_size <= kPreviewLogCapBytes) return;
	// FAT's rename does not replace an existing file, so the old one goes
	// first. Its not existing is the ordinary case.
	remove(old);
	const bool moved = rename(path, old) == 0;
	navLog("preview.log: %lld bytes at boot, over the 2 MiB cap; %s", (long long)st.st_size,
	       moved ? "moved to preview.old.log" : "could NOT be moved to preview.old.log");
}

bool navLogDue() { return (logCount || navLidDiagPending()) && (ms().navTrace || ms().logging) && !(logHasWritten && (u32)(vblankCount-lastWriteVb)<60); }
void navLogService(bool idle) {
    // Main thread only. Caller owns the quiet-state decision; independently
    // reject an active reader/input or an already spent card budget.
    if (!idle || !REG_IME || cardRunBusy() || gamePreviewBusy() || gameSfxPriming()
        || navInputPending() || navCardBudgetTaken()) return;
    if (logHasWritten && (u32)(vblankCount-lastWriteVb)<60) return;

	if (!logCount && !ms().navTrace) return;
	// Lid records waiting are a reason to write too (navLidDiag.h).
	if (!logCount && !navLidDiagPending() && (vblankCount - lastLogVb) < 600) return;
	if (!ms().navTrace && !ms().logging) { logCount = 0; return; }

	navTakeCardBudget();
	if (navInputPending()) return;
	lastWriteVb=vblankCount; logHasWritten=true;
	previewLogCapOnce();
	FILE *f = fopen(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/preview.log" : "fat:/_nds/TWiLightMenu/preview.log",
	                "ab");
	if (!f) { navTraceLogResult(false); return; }
    navTraceLogBegin(f);
    const int writtenCount=logCount;
    for (int i=0;i<writtenCount;++i) {
        const int slot=(logHead+i)%NAVLOG_LINES;
        fprintf(f,"[event=%lu vb=%lu tick=%lu] %s",(unsigned long)logSeq[slot],
            (unsigned long)logVb[slot],(unsigned long)logTick[slot],logLine[slot]);
    }
    // The lid ring's records (navLidDiag.h): kept apart from the queue above, so
    // its overflow never drops them; forgotten only once this write succeeds.
    const int lidWritten=navLidDiagWrite(f);
	if ((vblankCount - lastLogVb) >= 600) {
		u32 done = 0, cancelled = 0, bytes = 0, skipped = 0, misses = 0, cardBusy = 0;
		navRingStats(&done, &cancelled, &bytes, &skipped, &misses, &cardBusy);
		// cardbusy is gate 5 on its own. It is expected to be 0: see the gate's own note in
		// navRing.cpp. Anything else on a run means the ring met a card that was already busy.
		fprintf(f,
		        "  nav ring: done %lu cancelled %lu read %luKB skipped %lu (cardbusy %lu) misses %lu; "
		        "swap hit %lu miss %lu late %lu; entries %d stale %d; generator flag mismatches %lu\r\n",
		        (unsigned long)done, (unsigned long)cancelled, (unsigned long)(bytes >> 10),
		        (unsigned long)skipped, (unsigned long)cardBusy, (unsigned long)misses,
		        (unsigned long)swapHits,
		        (unsigned long)swapMisses, (unsigned long)lateSwaps,
		        usableCount, staleCount, (unsigned long)flagMismatches);
		// The RAM listings (navListingCache.h) and what opening catalogues has been
		// spared, one line so a run can be graded on hit rate and on bytes kept.
		const NavListingCache::Stats &lc = NavListingCache::stats();
		fprintf(f,
		        "  dir cache: hits %lu misses %lu stores %lu drops %lu (all %lu) evictions %lu settings %lu "
		        "toobig %lu nomem %lu raced %lu readerr %lu alias %lu; kept %d folders %lu of %lu bytes; "
		        "cat memo hits %lu\r\n",
		        (unsigned long)lc.hits, (unsigned long)lc.misses, (unsigned long)lc.stores,
		        (unsigned long)lc.drops, (unsigned long)lc.dropAlls, (unsigned long)lc.evictions,
		        (unsigned long)lc.signatureMisses, (unsigned long)lc.tooBig, (unsigned long)lc.noMemory,
		        (unsigned long)lc.racedScans, (unsigned long)lc.readErrors, (unsigned long)lc.unkeyable,
		        lc.folders, (unsigned long)lc.bytes, (unsigned long)NavListingCache::kBudgetBytes,
		        (unsigned long)openMemoHits);
		navTraceReport(f);
		lastLogVb = vblankCount;
	}
    fprintf(f,"diag queue dropped=%lu truncated=%lu retained=%d; events_after_last_checkpoint_may_be_missing\r\n",
        (unsigned long)logDropped,(unsigned long)logTruncated,writtenCount);
    navTraceLogEnd(f);
    bool success=!ferror(f) && fflush(f)==0;
    if(fclose(f)!=0)success=false;
    navTraceLogResult(success);
    if(success){logCount=logHead=0;logDropped=logTruncated=0;navLidDiagWritten(lidWritten);}
}

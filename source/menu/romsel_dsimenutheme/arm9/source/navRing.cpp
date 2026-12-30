#include <unistd.h>
#include "navRing.h"
#include "navCatalogue.h"
#include "navTrace.h"
#include "navObjectScene.h"

// DELIBERATELY NO GRAPHICS HEADER HERE. nav_design.md 4.5's "a prefetch never
// touches VRAM" is held up by what this file can name: there is no
// ThemeTextures.h, no graphics.h and no gl2d.h, so tex(), _bgSubBuffer,
// _frameBufferBot and the theme's own state are all out of reach. It is not an
// absolute proof - <nds.h> still defines BG_GFX_SUB and friends, and nothing
// stops someone writing through a raw address - so it is a strong convention
// that a reviewer can check in one grep, not a guarantee the compiler makes.
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <new>

#include "cardRun.h"
#include "gameSfx.h"
#include "gamePreview.h"
#include "streamingaudio.h"
#include "common/flashcard.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"

namespace {

// One bounded read per browse-loop iteration. 24KB is the ceiling the video
// read-ahead already proved (twilight_engineering.md:1074): an art record is
// therefore three iterations, about 60ms, against a cursor that can only move
// 6.6 entries a second.
const u32 READ_CAP = 24576;

enum JobType { JobNone = 0, JobArt, JobF0 };

struct Slot {
	int listing;   // live listing index this slot holds, -1 when free
	bool ready;
	u32 got;       // bytes filled so far
	u16 fps;       // f0 slots only, off the record header
	u16 frames;
};

u8 *artPool = NULL, *f0Pool = NULL, *packBuf = NULL;
Slot *artSlot = NULL, *f0Slot = NULL;
int artSlots = 0, f0Slots = 0;
int borrowedArtSlots = 0;
u32 artRec = 0;       // bytes of a cover in its slot
u32 artFile = 0;      // bytes of its record in the pool file (navRingAlloc)

int cursor = 0;
int window = 4;      // +-W entries of art, from the tier
int nearWindow = 1;  // +-N entries of frame 0, from the slot count
int listingCount = 0;

// Current job.
JobType jobType = JobNone;
int jobListing = -1;
int jobSlot = -1;
u32 jobOffset = 0;   // bytes already read into the slot
u32 jobTotal = 0;    // bytes this job needs
u32 jobFileOff = 0;  // where in the pool file this record starts
FILE *jobFile = NULL;

// Gates and counters.
// A job that failed for a reason that will not change - a missing pool file, a
// short read against a length the index promised, a block that will not decode -
// must not be asked for again. Gate 4 exempts P0 and P1, so without this the
// ring would retry the SAME first read every iteration for ever and frame 0
// would never arrive. Three bitmaps, 128 bytes each.
u8 failBits[2][NAVCAT_MAX_ENTRIES / 8];
bool poolOff[2] = {false, false};

int typeIndex(JobType t) { return t == JobArt ? 0 : 1; }

bool hasFailed(JobType t, int listing) {
	if (listing < 0 || listing >= NAVCAT_MAX_ENTRIES) return true;
	return (failBits[typeIndex(t)][listing >> 3] >> (listing & 7)) & 1;
}

void markFailed(JobType t, int listing) {
	if (listing < 0 || listing >= NAVCAT_MAX_ENTRIES) return;
	failBits[typeIndex(t)][listing >> 3] |= (u8)(1 << (listing & 7));
}

u32 prevIterVb = 1;
u32 refillsAtIterStart = 0;
bool budgetTaken = false;
u32 statDone = 0, statCancelled = 0, statBytes = 0, statSkipped = 0, statMisses = 0;
// Gate 5 alone. It is counted separately from statSkipped because it is expected to be
// zero on both Run 17 passes, and a lump inside statSkipped could never say so.
u32 statCardBusy = 0;

s32 clipRingUsed() {
	// Straight off the two volatile cursors streamingaudio.h publishes. Nothing
	// in gameSfx.cpp is called, which is what nav_design.md 4.5 requires.
	s32 used = gamesfx_fill_ptr - gamesfx_play_ptr;
	if (used < 0) used += GAMESFX_BUF_LENGTH;
	return used;
}

int slotCount(JobType t) { return t == JobArt ? artSlots : f0Slots; }
Slot *slots(JobType t) { return t == JobArt ? artSlot : f0Slot; }

u8 *slotData(JobType t, int i) {
	if (t == JobArt) return artPool + (u32)i * artRec;
	return f0Pool + (u32)i * NAVCAT_F0_SLOT_BYTES;
}

int findSlot(JobType t, int listing) {
	Slot *s = slots(t);
	for (int i = 0; i < slotCount(t); i++)
		if (s[i].listing == listing) return i;
	return -1;
}

int distance(int listing) {
	int d = listing - cursor;
	return d < 0 ? -d : d;
}

bool isPageAnchor(int listing);   // defined below, used by effDistance()

// What a slot is WORTH, for eviction. A page anchor is by design the furthest
// thing out, so ranking slots by raw distance let a P7 job - the lowest
// priority there is - evict it, after which canPlace() refused to put it back
// for the rest of the session. Capping it at window + 1 makes it beat anything
// outside the window and lose to anything inside it, which is its actual
// priority.
int effDistance(int listing) {
	const int d = distance(listing);
	if (!isPageAnchor(listing)) return d;
	return d > window + 1 ? window + 1 : d;
}

// Furthest from the cursor first, and never the slot holding the cursor's own
// record - nav_design.md 4.4.
int allocSlot(JobType t, int listing) {
	Slot *s = slots(t);
	const int n = slotCount(t);
	if (!n) return -1;
	for (int i = 0; i < n; i++)
		if (s[i].listing < 0) return i;
	int worst = -1, worstD = -1;
	for (int i = 0; i < n; i++) {
		if (s[i].listing == cursor) continue;
		if (i == jobSlot && jobType == t) continue;
		const int d = effDistance(s[i].listing);
		if (d > worstD) { worstD = d; worst = i; }
	}
	if (worst < 0) return -1;
	if (worstD <= effDistance(listing)) return -1; // nothing further out than us
	s[worst].listing = -1;
	s[worst].ready = false;
	s[worst].got = 0;
	return worst;
}

bool wanted(JobType t, int listing) {
	if (listing < 0 || listing >= listingCount) return false;
	if (poolOff[typeIndex(t)] || hasFailed(t, listing)) return false;
	if (!navEntryUsable(listing)) return false;
	NavPoolRef p;
	if (!navEntryPools(listing, &p)) return false;
	if (t == JobArt) return p.artOffset != NAVCAT_NO_OFFSET;
	return p.f0Offset != NAVCAT_NO_OFFSET;
}

bool have(JobType t, int listing) {
	const int i = findSlot(t, listing);
	return i >= 0 && slots(t)[i].ready;
}

// The two page anchors, so a page flip is not a cold start.
bool isPageAnchor(int listing) {
	const int page = cursor / 40;
	return listing == (page + 1) * 40 || listing == page * 40 - 1;
}

// Is this job still one of the things we want? This is the SAME set
// nextWanted() picks from, and it has to be: testing "within the art window"
// instead cancelled every page-anchor job on the very next iteration, and since
// nextWanted kept handing the anchor straight back, the ring started and
// abandoned it for ever - burning half a megabyte a second of idle card traffic
// and never reaching the frame-0 jobs at all. Caught by
// ds/tools/nav_ring_model.py, which reproduces it.
bool stillWantedJob(JobType t, int listing) {
	if (!wanted(t, listing)) return false;
	if (t != JobArt) return distance(listing) <= nearWindow;
	if (distance(listing) <= window) return true;
	if (isPageAnchor(listing)) return true;
	if (artSlots > 11 && (listing / 40) == (cursor / 40)) return true;   // P6
	return false;
}

// Would allocSlot() find somewhere to put this? Asked WITHOUT evicting
// anything, so nextWanted() can skip a candidate that cannot be placed instead
// of returning it for ever. At T0 the seven art slots are exactly the +-3
// window, so a page anchor can never be placed - and without this the ring
// would stop dead there rather than going on to frame 0.
bool canPlace(JobType t, int listing) {
	Slot *s = slots(t);
	const int n = slotCount(t);
	if (!n) return false;
	for (int i = 0; i < n; i++)
		if (s[i].listing < 0 || s[i].listing == listing) return true;
	int worstD = -1;
	for (int i = 0; i < n; i++) {
		if (s[i].listing == cursor) continue;
		if (i == jobSlot && jobType == t) continue;
		const int d = effDistance(s[i].listing);
		if (d > worstD) worstD = d;
	}
	return worstD > effDistance(listing);
}

// Inside the slide, ART ONLY. The model measured a five-second scroll reading
// about 4.4MB, 53-58 percent of it frame-0 and clip-prime records for entries
// the cursor goes straight past and never rests on. Those are needed when the
// user STOPS, and by then f0(cursor) is P1 with art(cursor) already resident,
// so it lands two or three iterations into a 150ms rest. Fetching them for
// every entry that flies by is card traffic and flash wear for nothing.
bool slideArtOnly = false;

bool pick(JobType t, int listing) {
	if (slideArtOnly && t != JobArt) return false;
	return wanted(t, listing) && !have(t, listing) && canPlace(t, listing);
}

// The priority order, recomputed from the cursor every time rather than kept as
// a queue - a bounded scan that costs nothing and cannot go stale.
//
// DEVIATION from nav_design.md 4.2, which put ALL of the art window and the
// page anchors above frame 0. ds/tools/nav_ring_model.py measured what that
// costs: after a scroll ends, f0(cursor) only became resident 39/61/107/200
// iterations later (T0..T3) - 0.9 seconds at T1, 4.5 at T3 - against the 150ms
// rest that is supposed to be waiting for it, and the WIDER the tier the later
// the preview. The order below is by what the user actually sees and when:
// the cursor's own cover is on screen now, its frame 0 is on screen 150ms
// later if they stay, and every neighbour is a guess about the next move.
bool nextWanted(JobType *type, int *listing) {
	const int page = cursor / 40;
	// P0: the cover on screen right now.
	if (pick(JobArt, cursor)) { *type = JobArt; *listing = cursor; return true; }
	// P1: the frame 0 the 150ms rest is waiting for.
	if (pick(JobF0, cursor)) { *type = JobF0; *listing = cursor; return true; }
	// P2: the next step in either direction, forward first - a held scroll is
	// far more often to the right.
	for (int d = 1; d <= 2 && d <= window; d++) {
		if (pick(JobArt, cursor + d)) { *type = JobArt; *listing = cursor + d; return true; }
		if (pick(JobArt, cursor - d)) { *type = JobArt; *listing = cursor - d; return true; }
	}
	// P4: the rest of the art window.
	for (int d = 3; d <= window; d++) {
		if (pick(JobArt, cursor + d)) { *type = JobArt; *listing = cursor + d; return true; }
		if (pick(JobArt, cursor - d)) { *type = JobArt; *listing = cursor - d; return true; }
	}
	// P5: the page anchors, so a page flip is not a cold start.
	const int anchors[2] = {(page + 1) * 40, page * 40 - 1};
	for (int i = 0; i < 2; i++)
		if (pick(JobArt, anchors[i])) { *type = JobArt; *listing = anchors[i]; return true; }
	// P6: frame 0 for the neighbours the tier has slots for.
	for (int d = 1; d <= nearWindow; d++) {
		if (pick(JobF0, cursor + d)) { *type = JobF0; *listing = cursor + d; return true; }
		if (pick(JobF0, cursor - d)) { *type = JobF0; *listing = cursor - d; return true; }
	}
	// P7: the rest of THIS page, nearest first, when the tier has the room.
	// Same page, because stillWantedJob() keeps only this page - the want set
	// and the keep set have to be the same set or a job starts and is cancelled
	// on the next iteration, for ever.
	if (artSlots > 11) {
		for (int d = window + 1; d < 40; d++) {
			for (int side = 0; side < 2; side++) {
				const int idx = side ? cursor + d : cursor - d;
				if (idx < 0 || (idx / 40) != page) continue;
				if (pick(JobArt, idx)) { *type = JobArt; *listing = idx; return true; }
			}
		}
	}
	return false;
}

const char *poolExt(JobType t) { return t == JobArt ? "art" : "f0"; }

void closeJob(bool cancelled) {
	if (jobFile) { fclose(jobFile); jobFile = NULL; }
	if (cancelled && jobSlot >= 0 && jobType != JobNone) {
		// A cancelled job NEVER leaves a slot marked ready.
		Slot *s = slots(jobType);
		s[jobSlot].listing = -1;
		s[jobSlot].ready = false;
		s[jobSlot].got = 0;
		statCancelled++;
	}
	jobType = JobNone;
	jobListing = -1;
	jobSlot = -1;
	jobOffset = jobTotal = jobFileOff = 0;
}

bool startJob(JobType t, int listing) {
	NavPoolRef p;
	if (!navEntryPools(listing, &p)) return false;

	u32 off = 0, total = 0;
	if (t == JobArt) { off = p.artOffset; total = artFile; }
	else { off = p.f0Offset; total = p.f0Bytes; }
	if (off == NAVCAT_NO_OFFSET || total == 0) return false;
	if (t == JobF0 && total > NAVCAT_F0_PACK_MAX) return false;

	int slot = findSlot(t, listing);
	if (slot < 0) slot = allocSlot(t, listing);
	if (slot < 0) return false;

	char path[320];
	snprintf(path, sizeof(path), "%s/%s.%s", sys().isRunFromSD() ? NAVCAT_DIR_SD : NAVCAT_DIR_FC,
	         navEntryFolderKey(listing), poolExt(t));
	FILE *f = fopen(path, "rb");
	if (!f) { statMisses++; markFailed(t, listing); return false; }
	if (fseek(f, (long)off, SEEK_SET) != 0) { fclose(f); statMisses++; markFailed(t, listing); return false; }

	Slot *s = slots(t);
	s[slot].listing = listing;
	s[slot].ready = false;
	s[slot].got = 0;
	jobType = t;
	jobListing = listing;
	jobSlot = slot;
	jobOffset = 0;
	jobTotal = total;
	jobFileOff = off;
	jobFile = f;
	return true;
}

// Decode an .f0 record that has just been read whole into packBuf, into the
// slot: 512 bytes of palette then the decoded 49152-byte index plane.
bool finishF0(int slot, u32 bytes) {
	if (bytes <= NAVCAT_F0_HDR_BYTES + NAVCAT_F0_PAL_BYTES) return false;
	const u32 blockBytes = (u32)packBuf[0] | ((u32)packBuf[1] << 8) | ((u32)packBuf[2] << 16) | ((u32)packBuf[3] << 24);
	const u32 palOff = (u32)packBuf[4] | ((u32)packBuf[5] << 8) | ((u32)packBuf[6] << 16) | ((u32)packBuf[7] << 24);
	if (palOff != NAVCAT_F0_HDR_BYTES) return false;
	if (blockBytes == 0 || NAVCAT_F0_HDR_BYTES + NAVCAT_F0_PAL_BYTES + blockBytes != bytes) return false;

	f0Slot[slot].fps = (u16)((u16)packBuf[8] | ((u16)packBuf[9] << 8));
	f0Slot[slot].frames = (u16)((u16)packBuf[10] | ((u16)packBuf[11] << 8));
	if (f0Slot[slot].fps < 1 || f0Slot[slot].fps > 60 || f0Slot[slot].frames < 1) return false;

	u8 *dst = slotData(JobF0, slot);
	memcpy(dst, packBuf + NAVCAT_F0_HDR_BYTES, NAVCAT_F0_PAL_BYTES);
	// The player's own decoder, so a frame the ring stages and a frame the
	// player reads off the clip are decoded by exactly the same code.
	if (!gamePreviewLz4Frame(packBuf + NAVCAT_F0_HDR_BYTES + NAVCAT_F0_PAL_BYTES, blockBytes,
	                         dst + NAVCAT_F0_PAL_BYTES, NAVCAT_F0_FRAME_BYTES))
		return false;
	// The palette's opacity bit is set on load, exactly as readVideoHeader does.
	u16 *pal = (u16 *)dst;
	for (int i = 0; i < 256; i++) pal[i] |= BIT(15);
	return true;
}

} // namespace

u32 navRingArtSlotBytes(u32 artRecordBytes) {
#ifdef HOME_GUEST
	// Home never de-bands: of a record's pair it shows only the plain image, half of
	// each field (ThemeTextures::drawBoxArtFromCatalogue, gameCaseFront). The slot
	// keeps that image alone, put together as it is read: half the store.
	if (artRecordBytes > NAVCAT_ART_FIELD_BYTES) return NAVCAT_ART_FIELD_BYTES;
#endif
	return artRecordBytes;
}

bool navRingAlloc(int tier, u32 artRecordBytes, int art) {
	if (tier < 0 || tier > 3 || artRecordBytes == 0) return false;
	if (artPool) return true;

	artSlots = art ? art : navTierArtSlots[tier];
	f0Slots = navTierF0Slots[tier];
	artFile = artRecordBytes;
	artRec = navRingArtSlotBytes(artRecordBytes);
	window = (tier == 0) ? 3 : (tier == 1 ? 4 : (tier == 2 ? 9 : 20));
	// Derived from the slots rather than fixed at +-1, or the extra f0 slots at
	// T2 and T3 could never be filled by any priority and were simply dead.
	nearWindow = (f0Slots - 1) / 2;
	if (nearWindow < 1) nearWindow = 1;

	artPool = new (std::nothrow) u8[(u32)artSlots * artRec];
	f0Pool = new (std::nothrow) u8[(u32)f0Slots * NAVCAT_F0_SLOT_BYTES];
	packBuf = new (std::nothrow) u8[NAVCAT_F0_PACK_MAX];
	artSlot = new (std::nothrow) Slot[std::max(artSlots, navTierArtSlots[tier])];   // (the store can grow: navRingArtResize)
	f0Slot = new (std::nothrow) Slot[f0Slots];
	if (!artPool || !f0Pool || !packBuf || !artSlot || !f0Slot) {
		// Never a half-enabled feature: give it all back and let the caller drop
		// a tier and try again.
		delete[] artPool; delete[] f0Pool; delete[] packBuf;
		delete[] artSlot; delete[] f0Slot;
		artPool = f0Pool = packBuf = NULL;
		artSlot = f0Slot = NULL;
		artSlots = f0Slots = 0;
		return false;
	}
	memset(artSlot, 0, sizeof(Slot) * artSlots);
	memset(f0Slot, 0, sizeof(Slot) * f0Slots);
	for (int i = 0; i < artSlots; i++) artSlot[i].listing = -1;
	for (int i = 0; i < f0Slots; i++) f0Slot[i].listing = -1;
	return true;
}

void navRingFree(void) {
	// A live inspector owns the tail until its RAII loan is returned.
	if (borrowedArtSlots) return;
	closeJob(true);
	delete[] artPool; delete[] f0Pool; delete[] packBuf;
	delete[] artSlot; delete[] f0Slot;
	artPool = f0Pool = packBuf = NULL;
	artSlot = f0Slot = NULL;
	artSlots = f0Slots = 0;
	artRec = artFile = 0;
	memset(failBits, 0, sizeof(failBits));
	poolOff[0] = poolOff[1] = false;
}

u8 *navRingBorrowArt(u32 bytes, u32 *capacity) {
	if (capacity) *capacity = 0;
	if (!bytes || !artPool || !artRec || borrowedArtSlots) return NULL;
	const u32 count = (bytes - 1) / artRec + 1;
	// Keep at least the immediate seven-entry neighbourhood available.
	if (artSlots < 7 || count > u32(artSlots - 7)) return NULL;
	closeJob(true);
	borrowedArtSlots = count;
	artSlots -= borrowedArtSlots;
	for (int i = artSlots; i < artSlots + borrowedArtSlots; ++i) {
		artSlot[i].listing = -1; artSlot[i].ready = false; artSlot[i].got = 0;
	}
	if (capacity) *capacity = count * artRec;
	return artPool + u32(artSlots) * artRec;
}

void navRingReturnArt(void) {
	artSlots += borrowedArtSlots;
	borrowedArtSlots = 0;
}

#ifndef HOME_GUEST
extern "C" { extern void *__malloc_av_[]; extern char *__malloc_sbrk_base, *fake_heap_end; }   // newlib: [2] is the piece at the end of the memory
namespace {
// What the store could grow by where it stands. A piece's length is the word before it, its lowest bit says whether the piece before
// that one is in use (newlib's mallocr.c); realloc() looks at the same two, but moves the store when they do not do.
u32 roomBehindArt(void) {
	const auto length = [](u8 *piece) { return reinterpret_cast<u32 *>(piece)[1] & ~3u; };
	u8 *const own = artPool - 8, *const next = own + length(own);
	const u32 slack = length(own) - 8 - (u32)artSlots * artRec;
	const u32 n = length(next);
	if (next == __malloc_av_[2]) return slack + (n > 16 ? n - 16 : 0);
	return slack + (reinterpret_cast<u32 *>(next + n)[1] & 1 ? 0 : n);
}
}

// The largest piece that could be had, the one right behind the store apart: the heap's end counts with what it can still grow by.
NavFree navRingFreePieces(void) {
	NavFree r = {0, 0};
	if (!artPool) return r;
	u8 *const own = artPool - 8, *const top = static_cast<u8 *>(__malloc_av_[2]), *before = nullptr;
	for (u8 *p = reinterpret_cast<u8 *>((reinterpret_cast<u32>(__malloc_sbrk_base) + 7) & ~7u);; before = p, p += reinterpret_cast<u32 *>(p)[1] & ~3u) {
		u32 n = reinterpret_cast<u32 *>(p)[1] & ~3u;
		const bool last = p >= top;
		if (last) n += fake_heap_end - static_cast<char *>(sbrk(0));
		else if (n < 16) break;
		if (last || !(reinterpret_cast<u32 *>(p + n)[1] & 1)) {
			u32 &most = before == own ? r.behindStore : r.elsewhere;
			most = std::max(most, n > 16 ? n - 16 : 0);
		}
		if (last) break;
	}
	return r;
}

bool navRingArtLent(void) { return borrowedArtSlots != 0; }
u32 navRingArtBytes(void) { return (u32)artSlots * artRec; }

int navRingArtResize(int covers) {
	covers = std::min(covers, navTierArtSlots[3]);
	if (!artPool || borrowedArtSlots || covers < 1 || covers == artSlots) return artSlots;
	closeJob(true);
	if (covers < artSlots) {
		// The nearest ones into the front part. `last`: what the furthest of those that stay is worth.
		const auto worth = [](int i) { return artSlot[i].ready ? effDistance(artSlot[i].listing) : 1 << 20; };
		for (int from = covers; from < artSlots; ++from) {
			int to = 0;
			for (int i = 1; i < covers; ++i) if (worth(i) > worth(to)) to = i;
			if (worth(from) >= worth(to)) continue;
			memcpy(slotData(JobArt, to), slotData(JobArt, from), artRec);
			artSlot[to] = artSlot[from];
		}
		artPool = static_cast<u8 *>(realloc(artPool, (u32)covers * artRec));   // smaller: it stays where it is
		artSlots = covers;
	} else {
		int there = artSlots + std::min<int>(covers - artSlots, roomBehindArt() / artRec);
		if (there > artSlots) {
			u8 *const grown = static_cast<u8 *>(realloc(artPool, (u32)there * artRec));
			if (grown) artPool = grown; else there = artSlots;
		}
		if (there < 64 && there < covers) for (int n = covers; n > there; --n) {
			u8 *const moved = new (std::nothrow) u8[(u32)n * artRec];
			if (!moved) continue;
			memcpy(moved, artPool, (u32)artSlots * artRec);
			delete[] artPool;
			artPool = moved; there = n;
			break;
		}
		for (int i = artSlots; i < there; ++i) artSlot[i] = {-1, false, 0, 0, 0};
		artSlots = there;
	}
	window = artSlots > 2 * 20 ? 20 : artSlots > 2 * 9 ? 9 : 3;   // as navRingAlloc has it for a store of that size
	return artSlots;
}
#endif

const u16 *navRingArtField(int listingIdx, int field) {
	if (!artPool) return NULL;
	const int i = findSlot(JobArt, listingIdx);
	if (i < 0 || !artSlot[i].ready) return NULL;
	if (field == 1) {
		if (artRec < 2 * NAVCAT_ART_FIELD_BYTES) return NULL;
		return (const u16 *)(slotData(JobArt, i) + NAVCAT_ART_FIELD_BYTES);
	}
	return (const u16 *)slotData(JobArt, i);
}

// A cover the menu decoded itself (no record of it in the pool file) kept in a
// cover space, so that coming back to the game shows it without the card or the
// decoder. Same format as a record; dropped with the folder like every slot.
void navRingArtKeep(int listingIdx, const u16 *fieldA, const u16 *fieldB, int w, int h) {
	if (!artPool || borrowedArtSlots || !fieldA || w != NAVCAT_ART_W || h != NAVCAT_ART_H) return;
	if (artRec < NAVCAT_ART_FIELD_BYTES || listingIdx < 0 || listingIdx >= listingCount) return;
	int i = findSlot(JobArt, listingIdx);
	if (i >= 0) return;   // resident already, or a read of it is under way
	i = allocSlot(JobArt, listingIdx);
	if (i < 0) return;
	u8 *record = slotData(JobArt, i);
	memcpy(record, fieldA, NAVCAT_ART_FIELD_BYTES);
	if (artRec >= 2 * NAVCAT_ART_FIELD_BYTES) memcpy(record + NAVCAT_ART_FIELD_BYTES, fieldB ? fieldB : fieldA, NAVCAT_ART_FIELD_BYTES);
	artSlot[i].listing = listingIdx;
	artSlot[i].ready = true;
	artSlot[i].got = artRec;
}

const u8 *navRingF0Frame(int listingIdx) {
	if (!f0Pool) return NULL;
	const int i = findSlot(JobF0, listingIdx);
	if (i < 0 || !f0Slot[i].ready) return NULL;
	return slotData(JobF0, i) + NAVCAT_F0_PAL_BYTES;
}

const u16 *navRingF0Palette(int listingIdx) {
	if (!f0Pool) return NULL;
	const int i = findSlot(JobF0, listingIdx);
	if (i < 0 || !f0Slot[i].ready) return NULL;
	return (const u16 *)slotData(JobF0, i);
}

bool navRingF0Info(int listingIdx, u16 *fps, u16 *frames) {
	if (!f0Pool) return false;
	const int i = findSlot(JobF0, listingIdx);
	if (i < 0 || !f0Slot[i].ready) return false;
	if (fps) *fps = f0Slot[i].fps;
	if (frames) *frames = f0Slot[i].frames;
	return true;
}

void navRingCentre(int idx, int count) {
	cursor = idx;
	listingCount = count;
	// A job whose target has left the window is abandoned at the next chunk
	// boundary - which is here, before the next chunk is read.
	// P0 pre-empts. "art(CURPOS) must be resident; if not, fetch before
	// anything" (nav_design.md 4.2): a neighbour's record does not get to hold
	// up the cover the user is looking at. At most two chunks of progress are
	// thrown away, and only on a move where the cursor's own record is not
	// resident.
	//
	// This was taken OUT and put back. The first measurement swept held scrolls
	// and single taps and found it inert - but neither of those is a move that
	// jumps twenty entries with a job already in flight, and a PAGE FLIP is.
	// At T3, four seconds into a page, the cover after a flip is 7 iterations
	// away without this rule and 3 with it: 170ms against 80ms. Every other
	// tier and a longer dwell are identical either way, so it earns its keep on
	// exactly one case - and that case is on the tier the heap probe is most
	// likely to choose. The counterfactual lives in
	// ds/tools/nav_ring_model.py so it stays measured rather than remembered.
	if (jobType != JobNone && jobListing >= 0) {
		if (!stillWantedJob(jobType, jobListing)) {
			closeJob(true);
		} else if (!(jobType == JobArt && jobListing == cursor) && wanted(JobArt, cursor)
		           && !have(JobArt, cursor)) {
			closeJob(true);
		}
	}
}

void navRingAbandon(void) { closeJob(true); }

void navRingDisablePool(int type) {
	if (type < 0 || type > 1) return;
	poolOff[type] = true;
}

void navRingDropAll(void) {
	closeJob(true);
	memset(failBits, 0, sizeof(failBits));
	poolOff[0] = poolOff[1] = false;
	if (artSlot) for (int i = 0; i < artSlots; i++) { artSlot[i].listing = -1; artSlot[i].ready = false; artSlot[i].got = 0; }
	if (f0Slot) for (int i = 0; i < f0Slots; i++) { f0Slot[i].listing = -1; f0Slot[i].ready = false; f0Slot[i].got = 0; }
}

void navRingNewIteration(u32 prevVblanks) {
	prevIterVb = prevVblanks;
	refillsAtIterStart = gameSfxRefills();
	budgetTaken = navHeldMoves();
}

bool navCardBudgetTaken(void) { return budgetTaken; }
void navTakeCardBudget(void) { budgetTaken = true; }

void navRingStats(u32 *done, u32 *cancelled, u32 *bytes, u32 *skipped, u32 *misses,
                 u32 *cardBusy) {
	if (done) *done = statDone;
	if (cancelled) *cancelled = statCancelled;
	if (bytes) *bytes = statBytes;
	if (skipped) *skipped = statSkipped;
	if (misses) *misses = statMisses;
	if (cardBusy) *cardBusy = statCardBusy;
}

static void navRingServiceInner(bool inSlide) {
	if (!artPool || !navEnabled() || borrowedArtSlots) return;

	// --- the four gates of nav_design.md 4.3 ------------------------------
	// 1. No key held. An iteration that reads is an iteration that might
	//    swallow a tap, and the browse loop polls keys once per iteration.
	//    Inside the slide that reasoning does not apply - see navRingSlideService.
	if (!inSlide
	    && (keysHeld() & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN | KEY_L | KEY_R | KEY_TOUCH | KEY_A | KEY_B))) {
		statSkipped++;
		return;
	}
	// 2. The preview owns the card while it is streaming or loading.
	if (gamePreviewBusy() || gamePreviewOwnsTopScreen()) { statSkipped++; return; }
	// 3. The clip ring has first claim: 3/4 of the buffer is 0.75s of runway.
	if (gameSfxAudible() && clipRingUsed() < (GAMESFX_BUF_LENGTH * 3) / 4) { statSkipped++; return; }
	if (gameSfxPriming()) { statSkipped++; return; }
	// 5. The direct reader has a request outstanding on the ARM7. It is INVISIBLE to the
	//    budget flag, because with CARD_ASYNC = 1 the ARM9 never blocked and so never set
	//    it. But under the code as it stands this gate is UNREACHABLE, and the merge review
	//    was right to say so:
	//
	//      - the only thing that ever leaves a read outstanding is cardRunSubmit(), and its
	//        only caller is videoAsyncStart() (gamePreview.cpp:898), which runs from the
	//        video tick;
	//      - every preview state in which that can happen is already caught by gate 2:
	//        the probe and load states by gamePreviewBusy(), the playing states by
	//        gamePreviewOwnsTopScreen(), which captureOutgoing() (gamePreview.cpp:619) sets
	//        on the very first tick of a preview;
	//      - and gamePreviewRelease() calls cardRunShutdown() (gamePreview.cpp:1384) BEFORE
	//        restoreTopScreen() clears owningTopScreen (:526), so by the time gate 2 stops
	//        holding, asyncArmed is already false and cardRunBusy() is already false.
	//
	//    So statCardBusy is expected to read 0 on both Run 17 passes, and a non-zero value
	//    means one of those three statements has stopped being true - which is the whole
	//    reason it is counted on its own rather than folded into statSkipped. The gate stays
	//    because the moment a future round lets the ring read while the video plays, gate 2
	//    is deliberately relaxed and this becomes the only thing standing between the ring
	//    and a card that is already busy. It is read per iteration and never averaged:
	//    measured, the card is idle about 94% of the time during playback, but the busy
	//    windows are bursty (about 7.2 chunks back to back, ~3.1ms of solid card time).
	if (cardRunBusy()) { statCardBusy++; statSkipped++; return; }
	// Decide WHAT before deciding whether to back off, because P0 - the cover
	// the user is looking at right now - is the one job that does not back off.
	// nextWanted() mutates nothing, so asking early is free.
	JobType t = JobNone;
	int listing = -1;
	if (jobType == JobNone && !nextWanted(&t, &listing)) return;
	// The cursor's OWN cover and its OWN frame 0: P0 and P1, the two things the
	// user is about to look at. Everything else can wait for a quiet iteration.
	const JobType cur = (jobType != JobNone) ? jobType : t;
	const int curListing = (jobType != JobNone) ? jobListing : listing;
	const bool isCursorJob = (curListing == cursor) && (cur == JobArt || cur == JobF0);

	// 4. Back off, never catch up - except for the cursor's own records.
	// nav_design.md 4.2 puts art(CURPOS) above everything ("must be resident; if
	// not, fetch before anything"), and f0(CURPOS) is what the 150ms rest is
	// literally waiting for. The back-off hurts both in the same way: the FIRST
	// iteration after a scroll always sees a huge prevIterVb - the whole scroll
	// - and stands down on the one iteration that matters most. Measured, with
	// the slide fetching covers only, f0(cursor) lands at 8.16 vblanks against a
	// 9-vblank rest at 3.0 MB/s but 9.78 at 2.1 MB/s and 12.95 with another
	// reader competing; with the exemption it is 4.57 to 7.39 across all of
	// those, and never late. Gate 1 still guarantees zero work while a key is
	// down, which is the invariant that protects input.
	if (!inSlide && prevIterVb > 1 && !isCursorJob) { statSkipped++; return; }
	// The card can go away mid-browse. checkSdEject() (main.cpp:1014) owns what
	// happens then, but nothing of ours may be holding a read open across it.
	if (sys().isRunFromSD() && !sdFound()) { closeJob(true); statSkipped++; return; }
	// Never two card reads in one iteration: the clip's refill counter moving
	// is the signal that gameSfxService() already read, and the video preview
	// calls navTakeCardBudget() from its own read.
	if (budgetTaken || gameSfxRefills() != refillsAtIterStart) { statSkipped++; return; }

	// Every slot already holds something nearer the cursor than this: a no-op,
	// not a read, and it must not land in the ring-read histogram.
	if (jobType == JobNone && !startJob(t, listing)) return;

	navSpanBegin(NavSpanRingRead);

	// One bounded read. Never a second one in the same call.
	u32 want = jobTotal - jobOffset;
	if (want > READ_CAP) want = READ_CAP;
	// A slot that holds the plain image only: field A goes into it, then field B's own
	// cells over it, by way of packBuf (a frame 0's, and no such job runs beside this one).
	const bool second = jobType == JobArt && artRec < artFile && jobOffset >= NAVCAT_ART_FIELD_BYTES;
	if (jobType == JobArt && artRec < artFile && !second && want > NAVCAT_ART_FIELD_BYTES - jobOffset) want = NAVCAT_ART_FIELD_BYTES - jobOffset;
	u8 *dst = (jobType == JobF0) ? (packBuf + jobOffset) : second ? packBuf : (slotData(jobType, jobSlot) + jobOffset);
	const size_t got = fread(dst, 1, want, jobFile);
	if (second) {
		u16 *plain = (u16 *)slotData(JobArt, jobSlot);
		const u16 *b = (const u16 *)packBuf;
		int i = (int)((jobOffset - NAVCAT_ART_FIELD_BYTES) / 2);
		for (const int end = i + (int)(got / 2); i < end; ++i, ++b)
			if ((i + i / NAVCAT_ART_W) & 1) plain[i] = *b;   // drawBoxArt's alternatePixel()
	}
	jobOffset += (u32)got;
	statBytes += (u32)got;
	navTakeCardBudget();

	if (got < want) {
		// A short read here is a bad or truncated pool, not a stall we can wait
		// out: the record's length came out of the index. Drop the job, and
		// never ask for this record again - gate 4 exempts P0 and P1, so a
		// retry loop here would be a permanent one.
		markFailed(jobType, jobListing);
		closeJob(true);
		navSpanEnd(NavSpanRingRead);
		return;
	}

	if (jobOffset >= jobTotal) {
		bool ok = true;
		if (jobType == JobF0) ok = finishF0(jobSlot, jobTotal);
		if (ok) {
			Slot *s = slots(jobType);
			s[jobSlot].ready = true;
			s[jobSlot].got = jobTotal;
			statDone++;
			closeJob(false);
		} else {
			markFailed(jobType, jobListing);   // a block that will not decode never will
			closeJob(true);
		}
	}
	navSpanEnd(NavSpanRingRead);
}

void navRingService(void) { navRingServiceInner(false); }

void navRingSlideService(void) {
	// moveCursor's slide is nine vblanks of swiWaitForVBlank() with nothing in
	// between. A 24KB read is about 8ms against a 16.7ms frame, so it fits
	// inside one of them and the slide is not extended by a single vblank -
	// and without this the ring cannot advance during a held scroll AT ALL,
	// because moveCursor never returns to the browse loop while the key is
	// down. That is the difference between a cover on every step of a
	// five-second scroll and a cover for the first few entries only.
	//
	// Each slide vblank is its own budget: nothing else has read in it.
	budgetTaken = false;
	refillsAtIterStart = gameSfxRefills();
	slideArtOnly = true;
	navRingServiceInner(true);
	slideArtOnly = false;
}

bool navRingArtPending(int listingIdx) {
    return navEnabled() && wanted(JobArt, listingIdx) && !have(JobArt, listingIdx);
}

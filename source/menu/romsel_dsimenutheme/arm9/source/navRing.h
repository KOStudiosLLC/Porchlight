#pragma once
#ifndef __TWILIGHTMENU_NAVRING__
#define __TWILIGHTMENU_NAVRING__

#include <nds/ndstypes.h>

/*
 * The background prefetch ring.
 *
 * Invariants, from nav_design.md 4.5. These are the acceptance criteria, not
 * aspirations:
 *
 *   - Input is never blocked. Zero work on any iteration where a key is down.
 *   - A prefetch never touches VRAM. This translation unit includes no graphics
 *     header, makes no tex() call and writes no screen buffer - by construction,
 *     not by discipline.
 *   - Nothing starts audio. The ring never calls into
 *     gameSfx.cpp; the clip's ring depth is read straight off the two volatile
 *     cursors streamingaudio.h publishes.
 *   - Never two card reads in one iteration.
 *   - Back off, never catch up: an iteration after a slow one does nothing.
 */

// Allocate the pools for `tier`. Once, at boot, never freed - the same pattern
// gamePreview.cpp:1068-1072 uses and for the same reason.
u32 navRingArtSlotBytes(u32 artRecordBytes);        // what a cover takes in the store
bool navRingAlloc(int tier, u32 artRecordBytes, int art = 0);

// Give the pools back. Only a bail-out between allocating them and enabling the
// catalogue has any use for this - the pools are otherwise held for the life of
// the menu on purpose - but a bail that leaks 1MB is worse than one that does
// not exist.
void navRingFree(void);

// Exclusive main-thread loan of the tail of the art cache. The inspector
// stops painting the case before borrowing; no art pointer may outlive a call.
// Close pending prefetch I/O, retain the unborrowed slots,
// and invalidate overwritten art before returning it to the ring.
u8 *navRingBorrowArt(u32 bytes, u32 *capacity);
void navRingReturnArt(void);

#ifndef HOME_GUEST
// The covers' store in another size, where it stands (navStoreFit and navStoreBack, navCatalogue.h). Smaller: the covers nearest the
// cursor stay. Larger: as far as the memory right behind it is free; only a store of under 64 covers is moved for it.
// Returns the covers there are now; unchanged while a part of it is lent.
int navRingArtResize(int covers);
struct NavFree { u32 behindStore, elsewhere; };       // the largest free piece, right behind the store and anywhere else
NavFree navRingFreePieces(void);
u32 navRingArtBytes(void);
bool navRingArtLent(void);
#endif

// Slot counts per tier. Defined in navCatalogue.cpp, which is where the tier is
// chosen; kept in one place so the module and ds/tools/nav_ring_model.py cannot
// disagree about what a tier is.
extern const int navTierArtSlots[4];
extern const int navTierF0Slots[4];

// Resident data, by LIVE LISTING index. NULL when the record is not resident.
const u16 *navRingArtField(int listingIdx, int field); // 0 = A, 1 = B
void navRingArtKeep(int listingIdx, const u16 *fieldA, const u16 *fieldB, int w, int h);   // a cover decoded here, kept as a record
const u8 *navRingF0Frame(int listingIdx);
const u16 *navRingF0Palette(int listingIdx);
bool navRingF0Info(int listingIdx, u16 *fps, u16 *frames);

// Every slot in this folder is invalid the moment the listing changes: the
// slots are keyed by LIVE LISTING index, and that index means something else in
// a different folder.
void navRingDropAll(void);

// A pool whose real length does not match what the .idx claims is unusable for
// the whole folder. Dropping the POOL, not the folder, is the point: the other
// keeps working and every entry falls back for that one asset only.
// type: 0 art, 1 f0.
void navRingDisablePool(int type);

// One bounded read from INSIDE moveCursor's slide. The slide is nine vblanks of
// swiWaitForVBlank() and nothing else, so a 24KB read fits inside one of them
// without extending it - and it is the only way the ring can keep up with a
// held scroll at all, because moveCursor never returns to the browse loop while
// the key is down. The no-key gate does not apply here for the same reason it
// exists: the keys are polled once per STEP, at the bottom of moveCursor's own
// loop, and a read that fits in a vblank cannot delay that.
void navRingSlideService(void);

// What navCatalogue.cpp has to tell the ring about an entry. Implemented there.
struct NavPoolRef {
	u32 artOffset;
	u32 f0Offset;
	u32 f0Bytes;
	u32 primeOffset;
	u32 primeBytes;
};
bool navEntryPools(int listingIdx, NavPoolRef *out);
const char *navFolderKeyStr(void);
const char *navEntryFolderKey(int listingIdx);
int navListingCount(void);
// The open listing in another order: order[i] is where the entry that belongs at i stood. Nothing is read; only pictures read ahead
// by index are thrown away, titles that point into the index stay good.
void navReorderListing(const int *order, int count);

#endif

bool navRingArtPending(int listingIdx);

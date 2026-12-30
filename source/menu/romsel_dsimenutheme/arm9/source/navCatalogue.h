#pragma once
#ifndef __TWILIGHTMENU_NAVCATALOGUE__
#define __TWILIGHTMENU_NAVCATALOGUE__

#include <string>
#include <nds/ndstypes.h>
#include <string.h>

/*
 * The library catalogue: everything the browser needs about a folder, already
 * in the exact form it needs it, generated offline on a host.
 *
 * The goal in one sentence: while browsing, no ROM is ever opened and no flat
 * directory is ever scanned.
 *
 * Four files per folder under  sd:/_nds/TWiLightMenu/cat/  so that entering a
 * folder reads only the small one and the big pools are seeked into per entry:
 *
 *     v1.hdr                one line, human readable, the generator's stamp
 *     <folderkey>.idx       header + entry table + string pool + icon pool
 *     <folderkey>.art       box-art pool, one fixed-size record per entry
 *     <folderkey>.f0        video frame-0 pool, LZ4 blocks
 *     <folderkey>.pr        clip prime pool, the first 0.5s of each clip (not read)
 *
 * EVERY field below is little-endian.
 *
 * Nothing here changes any semantics. Every value the catalogue carries is one
 * the browser already computes for itself; the catalogue only moves the work
 * off the console. Validation is per entry, so a stale or missing entry costs
 * one slow entry and not a slow folder - see navCatEntryUsable().
 */

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------
#define NAVCAT_DIR_SD "sd:/_nds/TWiLightMenu/cat"
#define NAVCAT_DIR_FC "fat:/_nds/TWiLightMenu/cat"
#define NAVCAT_HDR_NAME "v1.hdr"

// ---------------------------------------------------------------------------
// .idx file header, 64 bytes
// ---------------------------------------------------------------------------
#define NAVCAT_MAGIC0 0x434C5754u /* "TWLC" */
#define NAVCAT_MAGIC1 0x00005441u /* "AT\0\0" */
#define NAVCAT_VERSION 1

// flags
#define NAVCAT_F_ART BIT(0)      // .art pool present
#define NAVCAT_F_F0 BIT(1)       // .f0 pool present
#define NAVCAT_F_PRIME BIT(2)    // .pr pool present
#define NAVCAT_F_ART_TWOFIELD BIT(3) // .art records carry BOTH de-band fields

// The theme draws box art at a fixed size in this library. The loader checks
// these against the record stride rather than trusting them.
#define NAVCAT_ART_W 128
#define NAVCAT_ART_H 115
#define NAVCAT_ART_FIELD_BYTES (NAVCAT_ART_W * NAVCAT_ART_H * 2) /* 29440 */

// Entry records are a fixed stride so artOffset is index * artRecordBytes and
// the table can be indexed without walking it.
//
// DEVIATION from nav_design.md 2.2, which specified 64. The first 64 bytes are
// byte-for-byte that layout. The second 64 carry the ROM header facts that
// getGameInfo() reads, because three of the flags the design wanted BAKED -
// requiresDonorRom, requiresRamDisk and the isDSiMode()/SCFG-locked branches
// around them (iconTitle.cpp:534-551) - are functions of the CONSOLE's runtime
// state (isDSiMode(), *(u32*)0x02FFE1A0, REG_MBK9, sys().arm7SCFGLocked(),
// ms().secondaryDevice, bs().b4dsMode, sys().dsDebugRam()), not of the ROM. A
// generator cannot know them. Caching the INPUTS and running the console's own
// expressions over them is byte-identical by construction; caching the
// conclusions would be wrong on a different console or a different setting.
#define NAVCAT_ENTRY_BYTES 128
#define NAVCAT_HDR_BYTES 64
#define NAVCAT_MAX_ENTRIES 1024
#define NAV_DIRINFO_PAGE_ENTRIES 40
#define NAV_DIRINFO_MAX_PAGES 100
#define NAV_DIRINFO_MAX_ENTRIES (NAV_DIRINFO_PAGE_ENTRIES * NAV_DIRINFO_MAX_PAGES)

// The ordinary directory scanner has memory-dependent ceilings. The optional
// dirInfo.twlm.ini path is distinct: it loads one 40-entry page at a time and
// is bounded by fileBrowse.cpp's 100 page-state slots.
static inline int navDirectoryEntryCapacity(bool extendedMemory) {
	return extendedMemory ? NAVCAT_MAX_ENTRIES : NAVCAT_MAX_ENTRIES / 2;
}

static inline bool navDirectoryCanAppend(int count, bool extendedMemory) {
	return count >= 0 && count < navDirectoryEntryCapacity(extendedMemory);
}

static inline int navDirInfoClampEntryCount(int count) {
	if (count < 0) return 0;
	return count > NAV_DIRINFO_MAX_ENTRIES ? NAV_DIRINFO_MAX_ENTRIES : count;
}

static inline bool navCatalogueCountSupported(int count) {
	return count > 0 && count <= NAVCAT_MAX_ENTRIES;
}

// Icon pool record sizes, exactly the bytes iconUpdate() hands to loadIcon().
//
// A DSi record carries BOTH pairs, not just the animated one: iconUpdate()
// draws banner.icon / banner.palette (iconTitle.cpp:788) whenever
// bnriconisDSi is false, which is every time ANIMATE_DSI_ICONS is off. Storing
// only the DSi block would have drawn a zeroed icon in that case.
#define NAVCAT_ICON_STATIC_BYTES 544   /* u8 icon[512] + u16 palette[16] */
#define NAVCAT_ICON_DSI_BYTES 5024     /* the static 544, then dsi_icon[8][512] + dsi_palette[8][16] + dsi_seq[64] */

// iconKind
#define NAVCAT_ICON_NONE 2   /* no ROM banner: the theme's platform icon, as today */
#define NAVCAT_ICON_STATIC 0
#define NAVCAT_ICON_DSI 1

#define NAVCAT_NO_OFFSET 0xFFFFFFFFu

// .f0 record header, 16 bytes, then 512 bytes of palette, then the LZ4 block.
#define NAVCAT_F0_HDR_BYTES 16
#define NAVCAT_F0_PAL_BYTES 512
// .pr record header, 16 bytes, then raw s16le mono samples.
#define NAVCAT_PR_HDR_BYTES 16

// One decoded video frame plus its palette, which is what an f0 slot holds.
#define NAVCAT_F0_FRAME_BYTES 49152
#define NAVCAT_F0_SLOT_BYTES (NAVCAT_F0_PAL_BYTES + NAVCAT_F0_FRAME_BYTES) /* 49664 */
// Compressed scratch for an f0 job. Same ceiling gamePreview.cpp uses for a
// TWPV frame (49152 + 1024), plus the 4-byte length prefix it never stores.
#define NAVCAT_F0_PACK_MAX 50176

// ---------------------------------------------------------------------------
// Entry flag bits (record offset 60). Bits 0..19 are nav_design.md 2.2 as
// written. Everything above bit 19 is informational; the module RECOMPUTES
// every runtime-dependent flag from the facts at offsets 64..123.
// ---------------------------------------------------------------------------
#define NAVCAT_E_ISDIR BIT(0)
#define NAVCAT_E_ISVALID BIT(1)
#define NAVCAT_E_ISTWLM BIT(2)
#define NAVCAT_E_ISUNLAUNCH BIT(3)
#define NAVCAT_E_ISDSIWARE BIT(4)
#define NAVCAT_E_ISHOMEBREW BIT(5)
#define NAVCAT_E_ISMODERNHB BIT(6)
#define NAVCAT_E_REQRAMDISK BIT(7)
#define NAVCAT_E_BNRSYSSETTINGS BIT(8)
#define NAVCAT_E_WIRELESS_SHIFT 9  /* 2 bits: bnrWirelessIcon 0..2 */
#define NAVCAT_E_DONOR_SHIFT 11    /* 8 bits: requiresDonorRom 0..255 */
#define NAVCAT_E_HASSTILLS BIT(19)
#define NAVCAT_E_INFOFOUND BIT(20) /* the banner read succeeded, so cachedTitle is set */
#define NAVCAT_E_CUSTOMICON_UNK BIT(21) /* customIcon = -1: display as unknown */
#define NAVCAT_E_CUSTOMICON_BIN BIT(22) /* icons/<name>.bin existed at generation */
#define NAVCAT_E_CUSTOMICON_PNG BIT(23) /* icons/<name>.png existed at generation */
// Written by ds/tools/build_catalogue.py on a DIRECTORY entry: reserved0 holds
// how many items that folder held at generation time and, when iconOffset is
// set, the 544-byte static record is the folder's first game's icon. The
// console deliberately does NOT read it. The folder tile must show the first
// game the owner sees when he opens the folder today, and nothing here can
// prove this record still says that: hiding a game with the menu flips a FAT
// attribute inside the folder without moving any stamp, and every launch
// rewrites the Recent and Most Played order. navFolderPreview.cpp reads the
// folder itself instead. The bit stays named so it is never reused for
// something else while cards carrying it exist; directory entries are refused
// by navOpenFolder's isDirectory gate as they always were.
#define NAVCAT_E_FOLDERPREVIEW BIT(24)

// ---------------------------------------------------------------------------
// On-card structures and structural validation
// ---------------------------------------------------------------------------
// Kept header-only so the console loader and the host malformed-cache fixtures
// execute the same bounds code. Matching a record to a live directory entry is
// still navOpenFolder's job and remains per-entry fallback.
namespace NavCatalogueFormat {

struct Header {
	char magic[8];
	u16 version;
	u16 flags;
	u16 entryCount;
	u16 entryStride;
	u16 artWidth;
	u16 artHeight;
	u32 artRecordBytes;
	u32 tableOffset;
	u32 stringPoolOffset;
	u32 iconPoolOffset;
	u32 idxBytes;
	u32 dirStamp;
	u32 crc32;
	u32 generatorStamp;
	u32 artBytes;
	u32 f0Bytes;
	u32 primeBytes;
};

struct Entry {
	u32 nameHash;
	u32 nameOffset;
	u32 titleOffset;
	u32 mtime;
	u32 sizeLo;
	u32 iconOffset;
	u8 iconKind;
	u8 bnrRomType;
	u16 bannerVersion;
	u32 artOffset;
	u32 f0Offset;
	u32 f0Bytes;
	u32 primeOffset;
	u32 primeBytes;
	char gameTid[4];
	u8 unitCode;
	u8 romVersion;
	u16 headerCRC;
	u32 a7mbk6;
	u32 flags;
	u32 arm9StartSig[4];
	u32 arm9binarySize;
	u32 arm7binarySize;
	u32 arm7executeAddress;
	u32 arm7destination;
	u32 arm7idestination;
	u32 accessControl;
	u32 bannerOffset;
	u8 dsi_flags;
	u8 reserved0;
	u16 titleUnits;
	char gameTitle[12];
	u32 entryCrc32;
};

static_assert(sizeof(Header) == NAVCAT_HDR_BYTES, "catalogue header must be 64 bytes");
static_assert(sizeof(Entry) == NAVCAT_ENTRY_BYTES, "catalogue entry must be 128 bytes");

static inline u32 crc32(const u8 *p, u32 len) {
	static const u32 nibble[16] = {
		0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
		0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
		0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
		0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
	};
	u32 c = 0xFFFFFFFFu;
	for (u32 i = 0; i < len; i++) {
		c ^= p[i];
		c = (c >> 4) ^ nibble[c & 0xF];
		c = (c >> 4) ^ nibble[c & 0xF];
	}
	return ~c;
}

static inline bool headerSane(const Header *h, u32 fileBytes) {
	if (!h || fileBytes < NAVCAT_HDR_BYTES) return false;
	if (memcmp(h->magic, "TWLCAT\0\0", 8) != 0) return false;
	if (h->version != NAVCAT_VERSION || h->entryStride != NAVCAT_ENTRY_BYTES) return false;
	if (!navCatalogueCountSupported(h->entryCount)) return false;
	if (h->idxBytes != fileBytes || h->tableOffset != NAVCAT_HDR_BYTES) return false;
	// entryCount is capped first, so this multiplication and addition cannot wrap.
	const u32 tableEnd = h->tableOffset + (u32)h->entryCount * NAVCAT_ENTRY_BYTES;
	if (tableEnd > fileBytes) return false;
	if (h->stringPoolOffset < tableEnd || h->stringPoolOffset > fileBytes) return false;
	if (h->iconPoolOffset < h->stringPoolOffset || h->iconPoolOffset > fileBytes) return false;
	if (h->artRecordBytes != NAVCAT_ART_FIELD_BYTES
	    && h->artRecordBytes != 2 * NAVCAT_ART_FIELD_BYTES) return false;
	return h->artWidth == NAVCAT_ART_W && h->artHeight == NAVCAT_ART_H;
}

static inline bool byteRange(u32 offset, u32 bytes, u32 begin, u32 end) {
	return begin <= end && offset >= begin && bytes <= end - begin && offset <= end - bytes;
}

static inline bool entrySane(const u8 *idx, const Entry *e, const Header *h) {
	if (!idx || !e || !h) return false;
	if (e->entryCrc32 != crc32((const u8 *)e, NAVCAT_ENTRY_BYTES - 4)) return false;
	// Names and titles belong to the string pool, not merely somewhere in the
	// index. Their terminators must land before the icon pool begins.
	if (!byteRange(e->nameOffset, 1, h->stringPoolOffset, h->iconPoolOffset)) return false;
	u32 name = e->nameOffset;
	while (name < h->iconPoolOffset && idx[name]) name++;
	if (name == h->iconPoolOffset) return false;
	if (e->titleOffset != NAVCAT_NO_OFFSET) {
		if ((e->titleOffset & 1)
		    || !byteRange(e->titleOffset, 2, h->stringPoolOffset, h->iconPoolOffset)) return false;
		u32 title = e->titleOffset;
		while (byteRange(title, 2, h->stringPoolOffset, h->iconPoolOffset)
		       && (idx[title] || idx[title + 1])) title += 2;
		if (!byteRange(title, 2, h->stringPoolOffset, h->iconPoolOffset)) return false;
	}
	const u32 iconBytes = e->iconKind == NAVCAT_ICON_DSI
	                          ? NAVCAT_ICON_DSI_BYTES
	                          : (e->iconKind == NAVCAT_ICON_STATIC ? NAVCAT_ICON_STATIC_BYTES : 0);
	if (e->iconKind > NAVCAT_ICON_NONE) return false;
	if (iconBytes) {
		if (!byteRange(e->iconOffset, iconBytes, h->iconPoolOffset, h->idxBytes)) return false;
	} else if (e->iconOffset != NAVCAT_NO_OFFSET) {
		return false;
	}
	if (e->artOffset != NAVCAT_NO_OFFSET) {
		if (!h->artRecordBytes || (e->artOffset % h->artRecordBytes)
		    || !byteRange(e->artOffset, h->artRecordBytes, 0, h->artBytes)) return false;
	}
	if (e->f0Offset != NAVCAT_NO_OFFSET) {
		if (e->f0Bytes <= NAVCAT_F0_HDR_BYTES + NAVCAT_F0_PAL_BYTES
		    || !byteRange(e->f0Offset, e->f0Bytes, 0, h->f0Bytes)) return false;
	}
	if (e->primeOffset != NAVCAT_NO_OFFSET) {
		if (e->primeBytes <= NAVCAT_PR_HDR_BYTES
		    || !byteRange(e->primeOffset, e->primeBytes, 0, h->primeBytes)) return false;
	}
	return true;
}

} // namespace NavCatalogueFormat

// ---------------------------------------------------------------------------
// FNV-1a, 32-bit. The one hash both sides compute.
// ---------------------------------------------------------------------------
static inline u32 navFnv1a(const void *data, u32 len) {
	const u8 *p = (const u8 *)data;
	u32 h = 2166136261u;
	for (u32 i = 0; i < len; i++) {
		h ^= p[i];
		h *= 16777619u;
	}
	return h;
}

static inline u32 navFnv1aStr(const char *s) {
	u32 h = 2166136261u;
	while (*s) {
		h ^= (u8)*s++;
		h *= 16777619u;
	}
	return h;
}

// ---------------------------------------------------------------------------
// The ROM header facts getGameInfo() decides from. Passing these rather than a
// file handle is what lets the catalogue path and the stock path run the SAME
// expressions in the SAME function (navApplyRomFacts, in iconTitle.cpp), so
// there is no second implementation to drift.
// ---------------------------------------------------------------------------
struct NavRomFacts {
	char gameCode[4];
	char gameTitle[12];
	u8 unitCode;
	u8 romversion;
	u16 headerCRC16;
	u32 a7mbk6;
	u32 arm9destination;
	u32 arm9executeAddress;
	u32 arm9binarySize;
	u32 arm7binarySize;
	u32 arm7executeAddress;
	u32 arm7destination;
	u32 arm7idestination;
	u32 accessControl;
	u8 dsi_flags;
	u32 sig[4];   // the four ARM9 signature words at iconTitle.cpp:475
};

// Runs getGameInfo()'s flag decisions over `f`. Defined in iconTitle.cpp, next
// to the code it came out of, and called from getGameInfo() itself.
void navApplyRomFacts(int num, const NavRomFacts &f);
// cachedTitle[] and infoFound[] are file-static in iconTitle.cpp; the catalogue
// points the title straight at its resident string pool, with no copy.
void navSetCachedTitle(int num, const char16_t *title);

// ---------------------------------------------------------------------------
// RAM residency tiers, chosen at boot from the measured free heap.
// ---------------------------------------------------------------------------
enum NavTier {
	NavTierOff = -1,
	NavTier0 = 0,
	NavTier1,
	NavTier2,
	NavTier3
};

// ---------------------------------------------------------------------------
// Public API. Everything is a no-op and returns false when the catalogue is
// disabled, missing or rejected, so no caller needs to know whether it is on.
// ---------------------------------------------------------------------------

// Boot: read the heap probe, pick a tier, log both. Safe to call twice.
void navInit(void);
class ThemeConfig;
bool navThemeFits(const ThemeConfig &theme);   // the catalogue can stand beside this theme (its clock is out of the covers' way); else the menu starts without it

bool navEnabled(void);
int navTier(void);
u32 navFreeHeap(void); // bytes measured at navInit()

// Load (or reuse) the catalogue for the directory the browser has just chdir'd
// into. `names` / `dirs` / `count` are the live listing in the theme's own
// order, exactly as getDirectoryContents left it, and are used to compute the
// directory stamp and to validate per entry. Returns true if at least one
// entry validated.
struct DirEntryView {
	const char *name;
	bool isDirectory;
	u32 fileSize;
	u32 fatTime;
};
bool navOpenFolder(const DirEntryView *entries, int count);
// The catalogue of a folder that A may open next, a piece a call. True: the card was used.
bool navIndexAhead(const char *folder, std::string (*rests)(const char *folder));   // rests: the name on which the row will rest in it; empty: not known
bool navIndexAheadHas(const char *folder, const char *name, u32 size);   // the .idx read ahead for this folder has that game: no need to open its file
void navIndexAheadRests();   // the row stands on no folder: what is held for one is given back
// A small virtual row of original file paths, sharing the same icon/art cache.
// fullPaths and entries have the same order; no shortcuts or copied ROMs.
bool navOpenCollection(const char *const *fullPaths, const DirEntryView *entries, int count);

// Drop the current folder's catalogue (leaving the pools allocated).
void navCloseFolder(void);

// True when entry `idx` (an index into the LIVE listing) came from the
// catalogue and matched on (nameHash, mtime, size). Everything else must take
// the stock path for that entry and only that entry. Folders are never
// "usable" in this sense - nothing of theirs is read from the record - see
// navEntryFolderIconKnownAbsent() for what the catalogue does say about them.
bool navEntryUsable(int idx);
// True when entry `idx` is a FOLDER whose record matched (name, directory flag,
// size 0) and says that neither icons/<name>.bin nor icons/<name>.png existed
// when the catalogue was generated, and that neither is there now (the same
// check of names the ROM records' custom-icon claim relies on). For such a
// folder getGameInfo()'s two access() probes can only fail, so the caller may
// skip them; everything else getGameInfo() does for a folder still runs.
bool navEntryFolderIconKnownAbsent(int idx);
// No picture of its own in icons/, by the names read there at the start and every one written since. False: perhaps.
bool navIconKnownAbsent(const char *name);
// A card write the menu itself made (navFsHooks.cpp), as a path already in
// NavListingCache's normalised form; nullptr when the path could not be
// resolved. Anything under cat/ forgets what opening a folder's catalogue
// found; a name under icons/ withdraws that custom-icon claim.
void navCatalogueNoteChange(const char *normalisedPath);
// Stronger than usable: the record matched AND navFillGameInfo() will actually
// take it rather than handing back to getGameInfo(). This is what "the
// catalogue serves this slot" means to a reader of the log.
bool navEntryServes(int idx);

// True when no more than four entries in [first, first+count) will read the
// card while the page is filled - a ROM the catalogue serves and a folder whose
// icon it knows is absent both read nothing - which is what lets the Now
// Loading bar be suppressed: the bar has to be decided before the page is
// filled, not after.
bool navPageUsable(int first, int count);

// Fill the browser's per-box state for listing entry `idx` into box `num`
// exactly as getGameInfo() would have. Returns false if the entry is not
// usable, in which case the caller must run getGameInfo() itself.
bool navFillGameInfo(int idx, int num);

// --- box art -------------------------------------------------------------
// True when the art record for listing entry `idx` is resident.
bool navArtReady(int idx);
// Compose the resident art into the top-screen shadow buffers and queue a
// band-limited commit. Returns false if nothing was resident, in which case the
// stock updateBoxArt() path must run. Called from inside moveCursor().
// fromMove: the cursor just moved and this is the press-time swap. False when
// updateBoxArt() calls it for a cover the ring has only now finished fetching;
// those are counted separately and never enter the `move -> pixels` population.
bool navSwapTopScreen(int idx, bool fromMove);
// Closes the `move -> pixels` span once the VBlank IRQ has sent the band the
// swap queued. Safe and near-free to call every iteration.
void navSwapPixelsPoll(void);
// FNV-1a over (gameTid, title) for one live slot; 0 when the catalogue does not
// serve it. Identity, for checking a relist did not shift the map.
u32 navEntryIdentHash(int idx);
// True when the catalogue says this entry has no box art at all, so the stock
// path can skip its lookup entirely.
bool navArtKnownAbsent(int idx);

// --- preview -------------------------------------------------------------
// True when the decoded frame 0 for `idx` is resident.
bool navF0Ready(int idx);
// The resident frame-0 index plane (49152 bytes) and its 256-entry palette.
const u8 *navF0Frame(int idx);
const u16 *navF0Palette(int idx);
u16 navF0Fps(int idx);
u16 navF0FrameCount(int idx);
// True when the catalogue says this entry has no clip.pv, so the rest timer
// knows the preview will not be waiting on a video read.
bool navF0KnownAbsent(int idx);
bool navPreviewKnownAbsent(int idx);

// True when firing the preview will not put a card read on the browse loop:
// either frame 0 is already resident, or the catalogue says this title has
// neither a clip nor stills, so all the preview can do is three misses in
// bucketed directories. nav_design.md 5.3(b)'s condition, stated as what it
// actually means.
bool navShortRestOk(int idx);

// --- the prefetch ring ---------------------------------------------------
// Re-centre the ring on the cursor. Cheap: a bounded scan, no I/O.
void navRingCentre(int idx, int listingCount);
// One bounded read, at most, and only when every gate in nav_design.md 4.3
// holds. Called once per browse-loop iteration, after gameSfxService() and
// gamePreviewTick().
void navRingService(void);
// Abandon everything in flight (card ejected, folder left, launch).
void navRingAbandon(void);
// Ring counters for the stats block.
void navRingStats(u32 *done, u32 *cancelled, u32 *bytes, u32 *skipped, u32 *misses,
                 u32 *cardBusy);

// Called by whoever reads the card inside a browse-loop iteration, so that
// never more than one of {clip refill, video read, prefetch} reads per
// iteration. Cleared at the top of each iteration by navRingNewIteration().
void navRingNewIteration(u32 prevIterVblanks);
bool navCardBudgetTaken(void);
void navTakeCardBudget(void);

// Append anything the catalogue has to say, and the trace report, to
// preview.log. A card write, so `idle` must be true: no key down, nothing
// loading, and never inside a measured span.
void navLogService(bool idle);
bool navLogDue();   // there is something to write, and it is time for it
// Queue one already-formatted line into the same preview.log queue navLog()
// uses, for callers outside this file. Bounded and dropped-counted like the
// rest; never touches the card itself.
void navLogNote(const char *text);

#ifndef HOME_GUEST
// Another theme in the running menu (themeLive.cpp). The covers' store is as large as the theme leaves it, and that is worked out
// at a start. A change calls, in this order: Begin before anything is let go; Fit when the old theme is gone and before the new one
// asks for anything, with the largest pieces that one will want: the covers give way only as far as those would find no room, the
// nearest stay; Back when all of the new theme is there: as many covers as a start with it would have, so what is free beside them is
// the same after any number of changes.
bool navStoreBegin(u32 leaving = 0);                   // leaving: bytes in use that the change lets go and that belong to no theme. false: the store is lent (the manual is open); change nothing
void navStoreFit(const u32 *pieces, int count);
void navStoreBack(u32 leaving = 0);                    // leaving: bytes in use now that go soon; then the covers stay as few as they are until navStoreGrow()
void navStoreGrow(void);
bool navStoreLends(void);                              // for the copy of a theme: only the covers of the window stay, until navStoreGrow(). false: there is nothing to give
bool navStoreOwes(void);                               // it has, and has not grown again
bool navStoreGivesWay(void);                            // a request was refused in the middle of a change: the piece that is laid aside goes back
#endif
// The newest RAM log lines for a crash record (navCrashRecord.cpp); crash-safe.
unsigned navLogCrashTail(char (*out)[96], unsigned max);

// The ISR_TOTAL safety valve. Cheap, and called every browse-loop iteration
// rather than only when something is being logged, because it has to work on
// the shipped cards where NAV_TRACE is 0.
void navIsrGuard(void);

#endif

#pragma once
#include <dirent.h>
#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "navListing.h"

// What a folder tile shows when the folder has no picture of its own.
//
// The owner's decision, 2026-09-19: the folder's first game's own 32x32 icon,
// unchanged, on a small hand-drawn stack of cards - one card behind means the
// folder holds two items, two cards mean three or more. An empty folder is a
// plain folder tile. A folder that has been given its own picture keeps it
// exactly as before and never comes near this module.
//
// "First" means exactly the first game he sees when he opens that folder: the
// row's own visibility rules (the FAT hidden attribute, dot-files, folders,
// the extension list, the .md check, the entry cap) and the row's own order
// (Alphabetical, Recent, Most Played, File type, Custom - the same two position
// .ini files the row reads - and the folder's hand-made order on top, where it
// applies), because both come from navListing.h and the caller's own readers. Sub-folders count toward the cards but are never the picture.
// Since 2026-09-24 (lead) the picture is what the row itself draws for that
// game - a DS ROM's banner icon, or the row's per-system icon for any other
// file - and a game the row shows without a picture of its own (a DS ROM
// without a readable banner, the row's "?"; an .argv) is skipped for the next
// one. Before, such a first game gave cards with no picture.
//
// A FOLDER WITH NO GAMES OF ITS OWN (owner, 2026-09-23: "roms" holds only
// dsi, gba and nds) shows its first sub-folder's own picture - the picture
// that sub-folder's tile would show - instead of blank cards:
//   * the sub-folders are tried in the row's own order (the order he sees when
//     he opens the folder), and a sub-folder that has no game either is looked
//     into the same way, depth first, before the next one: an empty first
//     sub-folder falls through to the next;
//   * the picture is the first game on that walk that the row itself draws
//     with a picture: a DS ROM's own banner icon, or the theme's per-system
//     icon the row uses for any other file (GBA, GB, NES, ...; navListing.h
//     rowIconType()). A game the row would show without a picture of its own -
//     a DS ROM whose banner cannot be read (the row's "?"), an .argv - is
//     skipped: the next game in that folder, then the next folder (lead,
//     2026-09-24: roms -> dsi (empty) -> gba shows the GBA icon). The same rule
//     holds for a folder's own games, so a sub-folder lends exactly the picture
//     its own tile shows;
//   * at most MaxProbeDepth levels below the tile, MaxProbeFolders sub-folders
//     and MaxBannerReads banner reads per tile; nothing with a picture within
//     that: today's blank cards;
//   * the cards still count the folder's OWN items, sub-folders included: they
//     say how much is in the folder he is about to open, not in the one lent
//     its picture.
// Each sub-folder costs the same bounded steps as the tile's own folder (an
// opendir, EntriesPerTick entries, one .ini), at the same idle point, and the
// answer is cached like any other. It stays true because the cache entry
// remembers every folder the walk read (its path, its first game, the order of
// its sub-folders), and a relist of any of them that would change the walk
// drops it (reconcile(), forget()).
//
// This module owns three facts per row slot and nothing else:
//   * whether the folder's contents are KNOWN (an unknown folder draws the
//     plain tile, which is also the empty look - never a guess),
//   * how many items it holds, which is what the stack of cards counts,
//   * the picture: a game's icon and palette, or which per-system icon of the row.
// It never draws, never touches the icon banks and never decides what a tile
// looks like; graphics.cpp asks it and iconTitle.cpp uploads what it hands over.
//
// WHERE THE ANSWER COMES FROM
//
//  * The session cache, at page fill: pure memory, so a folder already read
//    this session is on the tile the moment the page is.
//  * Otherwise a read, bounded to one small step per main-loop pass (one
//    opendir, a few directory entries within a 3 ms budget, one .ini, one
//    banner) at the same arbitrated idle point as the folder-contents sampler -
//    never during a page fill, never while input is pending.
//
// NOT from the parent catalogue. The catalogue generator can bake a preview
// into a folder's .idx entry (NAVCAT_E_FOLDERPREVIEW), but nothing the console
// can check cheaply proves it is still true: hiding a game with the menu flips
// a FAT attribute inside the folder without moving any stamp, and every launch
// rewrites the Recent and Most Played order a full card is sorted by. A
// preview that was right at generation time is wrong after the next game he
// plays. So the field is ignored.
//
// WHY THE CACHE CANNOT GO STALE
//
// A folder's listing can only change while the owner is inside it (hide,
// unhide, delete, reorder, a launch that comes back) or while the menu is not
// running (a PC, a new catalogue - the cache does not survive a restart). The
// menu rebuilds the listing after every change it makes, and every rebuild of
// a folder's listing reports the truth about that folder here (reconcile()):
// if its tile would now look different - another first game, or another number
// of cards - the cached answer is dropped and the folder is read again the
// next time its tile is on screen. The folder's own FAT stamp and the whole
// listing policy are part of the key as well.
//
// Host-testable: the C++ standard library, dirent and stdio. The three things
// the row reads besides readdir - FAT attributes, the order .ini files and
// dirInfo.twlm.ini - come in through Source, so the host can supply them.
namespace NavFolderPreview {

constexpr int Slots = 41;            // the 40 row slots plus the lifted reorder tile
constexpr int CacheEntries = 40;     // one page of folders, ~33 KB, round-robin
constexpr int IconBytes = 544;       // 512 bytes of 4bpp icon + 16 u16 palette, a banner's own bytes
constexpr int EntriesPerTick = 8;    // at most this many directory entries per service() call...
constexpr int StepBudgetMs = 3;      // ...and none after the first once a call has run this long (Source::clock)
constexpr int ExaminedBudget = 4096; // raw directory entries examined before the folder is left unknown
constexpr int PathMax = 512;
constexpr int CachePathMax = 256;    // a folder path longer than this is simply never cached
constexpr int MaxItems = 255;        // the count is clamped; the cards only need 0, 1, 2 and 3+
constexpr int MaxExtensions = 64;    // the caller's live extension list is kept up to this many
constexpr int MaxProbeDepth = 3;     // a folder with no games looks this many levels down for a picture...
constexpr int MaxProbeFolders = 8;   // ...opening at most this many sub-folders per tile
constexpr int MaxVisited = 1 + MaxProbeFolders;   // the folders one tile's answer was read from
constexpr int MaxBannerReads = 4;    // DS ROMs opened per tile looking for a readable banner

// The order of a listed folder's sub-folders, as one number: the row's own
// entries in the row's own order, directories only, Back left out. The row
// hands it to reconcile(); the tile computes the same thing from its own scan.
inline uint64_t trailAdd(uint64_t h, const char *name) {
	for (; *name; ++name) { h ^= (uint8_t)*name; h *= 1099511628211ull; }
	h ^= 0x2F; h *= 1099511628211ull;   // a separator no name contains
	return h;
}
template <class E>
uint64_t folderTrail(const std::vector<E> &row) {
	uint64_t h = 14695981039346656037ull;
	for (const E &e : row)
		if (e.isDirectory && e.name != ".." && e.name != ".") h = trailAdd(h, e.name.c_str());
	return h;
}
// The same for its games: every listed file, in the row's order.
template <class E>
uint64_t fileTrail(const std::vector<E> &row) {
	uint64_t h = 14695981039346656037ull;
	for (const E &e : row)
		if (!e.isDirectory) h = trailAdd(h, e.name.c_str());
	return h;
}

// Every input getDirectoryContents() reads for a folder, apart from the files
// themselves. `extensions` is the row's own live list (fileBrowse.cpp's
// navActiveExtensionList) and is copied, not kept.
struct Policy {
	int sortMethod = NavListing::SortAlphabetical;
	bool showHidden = false;
	bool showDirectories = true;
	bool extendedCapacity = false;   // dsiFeatures() || sys().dsDebugRam(): navDirectoryEntryCapacity()
	const std::string_view *extensions = nullptr;
	int extensionCount = 0;
	// navLibraryEnabled(): in the DSi library view a folder's hand-made order
	// applies under every sort, elsewhere only under Custom
	// (NavListing::savedOrderApplies()).
	bool libraryView = false;
};

// The readers the row itself uses, handed in so this module stays host-testable.
struct Source {
	// FAT attributes of one entry, as FAT_getAttr() returns them (-1 on failure).
	int (*attributes)(const char *path) = nullptr;
	// The next entry of an open folder, as readdir() gives it, with its FAT attributes if they came along (`known`). Without
	// it, or without them, the scan asks `attributes`.
	struct dirent *(*entry)(DIR *dir, bool *known, int *attrs) = nullptr;
	// Recent and Most Played positions for a folder's entries, exactly as
	// getDirectoryContents() applies them. `folder` is the getcwd() form of the path.
	void (*applyOrder)(const char *folder, int sortMethod, std::vector<NavListing::Entry> &entries) = nullptr;
	// The folder's hand-made order (the order store, extras/gameorder.ini), as the
	// row reads it: true and the names in order, or false when it has none. Asked
	// only where one applies (NavListing::savedOrderApplies()).
	bool (*savedOrder)(const char *folder, std::vector<std::string> &names) = nullptr;
	// A folder listed from its own dirInfo.twlm.ini: true, its GAMES count and
	// LIST entry 0. False when the folder has none. Asked only for a folder
	// whose scan found that file.
	bool (*dirInfo)(const char *folder, int *itemCount, std::string *firstName) = nullptr;
	// A free-running counter and its rate, for the per-call time budget. With
	// none, a call is bounded by EntriesPerTick alone (the host tests).
	uint32_t (*clock)() = nullptr;
	uint32_t clockPerMs = 0;
};
void setSource(const Source &source);

// ---------------------------------------------------------------- the row asks
// A folder whose contents are not established yet answers false/0 to all
// three, which is the plain tile - the same thing an empty folder shows.
bool known(int slot);
bool hasIcon(int slot);
int itemCount(int slot);
int cardsBehind(int slot);   // 0, 1 or 2, by navFolderCardsArt.h's rule; 0 without a picture: the tile is the plain folder then, not a stack of blank cards
// The picture is a game the row draws with one of the theme's per-system icons:
// its bnrRomType (navListing.h rowIconType()). 0: the picture, if any, is the
// DS banner icon the slot's own banner holds.
int systemIcon(int slot);

// ------------------------------------------------------------- the page tells
// A new directory, a page flip, a rebuilt listing: every row slot goes back to
// unknown. Slot 40 (the lifted reorder tile) and the session cache survive.
void resetPage();
void clearSlot(int slot);
// The reorder mode lifts an entry into its own tile (slot 40) and draws it
// from snapshots taken at the lift; this is that snapshot for the folder art.
void copySlot(int from, int to);

// Page fill. NO file I/O. `path` is the folder's full path as getcwd() would
// return it inside the folder (parent + "/" + name); `fatTime`/`fileSize` are
// what the row's own stat() of it gave. A folder in the session cache is
// answered HERE: returns true, and *icon is its 544 bytes (or null for no
// picture), so the page is drawn with it. Otherwise returns false and the
// folder is read by service().
bool queue(int slot, const char *path, uint32_t fatTime, uint32_t fileSize, const Policy &policy,
           const uint8_t **icon);

// ------------------------------------------------------------- the idle point
struct Result {
	bool changed = false;          // a slot's answer became final on this call
	int slot = -1;
	int itemCount = 0;
	bool hasIcon = false;
	const uint8_t *icon = nullptr; // IconBytes, valid until the next service() call
	int systemIcon = 0;            // the picture is this per-system icon (then icon is null)
	bool touchedCard = false;      // this call read the card; the caller takes the iteration's card budget
};
// One bounded step, for the armed slot nearest `focusSlot` (the cursor):
// an opendir, up to EntriesPerTick directory entries within StepBudgetMs, one
// .ini read, or one banner. Does nothing at all when `budgetAvailable` is false.
// A game that could not be read (a failed open or read, not a game without a
// banner) is skipped for this page only: the answer is shown but not kept.
Result service(bool budgetAvailable, int focusSlot = 0);
// ------------------------------------------- the folders standing in the selected one
// On the top screen the selected folder holds its first ones; a folder among them shows what its own tile in there will: the
// same walk and the same cache, one folder at a time. 1: its picture is `icon` (IconBytes, until the next call) or the
// per-system icon `sys`; 0: it has none; -1: it is being read, and is asked for again with the same path (another path takes
// its place). `fatTime` 0: its stamp is not known. No card access. A page of tiles never loses its cached answers to these.
int beside(const char *path, uint32_t fatTime, uint32_t fileSize, const Policy &policy, const uint8_t **icon, int *sys);
// One step of service()'s for it; true when the card was read. A tile's read in flight ends first.
bool besideStep();
void besideDrop();

// Publication barrier for a transaction-held row: includes an in-flight scan
// whose queue entry was already consumed. Unknown after a failed read is a
// terminal answer, not a reason to wait forever. No I/O here.
bool pendingInRange(int first, int count);

// ---------------------------------------------------- the listing tells the truth
// The row has just (re)built the listing of `folder` (its getcwd() form):
// `itemCount` entries not counting Back, and `firstFile` the first
// non-directory one (null when there is none). A cached answer for that folder
// that would draw a different tile is dropped. Returns true when it dropped one.
// `dirTrail` and `fileTrail` (folderTrail() and fileTrail() of the row) are the
// order of its sub-folders and of its games. A tile remembers every folder its
// walk read, and is dropped when one of them no longer shows the walk what it
// saw: its first game, and - where the walk went past that first game, or on
// into the sub-folders - the games or sub-folders in order. Without them
// (null) only first games are compared.
bool reconcile(const char *folder, int itemCount, const char *firstFile, const uint64_t *dirTrail = nullptr,
               const uint64_t *fileTrail = nullptr);
// Drop whatever is cached for one folder, or for every folder. Also drops any
// tile whose picture was looked for inside that folder.
void forget(const char *folder);
void forgetCache();

// Drop any in-flight read and close its handles. The cache survives.
void cancel();

// Diagnostics for the host proof and the trace log; not used by the product's logic.
struct Stats {
	uint32_t scansStarted = 0, scansFinished = 0, cacheHits = 0, readdirCalls = 0, attributeCalls = 0,
	         orderReads = 0, dirInfoServed = 0, filesOpened = 0, abandoned = 0, reconcileDropped = 0,
	         transientFailures = 0, probes = 0;   // probes: sub-folders opened for a folder with no games
	int lastItems = -1;   // the unclamped count of the last folder a read finished (the tile clamps it)
};
const Stats &stats();
void resetStats();

} // namespace NavFolderPreview

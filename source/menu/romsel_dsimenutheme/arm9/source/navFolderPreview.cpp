#include "navFolderPreview.h"
#include "navFolderCardsArt.h"
#include "navCatalogue.h"   // navDirectoryCanAppend(): the row's own entry cap

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <strings.h>

// Standalone and host-testable: real opendir/readdir/fopen/fread, no DS headers
// beyond the integer types. Every policy input (the extension list, the sort
// method, the hidden-file setting, the entry cap) is passed in by the caller,
// and every reader the row uses besides readdir comes through Source, so this
// module never reads ms() and can be driven on the host against a real
// directory tree with the FAT attributes and .ini files supplied by the test.

namespace NavFolderPreview {
namespace {

// ------------------------------------------------------------------ the table
struct Tile {
	bool known = false;
	bool hasIcon = false;
	uint8_t items = 0;
	uint8_t sys = 0;             // the picture is this per-system icon (rowIconType())
};
Tile tiles[Slots];

// graphics.cpp's VBlank handler draws from this table every frame while the
// main loop writes it. `known` goes false FIRST and true LAST, each behind a
// compiler barrier (a single-core IRQ is exactly what a signal fence orders
// against), so a frame sees either "not known" or a whole answer - never the
// cards of one answer with the picture state of another.
void publish(int slot, int items, bool icon, int sys = 0) {
	tiles[slot].known = false;
	std::atomic_signal_fence(std::memory_order_seq_cst);
	tiles[slot].items = (uint8_t)(items < 0 ? 0 : (items > MaxItems ? MaxItems : items));
	tiles[slot].hasIcon = icon || sys;
	tiles[slot].sys = (uint8_t)sys;
	std::atomic_signal_fence(std::memory_order_seq_cst);
	tiles[slot].known = true;
}
void unpublish(int slot) {
	tiles[slot].known = false;
	std::atomic_signal_fence(std::memory_order_seq_cst);
	tiles[slot].items = 0;
	tiles[slot].hasIcon = false;
	tiles[slot].sys = 0;
}

Source source;
Stats counters;

uint8_t clampItems(int items) { return (uint8_t)(items < 0 ? 0 : (items > MaxItems ? MaxItems : items)); }

// FNV-1a, 64-bit: the first game's identity in a cache entry. Only compared
// with the listing's own first game in reconcile(), never used to find a file.
uint64_t nameHash(const char *s) {
	uint64_t h = 14695981039346656037ull;
	for (; *s; ++s) { h ^= (uint8_t)*s; h *= 1099511628211ull; }
	return h;
}

// A path key: the getcwd() form, with any trailing '/' dropped except the one
// that makes "sd:/" the root. A folder path built from its parent's getcwd()
// and one reported from inside it must compare equal.
bool normalise(char *out, size_t outLen, const char *in) {
	const size_t n = std::strlen(in);
	if (n + 1 > outLen) return false;
	std::memcpy(out, in, n + 1);
	size_t len = n;
	while (len > 1 && out[len - 1] == '/' && out[len - 2] != ':') out[--len] = 0;
	return true;
}

// A path join that FAILS rather than silently truncating into some shorter,
// unrelated path the cut-off bytes happen to spell.
bool joinPath(char *out, size_t outLen, const char *dir, const char *name) {
	const size_t dl = std::strlen(dir);
	const char *sep = (dl && dir[dl - 1] == '/') ? "" : "/";
	const int n = std::snprintf(out, outLen, "%s%s%s", dir, sep, name);
	return n > 0 && (size_t)n < outLen;
}

// ------------------------------------------------------------------- policy
// One page's folders share one parent and one policy, so both are held once
// for the page. The extension list is COPIED: the caller's vector is rebuilt
// when the browse session changes and a held pointer would outlive it.
struct PagePolicy {
	int sortMethod = NavListing::SortAlphabetical;
	bool showHidden = false, showDirectories = true, extendedCapacity = false, libraryView = false;
	std::vector<std::string> extStore;
	std::vector<std::string_view> ext;
	uint32_t key = 0;
	bool set = false;
};
PagePolicy policy;

uint32_t policyKey(const Policy &p) {
	uint32_t h = 2166136261u;
	auto mix = [&h](uint8_t b) { h ^= b; h *= 16777619u; };
	mix((uint8_t)p.sortMethod); mix((uint8_t)(p.sortMethod >> 8));
	mix(p.showHidden ? 1 : 0); mix(p.showDirectories ? 1 : 0); mix(p.extendedCapacity ? 1 : 0);
	mix(p.libraryView ? 1 : 0);
	const int n = p.extensionCount < 0 ? 0 : (p.extensionCount > MaxExtensions ? MaxExtensions : p.extensionCount);
	for (int i = 0; p.extensions && i < n; ++i) {
		for (char c : p.extensions[i]) mix((uint8_t)c);
		mix(0);
	}
	mix((uint8_t)n);
	return h;
}

// ------------------------------------------------------------ session cache
// One page of answers, kept across folder changes for the whole session. Key:
// the folder's path, the FAT stamp its parent's listing read for it, and the
// whole listing policy. reconcile() is what keeps it true - see the header.
// One folder a tile's answer was read from, as the walk saw it: its path, its
// first game (0: none) and the order of its sub-folders (folderTrail()).
// `usesFiles`: the walk went past its first game (skipped one, or all), so its
// games in order matter; `usesDirs`: it went on into its sub-folders.
struct Visit { uint64_t path = 0, first = 0, trail = 0, files = 0; bool usesFiles = false, usesDirs = false; };

struct CacheEntry {
	char path[CachePathMax] = {};
	uint32_t fatTime = 0, fileSize = 0, policyKey = 0;
	bool valid = false, hasIcon = false, hasFirst = false;
	bool beside = false;          // read for the top screen (beside()), no tile has asked for it yet
	int items = 0;                // the real count, for reconcile(); the tile clamps it
	uint64_t firstHash = 0;       // the first game's name, for reconcile()
	uint8_t icon[IconBytes] = {};
	uint8_t sys = 0;              // the picture is this per-system icon
	// Every folder its picture was looked for in, the folder itself first.
	int visitCount = 0;
	Visit visits[MaxVisited];
};
CacheEntry cache[CacheEntries];
unsigned cacheNext = 0;

const CacheEntry *cacheFind(const char *path, uint32_t fatTime, uint32_t fileSize, uint32_t key, bool forTile = true) {
	for (CacheEntry &e : cache)
		if (e.valid && ((e.fatTime == fatTime && e.fileSize == fileSize) || (!forTile && !fatTime)) && e.policyKey == key && !std::strcmp(e.path, path)) {
			if (forTile) e.beside = false;
			return &e;
		}
	return nullptr;
}
// Where a new answer goes: what a tile asked for makes room only for another tile's.
CacheEntry *cacheRoom(bool beside) {
	CacheEntry *aside = nullptr;
	for (CacheEntry &e : cache) { if (!e.valid) return &e; if (e.beside && !aside) aside = &e; }
	return aside || beside ? aside : &cache[cacheNext++ % CacheEntries];
}

void cacheStore(const char *path, uint32_t fatTime, uint32_t fileSize, uint32_t key, int items,
                const char *first, const uint8_t *icon, int sys, const Visit *visits, int visitCount, bool beside) {
	// Never key on a truncated path: a folder deeper than the cache can hold is
	// read again next time rather than answered from somebody else's entry.
	if (std::strlen(path) >= CachePathMax) return;
	CacheEntry *slot = nullptr;
	for (CacheEntry &e : cache)   // one entry per folder and policy: replace, never duplicate
		if (e.valid && e.policyKey == key && !std::strcmp(e.path, path)) { slot = &e; break; }
	const bool had = slot;
	if (!slot && !(slot = cacheRoom(beside))) return;
	CacheEntry &e = *slot;
	e.beside = beside && (!had || e.beside);
	std::snprintf(e.path, sizeof(e.path), "%s", path);
	e.fatTime = fatTime; e.fileSize = fileSize; e.policyKey = key;
	e.items = items < 0 ? 0 : items;
	e.hasFirst = first && first[0];
	e.firstHash = e.hasFirst ? nameHash(first) : 0;
	e.hasIcon = icon != nullptr || sys;
	e.sys = (uint8_t)sys;
	if (icon) std::memcpy(e.icon, icon, IconBytes); else std::memset(e.icon, 0, IconBytes);
	e.visitCount = visitCount < 0 ? 0 : (visitCount > MaxVisited ? MaxVisited : visitCount);
	for (int i = 0; i < e.visitCount; ++i) e.visits[i] = visits[i];
	e.valid = true;
}

// ------------------------------------------------------------------ the read
// The narrow, separate question of whether a name is a real DS/DSi ROM, i.e.
// whether its bytes may be read as a banner at all. A perfectly visible first
// game can be a Mega Drive ROM or a video; only a DS ROM's banner becomes an
// icon, so no other file's random bytes can ever be drawn as one.
bool isDSRomExtension(const char *name) {
	static const char *const ext[] = {".nds", ".dsi", ".ids", ".srl", ".app"};
	const size_t n = std::strlen(name);
	for (const char *e : ext) {
		const size_t el = std::strlen(e);
		if (n <= el) continue;
		bool eq = true;
		for (size_t i = 0; i < el; ++i) if (std::tolower((unsigned char)name[n - el + i]) != e[i]) { eq = false; break; }
		if (eq) return true;
	}
	return false;
}

enum class Stage { Idle, Open, Scan, DirInfo, Order, Header, Banner };

struct Scan {
	Stage stage = Stage::Idle;
	int slot = -1;
	char path[PathMax] = {};     // the tile's folder: the cache key
	uint32_t fatTime = 0, fileSize = 0, key = 0;

	// The folder being read now: the tile's own (depth 0) or, for a folder with
	// no games, one of its sub-folders (depth 1..MaxProbeDepth).
	std::string dirPath;
	int depth = 0;
	int probes = 0;              // sub-folders opened so far (MaxProbeFolders)
	bool transient = false;      // a sub-folder could not be read: show the answer, do not cache it
	// The sub-folders still to try at each level, in the row's order, and the
	// folder they are in. Depth first: the deepest level with any left goes next.
	std::vector<std::string> todo[MaxProbeDepth];
	std::string levelPath[MaxProbeDepth];
	Visit visits[MaxVisited];
	int visitCount = 0;
	int curVisit = -1;           // this folder's own record in visits
	std::vector<std::string> files, dirs;   // this folder's games and sub-folders, in the row's order
	size_t fileAt = 0;           // the game being tried
	int bannerReads = 0;         // DS ROMs opened so far (MaxBannerReads)
	std::string pick;            // the game whose icon is the picture, and the folder it is in
	std::string pickDir;

	DIR *dir = nullptr;
	int fileCount = 0;           // getDirectoryContents()'s file_count: listed entries plus Back
	bool backFound = false;
	bool capped = false;         // the row's entry cap was reached: nothing more is listed
	bool sawDirInfo = false;     // dirInfo.twlm.ini is in the folder: the row lists THAT instead
	int examined = 0;
	std::vector<NavListing::Entry> entries;

	int items = 0;               // the TILE's folder: its own entries, sub-folders included
	std::string first;           // the tile's folder's first non-directory entry in the row's order, or empty

	FILE *file = nullptr;
	uint32_t bannerOffset = 0;
	uint8_t icon[IconBytes] = {};
};
Scan scan;

void closeScan() {
	if (scan.dir) { closedir(scan.dir); scan.dir = nullptr; }
	if (scan.file) { std::fclose(scan.file); scan.file = nullptr; }
}

// Give up on this folder without claiming anything about it. The tile keeps
// the plain shell, which is honest: "not established" and "empty" look the
// same, and only one of them is ever claimed as a fact.
void cancelScan() {
	closeScan();
	scan = Scan();
}

// The folder beside() was asked for, and what came of it. Its scan has a slot of its own behind the row's.
constexpr int BesideSlot = Slots;
struct BesideOne {
	std::string path;            // empty: none
	uint32_t fatTime = 0, fileSize = 0;
	bool known = false, hasIcon = false;
	int sys = 0;
	uint8_t icon[IconBytes];
};
BesideOne one;
void besideKnown(const uint8_t *icon, int sys) {
	one.known = true; one.hasIcon = icon; one.sys = sys;
	if (icon) std::memcpy(one.icon, icon, IconBytes);
}

void abandon() {
	counters.abandoned++;
	if (scan.slot == BesideSlot) besideKnown(nullptr, 0);   // it could not be read: it stays plain while it stands there
	cancelScan();
}

// The queue: one pending slot per row slot. All of a page's folders live in
// the same parent, so the parent is held once and each slot keeps a name.
struct Pending {
	bool armed = false;
	std::string path;   // whole: the folders of a row need not lie in one folder (navGames.h)
	uint32_t fatTime = 0, fileSize = 0;
};
Pending pending[Slots];

// `definite`: the answer follows from what is on the card (no game, not a DS
// ROM, no banner, an unknown banner version) and is cached for the session. A
// read that FAILED says nothing about the card, so it is shown for this page
// only and the folder is read again the next time its page is filled.
void finish(int items, const uint8_t *icon, Result &out, bool definite = true, int sys = 0) {
	if (scan.transient) definite = false;
	if (definite) cacheStore(scan.path, scan.fatTime, scan.fileSize, scan.key, items, scan.first.c_str(), icon, sys, scan.visits, scan.visitCount, scan.slot == BesideSlot);
	else counters.transientFailures++;
	counters.lastItems = items;
	counters.scansFinished++;
	const int slot = scan.slot;
	if (slot >= 0 && slot < Slots) publish(slot, items, icon != nullptr, sys);
	else if (slot == BesideSlot) besideKnown(icon, sys);
	out.changed = slot != BesideSlot;
	out.slot = slot == BesideSlot ? -1 : slot;
	out.itemCount = clampItems(items);
	out.hasIcon = icon != nullptr || sys;
	out.icon = icon;
	out.systemIcon = sys;
	closeScan();
	// Not scan = Scan(): out.icon points into scan.icon until the next call.
	scan.stage = Stage::Idle;
	scan.slot = -1;
	std::vector<NavListing::Entry>().swap(scan.entries);
	for (std::vector<std::string> &t : scan.todo) std::vector<std::string>().swap(t);
	scan.pick.clear();
	std::vector<std::string>().swap(scan.files);
	std::vector<std::string>().swap(scan.dirs);
	scan.fileAt = 0;
	scan.visitCount = scan.probes = scan.bannerReads = 0;
	scan.curVisit = -1;
	scan.transient = false;
}

uint64_t pathHash(const char *path) {
	char key[PathMax];
	return normalise(key, sizeof(key), path) ? nameHash(key) : nameHash(path);
}

// Start reading one folder (the tile's own, or a sub-folder on the walk).
void beginFolder(const char *path, int depth) {
	scan.dirPath = path;
	scan.depth = depth;
	scan.fileCount = 0;
	scan.backFound = scan.capped = scan.sawDirInfo = false;
	scan.examined = 0;
	std::vector<NavListing::Entry>().swap(scan.entries);
	scan.stage = Stage::Open;
}

// The folder just read has no game. Go on to the next sub-folder on the walk
// (depth first, in the row's order), or answer: nothing with a game within the
// limits, so the blank cards of today.
void walkOn(Result &out) {
	for (int d = MaxProbeDepth - 1; d >= 0; --d) {
		while (!scan.todo[d].empty() && scan.probes < MaxProbeFolders) {
			const std::string name = scan.todo[d].front();
			scan.todo[d].erase(scan.todo[d].begin());
			char next[PathMax];
			if (!joinPath(next, sizeof(next), scan.levelPath[d].c_str(), name.c_str())) { scan.transient = true; continue; }
			scan.probes++;
			counters.probes++;
			beginFolder(next, d + 1);
			return;
		}
	}
	finish(scan.items, nullptr, out);
}

// A sub-folder that cannot be read says nothing about the card: skip it, and
// do not keep the answer. The tile's own folder is abandoned as before.
void failFolder(Result &out) {
	if (scan.depth == 0) { abandon(); return; }
	if (scan.dir) { closedir(scan.dir); scan.dir = nullptr; }
	scan.transient = true;
	walkOn(out);
}

// Try this folder's games in the row's order: the first one the row draws with
// a picture decides. A per-system icon needs nothing more from the card; a DS
// ROM needs its banner (the Header and Banner steps), and one without a
// readable banner - the row's "?" - is skipped, as is an .argv. None left: its
// sub-folders, then the rest of the walk.
void tryNextFile(Result &out) {
	Visit *v = scan.curVisit >= 0 ? &scan.visits[scan.curVisit] : nullptr;
	while (scan.fileAt < scan.files.size()) {
		if (scan.fileAt > 0 && v) v->usesFiles = true;   // went past the first game: the games' order matters
		const char *name = scan.files[scan.fileAt].c_str();
		const int type = NavListing::rowIconType(name);
		if (type != 0) { finish(scan.items, nullptr, out, true, type); return; }
		if (isDSRomExtension(name)) {
			if (scan.bannerReads >= MaxBannerReads) { finish(scan.items, nullptr, out); return; }
			scan.pick = scan.files[scan.fileAt];
			scan.pickDir = scan.dirPath;
			scan.stage = Stage::Header;
			return;
		}
		++scan.fileAt;   // an .argv: the row follows it to another file; the tile does not
	}
	if (!scan.files.empty() && v) v->usesFiles = true;
	if (scan.depth < MaxProbeDepth && !scan.dirs.empty()) {
		if (v) v->usesDirs = true;
		scan.todo[scan.depth] = scan.dirs;
		scan.levelPath[scan.depth] = scan.dirPath;
	}
	walkOn(out);
}

// The game being tried has no picture (or could not be read): the next one.
void skipFile(Result &out) {
	if (scan.file) { std::fclose(scan.file); scan.file = nullptr; }
	++scan.fileAt;
	tryNextFile(out);
}

// What the folder just read holds: its games and sub-folders in the row's
// order, and the two orders as trails for reconcile().
void decide(std::vector<std::string> files, std::vector<std::string> dirs, uint64_t dirTrail, uint64_t filesTrail, Result &out) {
	scan.curVisit = -1;
	if (scan.visitCount < MaxVisited) {
		scan.curVisit = scan.visitCount;
		scan.visits[scan.visitCount++] = Visit{pathHash(scan.dirPath.c_str()), files.empty() ? 0 : nameHash(files[0].c_str()),
		                                       dirTrail, filesTrail, false, false};
	}
	scan.files.swap(files);
	scan.dirs.swap(dirs);
	scan.fileAt = 0;
	tryNextFile(out);
}

void scanFor(int slot, const char *full, uint32_t fatTime, uint32_t fileSize) {
	scan = Scan();
	scan.slot = slot;
	std::snprintf(scan.path, sizeof(scan.path), "%s", full);
	scan.fatTime = fatTime;
	scan.fileSize = fileSize;
	scan.key = policy.key;
	beginFolder(full, 0);
	counters.scansStarted++;
}

void takePolicy(const Policy &p, uint32_t key) {
	policy.sortMethod = p.sortMethod;
	policy.showHidden = p.showHidden;
	policy.showDirectories = p.showDirectories;
	policy.extendedCapacity = p.extendedCapacity;
	policy.libraryView = p.libraryView;
	const int n = p.extensionCount < 0 ? 0 : (p.extensionCount > MaxExtensions ? MaxExtensions : p.extensionCount);
	policy.extStore.assign(p.extensions, p.extensions + (p.extensions ? n : 0));
	policy.ext.assign(policy.extStore.begin(), policy.extStore.end());
	policy.key = key;
	policy.set = true;
}

// Take the armed slot nearest the cursor, so the tiles he is looking at are
// read first. Returns false when nothing is armed.
bool startNext(int focusSlot, Result &out) {
	for (int d = 0; d < Slots; ++d) {
		for (int side = 0; side < 2; ++side) {
			const int i = focusSlot + (side ? -d : d);
			if (d == 0 && side) break;
			if (i < 0 || i >= Slots) continue;
			Pending &p = pending[i];
			if (!p.armed) continue;
			p.armed = false;
			if (tiles[i].known) continue;
			const char *const full = p.path.c_str();
			if (const CacheEntry *e = cacheFind(full, p.fatTime, p.fileSize, policy.key)) {
				counters.cacheHits++;
				publish(i, e->items, e->hasIcon && !e->sys, e->sys);
				out.changed = true;
				out.slot = i;
				out.itemCount = clampItems(e->items);
				out.hasIcon = e->hasIcon;
				out.icon = e->hasIcon && !e->sys ? e->icon : nullptr;
				out.systemIcon = e->sys;
				return true;
			}
			scanFor(i, full, p.fatTime, p.fileSize);
			return true;
		}
	}
	return false;
}

} // namespace

void setSource(const Source &s) { source = s; }

bool known(int slot) { return slot >= 0 && slot < Slots && tiles[slot].known; }
bool hasIcon(int slot) { return slot >= 0 && slot < Slots && tiles[slot].known && tiles[slot].hasIcon; }
int itemCount(int slot) { return slot >= 0 && slot < Slots && tiles[slot].known ? tiles[slot].items : 0; }
int cardsBehind(int slot) { return hasIcon(slot) ? nav_cards_behind(itemCount(slot)) : 0; }   // never blank ones
int systemIcon(int slot) { return slot >= 0 && slot < Slots && tiles[slot].known ? tiles[slot].sys : 0; }

void resetPage() {
	// Slots 0..39 are the page and go back to "not established". Slot 40 is the
	// raised tile of an entry being REORDERED, which is in the air across page
	// flips: turning a page while holding a folder rebuilds the listing, and
	// clearing 40 here would take the cards out from under the tile the owner is
	// still carrying. copySlot() writes it at the lift.
	for (int i = 0; i < Slots - 1; ++i) { unpublish(i); pending[i].armed = false; }
	cancelScan();
}

void clearSlot(int slot) {
	if (slot < 0 || slot >= Slots) return;
	unpublish(slot);
	pending[slot].armed = false;
	if (scan.slot == slot) cancelScan();
}

void copySlot(int from, int to) {
	if (from < 0 || from >= Slots || to < 0 || to >= Slots) return;
	if (tiles[from].known) publish(to, tiles[from].items, tiles[from].hasIcon && !tiles[from].sys, tiles[from].sys);
	else unpublish(to);
}

bool queue(int slot, const char *path, uint32_t fatTime, uint32_t fileSize, const Policy &p, const uint8_t **icon) {
	if (icon) *icon = nullptr;
	if (slot < 0 || slot >= Slots) return false;
	// Whatever this slot showed or was waiting for belongs to the entry that
	// was there before - including a read already in flight for it, which would
	// otherwise land on the new folder's tile.
	unpublish(slot);
	pending[slot].armed = false;
	if (scan.slot == slot) cancelScan();
	if (!path) return false;
	char full[PathMax];
	if (!normalise(full, sizeof(full), path)) return false;       // never a truncated path
	const char *slash = std::strrchr(full, '/');
	if (!slash || !slash[1]) return false;

	// A page's folders share one policy. A different one means the page changed
	// under us, so nothing queued for the old one is wanted.
	const uint32_t key = policyKey(p);
	if (!policy.set || key != policy.key) {
		for (Pending &q : pending) q.armed = false;
		if (scan.stage != Stage::Idle) cancelScan();
		takePolicy(p, key);
	}

	if (const CacheEntry *e = cacheFind(full, fatTime, fileSize, policy.key)) {
		counters.cacheHits++;
		publish(slot, e->items, e->hasIcon && !e->sys, e->sys);
		pending[slot].armed = false;
		if (icon) *icon = e->hasIcon && !e->sys ? e->icon : nullptr;
		return true;
	}
	Pending &q = pending[slot];
	q.path.assign(full);
	q.fatTime = fatTime;
	q.fileSize = fileSize;
	q.armed = true;
	return false;
}

bool reconcile(const char *folder, int count, const char *firstFile, const uint64_t *dirTrail, const uint64_t *filesTrail) {
	char key[CachePathMax];
	if (!folder || !normalise(key, sizeof(key), folder)) return false;
	const bool hasFirst = firstFile && firstFile[0];
	const uint64_t firstHash = hasFirst ? nameHash(firstFile) : 0;
	const uint64_t folderHash = nameHash(key);
	bool dropped = false;
	for (CacheEntry &e : cache) {
		if (!e.valid) continue;
		// A tile that looked inside this folder for its picture: still true only
		// while the folder shows the walk the same first game and, where the walk
		// went on into its sub-folders, the same sub-folders in the same order.
		for (int i = 0; i < e.visitCount && e.valid; ++i) {
			const Visit &v = e.visits[i];
			if (v.path != folderHash) continue;
			if (v.first != firstHash || (v.usesDirs && dirTrail && *dirTrail != v.trail)
			    || (v.usesFiles && filesTrail && *filesTrail != v.files)) {
				e.valid = false;
				counters.reconcileDropped++;
				dropped = true;
			}
		}
		if (!e.valid || std::strcmp(e.path, key) != 0) continue;
		const bool sameTile = nav_cards_behind(e.items) == nav_cards_behind(count)
		                      && e.hasFirst == hasFirst && e.firstHash == firstHash;
		if (sameTile) {
			e.items = count < 0 ? 0 : count;   // still the same tile; keep the count exact
		} else {
			e.valid = false;
			counters.reconcileDropped++;
			dropped = true;
		}
	}
	return dropped;
}

void forget(const char *folder) {
	char key[CachePathMax];
	if (!folder || !normalise(key, sizeof(key), folder)) return;
	const uint64_t folderHash = nameHash(key);
	for (CacheEntry &e : cache) {
		if (e.valid && !std::strcmp(e.path, key)) e.valid = false;
		for (int i = 0; i < e.visitCount; ++i)
			if (e.visits[i].path == folderHash) e.valid = false;
	}
}

void forgetCache() {
	for (CacheEntry &e : cache) e.valid = false;
	cacheNext = 0;
}

void cancel() { cancelScan(); }

void besideDrop() {
	if (scan.slot == BesideSlot) cancelScan();
	one.path.clear();
	one.known = false;
}

int beside(const char *path, uint32_t fatTime, uint32_t fileSize, const Policy &p, const uint8_t **icon, int *sys) {
	*icon = nullptr; *sys = 0;
	char full[PathMax];
	if (!path || !normalise(full, sizeof(full), path)) return 0;
	if (one.path != full) {
		besideDrop();
		const uint32_t key = policyKey(p);
		if (!policy.set || key != policy.key) {   // the page was filled under another one: as in queue()
			for (Pending &q : pending) q.armed = false;
			if (scan.stage != Stage::Idle) cancelScan();
			takePolicy(p, key);
		}
		one.path = full; one.fatTime = fatTime; one.fileSize = fileSize;
		if (const CacheEntry *e = cacheFind(full, fatTime, fileSize, key, false)) {
			counters.cacheHits++;
			besideKnown(e->hasIcon && !e->sys ? e->icon : nullptr, e->sys);
		}
	}
	if (!one.known) return -1;
	if (one.hasIcon) *icon = one.icon;
	*sys = one.sys;
	return one.hasIcon || one.sys;
}

bool besideStep() {
	if (one.path.empty() || one.known) return false;
	if (scan.stage == Stage::Idle) scanFor(BesideSlot, one.path.c_str(), one.fatTime, one.fileSize);   // (also one that a new page's queue() cut short)
	return scan.slot == BesideSlot && service(true).touchedCard;
}

bool pendingInRange(int first, int count) {
	for (int i = first; i < first + count; ++i) {
		if (i < 0 || i >= Slots) continue;
		if (pending[i].armed || (scan.stage != Stage::Idle && scan.slot == i)) return true;
	}
	return false;
}

const Stats &stats() { return counters; }
void resetStats() { counters = Stats(); }

Result service(bool budgetAvailable, int focusSlot) {
	Result out;
	if (!budgetAvailable) return out;

	// Nothing in flight: take the next armed slot. A cache hit (a folder read
	// for another slot since this one was queued) is answered without the card.
	if (scan.stage == Stage::Idle && (!startNext(focusSlot, out) || out.changed)) return out;

	switch (scan.stage) {
	case Stage::Open: {
		out.touchedCard = true;
		scan.dir = opendir(scan.dirPath.c_str());
		if (!scan.dir) { failFolder(out); return out; }   // unreadable is not "empty"
		scan.stage = Stage::Scan;
		return out;
	}
	case Stage::Scan: {
		out.touchedCard = true;
		// Bounded twice: at most EntriesPerTick entries, and no further entry
		// once StepBudgetMs has passed (the first always runs), so a slow card
		// costs more passes, never a longer one.
		const uint32_t started = source.clock ? source.clock() : 0;
		for (int n = 0; n < EntriesPerTick; ++n) {
			if (n && source.clock && source.clockPerMs
			    && (uint32_t)(source.clock() - started) >= (uint32_t)StepBudgetMs * source.clockPerMs) break;
			bool said = false;
			int saidAttrs = 0;
			struct dirent *ent = source.entry ? source.entry(scan.dir, &said, &saidAttrs) : readdir(scan.dir);
			counters.readdirCalls++;
			if (!ent) {
				closedir(scan.dir); scan.dir = nullptr;
				scan.stage = scan.sawDirInfo ? Stage::DirInfo : Stage::Order;
				return out;
			}
			if (++scan.examined > ExaminedBudget) { failFolder(out); return out; }
			const char *name = ent->d_name;
			// getDirectoryContents() checks for dirInfo.twlm.ini before it reads
			// the directory at all (access(), which FAT answers case-blind); the
			// tile notices the same file on its way through instead of paying a
			// whole-folder lookup for it.
			if (!strcasecmp(name, "dirInfo.twlm.ini")) scan.sawDirInfo = true;
			// The row stops listing at its own entry cap. Past it the tile only
			// keeps looking for dirInfo.twlm.ini, which would replace the list.
			if (scan.capped || !navDirectoryCanAppend(scan.fileCount, policy.extendedCapacity)) {
				scan.capped = true;
				continue;
			}
			const bool isDir = ent->d_type == DT_DIR;
			// getDirectoryContents()'s gates, with the same outcome for every
			// entry. The row asks for each entry's attributes first; the tile
			// asks only where they can change something - an entry the other
			// gates would list, or ".." while it could still become the Back
			// tile - because every lookup costs a directory walk on the card.
			if (NavListing::hiddenFromRow(name, 0, policy.showHidden)) continue;                 // dot-files
			const bool listed = NavListing::listedInRow(name, isDir, policy.showDirectories, policy.ext);
			const bool backCandidate = policy.showDirectories && !scan.backFound && isDir && std::strcmp(name, "..") == 0;
			if (!listed && !backCandidate) continue;
			char full[PathMax + 256];
			if (!joinPath(full, sizeof(full), scan.dirPath.c_str(), name)) { failFolder(out); return out; }
			if (!policy.showHidden) {
				const int attrs = said ? saidAttrs : source.attributes ? source.attributes(full) : 0;
				if (!said) counters.attributeCalls++;
				if (NavListing::hiddenFromRow(name, attrs, policy.showHidden)) continue;          // the FAT hidden bit
			}
			if (backCandidate) {
				scan.backFound = true;
				scan.fileCount++;
			}
			if (!listed) continue;
			if (!isDir && NavListing::isMegaDriveName(name) && !NavListing::megaDriveHeaderAccepted(full)) continue;
			NavListing::Entry e;
			e.name = name;
			e.isDirectory = policy.showDirectories ? isDir : false;
			e.position = scan.fileCount;
			scan.entries.push_back(std::move(e));
			scan.fileCount++;
		}
		return out;
	}
	case Stage::DirInfo: {
		// The folder is listed from its dirInfo.twlm.ini: that file's GAMES
		// count and its LIST, in its own order, unsorted.
		out.touchedCard = true;
		int count = 0;
		std::string first;
		if (source.dirInfo && source.dirInfo(scan.dirPath.c_str(), &count, &first)) {
			counters.dirInfoServed++;
			std::vector<NavListing::Entry>().swap(scan.entries);
			if (scan.depth == 0) {
				scan.items = count < 0 ? 0 : count;
				scan.first = first;
			}
			// Listed from its .ini, a page at a time: its LIST names games, and
			// the walk does not go below it.
			decide(first.empty() ? std::vector<std::string>() : std::vector<std::string>{first},
			       std::vector<std::string>(), 0, 0, out);
			return out;
		}
		scan.stage = Stage::Order;   // gone since the scan saw it: the row would list the folder itself
		return out;
	}
	case Stage::Order: {
		// The positions for Recent and Most Played come from the same .ini line
		// the row would read inside this folder; then the row's own order
		// (navListing.h's orderRow()): the sort, and the folder's hand-made order
		// on top where it applies, from the same store the row reads it from.
		if (NavListing::sortTakesPositions(policy.sortMethod)) {
			if (!source.applyOrder) { abandon(); return out; }   // no order, no claim
			out.touchedCard = true;
			counters.orderReads++;
			source.applyOrder(scan.dirPath.c_str(), policy.sortMethod, scan.entries);
		}
		std::vector<std::string> saved;
		bool handMade = false;
		if (NavListing::savedOrderApplies(policy.libraryView, policy.sortMethod)) {
			if (!source.savedOrder) { abandon(); return out; }   // no order, no claim
			out.touchedCard = true;   // the store reads its file on first use
			counters.orderReads++;
			handMade = source.savedOrder(scan.dirPath.c_str(), saved);
		}
		NavListing::orderRow(scan.entries, policy.sortMethod, handMade ? &saved : nullptr);
		std::vector<std::string> files, dirs;
		for (const NavListing::Entry &e : scan.entries) {
			if (!e.isDirectory) files.push_back(e.name);   // the picture is a GAME
			else if (e.name != ".." && e.name != ".") dirs.push_back(e.name);
		}
		const uint64_t dirTrail = folderTrail(scan.entries), filesTrail = fileTrail(scan.entries);
		if (scan.depth == 0) {
			scan.items = (int)scan.entries.size();
			scan.first = files.empty() ? std::string() : files[0];
		}
		std::vector<NavListing::Entry>().swap(scan.entries);
		decide(std::move(files), std::move(dirs), dirTrail, filesTrail, out);
		return out;
	}
	case Stage::Header: {
		// A DS ROM on the walk (tryNextFile()): its banner is the picture if it
		// can be read. One that has none is what the row shows as "?": skipped.
		char full[PathMax + 256];
		if (!joinPath(full, sizeof(full), scan.pickDir.c_str(), scan.pick.c_str())) { abandon(); return out; }
		out.touchedCard = true;
		scan.file = std::fopen(full, "rb");
		counters.filesOpened++;
		scan.bannerReads++;
		if (!scan.file) { scan.transient = true; skipFile(out); return out; }   // could not open it: not kept, read again next time
		// The banner pointer, 4 bytes at 0x68 of the ROM header - one bounded
		// read, never the whole header. A file too short to have one has no
		// banner (a definite answer); a read ERROR is not an answer.
		uint8_t word[4];
		if (std::fseek(scan.file, 0x68, SEEK_SET) != 0 || std::fread(word, 1, 4, scan.file) != 4) {
			if (std::ferror(scan.file)) { scan.transient = true; skipFile(out); return out; }
			scan.bannerOffset = 0;
		} else {
			scan.bannerOffset = (uint32_t)word[0] | ((uint32_t)word[1] << 8) | ((uint32_t)word[2] << 16) | ((uint32_t)word[3] << 24);
		}
		scan.stage = Stage::Banner;
		return out;
	}
	case Stage::Banner: {
		out.touchedCard = true;
		// version(2) + crc(8) + reserved(22) + icon(512) + palette(32): the
		// fixed prefix every banner version shares.
		uint8_t head[2 + 8 + 22 + 512 + 32];
		bool good = false;
		if (scan.bannerOffset >= 0x80000000u) {
			// Not an offset any ROM has (and past what a seek can express here):
			// the row cannot read a banner from it either. A definite answer.
		} else if (scan.bannerOffset && scan.file) {
			const bool seeked = std::fseek(scan.file, (long)scan.bannerOffset, SEEK_SET) == 0;
			const bool read = seeked && std::fread(head, 1, sizeof(head), scan.file) == sizeof(head);
			// A banner that runs off the end of the file is no banner; a failed
			// seek or read is not an answer at all.
			if (!read && (!seeked || std::ferror(scan.file))) { scan.transient = true; skipFile(out); return out; }
			if (!read) { skipFile(out); return out; }
			const uint16_t version = (uint16_t)(head[0] | (head[1] << 8));
			// The banner versions this menu knows (gbatek): 1, 2, 3, 0x103.
			// Anything else is not a banner, so its bytes are never drawn.
			if (version == 1 || version == 2 || version == 3 || version == 0x103) {
				std::memcpy(scan.icon, head + 32, 512);
				std::memcpy(scan.icon + 512, head + 32 + 512, 32);
				good = true;
			}
		}
		if (!good) { skipFile(out); return out; }   // no banner the row can draw: its "?", skipped
		finish(scan.items, scan.icon, out);
		return out;
	}
	default:
		scan.stage = Stage::Idle;
		return out;
	}
}

} // namespace NavFolderPreview

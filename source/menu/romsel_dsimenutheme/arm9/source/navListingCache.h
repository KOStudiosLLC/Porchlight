#pragma once
#ifndef __TWILIGHTMENU_NAVLISTINGCACHE__
#define __TWILIGHTMENU_NAVLISTINGCACHE__

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <string_view>
#include <vector>

/*
 * Recent folder listings, kept in RAM.
 *
 * Every Enter and every Back used to list the target folder from the card:
 * readdir plus two by-name lookups per entry (FAT_getAttr for the hidden bit,
 * stat for size and time), 3.7-5 ms an entry on the owner's DSi, so 65-225 ms
 * for the folders on a full card (v59e28 log). This keeps the finished
 * listing - filtered and sorted, exactly what getDirectoryContents() produced -
 * for the folders visited recently, and hands it back without touching the
 * card.
 * File operations may also publish a verified in-RAM projection after their
 * journal commits (navFileOpsRows.h): changed names have fresh metadata, the
 * core's order edits preserve untouched neighbours, and the current settings
 * and reloaded order-store revision supply a fresh signature. The filesystem
 * hooks are never suppressed; unknown rows remain invalidated cache misses.
 *
 * Nothing here decides what a listing contains. A hit returns the records a
 * scan of the same folder produced under the same settings; the only question
 * is whether that scan is still true. Three rules keep it true, and each is a
 * rule rather than a list of call sites:
 *
 *  1. The key is the folder's full path, and the signature covers every
 *     setting the scan reads: showHidden, showDirectories, sortMethod, the
 *     capacity rule and the whole extension list. A different setting is a
 *     different listing and simply misses.
 *  2. Within one run of the menu nothing but the menu writes the card: a hook
 *     only reads, the ARM7 only moves sectors for the ARM9, and pulling the SD
 *     card stops the menu on the "SD card was removed" screen (checkSdEject).
 *     Every write the menu makes goes through newlib, and navFsHooks.cpp wraps
 *     the calls that can change a listing (open for writing, unlink, rename,
 *     mkdir, rmdir, FAT_setAttr) at link time. Each one drops the listing of
 *     the folder it touched, and of the object itself and anything under it.
 *     A path it cannot resolve for certain drops everything.
 *  3. The sort inputs that live in other files - gameorder.ini,
 *     recentlyplayed.ini, timesplayed.ini - drop every listing when written.
 *  4. A scan is only kept if nothing touched its folder while it ran: the scan
 *     services the frame between readdir steps, and what runs there can write
 *     (see scanBegin()).
 *  5. A scan is only kept if it met no read error. A one-off error changes what
 *     that one scan lists (a failed FAT_getAttr reads as "hidden", a failed
 *     stat as size 0, a failed readdir ends the folder early); kept, it would
 *     last the whole run. getDirectoryContents() hands such a scan to
 *     discardScan() instead, and the next visit scans again.
 *
 * Only folders on the device the menu itself runs from are kept: a Slot-1
 * flashcard browsed from an SD-booted DSi can be swapped under the menu.
 *
 * RAM: at most kBudgetBytes, charged as packed bytes plus a fixed overhead per
 * folder, over at most kMaxFolders folders. A listing that would not fit on
 * its own is not kept. The folders on the way up from the one being stored are
 * the last to be evicted, because Back is the move this exists for.
 *
 * Host-testable: no libnds, no ms(), no card. tools/host-tests
 * nav_listing_cache_test.cpp drives it against a fake card.
 */
namespace NavListingCache {

constexpr size_t kBudgetBytes = 32 * 1024;
// 16, not 8: browsing all fifteen genre folders on a full card used 4.9 KB
// of the budget at 8, so the folder count, not the bytes, was what evicted.
constexpr int kMaxFolders = 16;
// Fixed bookkeeping charged per kept folder on top of its packed bytes and its
// key, so the budget bounds what the heap loses and not only the blobs.
constexpr size_t kSlotOverheadBytes = 64;

struct Meta {
	int fileCount = 0;
	int fileStartPos = 0;
	bool backFound = false;
};

struct Stats {
	uint32_t hits = 0;
	uint32_t misses = 0;
	uint32_t stores = 0;
	uint32_t evictions = 0;
	uint32_t drops = 0;           // listings dropped because something changed
	uint32_t dropAlls = 0;        // times everything was dropped at once
	uint32_t signatureMisses = 0; // a kept listing, but for other settings
	uint32_t tooBig = 0;          // listings that would not fit the budget on their own
	uint32_t noMemory = 0;        // the heap refused the allocation
	uint32_t racedScans = 0;      // a change touched the folder while it was being scanned
	uint32_t readErrors = 0;      // scans that met a read error, so were not kept
	uint32_t unkeyable = 0;       // folders whose path cannot be a key (an 8.3 alias in it)
	uint32_t bytes = 0;           // charged bytes currently kept
	int folders = 0;
};

enum class Change {
	Write,     // opened for writing: a file is created, or its size/time changes
	Remove,    // unlink
	Rename,    // either side of a rename
	Attr,      // FAT_setAttr: the hidden bit decides whether an entry is listed
	MakeDir,
	RemoveDir,
};

// Packed record, 20 bytes; the names follow the table in one pool.
struct Packed {
	uint32_t nameOffset;
	uint32_t fileSize;
	uint32_t fatTime;
	int32_t position;
	uint8_t flags;
	uint8_t pad[3];
};
static_assert(sizeof(Packed) == 20, "packed listing record must stay 20 bytes");
constexpr uint8_t kFlagDirectory = 1;
constexpr uint8_t kFlagCustomPos = 2;
constexpr int kBesideShift = 2;   // the files beside a game (navBeside.h), four bits

// A kept listing's bytes. malloc-owned so that a refusal is visible under
// -fno-exceptions instead of aborting.
struct Blob {
	uint8_t *data = nullptr;
	size_t size = 0;
};

// --- keys ------------------------------------------------------------------
// The cache's form of a path: "dev:/a/b", ASCII lower-cased (FAT compares
// names without case), no "." or ".." components, no trailing slash except on
// a device root ("sd:/"). `cwd` resolves a relative path and a path without a
// device. Returns false when the path cannot be resolved with certainty.
bool normalise(const char *path, const char *cwd, std::string &out);

// True when `cwd` is on the device named by `device` ("sd:" or "fat:").
bool onDevice(const char *cwd, const char *device);

// FNV-1a over every setting the scan reads.
uint32_t signature(bool showHidden, bool showDirectories, int sortMethod, bool extendedCapacity,
                   const std::vector<std::string_view> &extensions);
// Fold one more input into a signature. Anything the scan comes to read later
// (a saved-order store's revision, navLibraryEnabled()) goes in through this -
// see navListingSignature() in fileBrowse.cpp - or a kept listing outlives it.
static inline uint32_t mix(uint32_t sig, uint32_t word) {
	for (int b = 0; b < 4; ++b) {
		sig ^= (uint8_t)(word >> (b * 8));
		sig *= 16777619u;
	}
	return sig;
}

// An 8.3 alias ("~" and a digit) somewhere in a normalised path. A folder kept
// under its alias could not be matched by a change spelled with its long name,
// so such a path is never a key; a change spelled with one drops everything.
bool hasAlias(const std::string &normalised);

// --- the store (navListingCache.cpp) -----------------------------------------
// The charge for keeping `payload` bytes under `key`.
size_t charge(const std::string &key, size_t payload);
// malloc `size` bytes into `out`; false (and counted) when the heap refuses.
bool allocate(size_t size, Blob &out);
void release(Blob &blob);
// The kept listing of `key` under `signature`, or nullptr. A kept listing under
// another signature is dropped: it describes settings no longer in force.
const Blob *find(const std::string &key, uint32_t signature, Meta &meta);
// Keep `blob` for `key`, evicting as needed. Takes ownership of blob.data
// either way.
bool put(const std::string &key, uint32_t signature, Blob &blob, const Meta &meta);
// A scan of `key` produced a listing that will not be kept (too big for the
// budget, or the heap refused it): whatever was kept for `key` goes too, since
// the scan just replaced it.
void refuse(const std::string &key, bool tooBig);
// The same, for a path that can never be a key (hasAlias()); counted apart.
void refuseUnkeyable(const std::string &key);

// The scan window. The scan calls bgOperations() between readdir steps, and
// what runs there can write (the theme music cache, the preview log). A change
// reported while `cwd` is being scanned that touches it - or one that cannot be
// placed - marks the scan, and a marked scan is not kept: the listing it built
// may predate the change. store() and discardScan() close the window, and so
// does ScanWindow's destructor, however the scan ends.
void scanBegin(const char *cwd);
bool scanRaced(const std::string &key);
void scanEnd();

class ScanWindow {
public:
	ScanWindow() = default;
	ScanWindow(const ScanWindow &) = delete;
	ScanWindow &operator=(const ScanWindow &) = delete;
	void begin(const char *cwd) { scanBegin(cwd); }
	~ScanWindow() { scanEnd(); }
};

// A scan of `cwd` met a read error: what it built is not kept (and nothing
// kept for `cwd` survives it). Counted in Stats::readErrors.
void discardScan(const char *cwd);

// Everything goes. `why` is kept for the next log line.
void dropAll(const char *why);
// A mutation at `path` (resolved against `cwd`): drops the listing of the
// folder that holds it, and of the object itself and everything under it.
// Paths are matched without their device, because one card can be mounted
// under two names (see pathPart() in the .cpp). Writes to the sort-input INIs
// drop everything. An unresolvable path, a non-ASCII one (FAT folds case
// beyond ASCII, this does not) or one with an 8.3 alias in it ("~1") also
// drops everything.
void noteChange(const char *path, const char *cwd, Change kind);
// The same, for a path already normalised; nullptr means "unknown".
void noteChangeNormalised(const char *normalised, Change kind);

const Stats &stats();
// The reason for the most recent drop since the last call, or nullptr.
const char *takeDropNote();
void resetForTest();

// Does an open() with these flags change what a listing could say about the
// file (whether it exists, its size or its time)? Read-only opens do not.
static inline bool openChangesListing(int flags) {
	if (flags & (O_CREAT | O_TRUNC | O_APPEND)) return true;
	const int acc = flags & O_ACCMODE;
	return acc == O_WRONLY || acc == O_RDWR;
}

// How the write hooks (navFsHooks.cpp) turn the path a call was given into a
// key: an absolute "dev:/..." path needs no working directory, so `cwd(buf,
// size)` - which must return true and fill buf - is only asked for a relative
// one. False means "could be anything".
template <class CwdFn>
bool resolveForHook(const char *path, CwdFn cwd, std::string &out) {
	if (normalise(path, nullptr, out)) return true;
	char buf[768];
	return cwd(buf, sizeof(buf)) && normalise(path, buf, out);
}

// --- typed halves -------------------------------------------------------------
// T is any record with name (std::string), isDirectory, position, customPos,
// fileSize, fatTime and beside - fileBrowse.cpp's DirEntry, or the host test's.
template <class T>
size_t packedBytes(const std::vector<T> &entries) {
	size_t bytes = entries.size() * sizeof(Packed);
	for (const T &e : entries) bytes += e.name.size() + 1;
	return bytes;
}

template <class T>
void pack(const std::vector<T> &entries, uint8_t *out) {
	uint32_t at = (uint32_t)(entries.size() * sizeof(Packed));
	for (size_t i = 0; i < entries.size(); ++i) {
		const T &e = entries[i];
		Packed p{};
		p.nameOffset = at;
		p.fileSize = e.fileSize;
		p.fatTime = e.fatTime;
		p.position = e.position;
		p.flags = (uint8_t)((e.isDirectory ? kFlagDirectory : 0) | (e.customPos ? kFlagCustomPos : 0) | (e.beside & 15) << kBesideShift);
		std::memcpy(out + i * sizeof(Packed), &p, sizeof(p));
		std::memcpy(out + at, e.name.data(), e.name.size());
		out[at + e.name.size()] = 0;
		at += (uint32_t)e.name.size() + 1;
	}
}

template <class T>
void unpack(const Blob &blob, std::vector<T> &out) {
	out.clear();
	if (!blob.data || blob.size < sizeof(Packed)) return;
	Packed first;
	std::memcpy(&first, blob.data, sizeof(first));
	const size_t count = first.nameOffset / sizeof(Packed);
	out.resize(count);
	for (size_t i = 0; i < count; ++i) {
		Packed p;
		std::memcpy(&p, blob.data + i * sizeof(Packed), sizeof(p));
		T &e = out[i];
		e.name.assign((const char *)blob.data + p.nameOffset);
		e.isDirectory = (p.flags & kFlagDirectory) != 0;
		e.customPos = (p.flags & kFlagCustomPos) != 0;
		e.beside = p.flags >> kBesideShift & 15;
		e.position = p.position;
		e.fileSize = p.fileSize;
		e.fatTime = p.fatTime;
	}
}

// Is there one? Nothing is copied; it counts as used.
inline bool has(const char *cwd, uint32_t sig) {
	std::string key; Meta meta;
	return normalise(cwd, cwd, key) && find(key, sig, meta);
}

// Hand back the kept listing of `cwd`, if there is one under this signature.
template <class T>
bool restore(const char *cwd, uint32_t sig, std::vector<T> &out, Meta &meta) {
	std::string key;
	if (!normalise(cwd, cwd, key)) return false;
	const Blob *blob = find(key, sig, meta);
	if (!blob) return false;
	unpack(*blob, out);
	return true;
}

// Keep the listing a scan of `cwd` has just produced. When it is not kept,
// `whyNot` (if given) says why, in words for the log.
template <class T>
bool store(const char *cwd, uint32_t sig, const std::vector<T> &entries, const Meta &meta,
           const char **whyNot = nullptr) {
	auto no = [whyNot](const char *why) {
		if (whyNot) *whyNot = why;
		return false;
	};
	std::string key;
	if (!normalise(cwd, cwd, key)) {
		scanEnd();
		return no("path");
	}
	if (scanRaced(key)) {
		refuse(key, false);
		return no("changed while scanned");
	}
	if (hasAlias(key)) {
		refuseUnkeyable(key);
		return no("8.3 alias in the path");
	}
	const size_t bytes = packedBytes(entries);
	if (charge(key, bytes) > kBudgetBytes) {
		refuse(key, true);
		return no("too big");
	}
	Blob blob;
	if (!allocate(bytes, blob)) {
		refuse(key, false);
		return no("no memory");
	}
	if (bytes) pack(entries, blob.data);
	return put(key, sig, blob, meta) || no("no slot");
}

} // namespace NavListingCache

#endif

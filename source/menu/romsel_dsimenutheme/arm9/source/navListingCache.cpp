#include "navListingCache.h"

#include <cstdio>
#include <cstdlib>

// See navListingCache.h for what this keeps and why it can be trusted.
namespace NavListingCache {

namespace {

struct Slot {
	bool used = false;
	std::string key;
	uint32_t sig = 0;
	Meta meta;
	Blob blob;
	size_t charged = 0;
	uint32_t lastUse = 0;
};

Slot slots[kMaxFolders];
Stats st;
uint32_t useClock = 0;
char dropNote[112] = {0};
bool dropNoted = false;
// The scan window: the folder being scanned right now, and whether a change
// touched it before its listing could be stored.
bool scanning = false;
bool scanDirty = false;
std::string scanKey;

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
bool separator(char c) { return c == '/' || c == '\\'; }

// "sd:" from "sd:/roms", or empty when there is no device part.
size_t deviceLength(const char *p) {
	for (size_t i = 0; p[i]; ++i) {
		if (p[i] == ':') return i + 1;
		if (separator(p[i])) return 0;
	}
	return 0;
}

// Is `a` a folder above `b`? Both normalised.
bool isAncestor(const std::string &a, const std::string &b) {
	if (b.size() <= a.size() || b.compare(0, a.size(), a) != 0) return false;
	return a.back() == '/' || b[a.size()] == '/';
}

// A normalised path without its device: "/roms/nds" from "sd:/roms/nds".
// Changes are matched on this, so a write through one device name drops the
// same folder kept under another. flashcardFound() is only access("fat:/"),
// and nothing stops a DLDI driver from mounting the SD card itself as fat:,
// in which case the same folder has two names. Matching without the device
// costs, at worst, a rescan after a write on the other device.
std::string pathPart(const std::string &normalised) {
	const size_t dev = deviceLength(normalised.c_str());
	return normalised.substr(dev);
}

void note(const char *what, const char *path) {
	std::snprintf(dropNote, sizeof(dropNote), "%s%s%s", what, path ? " " : "", path ? path : "");
	dropNoted = true;
}

void releaseSlot(Slot &s) {
	if (!s.used) return;
	release(s.blob);
	st.bytes -= (uint32_t)s.charged;
	st.folders--;
	s.used = false;
	s.key.clear();
	s.key.shrink_to_fit();
	s.charged = 0;
}

Slot *slotFor(const std::string &key) {
	for (Slot &s : slots)
		if (s.used && s.key == key) return &s;
	return nullptr;
}

// Least recently used first, but never a folder above `keeping` while anything
// else is left: Back from `keeping` is the move this cache exists for.
Slot *victim(const std::string &keeping) {
	Slot *best = nullptr;
	bool bestAncestor = true;
	for (Slot &s : slots) {
		if (!s.used || s.key == keeping) continue;
		const bool ancestor = isAncestor(s.key, keeping);
		if (!best || (bestAncestor && !ancestor) || (ancestor == bestAncestor && s.lastUse < best->lastUse)) {
			best = &s;
			bestAncestor = ancestor;
		}
	}
	return best;
}

bool aliasIn(const char *p) {
	for (const char *c = p; *c; ++c)
		if (*c == '~' && c[1] >= '0' && c[1] <= '9' && c != p && c[-1] != '/') return true;   // (an alias has something in front of it; a drawn case's own file has not)
	return false;
}

bool nonAsciiOrAlias(const char *p) {
	for (const char *c = p; *c; ++c)
		if ((unsigned char)*c >= 0x80) return true;
	return aliasIn(p);
}

bool endsWith(const char *s, const char *tail) {
	const size_t n = std::strlen(s), t = std::strlen(tail);
	return n >= t && std::memcmp(s + n - t, tail, t) == 0;
}

// Does a change to `changed` (whose folder is `parent`) touch the listing of
// the folder at `kept`? All three device-less. Its folder, itself, or below it.
// The top of the card also looks into "roms": it is listed there or not by whether a game is in it (navFirstFolder.h).
bool touches(const std::string &kept, const std::string &parent, const std::string &changed) {
	return kept == parent || kept == changed || isAncestor(changed, kept) || (kept == "/" && isAncestor("/roms", changed));
}

} // namespace

bool normalise(const char *path, const char *cwd, std::string &out) {
	out.clear();
	if (!path || !path[0]) return false;
	std::string device, rest;
	const size_t dev = deviceLength(path);
	if (dev && separator(path[dev])) {
		// Absolute with a device, which is how nearly every write in this menu
		// names its file: the working directory is not needed at all.
		device.assign(path, dev);
		rest = path + dev;
	} else {
		const size_t cwdDev = cwd ? deviceLength(cwd) : 0;
		if (!cwdDev || !separator(cwd[cwdDev])) return false;
		if (dev) {
			// "sd:name" is relative to that device's own directory, which is only
			// known when it is the current one.
			if (dev != cwdDev) return false;
			for (size_t i = 0; i < dev; ++i)
				if (lowerAscii(path[i]) != lowerAscii(cwd[i])) return false;
			device.assign(path, dev);
			rest = std::string(cwd + cwdDev) + "/" + (path + dev);
		} else {
			device.assign(cwd, cwdDev);
			rest = separator(path[0]) ? std::string(path) : std::string(cwd + cwdDev) + "/" + path;
		}
	}

	// Walk the components. "." goes, ".." climbs (and may not climb past the
	// root), and FatFs's own rule is followed for trailing dots and spaces,
	// which it strips from a name before looking it up.
	std::vector<std::string> parts;
	size_t i = 0;
	while (i < rest.size()) {
		while (i < rest.size() && separator(rest[i])) ++i;
		size_t j = i;
		while (j < rest.size() && !separator(rest[j])) ++j;
		if (j > i) {
			std::string part = rest.substr(i, j - i);
			if (part == ".") {
				// nothing
			} else if (part == "..") {
				if (parts.empty()) return false;
				parts.pop_back();
			} else {
				while (!part.empty() && (part.back() == '.' || part.back() == ' ')) part.pop_back();
				if (part.empty()) return false;
				parts.push_back(part);
			}
		}
		i = j;
	}

	out = device;
	out += '/';
	for (size_t k = 0; k < parts.size(); ++k) {
		if (k) out += '/';
		out += parts[k];
	}
	for (char &c : out) c = lowerAscii(c);
	return true;
}

bool onDevice(const char *cwd, const char *device) {
	if (!cwd || !device) return false;
	const size_t n = std::strlen(device);
	if (!n || device[n - 1] != ':') return false;
	for (size_t i = 0; i < n; ++i)
		if (!cwd[i] || lowerAscii(cwd[i]) != lowerAscii(device[i])) return false;
	return separator(cwd[n]);
}

uint32_t signature(bool showHidden, bool showDirectories, int sortMethod, bool extendedCapacity,
                   const std::vector<std::string_view> &extensions) {
	uint32_t h = 2166136261u;
	auto mix = [&h](uint8_t b) { h ^= b; h *= 16777619u; };
	mix(showHidden ? 1 : 0);
	mix(showDirectories ? 1 : 0);
	for (int b = 0; b < 4; ++b) mix((uint8_t)((uint32_t)sortMethod >> (b * 8)));
	mix(extendedCapacity ? 1 : 0);
	for (const std::string_view &e : extensions) {
		for (char c : e) mix((uint8_t)c);
		mix(0);
	}
	mix((uint8_t)extensions.size());
	return h;
}

bool hasAlias(const std::string &normalised) { return aliasIn(normalised.c_str()); }

size_t charge(const std::string &key, size_t payload) { return payload + key.size() + 1 + kSlotOverheadBytes; }

bool allocate(size_t size, Blob &out) {
	out.data = nullptr;
	out.size = 0;
	if (!size) return true;
	out.data = (uint8_t *)std::malloc(size);
	if (!out.data) {
		++st.noMemory;
		return false;
	}
	out.size = size;
	return true;
}

void release(Blob &blob) {
	std::free(blob.data);
	blob.data = nullptr;
	blob.size = 0;
}

const Blob *find(const std::string &key, uint32_t signature, Meta &meta) {
	Slot *s = slotFor(key);
	if (s && s->sig != signature) {
		++st.signatureMisses;
		releaseSlot(*s);
		s = nullptr;
	}
	if (!s) {
		++st.misses;
		return nullptr;
	}
	++st.hits;
	s->lastUse = ++useClock;
	meta = s->meta;
	return &s->blob;
}

bool put(const std::string &key, uint32_t signature, Blob &blob, const Meta &meta) {
	const size_t charged = charge(key, blob.size);
	if (charged > kBudgetBytes) {
		release(blob);
		refuse(key, true);
		return false;
	}
	if (Slot *old = slotFor(key)) releaseSlot(*old);
	while (st.folders >= kMaxFolders || st.bytes + charged > kBudgetBytes) {
		Slot *v = victim(key);
		if (!v) break;
		releaseSlot(*v);
		++st.evictions;
	}
	for (Slot &s : slots) {
		if (s.used) continue;
		s.used = true;
		s.key = key;
		s.sig = signature;
		s.meta = meta;
		s.blob = blob;
		s.charged = charged;
		s.lastUse = ++useClock;
		blob.data = nullptr;
		blob.size = 0;
		st.bytes += (uint32_t)charged;
		st.folders++;
		st.stores++;
		return true;
	}
	release(blob);   // unreachable while kMaxFolders slots exist and eviction ran
	return false;
}

void scanBegin(const char *cwd) {
	scanDirty = false;
	scanning = cwd && normalise(cwd, cwd, scanKey);
}

bool scanRaced(const std::string &key) {
	const bool raced = scanning && scanDirty && scanKey == key;
	scanEnd();
	if (raced) ++st.racedScans;
	return raced;
}

void scanEnd() {
	scanning = false;
	scanDirty = false;
}

void discardScan(const char *cwd) {
	scanEnd();
	++st.readErrors;
	std::string key;
	if (cwd && normalise(cwd, cwd, key)) refuse(key, false);
}

void refuseUnkeyable(const std::string &key) {
	++st.unkeyable;
	refuse(key, false);
}

void refuse(const std::string &key, bool tooBig) {
	if (tooBig) ++st.tooBig;
	if (Slot *old = slotFor(key)) releaseSlot(*old);
}

void dropAll(const char *why) {
	if (scanning) scanDirty = true;   // whatever this was, it may have touched the scan too
	int dropped = 0;
	for (Slot &s : slots) {
		if (!s.used) continue;
		releaseSlot(s);
		++dropped;
	}
	if (dropped) {
		st.drops += (uint32_t)dropped;
		++st.dropAlls;
		note(why ? why : "everything", nullptr);
	}
}

void noteChangeNormalised(const char *p, Change kind) {
	if (!st.folders && !scanning) return;   // nothing kept or being built, nothing to drop
	if (!p) {
		dropAll("unresolved path");
		return;
	}
	if (nonAsciiOrAlias(p)) {
		dropAll("non-ASCII or 8.3 path");
		return;
	}
	// The sort inputs. They live under _nds, but every folder's order can come
	// from them.
	static const char *const sortInputs[] = {"/_nds/twilightmenu/extras/gameorder.ini",
	                                        "/_nds/twilightmenu/extras/recentlyplayed.ini",
	                                        "/_nds/twilightmenu/extras/timesplayed.ini"};
	for (const char *tail : sortInputs) {
		if (endsWith(p, tail)) {
			dropAll("sort input written");
			return;
		}
	}
	const std::string path(p);
	const size_t slash = path.rfind('/');
	const size_t dev = deviceLength(p);
	if (slash == std::string::npos || !dev || slash < dev) {
		dropAll("unresolved path");
		return;
	}
	// The root itself changing ("sd:/"): there is no folder above it to drop,
	// and everything is under it.
	if (slash + 1 == path.size()) {
		dropAll("device root changed");
		return;
	}
	// Compared without the device: see pathPart().
	const std::string changed = path.substr(dev);
	const std::string parent = slash == dev ? std::string("/") : path.substr(dev, slash - dev);
	if (scanning && touches(pathPart(scanKey), parent, changed)) scanDirty = true;
	int dropped = 0;
	for (Slot &s : slots) {
		if (!s.used) continue;
		if (touches(pathPart(s.key), parent, changed)) {
			releaseSlot(s);
			++dropped;
		}
	}
	if (dropped) {
		st.drops += (uint32_t)dropped;
		static const char *const kindName[] = {"write", "remove", "rename", "attr", "mkdir", "rmdir"};
		note(kindName[(int)kind], p);
	}
}

void noteChange(const char *path, const char *cwd, Change kind) {
	if (!st.folders && !scanning) return;
	std::string p;
	noteChangeNormalised(normalise(path, cwd, p) ? p.c_str() : nullptr, kind);
}

const Stats &stats() { return st; }

const char *takeDropNote() {
	if (!dropNoted) return nullptr;
	dropNoted = false;
	return dropNote;
}

void resetForTest() {
	for (Slot &s : slots) releaseSlot(s);
	scanning = scanDirty = false;
	scanKey.clear();
	st = Stats();
	useClock = 0;
	dropNote[0] = 0;
	dropNoted = false;
}

} // namespace NavListingCache

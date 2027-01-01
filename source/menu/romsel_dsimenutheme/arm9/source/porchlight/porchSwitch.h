#pragma once
// porchSwitch.h - which of two whole versions of Porchlight runs, and the change from one to the other.
// Used by the starter (BOOT.NDS) and by the menu, and by the desk tests: it knows nothing of the console and calls no file system. All it has is
// "read sectors" and "write one sector", so a test can cut the power after any single write.
//
// The live files keep their names. A change-over exchanges what the names point at: first cluster, size and time in the directory entries. Nothing
// is copied, no cluster is taken or freed.
//   forward   update/in/NN.part -> live, live -> update/old/NN.part, that -> update/in/NN.part
//   undone    the exact reverse, for a version that did not say "good" at its first start
//   back      live <-> update/old, later, by hand (L+R at power-on) or because the menu was asked to
// update/mark.bin holds two places for the mark, written in turn; the newest whole one counts. Before the first entry changes, the mark holds the
// place and the old value of every entry, and which way it goes. Whoever starts next finishes that first. An entry that holds none of the noted
// values was changed by somebody else: then nothing is written.
// BOOT.NDS is never replaced this way, so it knows no file of ours by name: the names stand in mark.bin too, written by the menu, and only ever get
// more. A later version may bring files that nobody knows of today.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace PorchSwitch {

constexpr unsigned kSector = 512, kPart = 4, kFiles = 31;       // kPart: sectors of a mark, and of a table of names. 31 files: a mask has a bit for each, and one to spare
constexpr uint8_t kVersion = 2;                 // of the mark, and what a starter that can do this writes into it
constexpr uint32_t kMarkBytes = 32768, kMarkSecond = 16384, kNamesAt = 4096;       // the names lie behind each of the two places, at kNamesAt from it
#define PORCH_UPDATE "/_nds/TWiLightMenu/update"
constexpr const char *kMarkFile = PORCH_UPDATE "/mark.bin";
constexpr const char *kStarterFile = "/BOOT.NDS";
constexpr const char *kStarterSign = "changes over 2: forward, undone, back";   // stands in a BOOT.NDS that can. 1 (Beta 1 to 4, which had no updates): 15 files, two sectors each. Nothing of the one reads the other's mark

// ---- The names: which files a version is made of. One table is kPart sectors.
enum Kind : uint8_t { Plain, Program, HomeImage };      // Program: a DS header with a checksum. HomeImage: 'HGI1' and its own length
struct Name { uint8_t kind; char path[63]; };           // the path from the card's root, "/_nds/..."; empty: a place no version here uses
struct Names {
	uint8_t magic[8];
	uint8_t count, spare[51];
	uint32_t crc;                                   // over everything else, spare included
	Name file[kFiles];
};
static_assert(sizeof(Name) == 64 && sizeof(Names) == kPart * kSector, "kPart sectors");
constexpr uint8_t kNamesMagic[8] = {'P', 'L', 'N', 'A', 'M', 'E', 'S', '2'};
// A file with just this in it: that version has no such file. So nothing is ever empty that should not be, and no entry has to be made or removed at a start.
constexpr char kNone[] = "PLNONE1\n";
constexpr unsigned kNoneBytes = sizeof kNone - 1;

struct Disk {
	bool (*read)(void *ctx, uint32_t sector, uint32_t count, void *to);
	bool (*write)(void *ctx, uint32_t sector, const void *from);    // one sector
	void *ctx;
};

inline uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
inline uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }
inline void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

inline uint32_t crc32(const void *data, unsigned n) {
	const uint8_t *p = (const uint8_t *)data;
	uint32_t c = ~0u;
	while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); }
	return ~c;
}
inline uint16_t crc16(const uint8_t *p, unsigned n) {
	uint32_t c = 0xFFFF;
	while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xA001u & -(c & 1)); }
	return (uint16_t)c;
}

// ---- What a directory entry points at, and where the entry is
struct Value { uint32_t cluster, size, time; };
inline bool same(const Value &a, const Value &b) { return a.cluster == b.cluster && a.size == b.size && a.time == b.time; }
struct Place { uint32_t sector; uint8_t index; };
inline Value valueAt(const uint8_t *e) { return {(uint32_t)get16(e + 0x14) << 16 | get16(e + 0x1A), get32(e + 0x1C), get32(e + 0x16)}; }
inline void valuePut(uint8_t *e, const Value &v) { put16(e + 0x14, v.cluster >> 16); put16(e + 0x1A, v.cluster); put32(e + 0x1C, v.size); put32(e + 0x16, v.time); }

// ---- The card's file table, for reading only
class Volume {
	Disk disk;
	uint32_t fat = 0, data = 0, root = 0, rootSectors = 0, rootCluster = 0, perCluster = 0, clusters = 0;
	uint32_t at = 0, have = 0;
	uint32_t within = 0;                    // the folder the last find() ended in
	bool missed = false;                    // a sector could not be read since fresh()
	alignas(32) uint8_t window[8 * kSector];

	static bool isVolume(const uint8_t *b) {
		return get16(b + 510) == 0xAA55 && (b[0] == 0xEB || b[0] == 0xE9) && get16(b + 11) == kSector && b[13] && !(b[13] & (b[13] - 1)) && get16(b + 14) && b[16] >= 1 && b[16] <= 2;
	}
	static constexpr uint32_t kFolderSectors = 0x1000;     // no folder is longer (65536 entries)
	static char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
	static bool sameName(const char *a, const char *name, unsigned length) {
		for (unsigned i = 0; i < length; i++) if (!a[i] || low(a[i]) != low(name[i])) return false;
		return a[length] == 0;
	}
	bool lookIn(uint32_t cluster, const char *name, unsigned length, Place *place, uint8_t entry[32]) {
		char text[14 * 20];                     // the long name collected so far
		int left = -1;                          // its pieces still to come; -1: none
		uint8_t sum = 0;
		const bool fixedRoot = !cluster;
		uint32_t n = 0, seen = cluster, again = 1;      // as in chain(): a folder that leads back into itself is not walked through again and again
		for (uint32_t done = 0; done < kFolderSectors;) {
			const uint32_t first = fixedRoot ? root : sectorOf(cluster), count = fixedRoot ? rootSectors : perCluster;
			for (uint32_t s = 0; s < count; s++, done++) for (unsigned i = 0; i < 16; i++) {
				const uint8_t *b = sector(first + s);
				if (!b) return false;
				const uint8_t *e = b + i * 32;
				if (!e[0]) return false;
				if (e[0] == 0xE5) { left = -1; continue; }
				if ((e[11] & 0x3F) == 0x0F) {
					const int n = e[0] & 0x1F;
					if (e[0] & 0x40) { left = n; sum = e[13]; memset(text, 0, sizeof text); }
					if (n < 1 || n > 20 || left != n || sum != e[13]) { left = -1; continue; }
					static const uint8_t At[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
					for (int k = 0; k < 13; k++) { const uint16_t c = get16(e + At[k]); text[(n - 1) * 13 + k] = c == 0xFFFF ? 0 : c < 0x80 ? (char)c : 1; }
					left = n - 1;
					continue;
				}
				uint8_t own = 0;
				for (int k = 0; k < 11; k++) own = (uint8_t)((own >> 1 | own << 7) + e[k]);
				const bool isLong = left == 0 && own == sum;
				left = -1;
				if (e[11] & 0x08) continue;
				if (!isLong) {
					int n = 0;
					for (int k = 0; k < 8 && e[k] != ' '; k++) text[n++] = (char)e[k];
					if (e[8] != ' ') { text[n++] = '.'; for (int k = 8; k < 11 && e[k] != ' '; k++) text[n++] = (char)e[k]; }
					text[n] = 0;
				}
				if (!sameName(text, name, length)) continue;
				*place = {first + s, (uint8_t)i};
				memcpy(entry, e, 32);
				return true;
			}
			if (fixedRoot || !(cluster = next(cluster)) || cluster == End || cluster == seen) return false;
			if (++n == again) { seen = cluster; again *= 2; }
		}
		return false;
	}

public:
	static constexpr uint32_t End = ~0u;
	explicit Volume(const Disk &d) : disk(d) {}
	const uint8_t *sector(uint32_t s) {
		if (have && s >= at && s < at + have) return window + (s - at) * kSector;
		at = s;
		have = disk.read(disk.ctx, s, 8, window) ? 8 : disk.read(disk.ctx, s, 1, window) ? 1 : 0;
		if (!have) missed = true;
		return have ? window : nullptr;
	}
	bool write(uint32_t s, const uint8_t *from) { have = 0; return disk.write(disk.ctx, s, from); }
	void fresh(void) { have = 0; missed = false; }  // somebody else may have written since
	// "Not there", "damaged" and "changed" may only mean "could not be read" then: no reason to write anything.
	bool unread(void) const { return missed; }
	bool mount(void) {
		const uint8_t *b = sector(0);
		uint32_t start = 0;
		if (!b || get16(b + 510) != 0xAA55) return false;
		if (!isVolume(b)) {
			uint32_t starts[4];
			for (int i = 0; i < 4; i++) starts[i] = get32(b + 0x1C6 + i * 16);
			int i = 0;
			for (; i < 4; i++) if ((start = starts[i]) && (b = sector(start)) && isVolume(b)) break;
			if (i == 4) return false;
		}
		const uint32_t table = get16(b + 22) ? get16(b + 22) : get32(b + 36), total = get16(b + 19) ? get16(b + 19) : get32(b + 32);
		perCluster = b[13];
		rootSectors = (get16(b + 17) * 32 + kSector - 1) / kSector;
		rootCluster = rootSectors ? 0 : get32(b + 44);
		fat = start + get16(b + 14);
		root = fat + b[16] * table;
		data = root + rootSectors;
		if (total <= data - start) return false;
		clusters = (total - (data - start)) / perCluster;
		return clusters >= 4085 && (rootSectors || rootCluster >= 2);        // no FAT12
	}
	uint32_t firstOf(const Value &v) const { return rootSectors ? v.cluster & 0xFFFF : v.cluster; }
	uint32_t clusterBytes(void) const { return perCluster * kSector; }
	bool isCluster(uint32_t c) const { return c >= 2 && c < clusters + 2; }
	bool holds(uint32_t s) const { return s < data + clusters * perCluster; }
	uint32_t sectorOf(uint32_t cluster) const { return data + (cluster - 2) * perCluster; }
	uint32_t next(uint32_t cluster) {               // 0: damaged
		const uint32_t width = rootSectors ? 2 : 4;
		const uint8_t *b = isCluster(cluster) ? sector(fat + cluster / (kSector / width)) : nullptr;
		if (!b) return 0;
		b += cluster % (kSector / width) * width;
		const uint32_t n = width == 2 ? get16(b) : get32(b) & 0x0FFFFFFF;
		return n >= (width == 2 ? 0xFFF8u : 0x0FFFFFF8u) ? End : isCluster(n) ? n : 0;
	}
	bool find(const char *path, Place *place, Value *value, bool folder = false) {
		uint32_t cluster = rootCluster;
		uint8_t e[32];
		while (*path == '/') {
			const char *name = ++path;
			while (*path && *path != '/') path++;
			within = cluster;
			if (!lookIn(cluster, name, (unsigned)(path - name), place, e)) return false;
			*value = valueAt(e);
			if (!*path) return !(e[11] & 0x10) != folder;
			if (!(e[11] & 0x10) || !isCluster(cluster = firstOf(*value))) return false;
		}
		return false;
	}
	// How many clusters a chain has that comes to its end; 0: it does not, one of them is damaged, or there are more than `most`.
	uint32_t chain(uint32_t c, uint32_t most) {
		uint32_t n = 0, seen = c, again = 1;    // seen: an earlier one, ever later: a chain that leads back into itself meets it soon
		while (isCluster(c) && n++ < most) {
			if ((c = next(c)) == End) return n;
			if (c == seen) return 0;
			if (n == again) { seen = c; again *= 2; }
		}
		return 0;
	}
	// The clusters of a file are exactly as many as its length needs.
	bool chained(const Value &v) {
		const uint32_t n = (uint32_t)(((uint64_t)v.size + perCluster * kSector - 1) / (perCluster * kSector));
		return n && chain(firstOf(v), n) == n;
	}
	// Every cluster of a chain is there, and at least as many as the length needs.
	bool sound(const Value &v) {
		if (!firstOf(v)) return !v.size;
		const uint32_t n = chain(firstOf(v), clusters);
		return n && (uint64_t)n * perCluster * kSector >= v.size;
	}
	// The clusters behind a folder's name are its own: the chain is whole and begins with the entries for itself and for the folder it lies in. Whoever
	// has been given them since has something else there, or, a new folder, lies elsewhere. Only right after find().
	bool ownFolder(const Value &v) {
		const uint32_t c = firstOf(v);
		const uint8_t *b = isCluster(c) && sound(v) ? sector(sectorOf(c)) : nullptr;
		return b && b[0] == '.' && b[1] == ' ' && b[11] & 0x10 && firstOf(valueAt(b)) == c && b[32] == '.' && b[33] == '.' && firstOf(valueAt(b + 32)) == within;
	}
	bool soundFolder(const char *path) { Place p; Value v; return find(path, &p, &v, true) && ownFolder(v); }
	// The name lets go of its clusters, and nobody frees them: gone (a folder), or an empty file.
	bool letGo(const Place &p, bool gone, uint8_t *buffer) {
		const uint8_t *b = sector(p.sector);
		if (!b) return false;
		memcpy(buffer, b, kSector);
		uint8_t *e = buffer + p.index * 32;
		if (gone) e[0] = 0xE5; else valuePut(e, {0, 0, valueAt(e).time});
		return put(p.sector, buffer);
	}
	// The power went while the menu's file system wrote: it keeps no order between names and the file table, so a name in this folder may
	// lead to clusters that count as free. Whoever is given them next would lose them with that name. The name becomes an empty file, and the
	// folder itself goes when it stands on such clusters. ours: a mark was read out of this folder, it stays. False: to be done again.
	bool mend(const char *folder, uint8_t *buffer, bool ours = false) {
		Place p; Value v;
		if (!find(folder, &p, &v, true)) return !missed;
		if (!ours && !ownFolder(v)) return !missed && letGo(p, true, buffer);
		for (uint32_t c = firstOf(v), n = 0; isCluster(c) && n < 64; c = next(c), n++) for (uint32_t s = 0; s < perCluster; s++) {
			const uint8_t *b = sector(sectorOf(c) + s);
			if (!b) return false;
			memcpy(buffer, b, kSector);
			bool other = false;
			for (unsigned i = 0; i < 16; i++) {
				uint8_t *e = buffer + i * 32;
				if (!e[0]) { if (other && !put(sectorOf(c) + s, buffer)) return false; return !missed; }
				if (e[0] == 0xE5 || e[11] & 0x18) continue;     // gone, a piece of a long name, a folder
				const Value is = valueAt(e);
				if (sound(is)) continue;
				if (missed) return false;
				valuePut(e, {0, 0, is.time}); other = true;
			}
			if (other && !put(sectorOf(c) + s, buffer)) return false;
		}
		return !missed;
	}
	bool put(uint32_t s, const uint8_t *from) {     // and looked at afterwards
		for (int tries = 0; tries < 3; tries++) { const bool wrote = write(s, from); const uint8_t *b = sector(s); if (wrote && b && !memcmp(b, from, kSector)) return true; }
		return false;
	}
	uint32_t sectorAt(const Value &v, uint32_t byte) {      // 0: not there
		uint32_t c = firstOf(v), n = byte / kSector;
		for (; n >= perCluster; n -= perCluster) c = next(c);
		return isCluster(c) ? sectorOf(c) + n : 0;
	}
};

// ---- The mark
enum State : uint8_t {
	Rest = 1,       // what is live is good, or came by card
	Go,             // the menu: update/in is whole; change over at the next start
	Trial,          // the starter: the new version has been started. A start that still finds this goes back
	Back            // the menu, asked to: change with update/old at the next start
};
enum Why : uint8_t { WhyNone, WhyNoGood, WhyHeld, WhyAsked, WhyNotWhole, WhyChanged, WhyCard };
inline const char *whyText(unsigned w) {
	static const char *const text[] = {"-", "it did not say good at its first start", "L+R held at power-on", "asked in the menu", "a file was not whole",
		"the files were changed on a computer", "the card did not take the change"};
	return w < sizeof text / sizeof *text ? text[w] : "?";
}
enum { Live, Old, In, Places };

struct Record {
	uint8_t magic[8];
	uint32_t seq;
	uint8_t version, state, why, moving;    // moving: the entries are being changed to what this record says
	uint8_t way;                            // what the entries hold compared with v: 0 the same, 1 forward, 2 live and old exchanged
	uint8_t starter;                        // version of the BOOT.NDS that has seen this card; 0: none that can change over
	uint8_t oldGood, beforeGood;            // oldGood: L+R may take it. before: what update/old was before the version on trial
	uint8_t gaveUp;                         // badId was tried and came back
	uint8_t busy;                           // files below update/ may have been in the middle of being written or removed
	uint8_t count, namesIn;                 // how many files, and in which of the two places their names stand
	uint32_t namesCrc;
	uint32_t inMask, oldMask, beforeMask;   // files that differ from the live ones; bit = place in the names
	uint8_t stood, kept, none[2];           // on trial: 1 the page stood and the keys were read, 2 and it has had its second start. kept: at rest, and update/in is whole all the same (keep())
	uint32_t liveId, oldId, inId, beforeId, badId;          // numbers of versions; 0: not known
	uint8_t index[kFiles][Places], pad[3];
	uint32_t sector[kFiles][Places];
	Value v[kFiles][Places];
	uint8_t rest[kPart * kSector - 12 - 12 - 4 - 12 - 4 - 20 - 96 - 12 * kFiles - 36 * kFiles - 4];       // 0, for later. BOOT.NDS writes it back as it was, and the sum covers it
	uint32_t crc;
};
static_assert(sizeof(Record) == kPart * kSector && sizeof(Record::index) + sizeof(Record::pad) == 96 && kNamesAt >= sizeof(Record), "kPart sectors; its sum says whether all are there");
constexpr uint8_t kMagic[8] = {'P', 'L', 'M', 'A', 'R', 'K', '1', 0};

inline void recordNew(Record *r) { memset(r, 0, sizeof *r); memcpy(r->magic, kMagic, 8); r->version = kVersion; r->state = Rest; }
inline void recordSeal(Record *r) { r->crc = crc32(r, offsetof(Record, crc)); }
inline bool recordWhole(const Record *r) {
	for (auto &file : r->index) for (uint8_t i : file) if (i >= kSector / 32) return false;      // no entry of a sector
	return !memcmp(r->magic, kMagic, 8) && r->version == kVersion && r->crc == crc32(r, offsetof(Record, crc)) && r->state >= Rest && r->state <= Back && r->way <= 2 && r->count <= kFiles && r->namesIn < 2;
}

// What entry `place` of file `f` has to hold.
inline Value target(const Record &r, unsigned f, unsigned place) {
	const uint32_t mask = r.way == 2 ? r.oldMask : r.inMask;
	if (!(mask >> f & 1) || !r.way) return r.v[f][place];
	if (r.way == 1) return r.v[f][place == Live ? In : place == Old ? Live : Old];
	return r.v[f][place == Live ? Old : place == Old ? Live : In];
}

class Switch {
	Volume &card;
	uint32_t slot[2][2 * kPart] = {};       // the sectors of the two places: those of the mark, then those of the names
	int newest = 0;
	bool sure = true;                       // the card holds what r said at the last save()
	alignas(32) uint8_t buffer[kPart * kSector];
	Record was;                             // what r was, while it is changed: too long for a small stack

	bool part(int place, unsigned first, void *to) {
		for (unsigned i = 0; i < kPart; i++) { const uint8_t *b = card.sector(slot[place][first + i]); if (!b) return false; memcpy((uint8_t *)to + i * kSector, b, kSector); }
		return true;
	}
	bool putPart(int place, unsigned first, const void *from) {
		for (unsigned i = 0; i < kPart; i++) if (!card.put(slot[place][first + i], (const uint8_t *)from + i * kSector)) return false;
		return true;
	}
	uint32_t all(void) const { return (1u << r.count) - 1; }
	static const char *partPath(char *path, unsigned p, unsigned f) {       // as short names, one entry each
		strcpy(path, p == Old ? PORCH_UPDATE "/old/00.OLD" : PORCH_UPDATE "/in/00.NEW");
		char *n = path + strlen(path) - 6;
		n[0] = (char)('0' + f / 10); n[1] = (char)('0' + f % 10);
		return path;
	}
	bool entry(const Record &r, unsigned f, unsigned p, uint32_t mask) const { return mask >> f & 1 && r.sector[f][p]; }
	// The entry holds one of the noted values. cutOff: the last write may have reached the card in part, so each 16 bits count alone.
	static bool known(const uint8_t *e, const Value *v, bool cutOff) {
		if (!e[0] || e[0] == 0xE5) return false;        // removed on a computer, by Setup or by hand: all the rest still stands there, but its clusters are free or somebody else's
		const Value is = valueAt(e);
		if (same(is, v[Live]) || same(is, v[Old]) || same(is, v[In])) return true;
		if (!cutOff) return false;
		uint8_t n[Places][32];
		for (unsigned p = 0; p < Places; p++) valuePut(n[p], v[p]);
		for (unsigned i = 0x14; i < 0x20; i += 2) if (get16(e + i) != get16(n[Live] + i) && get16(e + i) != get16(n[Old] + i) && get16(e + i) != get16(n[In] + i)) return false;
		return true;
	}
	// Every entry of the files in mask to its target. Looks at all of them before it writes the first.
	enum Outcome { Done, Changed, Card };
	Outcome apply(uint32_t mask, bool cutOff) {
		for (int pass = 0; pass < 2; pass++) for (unsigned f = 0; f < r.count; f++) for (unsigned p = 0; p < Places; p++) {
			if (!entry(r, f, p, mask)) continue;
			const uint32_t s = r.sector[f][p];
			bool before = false;                    // this sector was done with an earlier entry
			for (unsigned k = 0; k < f * Places + p; k++) before |= entry(r, k / Places, k % Places, mask) && r.sector[k / Places][k % Places] == s;
			if (before) continue;
			if (!card.holds(s)) return Changed;     // the mark was copied here from a larger card: these places are not on this one, and never will be
			const uint8_t *now = card.sector(s);
			if (!now) return Card;
			memcpy(buffer, now, kSector);
			bool other = false;
			for (unsigned g = f; g < r.count; g++) for (unsigned q = 0; q < Places; q++) {
				if (!entry(r, g, q, mask) || r.sector[g][q] != s) continue;
				uint8_t *e = buffer + r.index[g][q] * 32;
				const Value is = valueAt(e), to = target(r, g, q);
				if (!known(e, r.v[g], cutOff)) return Changed;
				if (!same(is, to)) { valuePut(e, to); other = true; }
			}
			if (!pass || !other) continue;
			for (int tries = 0;; tries++) {
				const bool wrote = card.write(s, buffer);
				now = card.sector(s);
				if (wrote && now && !memcmp(now, buffer, kSector)) break;
				if (tries == 2) return Card;
			}
		}
		return Done;
	}
	void settle(void) {                     // way 0 again: v is what the entries hold now
		for (unsigned f = 0; f < r.count; f++) { Value t[Places]; for (unsigned p = 0; p < Places; p++) t[p] = target(r, f, p); memcpy(r.v[f], t, sizeof t); }
		r.way = 0;
	}
	void forget(Why why) {                  // somebody changed the files: what lies there is what runs, and nothing else is known
		was = r;
		recordNew(&r);
		r.seq = was.seq; r.starter = was.starter; r.busy = was.busy; r.why = why; r.gaveUp = was.gaveUp; r.badId = was.badId;
		r.count = was.count; r.namesIn = was.namesIn; r.namesCrc = was.namesCrc;
	}
	// Cut off half-way, two names of a file may lead to the same clusters. If a computer then removed or replaced one of them, those clusters are free
	// or somebody else's, and a part that still leads there would take them along when it is written or removed. So the parts let go of theirs, and
	// nobody frees them: some room is lost, no file is.
	bool letPartsGo(void) {
		char path[40];
		for (unsigned f = 0; f < r.count; f++) for (unsigned p : {(unsigned)Old, (unsigned)In}) {
			Place at; Value v;
			if (card.find(partPath(path, p, f), &at, &v) && card.firstOf(v) && !card.letGo(at, false, buffer)) return false;
			if (card.unread()) return false;
		}
		return true;
	}
	bool finish(bool cutOff = false) {                     // the noted change, then the mark without "moving"
		const uint32_t mask = r.way == 2 ? r.oldMask : r.inMask;
		Outcome o = apply(mask, cutOff);
		for (int tries = 0; o == Card && tries < 3; tries++) o = apply(mask, true);     // what is done already stays as it is; without this a mixture would be started
		if (o == Changed && cutOff && !letPartsGo()) o = Card;  // done again at the next start
		if (o == Changed) { forget(WhyChanged); save(); return false; }
		if (o == Card) { r.why = WhyCard; return false; }      // the mark still says "moving": the next start goes on
		r.moving = 0;
		if (r.state == Rest) settle();
		return save();
	}

public:
	Record r;
	explicit Switch(Volume &v) : card(v) { recordNew(&r); }

	Names names;
	// The mark's two places. False: no file, or too short.
	bool open(void) {
		Place p; Value v;
		if (!card.find(kMarkFile, &p, &v) || v.size < kMarkBytes || !card.sound(v)) return false;
		bool there = true;
		for (int i = 0; i < 2; i++) for (int k = 0; k < 2 * (int)kPart; k++) there = (slot[i][k] = card.sectorAt(v, byteOf(i, k))) && there;
		return there;
	}
	static uint32_t byteOf(int i, int k) { return i * kMarkSecond + k / kPart * kNamesAt + k % kPart * kSector; }
	// Where in mark.bin a sector of ours is; the menu writes the mark through its file system, which would otherwise undo it. ~0: none of ours.
	uint32_t byteAt(uint32_t sector) const { for (int i = 0; i < 2; i++) for (int k = 0; k < 2 * (int)kPart; k++) if (sector && slot[i][k] == sector) return byteOf(i, k); return ~0u; }
	// False: neither place holds a whole mark, r is a new one then; or one cannot be read (card.unread()): it may be the newer one, and going by
	// the older could begin a change a second time that was cut off half-way.
	bool load(void) {
		bool any = false;
		for (int i = 0; i < 2; i++) {
			if (!part(i, 0, buffer)) return recordNew(&r), false;
			const Record *n = (const Record *)buffer;
			if (!recordWhole(n) || (any && (int32_t)(n->seq - r.seq) <= 0)) continue;
			memcpy(&r, n, sizeof r); newest = i; any = true;
		}
		if (!any) recordNew(&r);
		return any;
	}
	bool save(void) {                       // over the older one, and looked at afterwards
		r.seq++;
		recordSeal(&r);
		if (putPart(!newest, 0, &r)) { newest = !newest; return sure = true; }
		return sure = false;            // a card library may still write it later
	}
	bool saved(void) const { return sure; }

	// The names that belong to the mark. Read only for what needs them: a change that was begun is finished, or undone, without.
	bool readNames(void) {
		return r.count && part(r.namesIn, kPart, &names) && !memcmp(names.magic, kNamesMagic, 8) && names.count == r.count && names.crc == r.namesCrc && namesSum(names) == names.crc;
	}
	static uint32_t namesSum(const Names &n) { uint32_t was = n.crc; Names &m = const_cast<Names &>(n); m.crc = 0; const uint32_t sum = crc32(&m, sizeof m); m.crc = was; return sum; }
	// The menu: other names, in the place the mark does not use; they count from the next save() on.
	bool putNames(void) {
		memcpy(names.magic, kNamesMagic, 8);
		names.crc = namesSum(names);
		if (!putPart(!r.namesIn, kPart, &names)) return false;
		r.namesIn = !r.namesIn; r.count = names.count; r.namesCrc = names.crc;
		return true;
	}

	// Where the entry of each file is, and what it holds. False: one is missing.
	bool locate(unsigned p, uint32_t mask) {
		char path[40];
		for (unsigned f = 0; f < r.count; f++) {
			if (!names.file[f].path[0]) { r.sector[f][p] = 0; r.v[f][p] = {}; continue; }
			if (!(mask >> f & 1)) { if (p != Live) { r.sector[f][p] = 0; r.v[f][p] = {}; } continue; }
			Place at;
			if (!card.find(p == Live ? names.file[f].path : partPath(path, p, f), &at, &r.v[f][p])) return false;
			r.sector[f][p] = at.sector; r.index[f][p] = at.index;
		}
		return true;
	}
	// Whether the files of mask at `p` look whole: all clusters there, and the header of a program or of Home right.
	bool whole(unsigned p, uint32_t mask) {
		for (unsigned f = 0; f < r.count; f++) {
			if (!(mask >> f & 1)) continue;
			const Value v = target(r, f, p);
			if (!names.file[f].path[0] || !card.chained(v)) return false;
			const uint8_t *b = card.sector(card.sectorAt(v, 0));
			if (!b) return false;
			if (v.size == kNoneBytes && !memcmp(b, kNone, kNoneBytes)) continue;
			if (names.file[f].kind == Program && (v.size < kSector || crc16(b, 0x15E) != get16(b + 0x15E))) return false;
			if (names.file[f].kind == HomeImage && (get32(b) != 0x31494748 || get32(b + 12) != v.size)) return false;   // 'HGI1', the length of the image
		}
		return true;
	}
	// No two names lead to the same clusters.
	bool apart(void) const {
		for (unsigned a = 0; a < r.count * Places; a++) for (unsigned b = 0; b < a; b++) {
			const uint32_t x = r.v[a / Places][a % Places].cluster;
			if (x && x == r.v[b / Places][b % Places].cluster) return false;
		}
		return true;
	}
	// The live files are still the ones of the mark (they may have been changed on a computer).
	bool unchanged(void) {
		for (unsigned f = 0; f < r.count; f++) {
			Place at; Value v;
			if (!names.file[f].path[0]) continue;
			if (!r.sector[f][Live] || !card.find(names.file[f].path, &at, &v) || !same(v, target(r, f, Live))) return false;
		}
		return true;
	}

private:
	bool refuse(Why why) { r.state = Rest; r.why = why; return save(); }
	void giveUp(uint32_t id) { r.gaveUp = 1; r.badId = id; }

	bool forward(void) {
		const bool as = readNames() && unchanged();
		if (card.unread()) return false;        // nothing is written, and it is asked again at the next start
		if (!as) return forget(WhyChanged), save(), false;      // Setup, or a hand on a computer, was here since: the update was made for other files
		if (!locate(Old, r.inMask) || !locate(In, r.inMask) || !r.inMask || !apart() || !whole(In, r.inMask)) {
			if (card.unread()) return false;
			giveUp(r.inId);
			return refuse(WhyNotWhole), false;
		}
		r.beforeMask = r.oldMask; r.beforeGood = r.oldGood; r.beforeId = r.oldId;
		r.oldMask = r.inMask; r.oldGood = 1; r.oldId = r.liveId;
		r.liveId = r.inId;
		r.state = Trial; r.why = WhyNone; r.way = 1; r.moving = 1; r.gaveUp = 0; r.stood = 0;
		return save() && finish();
	}
	bool undo(Why why) {
		giveUp(r.liveId);
		r.liveId = r.oldId;
		r.oldMask = r.beforeMask; r.oldGood = r.beforeGood; r.oldId = r.beforeId;
		r.state = Rest; r.why = why; r.way = 0; r.moving = 1;
		return save() && finish();
	}
	bool exchange(Why why) {
		const bool as = r.oldMask && readNames() && unchanged();
		if (card.unread()) return false;
		if (!as) { forget(WhyChanged); return save(), false; }
		locate(In, 0);                  // nothing of an earlier exchange
		if (!locate(Live, all()) || !locate(Old, r.oldMask) || !apart() || !whole(Old, r.oldMask)) return !card.unread() && refuse(WhyNotWhole), false;
		for (unsigned f = 0; f < r.count; f++) { r.sector[f][In] = 0; r.v[f][In] = r.v[f][Live]; }
		giveUp(r.liveId);
		const uint32_t id = r.liveId; r.liveId = r.oldId; r.oldId = id;
		r.state = Rest; r.why = why; r.oldGood = 0; r.way = 2; r.moving = 1;
		return save() && finish();
	}

public:
	// The starter's whole part, before it opens anything of ours; only after load() said yes. back: L+R held. One power-on
	// goes one step: forward, or back by one good version. True: our files may have changed.
	bool start(bool back) {
		const bool known = r.starter == kVersion;
		r.starter = kVersion;
		const bool mended = r.busy && card.mend(PORCH_UPDATE, buffer, true) && card.mend(PORCH_UPDATE "/in", buffer) && card.mend(PORCH_UPDATE "/old", buffer);
		if (mended) r.busy = 0;         // reaches the card with the next mark; until then it is done again
		if (r.moving) {
			if (finish(true) && r.state == Trial && back) undo(WhyHeld);        // else: this is the new version's first start
			return true;
		}
		// The page stood last time and nobody said good: switched off soon after, more likely than broken. One more start; a version that never got to its page has none.
		if (r.state == Trial && !back && !r.why && r.stood == 1) { r.stood = 2; if (save()) return false; }
		if (r.state == Trial) return undo(back ? WhyHeld : r.why ? (Why)r.why : WhyNoGood), true;
		if (r.state == Go && back) return giveUp(r.inId), refuse(WhyHeld), false;
		if (r.state == Go) return forward(), true;
		if (r.state == Back) return exchange(WhyAsked), true;
		if (back && r.oldGood) return exchange(WhyHeld), true;
		if (!known || mended) save();
		return false;
	}

	// The starter's whole part when open() or load() said no. The power may have gone while the menu made the folders or the mark. Nobody has written
	// since: names that lead to free clusters go now, before those are given to anybody else. A mark.bin that never held a mark may even stand on
	// clusters that were given away (a program started past this one): its name lets go of them.
	void none(void) {
		Place p; Value v;
		if (!card.mend(PORCH_UPDATE, buffer)) return;
		if (card.find(kMarkFile, &p, &v) && card.firstOf(v)) {
			bool mark = false;
			for (uint32_t at : {(uint32_t)0, kMarkSecond}) { const uint8_t *b = at < v.size ? card.sector(card.sectorAt(v, at)) : nullptr; mark |= b && !memcmp(b, kMagic, sizeof kMagic); }
			if (card.unread() || (!mark && !card.letGo(p, false, buffer))) return;
		}
		// Without a mark nothing in update/in is of use, and it is the one folder that was made longer: its later clusters do not say whose they are.
		if (card.find(PORCH_UPDATE "/in", &p, &v, true) && !card.unread() && !card.letGo(p, true, buffer)) return;
		card.mend(PORCH_UPDATE "/old", buffer);
	}

	// The menu: update/in is whole and may go live at the next start, if the live files are still these then. running: the number of the version that
	// runs. After readNames() or putNames(). Or, ask(): the old version is wanted back.
	bool hand(uint32_t mask, uint32_t id, uint32_t running, bool keep = false) {
		if (r.starter != kVersion || r.state != Rest || r.moving || !mask || !r.count) return false;
		was = r;
		if (r.liveId != running || !unchanged()) r.oldId = r.oldMask = r.oldGood = 0;           // put there by Setup, or the first time: update/old does not belong to it
		if (locate(Live, all())) {
			r.liveId = running; r.state = keep ? Rest : Go; r.kept = keep; r.inMask = mask; r.inId = id; r.busy = 0; r.why = WhyNone;
			if (save()) return true;
		}
		r = was; return false;
	}
	// It is whole, but not to go in at the next start: a game waits that would not come back. BOOT.NDS sees a mark at rest. Handed over again by again().
	bool keep(void) {
		if (r.state != Go || r.moving) return false;
		r.state = Rest; r.kept = 1;
		if (save()) return true;
		r.state = Go; r.kept = 0; return false;
	}
	// Still what it was: BOOT.NDS has not taken the old version back since (that leaves its reason), and the version it was made for runs.
	bool isKept(uint32_t running) const { return r.kept && r.state == Rest && !r.moving && r.why == WhyNone && r.inMask && r.liveId == running; }
	bool again(void) { return isKept(r.liveId) && readNames() && unchanged() && hand(r.inMask, r.inId, r.liveId); }
	bool ask(void) {
		if (r.starter != kVersion || r.state != Rest || r.moving || !r.oldGood) return false;
		r.state = Back;
		if (save()) return true;
		r.state = Rest; return false;
	}

	// The menu, on trial: its page stands and it reads the keys. Once; good() follows when that has lasted.
	bool stands(void) {
		if (r.state != Trial || r.moving || r.stood) return true;
		r.stood = 1;
		if (save()) return true;
		r.stood = 0; return false;
	}

	// The menu: it is good. v becomes what the entries hold, update/in is nobody's any more. Not while a change is half done: somebody started the menu past BOOT.NDS, which still has to finish it.
	bool good(void) {
		if (r.state != Trial || r.moving) return false;
		was = r;
		settle();
		r.state = Rest; r.why = WhyNone; r.inMask = 0; r.busy = 1; r.stood = r.kept = 0;   // the parts are removed next
		if (save()) return true;
		r = was;                        // still on trial, here as on the card: tried again
		return false;
	}
};

} // namespace PorchSwitch

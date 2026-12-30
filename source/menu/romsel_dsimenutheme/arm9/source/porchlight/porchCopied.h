#pragma once
// porchCopied.h - update files somebody copied to the top of the card (porchlight-<version>.update): which is the newest that can go in?
// One search for two: the menu, which only says that there is one, and the updates program, which puts it together and believes nothing the menu found.
// One small piece of work per step(). It writes nothing. Of each file alone its signed first 1024 bytes are read, and its length is compared with them.
//
// What the program refused is remembered (Refused, in update/wifi.bin), or the menu would offer the same file for ever. Of a damaged copy the wrong piece is kept:
// where it is, how long, its sum. Is it wrong in the same way still, it is the same copy; anything else is another one, and that is offered.
#include <dirent.h>
#include <strings.h>
#include "porchUpdate.h"

namespace PorchUpdate {
struct Refused { uint32_t number, runs, why, lack, at, bytes, sum; };           // the file's version, the one that ran, a Copied::Why, MB that were missing; the wrong piece

class Copied {
public:
	enum Why : uint8_t { Nothing, Copy, Unreal, Computer, Changed, Room, Starts, Else };       // 1 to 7 are written on cards
	static const char *word(uint32_t w) { static const char *const t[] = {"", "copy", "unreal", "computer", "changed", "room", "starts", "else"}; return t[w < sizeof t / sizeof *t ? w : Else]; }       // as Settings knows them (update/news.txt)
	static constexpr unsigned only(Why w) { return 1u << w; }
	struct Best { uint32_t number; char file[96]; Head head; };                                     // the newest that can go in; number 0: none
	struct No { Why why; uint32_t number, lack; char version[17]; bool again; };                    // the newest that cannot. again: the program said so, and it may be another time
private:
	const Card card; const Key *keys; const unsigned keyCount; const uint32_t tried; const Refused was; const unsigned oncemore;
	DIR *folder = nullptr; FileSource *source = nullptr; Update *update = nullptr; Sha256 *sum = nullptr; uint32_t summed = 0;
	Best best_{}, second{}; No no_{}; bool over = false; char file[96]; uint8_t some[4096];

	void shut(void) { delete update; update = nullptr; delete source; source = nullptr; delete sum; sum = nullptr; }
	void refuse(Why w, uint32_t number, const char *version, uint32_t lack = 0, bool again = false) {
		if (no_.why && number <= no_.number) return;
		no_.why = w; no_.number = number; no_.lack = lack; no_.again = again; snprintf(no_.version, sizeof no_.version, "%.16s", version);
	}
	void take(Best &b) { const Head &h = update->head(); if (h.number > b.number) { b.number = h.number; b.head = h; memcpy(b.file, file, sizeof file); } }
	bool names(void) {              // one name of the card's top folder
		if (!folder) { snprintf(file, sizeof file, "%s/", card.root); if (!(folder = opendir(file))) { over = true; return false; } }
		const dirent *e = readdir(folder);
		if (!e) { closedir(folder); folder = nullptr; over = true; return false; }
		const size_t n = strlen(e->d_name);
		if (n <= 18 || n >= 80 || strncasecmp(e->d_name, "porchlight-", 11) || strcasecmp(e->d_name + n - 7, ".update")) return true;
		snprintf(file, sizeof file, "%s/%s", card.root, e->d_name);
		source = new (std::nothrow) FileSource(file); update = source && source->there() ? new (std::nothrow) Update(card, *source, keys, keyCount) : nullptr;
		if (update) update->start(true, tried); else shut();
		return true;
	}
	bool same(void) {               // the piece that was wrong, read once more
		const uint32_t left = was.bytes - summed, n = left < sizeof some ? left : (uint32_t)sizeof some; const int k = source->read(was.at + summed, some, n, 0);
		if (k > 0) { sum->add(some, (uint32_t)k); if ((summed += (uint32_t)k) < was.bytes) return true; }
		if (k > 0 && sumOf(*sum) != was.sum) take(best_); else refuse(Copy, update->head().number, update->head().version);
		shut(); return true;
	}
	bool asked(void) {              // genuine, all of it there, and newer than what runs?
		const Head &h = update->head(); const Fault f = update->why(); const bool whole = update->isWhole();
		if (whole && source->length() < kHeadBytes + (uint64_t)h.listBytes + h.dataBytes) refuse(Copy, h.number, h.version);
		else if (whole && h.number == was.number && (was.why == Copy || update->runs().number == was.runs)) {
			if (was.why == Copy && was.bytes && was.bytes <= kPieceBytes) { summed = 0; if ((sum = new (std::nothrow) Sha256)) { sum->begin(); return true; } }
			else if (was.why == Copy) take(best_); else if (oncemore >> was.why & 1) take(second);
			else refuse((Why)was.why, h.number, h.version, was.lack, was.why == Room || was.why == Else);
		} else if (whole) take(best_);
		else if (f == NeedsComputer) refuse(Computer, h.number, h.version);
		else if (f == NoAnswer || f == NotGenuine || f == NotOurs) {                            // whose number nobody knows, or may believe: by its name
			const char *n = strrchr(file, '/') + 12; char v[17]; const int k = (int)strlen(n) - 7; snprintf(v, sizeof v, "%.*s", k < 16 ? k : 16, n);
			refuse(f == NotGenuine ? Unreal : f == NotOurs ? Changed : Copy, 0, v);
		}                                                                                       // the same or an older one, or one that did not start: nothing to say
		shut(); return true;
	}
public:
	// tried: Porch::refused(). oncemore: the reasons (only(...)) for which a file that was refused is taken up again all the same, if there is no other.
	Copied(const Card &c, const Key *k, unsigned n, uint32_t triedAndRefused, const Refused &refusedBefore, unsigned oncemore_) : card(c), keys(k), keyCount(n), tried(triedAndRefused), was(refusedBefore), oncemore(oncemore_) {}
	~Copied() { shut(); if (folder) closedir(folder); }
	Copied(const Copied &) = delete;
	Copied &operator=(const Copied &) = delete;
	bool step(void) {               // false: all of them were looked at
		if (over) return false;
		if (sum) return same();
		if (update) return update->step() || asked();
		return names();
	}
	const Best &best(void) const { return best_.number ? best_ : second; }          // one that was refused before only if there is nothing else
	const No &no(void) const { return no_; }

	static uint32_t sumOf(Sha256 &s) { uint8_t x[32]; s.end(x); return x[0] | (uint32_t)x[1] << 8 | (uint32_t)x[2] << 16 | (uint32_t)x[3] << 24; }
	// The sum of the piece that was wrong, for Refused. A piece that cannot be read has 0: once it can be, it is another one.
	static uint32_t pieceOf(Source &s, uint32_t at, uint32_t bytes) {
		Sha256 h; h.begin(); static uint8_t b[512];
		for (uint32_t is = 0; is < bytes;) { const int k = s.read(at + is, b, bytes - is < sizeof b ? bytes - is : (uint32_t)sizeof b, 0); if (k <= 0) return 0; h.add(b, (uint32_t)k); is += (uint32_t)k; }
		return sumOf(h);
	}
};
} // namespace PorchUpdate

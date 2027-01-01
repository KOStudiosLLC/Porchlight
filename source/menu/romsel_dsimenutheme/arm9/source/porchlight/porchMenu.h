#pragma once
// porchMenu.h - the menu's side of an update: what happened at the last start, "it is good", preparing the card before the first part is written, and
// handing the finished parts over. The card library keeps pages in memory and writes them back whole, so nothing is ever written past it here: the mark
// goes through it as a file, and is read back from the card itself. Main thread only.
#include <unistd.h>
#include "porchUpdate.h"
#include "porchGames.h"

namespace PorchUpdate {
using namespace PorchSwitch;

struct Hands {
	const char *root;                                                       // "sd:"
	bool (*readRaw)(void *ctx, uint32_t sector, uint32_t count, void *to);  // the card itself, not the library's memory of it
	bool (*settle)(void *ctx);                                              // everything the library still holds goes to the card; false: some of it could not
	void *ctx;
};

// The 300 places of the Manual that push the library's last writes onto the card: as far apart as its length allows. 0: too short for it.
inline long settleStep(long bytes) { const long s = (bytes - 4) / 300 & ~511L; return s > 65536 ? 65536 : s < 32768 ? 0 : s; }

class Porch {
public:
	enum Now : uint8_t {
		Never,          // nothing was ever changed over on this card
		Rests,          // nothing to say
		OnTrial,        // a new version, first start: good() after ten seconds in which it shows its page and reads the keys
		CameBack,       // the new version did not start well, the old one is back
		Waits,          // an update is ready and was not put in: Porchlight was started past BOOT.NDS
		Kept            // one is ready and does not go in at the next start: a game waited that would not have come back after it (porchGames.h)
	};
private:
	static constexpr uint32_t kStoodMs = 1000, kGoodMs = 10000, kStepMost = 250; static constexpr unsigned kStoodTurns = 30, kGoodTurns = 200;
	Hands hand; Volume card; Switch mark; char p[128];
	bool there = false; Now now_ = Never;
	uint32_t calm = 0, last = 0; unsigned turns = 0; bool stood = false;
	bool isGood(void) { card.fresh(); if (!mark.good()) { calm = 0; return false; } now_ = Rests; return true; }

	static bool readRaw(void *c, uint32_t s, uint32_t n, void *to) { Porch *me = (Porch *)c; return me->hand.readRaw(me->hand.ctx, s, n, to); }
	static bool writeMark(void *c, uint32_t s, const void *from) {
		Porch *me = (Porch *)c; const uint32_t at = me->mark.byteAt(s);
		if (at == ~0u) return false;                                    // the menu writes no other sector itself
		FILE *f = fopen(me->path(kMarkFile), "r+b");
		if (!f) return false;
		const bool ok = !fseek(f, (long)at, SEEK_SET) && fwrite(from, 1, kSector, f) == kSector && !fflush(f) && !fsync(fileno(f));
		return !fclose(f) && ok;
	}
	const char *path(const char *q) { snprintf(p, sizeof p, "%s%s", hand.root, q); return p; }
	const char *part(const char *folder, const char *type, unsigned i) { snprintf(p, sizeof p, "%s" PORCH_UPDATE "/%s/%02u.%s", hand.root, folder, i, type); return p; }
	bool folder(const char *q) { struct stat s; if (stat(path(q), &s) && mkdir(p, 0777)) return false; card.fresh(); return card.soundFolder(q); }
	// Only a BOOT.NDS that can change over looks after the names below update/ before anybody else writes. Under any other one nothing is made.
	bool starterCan(void) {
		FILE *f = fopen(path(kStarterFile), "rb"); static char b[1024 + 64]; bool found = false; const size_t n = strlen(kStarterSign); size_t kept = 0;
		while (f && !found) {
			const size_t got = fread(b + kept, 1, 1024, f), all = kept + got;
			for (size_t i = 0; i + n <= all && !found; i++) found = b[i] == *kStarterSign && !memcmp(b + i, kStarterSign, n);
			if (got != 1024) break;
			kept = 63; memmove(b, b + all - kept, kept);
		}
		if (f) fclose(f);
		return found;
	}
	bool make(void) {
		if (!folder(PORCH_UPDATE) || !folder(PORCH_UPDATE "/in") || !folder(PORCH_UPDATE "/old")) return false;       // the folders first: once there is a mark the starter looks after them
		static Record r; recordNew(&r); r.seq = 1; r.busy = 1; r.starter = kVersion; recordSeal(&r);
		FILE *f = fopen(path(kMarkFile), "wb"); static const uint8_t none[sizeof r] = {}; bool ok = f;
		static_assert(!(kMarkBytes % sizeof r), "");
		for (uint32_t at = 0; ok && at < kMarkBytes; at += sizeof none) ok = fwrite(at ? (const void *)none : (const void *)&r, 1, sizeof none, f) == sizeof none;
		ok = ok && !fflush(f) && !fsync(fileno(f));
		if (f) ok = !fclose(f) && ok;
		card.fresh();
		return ok && mark.open() && mark.load();
	}

	bool unsure(void) { if (!mark.r.busy || !mark.saved()) { mark.r.busy = 1; if (!mark.save()) return false; } return true; }      // names below update/ may be half written from now on: BOOT.NDS looks after them
	static bool headAt(const char *q, Head *h) { FILE *f = fopen(q, "rb"); const bool ok = f && fread(h, 1, sizeof *h, f) == sizeof *h && sane(*h); if (f) fclose(f); return ok; }

public:
	explicit Porch(const Hands &h) : hand(h), card(Disk{readRaw, writeMark, this}), mark(card) {}
	Porch(const Porch &) = delete;
	Porch &operator=(const Porch &) = delete;
	// Once, when the first page stands. Reads only.
	Now begin(void) {
		there = card.mount() && mark.open() && mark.load();
		if (there) now_ = mark.r.moving ? Waits : mark.r.state == Trial ? OnTrial : mark.r.state == Go || mark.r.state == Back ? Waits : mark.r.gaveUp && (mark.r.why == WhyNoGood || mark.r.why == WhyNotWhole) ? CameBack : Rests;
		if (now_ == Rests && mark.r.kept) { Head *h = new (std::nothrow) Head; if (h && runs(h) && mark.isKept(h->number)) now_ = Kept; delete h; }
		return now_;
	}
	Now now(void) const { return now_; }
	const Record &record(void) const { return mark.r; }
	uint32_t refused(void) const { return there && mark.r.gaveUp ? mark.r.badId : 0; }
	// Once a picture, while the page stands and the keys are read. True: just now it was found good.
	bool goes(uint32_t ms) {
		if (now_ != OnTrial) return false;
		const uint32_t d = ms - last; last = ms;
		if (turns++) calm += d < kStepMost ? d : kStepMost;             // a longer pause (the lid, a sheet) counts as this much
		if (!stood && calm >= kStoodMs && turns >= kStoodTurns) { stood = true; card.fresh(); mark.stands(); }
		return calm >= kGoodMs && turns >= kGoodTurns && isGood();
	}
	// Something is started from the page: whoever does that has a menu that works. Before anything is handed over to the program.
	void starts(void) { if (now_ == OnTrial) isGood(); }
	// Before the first part is written. False: this card cannot change over by itself (another BOOT.NDS, or a file table nobody knows).
	bool prepare(void) {
		if (now_ == OnTrial || now_ == Waits || !starterCan()) return false;
		if (!card.mount() || card.clusterBytes() < 1024) return false;
		if (!there) there = make();
		if (!there) return false;
		mark.r.starter = kVersion; mark.r.kept = 0; if (now_ == Kept) now_ = Rests;         // what lay ready is written over
		return unsure();
	}
	// All parts are there and right. The next start changes over. keep: not before letGo().
	bool handOver(const Update &u, bool keep = false) {
		if (!there || !u.isWhole() || !hand.settle(hand.ctx)) return false;
		card.fresh();
		u.names(mark.names); static Names was; was = mark.names;
		if (!mark.readNames() || memcmp(was.file, mark.names.file, sizeof was.file) || was.count != mark.names.count) { mark.names = was; if (!mark.putNames()) return false; }
		if (!mark.hand(u.files(), u.head().number, u.runs().number, keep)) return false;
		now_ = keep ? Kept : Waits; return true;
	}
	// Does the one that is ready end the games that wait?
	bool endsGames(void) {
		if (now_ != Waits && now_ != Kept) return false;
		card.fresh(); if (!mark.readNames()) return true;
		for (unsigned i = 0; i < mark.r.count; i++) if (mark.r.inMask >> i & 1 && Games::endedBy(mark.names.file[i].path)) return true;
		return false;
	}
	bool keep(void) { if (now_ != Waits) return now_ == Kept; card.fresh(); if (!mark.keep()) return false; now_ = Kept; return true; }
	bool letGo(void) { if (now_ != Kept) return now_ == Waits; if (!starterCan()) return false; card.fresh();         // another BOOT.NDS by now: it stays kept
	                   if (mark.again()) { now_ = Waits; return true; } if (!card.unread()) { mark.r.kept = 0; mark.save(); now_ = Rests; } return false; }          // the files were changed on a computer since: it was made for others
	// After good(), or when a version came back: what lies in update/in is nobody's. One name per call; false: done.
	unsigned tidied = 0;
	bool tidy(void) {
		if (!there || now_ == OnTrial || now_ == Waits || now_ == Kept || tidied >= kFiles) return false;
		if (!tidied) mark.r.kept = 0;
		if (!tidied && !unsure()) return false;
		remove(part("in", "NEW", tidied++)); return true;
	}
	// The version that runs, by its own list on the card.
	bool runs(Head *h) { return headAt(path(PORCH_UPDATE "/version.lst"), h); }
	// The words of a version whose list lies in update/in or update/old. After a change-over update/in holds what was in update/old before it.
	bool wordsOf(bool old, Head *h) { return headAt(part(old ? "old" : "in", old ? "OLD" : "NEW", 0), h); }
};
} // namespace PorchUpdate

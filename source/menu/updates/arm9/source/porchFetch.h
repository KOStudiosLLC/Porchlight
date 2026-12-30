#pragma once
// porchFetch.h - a new version over Wi-Fi, from the press of a key to the word that says how it went. A little work per picture, so the page lives on.
//   look(): is there something newer? One question for 1024 bytes, then the radio goes off again.
//   take(): fetch what the card lacks and put it together. What has come stays on the card: the next take() goes on from there.
// from(file): the same out of an update file that lies on the card (porchCopied.h). Then neither the network settings nor the radio are asked for anything.
// Nothing here begins by itself: whoever calls look() or take() has a key that was pressed, or a switch the player has set.
//
// Every wait has an end. Off to connected: Radio::kJoin. The one question of a look: kAnswer. A page that falls silent while fetching: porchHttp.h.
// A connection that is lost while fetching is made again, kJoins times. After each of them say() has a word for the page and everything goes on. A radio
// that does not even answer that it is off holds nobody: look() and take() say NoWifi at once, and leave() tells within Radio::kPatience.
#include "porchHttp.h"
#include "porchRadio.h"

namespace PorchUpdate {
struct FetchHands {                                             // what the console does, or the desk
	bool (*setUp)(void *);                                  // has the person set up a connection in the console's own settings
	bool (*prepare)(void *);                                // Porch::prepare(): can this card change over at all. Before the first byte is written
	bool (*handOver)(void *, Update &);                     // Porch::handOver(). Called with the radio off, or silent for kPatience
	uint32_t (*refused)(void *);                            // Porch::refused()
	void *ctx;
};
class Fetch {
public:
	enum Say : uint8_t {
		Nothing,
		Joining, Asking, Looking, Fetching, Finishing,                                  // it goes on: Wi-Fi; the one question; what is on the card; what is not; the last look
		Newest, Found, Ready,                                                           // over, and well: nothing newer; a newer one, new_() has its words; it goes in at the next start
		NotSetUp, NoWifi, NoPage, NotReal, Tried, Changed, Computer, Room, CardBad,     // over, and not
		BadCopy                                                                         // the file on the card is genuine at its beginning and wrong, or not all there, behind it: copy it again
	};
	static constexpr uint32_t kAnswer = 20000, kRead = 1, kMake = 1, kCome = 3, kText = 5000; static constexpr unsigned kJoins = 3;         // kText: longer than that nobody waits for the text about the new version
private:
	Radio &radio; HttpSource &page; Source *file = nullptr; const Card card; const Key *keys; const unsigned keyCount; const FetchHands hand;
	Update *u = nullptr; Say say_ = Nothing; Head found{}; bool taking = false; unsigned joins = 0, shown = 0; uint32_t since = 0, textSince = 0; bool textAsked = false;
	uint8_t *text = nullptr; uint32_t textRoom = 0, textHas_ = 0, badAt_ = 0, badBytes_ = 0;

	bool end(Say s) { say_ = s; if (!file) page.hang(); if (u) { textHas_ = u->textHas(); badAt_ = u->badAt; badBytes_ = u->badBytes; } delete u; u = nullptr; return false; }          // false, for whoever returns it
	Say word(Fault f) const {
		if (file && (f == NoAnswer || (f == NotGenuine && u->badBytes))) return BadCopy;
		switch (f) {
			case NotGenuine: return NotReal; case NothingNew: return Newest; case TriedBefore: return Tried; case NotOurs: return Changed;
			case NeedsComputer: return Computer; case NoRoom: return Room; case CardFault: return CardBad; default: return NoPage;
		}
	}
	bool begin(bool take, uint32_t ms) {
		if (goesOn() || radio.isLocked()) return false;
		taking = take; joins = shown = 0; say_ = Nothing; badAt_ = badBytes_ = 0;
		if (!file && !hand.setUp(hand.ctx)) { say_ = NotSetUp; return false; }
		if (take && !hand.prepare(hand.ctx)) { say_ = card.room(card.ctx, found.dataBytes) ? Computer : Room; return false; }          // on a card that is full to the last not even that can be made
		if (file) return begun(ms) || end(CardBad);
		if (!radio.on(ms)) { say_ = NoWifi; return false; }
		say_ = Joining; return true;
	}
	bool begun(uint32_t ms) {
		since = ms; u = new (std::nothrow) Update(card, file ? *file : (Source &)page, keys, keyCount); if (!u) return false;
		u->textTo(text, textRoom, textHas_); textAsked = false; u->start(!taking, hand.refused(hand.ctx)); say_ = Asking; return true;
	}
	void finished(uint32_t ms) {
		found = u->head(); if (!file) { radio.off(ms); page.hang(); }
		if (!u->isWhole()) end(word(u->why()));
		else if (!taking) end(Found);
		else { say_ = Finishing; since = ms; }                                          // handed over once the radio is off, or does not say so in time: all of it lies on the card
	}
public:
	Fetch(Radio &r, HttpSource &p, const Card &c, const Key *k, unsigned n, const FetchHands &h) : radio(r), page(p), card(c), keys(k), keyCount(n), hand(h) {}
	~Fetch() { end(Nothing); }
	Fetch(const Fetch &) = delete;
	Fetch &operator=(const Fetch &) = delete;

	void from(Source *f) { if (!goesOn()) file = f; }                                       // nullptr: the page
	bool look(uint32_t ms) { return begin(false, ms); }                                     // false: it does not even begin; say() says why
	bool take(uint32_t ms) { return begin(true, ms); }
	// Where the text about the new version goes (porchNews.h), before look() or take(). textHas(): so much of it is there and right, once it is over; 0: none.
	void textTo(uint8_t *to, uint32_t room) { text = to; textRoom = room; textHas_ = 0; }
	uint32_t textHas(void) const { return textHas_; }
	void bad(uint32_t &at, uint32_t &bytes) const { at = badAt_; bytes = badBytes_; }       // after BadCopy: the piece
	// Once a picture.
	void picture(uint32_t ms) {
		radio.step(ms); const Radio::State r = radio.now();
		if (say_ == Finishing) { if (r == Radio::Off || ms - since > Radio::kPatience) end(hand.handOver(hand.ctx, *u) ? Ready : CardBad); return; }
		if (!goesOn() || file) return;                                                  // a file answers at once, and nothing can be lost on the way
		if (say_ == Joining) {
			if (r == Radio::Up) {
				if (!u && !begun(ms)) { radio.off(ms); end(CardBad); return; }
				since = ms; say_ = Asking;
			} else if (r == Radio::Off && u && joins < kJoins && radio.on(ms)) joins++;      // it was up and went away
			else if (r != Radio::Coming && !(u && r == Radio::Going && joins < kJoins)) end(NoWifi);
			return;
		}
		if (u->now() == AskText) {                                                      // what is needed is known: neither a slow page nor a lost network takes that away
			if (!textAsked) { textAsked = true; textSince = ms; }
			if (ms - textSince > kText || (!taking && (r != Radio::Up || ms - since > kAnswer))) { page.hang(); u->noText(); if (!taking) { finished(ms); return; } }
		}
		if (r != Radio::Up) { page.hang(); if (taking) say_ = Joining; else end(NoWifi); return; }
		if (!taking && ms - since > kAnswer) { radio.off(ms); end(NoPage); }
	}
	// One small piece of work. As often as the picture has room for. False: nothing to do before the next picture.
	bool step(uint32_t ms) {
		if (say_ != Asking && say_ != Looking && say_ != Fetching) return false;
		const bool more = u->step(); const Phase p = u->now();
		say_ = p == Build || p == LookBack ? Fetching : p > AskList && p < Build ? Looking : Asking;
		if (!more) finished(ms);
		return more;
	}
	// A key, the page is left, the lid: whatever goes on ends here. What has come stays on the card.
	void stop(uint32_t ms) { if (goesOn()) { if (!file) radio.off(ms); end(Nothing); } }
	// Before any program is started, this one's way back to the menu too: asked once a picture until it is not Wait. There is no way back from it.
	Radio::Start leave(uint32_t ms) { stop(ms); radio.lock(ms); return radio.release(ms); }

	Say say(void) const { return say_; }
	bool endsGames(void) const { return u && u->endsGames(); }                              // known as soon as the lists were compared
	bool goesOn(void) const { return say_ >= Joining && say_ <= Finishing; }
	const Head &new_(void) const { return found; }                                          // after Found, Ready, Computer, Tried, Room, Changed: which version
	// 0 ... 1000, never back. The parts by the time they take on a card at the console's pace: reading what runs, putting together and reading back, what comes over Wi-Fi.
	unsigned far(void) {
		if (say_ == Finishing || say_ == Ready) return shown = 1000;
		if (!u || !taking) return shown;
		uint32_t a, aa, b, bb; u->far(a, aa, b, bb); const uint32_t c = file ? 0 : u->fetched(), cc = file ? 0 : u->toFetch();             // out of a file it is part of putting together
		const uint64_t all = kRead * (uint64_t)aa + kMake * (uint64_t)bb + kCome * (uint64_t)cc, is = kRead * (uint64_t)a + kMake * (uint64_t)b + kCome * (uint64_t)c;
		const unsigned now = aa && all ? (unsigned)(is * 990 / all) : 0; if (now > shown) shown = now < 990 ? now : 990;
		return shown;
	}
	void parts(uint32_t (&n)[6]) const { for (uint32_t &x : n) x = 0; if (u) { u->far(n[0], n[1], n[2], n[3]); n[4] = u->fetched(); n[5] = u->toFetch(); } }          // for the log: read, all of it; put together, all of it; fetched, all of it
	uint32_t toFetch(void) const { return u ? u->toFetch() : 0; }
	uint32_t fetched(void) const { return u ? u->fetched() : 0; }
};
} // namespace PorchUpdate

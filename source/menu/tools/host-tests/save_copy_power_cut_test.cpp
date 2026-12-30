// A save goes to the other card and back (SaveFile::copy) and the power goes at any sector (fat_cut.h: the real FatFs, every
// card a cut can leave). The two cards are two folders of one here; the function does not know. After the cut the newest save
// is whole somewhere, and the next start brings it to its place; the older one is never gone before that. "names=7": with seven
// more files in the folder its names lie in two sectors, and a rename is no longer one write: there the older one can go in the
// cut inside its own rename, while the newest is whole twice (where it was, and beside as ".new").
#include <memory>
#include <new>
#include "fat_cut.h"
#include "fat_cut_on.h"
#include HEADER
#include "fat_cut_off.h"
using SaveFile::Made;
static const std::string SD = "/sd/saves/Mario Kart DS.sav", FC = "/fc/Mario Kart DS.sav", Other = "/sd/saves/Other.sav";
static std::string bytes(size_t n, int seed) { std::string s; for (size_t i = 0; i < n; ++i) s += (char)((i * 2654435761u + seed * 97) >> 11); return s; }
static bool there(const std::string &p) { return slurp(p) != "(none)"; }
// title main.cpp: a save lies on the flashcard; back with it, and only when it is whole over there it goes from here.
static Made back() { if (!there(FC)) return Made::Whole; const Made m = SaveFile::copy(("fat:" + FC).c_str(), ("sd:" + SD).c_str()); if (m == Made::Whole) SaveFile::away(("fat:" + FC).c_str()); return m; }
static Made out() { return SaveFile::copy(("sd:" + SD).c_str(), ("fat:" + FC).c_str()); }

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IOLBF, 0);
	bool quick = false; int names = 0;
	for (int i = 1; i < argc; ++i) if (sscanf(argv[i], "names=%d", &names) != 1) quick = true;
	std::mt19937 rng(20261225);
	static BYTE work[FF_MAX_SS * 64]; const FF_MKFS_PARM opt = {FM_FAT32, 2, 0, 0, 4096};
	if (f_mkfs("", &opt, work, sizeof work) != FR_OK) { printf("FAIL: mkfs\n"); return 1; }
	mount(); for (const char *d : {"/sd", "/sd/saves", "/fc"}) f_mkdir(d);
	const std::string other = bytes(9000, 9), old = bytes(20480, 1), newest = bytes(20480, 2);
	// Between a cut and the next start something new is written (a file from before gets anew, and with it the first free room is the
	// next to be taken), and after it once more: what a cut left half gone must take nothing away from that.
	const std::string Early = "/early", Next = "/sd/saves/Next.sav", next = bytes(20480, 8), last = bytes(20480, 9);
	bool found = false; unsigned long unfound = 0;   // in a folder left with an end mark before old names nobody finds the new file, before the program has done anything
	bool writes = true;      // every cut is tried without that too: the new name itself changes where the next ones go
	auto meanwhile = [&] { found = false; if (!writes) return; put(Early, "e"); put(Next, next); mount(); found = slurp(Next) == next; unfound += !found; };
	auto unharmed = [&] { mount(); put("/sd/saves/Last.sav", last); mount(); return !found || slurp(Next) == next; };
	put(Early, "e"); put(Other, other); for (int i = 0; i < names; ++i) { put("/sd/saves/" + std::to_string(i) + ".sav", "x"); put("/sd/" + std::to_string(i) + ".nds", "x"); }
	settle(); const Card empty = under;
	auto fresh = [&] { under = empty; card.clear(); mount(); };

	struct Case { const char *name; bool sdOld, isBack, fcOther, before; };
	for (const Case &c : {Case{"back, over an older one", true, true, false, false}, Case{"back, an older one and one before it", true, true, false, true}, Case{"back, none there yet", false, true, false, false},
	                      Case{"out, nothing on the flashcard", true, false, false, false}, Case{"out, another save lies there", true, false, true, false}}) {
		fresh();
		const std::string &from = c.isBack ? FC : SD, &to = c.isBack ? SD : FC;
		if (c.isBack) put(FC, newest);
		if (c.sdOld) put(SD, c.isBack ? old : newest);
		if (c.fcOther) put(FC, old);
		if (c.before) put(SD + ".before", other);
		settle(); mount(); events.clear();
		const Made m = c.isBack ? back() : out(); const std::vector<Event> ev = events;
		const bool hadOld = c.isBack ? c.sdOld : c.fcOther;
		check(m == Made::Whole && slurp(to) == newest && there(from) == !c.isBack && (!hadOld || slurp(to + ".before") == old) && !there(to + ".new"), std::string(c.name) + ": whole over there, the one before kept, nothing left beside");
		unsigned long cards = 0, lost = 0, oldLost = 0, notDone = 0, otherHarmed = 0, broken = 0, again = 0; std::string first;
		std::function<void(const Card &, size_t, bool)> one = [&](const Card &cut, size_t at, bool nest) {
			++(nest ? cards : again);
			auto say = [&](const char *x) { if (first.empty()) first = " - cut at " + std::to_string(at) + " of " + std::to_string(ev.size()) + (nest ? ": " : " (a second cut): ") + x; };
			card = cut; mount();
			if (slurp(from) != newest && slurp(to) != newest) { ++lost; say("the newest save is nowhere whole"); }
			if (hadOld && slurp(to) != newest && slurp(to) != old && slurp(to + ".before") != old && !(names && slurp(from) == newest && slurp(to + ".new") == newest)) { ++oldLost; say("the older one went before the newest was in its place"); }
			if (slurp(Other) != other) { ++otherHarmed; say("another save changed"); }
			card = cut; mount(); meanwhile(); events.clear();
			const Made r = c.isBack ? back() : out(); const std::vector<Event> rep = events;
			mount(); if (slurp(from) != newest && slurp(to) != newest) { ++lost; say("the next start loses the newest save"); }
			if (r != Made::Whole) { ++broken; if (slurp(from) != newest && slurp(to) != newest) { ++notDone; say("not brought over, and not whole where it was"); } }
			else if (slurp(to) != newest || slurp(Other) != other) { ++notDone; say("the next start does not finish it"); }
			const Card after = card; if (!unharmed()) { ++otherHarmed; say("a save made after the cut changed"); } card = after;
			if (nest && !quick) cuts(cut, rep, rng, 1, [&](const Card &c2, size_t k) { if (rng() % 40 == 0) one(c2, at, false); });
		};
		cuts(Card(), ev, rng, quick ? 2 : 4, [&](const Card &cut, size_t at) { for (const bool w : {true, false}) { writes = w; one(cut, at, true); } });
		check(!lost && !oldLost && !notDone && !otherHarmed, std::string(c.name) + ": " + std::to_string(cards) + " cards after a cut, " + std::to_string(again) + " after a second one: " + std::to_string(lost) + " without the newest save, " + std::to_string(oldLost) + " without the older too early, " +
		      std::to_string(notDone) + " not finished by the next start; " + std::to_string(broken) + " times it said so and left both" + first);
	}
	// A DSiWare from the flashcard, played from the SD card: its save is there on loan, under one name for every game (main.cpp,
	// noDSiWareLoan, lendDSiWareSaves, bringDSiWareSavesHome). The settings say whose it is.
	const std::string Loan = "/sd/tempDSiWare.pub", A = "/fc/A.pub", B = "/fc/B.pub", Whose = "/sd/whose", hers = bytes(20480, 5);
	auto home = [&] { return SaveFile::bringHome(("sd:" + Loan).c_str(), ("fat:" + (slurp(Whose) == "B" ? B : A)).c_str()); };
	auto nowB = [&] { FF_FIL f; UINT n; if (f_open(&f, Whose.c_str(), FA_WRITE | FA_OPEN_EXISTING) != FR_OK || f_write(&f, "B", 1, &n) != FR_OK || f_close(&f) != FR_OK) { printf("FAIL: the settings\n"); exit(1); } };   // in its place, as the settings are saved
	auto lend = [&] { if (!SaveFile::noLoan(("sd:" + Loan).c_str())) return Made::Unreadable; nowB(); return SaveFile::copy(("fat:" + B).c_str(), ("sd:" + Loan).c_str()); };
	auto played = [&] { for (const std::string &p : {Loan, Loan + ".old", Loan + ".old2", Loan + ".bak", A}) if (slurp(p) == newest) return true; return false; };   // A's newest is whole somewhere
	struct Loans { const char *name; bool lends, again; };   // `again`: at the next start another one is lent, or the first one's flashcard is there
	for (const Loans &l : {Loans{"a loan comes home", false, false}, Loans{"another game is lent while one is still on loan", true, false}, Loans{"another game is lent while one is still on loan, and again after the cut", true, true}}) {
		const bool lends = l.lends, again = l.again; const std::string name = l.name;
		fresh(); put(Whose, "A"); put(Loan, newest); put(A, old); put(B, hers); if (!lends) put(Loan + ".bak", other);
		settle(); mount(); events.clear();
		const Made m = lends ? lend() : home(); const std::vector<Event> ev = events;
		check(m == Made::Whole && slurp(B) == hers && (lends ? slurp(Loan) == hers && slurp(Loan + ".old") == newest && slurp(A) == old : slurp(A) == newest && slurp(A + ".before") == old && !there(Loan) && slurp(Loan + ".bak") == newest), name + ": done");
		unsigned long cards = 0, wrong = 0, left = 0; std::string first;
		cuts(Card(), ev, rng, quick ? 2 : 6, [&](const Card &cut, size_t at) {
		  for (const bool w : {true, false}) {
			writes = w; ++cards; card = cut; mount(); const char *x = nullptr;
			if (!played()) x = "what was played is nowhere whole";
			meanwhile(); const Made r = again ? lend() : home(); mount();
			if (!played()) x = "the next start loses what was played";
			else if (!unharmed()) x = "a save made after the cut changed";
			else if (again) { if (r != Made::Whole) ++left; }
			else if (slurp(B) != hers) x = "another game's save lies over this one's";
			else if (slurp(A) != newest && slurp(A) != old && slurp(A + ".before") != old) x = "the older one is gone";
			else if (r != Made::Whole) ++left;
			else if (!lends && slurp(A) != newest) x = "the next start does not bring it home";
			if (x) { ++wrong; if (first.empty()) first = " - cut at " + std::to_string(at) + " of " + std::to_string(ev.size()) + ": " + x; }
		  }
		});
		check(!wrong, name + ": " + std::to_string(cards) + " cards after a cut: " + std::to_string(wrong) + " wrong; " + std::to_string(left) + " times it said so and left both" + first);
	}
	fresh(); put(Whose, "A"); put(Loan, newest); put(A, old); flip = 1; { const Made m = home(); flip = 0; check(m != Made::Whole && slurp(Loan) == newest && slurp(A) == old, "a loan that does not come home whole stays on loan"); }

	// The flashcard is full: over the old one where it stands, cut there and cut again in the next start's repair.
	{
		auto full = [&] { fresh(); put(Whose, "A"); put(Loan, newest); put(A, old); put(B, hers); fill(); };
		full(); settle(); mount(); events.clear(); const Made m = home(); const std::vector<Event> ev = events;
		check(m == Made::Whole && slurp(A) == newest && !there(Loan) && slurp(Loan + ".bak") == newest && slurp(B) == hers, "a loan comes home to a full flashcard: done");
		unsigned long cards = 0, again = 0, half = 0, wrong = 0, left = 0; std::string first;
		std::function<void(const Card &, size_t, bool)> one = [&](const Card &cut, size_t at, bool nest) {
			++(nest ? cards : again); card = cut; mount(); const char *x = nullptr;
			if (!played()) x = "what was played is nowhere whole";
			if (slurp(A) != newest && slurp(A) != old) ++half;
			events.clear(); const Made r = home(); const std::vector<Event> rep = events; mount();
			if (!played()) x = "the next start loses what was played";
			else if (slurp(B) != hers) x = "another save changed";
			else if (r != Made::Whole) ++left;
			else if (slurp(A) != newest) x = "the next start does not bring it home";
			if (x) { ++wrong; if (first.empty()) first = std::string(nest ? " - cut at " : " - a second cut after ") + std::to_string(at) + " of " + std::to_string(ev.size()) + ": " + x; }
			if (nest) cuts(cut, rep, rng, 1, [&](const Card &c2, size_t) { if (rng() % (quick ? 40 : 8) == 0) one(c2, at, false); });
		};
		cuts(Card(), ev, rng, quick ? 2 : 6, [&](const Card &cut, size_t at) { one(cut, at, true); });
		check(!wrong && half, "a loan comes home to a full flashcard: " + std::to_string(cards) + " cards after a cut (" + std::to_string(half) + " times the one there was half), " + std::to_string(again) + " after a second one: " + std::to_string(wrong) + " wrong; " + std::to_string(left) + " times it said so and left both" + first);
		full(); flip = 1; { const Made r = home(); flip = 0; check(r != Made::Whole && slurp(Loan) == newest, "one wrong bit on a full flashcard: seen, the loan stays"); }
		check(home() == Made::Whole && slurp(A) == newest, "and the next start puts it right");
	}
	fresh(); put(Whose, "A"); put(Loan, newest); settle(); events.clear(); check(!SaveFile::due(("sd:" + Loan).c_str(), ("fat:" + A).c_str()) && home() == Made::Whole && events.empty() && slurp(Loan) == newest && !there(A), "another flashcard, without that game: nothing is written, the loan waits");

	// Not a power cut.
	auto hole = [&] { fresh(); put(FC, newest); put(SD, old); };
	hole(); fill(); { const Made m = back(); check(m == Made::Full && slurp(FC) == newest && slurp(SD) == old && !there(SD + ".new"), "a full card: said, the newest stays where it is, the older one too"); }
	hole(); noOpen = true; { const Made m = back(); noOpen = false; check(m == Made::Unreadable && slurp(FC) == newest && slurp(SD) == old, "a card that cannot be read: said, nothing touched"); }
	hole(); refuse = true; { const Made m = back(); refuse = false; mount(); check(m != Made::Whole && slurp(FC) == newest && slurp(SD) == old, "a card that takes nothing: said, nothing touched"); }
	hole(); flip = 1; { const Made m = back(); flip = 0; check(m != Made::Whole && slurp(FC) == newest && slurp(SD) == old, "one wrong bit on the way: seen, the newest stays where it is"); }
	fresh(); put(FC, newest); put(SD, newest); events.clear(); { const Made m = SaveFile::copy(("fat:" + FC).c_str(), ("sd:" + SD).c_str()); check(m == Made::Whole && events.empty(), "already the same: nothing is written"); }
	fresh(); put(SD, old); put(FC, ""); check(back() == Made::Whole && slurp(SD) == old, "an empty file on the flashcard is not a save");
	check(unfound < 100, "the new file could be written after the cut, but for " + std::to_string(unfound) + " cards");
	if (failures) { printf("FAIL: %d\n", failures); return 1; }
	printf("PASS: no power cut and no bad card costs a save on its way\n"); return 0;
}

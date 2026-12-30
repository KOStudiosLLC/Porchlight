// Reordering (owner decisions, 2026-09-22), proved on the Mac against the
// menu's own headers and the real CIniFile, over real files:
//
//   Part 1  the listing: a folder's saved order over any global sort, new
//           entries after it, the Back tile never part of an order
//   Part 2  per-folder storage: one folder's order never touches another's,
//           a restart reads back exactly what was saved
//   Part 3  reset: one folder forgotten, the others kept
//   Part 4  the carry: cancel puts it back on its own page and slot, rows and
//           pages end where they should, the Back tile is never lifted or
//           displaced
//   Part 5  failure: a card that refuses the write, a card that fills up
//           half way, a file that cannot be read - each leaves the listing,
//           the store and the file exactly as they were
//   Part 6  the stylus: which tile a hold lifts, and how a drag steps
//   Part 7  the keys: every press counts while a step slides by - the real
//           VBlank queue and button latch (navInput.h) frame by frame, the
//           carry loop's pass run whenever the loop is free - side by side
//           with the loop as it was, which lost them
//
// Driven by nav_reorder_test.py. The store reaches the card only through
// FaultIo below - the store's own card access, with the fault switches in
// front of it. Prints PASS/FAIL per check and exits 1 on any FAIL.

#include "navFolderOrder.h"
#include "navFolderOrderStore.h"
#include "navInput.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace NavFolderOrder;

// ---------------------------------------------------------------- faults ----
// Every card access the order store makes comes through FaultIo, which hands
// it to the store's own card access (NavFolderOrder::CardIo: real files) unless
// a switch below says the card fails.
struct Faults {
	bool refuseWrites = false;   // a locked card: every write is refused
	bool refuseReads = false;    // a card read error: reading a file fails
	long armShort = -1;          // the NEXT new file takes only this many bytes, and the card says it took them all
	long everyShort = -1;        // every new file takes only this many bytes, and the card says it took them all
	bool refuseNextClose = false;   // the NEXT new file takes every byte but refuses its final write (the close fails)
	bool pinFolderOnWrite = false;  // once a file is written, its folder refuses changes: nothing in it can be removed or renamed
	int failWritesFrom = -1;     // from this write on (counted from 0) every write fails: a card that gives out part way
	int writeOpens = 0;          // writes asked of the card
	std::string pinned;
};
static Faults faults;

class FaultIo : public NavFileOps::Io {
public:
	typedef NavFileOps::Err Err;
	bool info(const std::string &p, NavFileOps::Info &o) override { return card_.info(p, o); }
	bool read(const std::string &p, std::string &b) override { return !faults.refuseReads && card_.read(p, b); }
	bool list(const std::string &p, std::vector<NavFileOps::DirEntry> &o) override { return card_.list(p, o); }
	bool freeBytes(uint64_t &o) override { return card_.freeBytes(o); }
	Err makeDir(const std::string &p) override { return refused(p) ? Err::Locked : card_.makeDir(p); }
	Err removeDir(const std::string &p) override { return refused(p) ? Err::Locked : card_.removeDir(p); }
	Err rename(const std::string &a, const std::string &b) override { return refused(a) ? Err::Locked : card_.rename(a, b); }
	Err remove(const std::string &p) override { return refused(p) ? Err::Locked : card_.remove(p); }
	Err setHidden(const std::string &p, bool h) override { return refused(p) ? Err::Locked : card_.setHidden(p, h); }
	Err overwrite(const std::string &p, uint32_t off, const std::string &b) override { return refused(p) ? Err::Locked : card_.overwrite(p, off, b); }
	Err create(const std::string &p, const std::string &bytes) override {
		if (refused(p)) return Err::Locked;
		long keep = -1;
		if (faults.armShort >= 0) { keep = faults.armShort; faults.armShort = -1; }
		else if (faults.everyShort >= 0) keep = faults.everyShort;
		const std::string landed = keep >= 0 && (size_t)keep < bytes.size() ? bytes.substr(0, (size_t)keep) : bytes;
		const Err e = card_.create(p, landed);
		if (faults.pinFolderOnWrite) faults.pinned = p.substr(0, p.find_last_of('/'));
		if (e == Err::Ok && faults.refuseNextClose) {
			faults.refuseNextClose = false;
			return Err::Failed;
		}
		return e;
	}

private:
	bool refused(const std::string &p) {
		const int n = faults.writeOpens++;
		if (faults.refuseWrites || (faults.failWritesFrom >= 0 && n >= faults.failWritesFrom)) return true;
		return !faults.pinned.empty() && p.compare(0, faults.pinned.size() + 1, faults.pinned + "/") == 0;
	}
	CardIo card_;
};
static FaultIo faultIo;
// The store as the menu has it, on the card above.
struct CardStore : Store {
	CardStore() { setIo(&faultIo); }
};

static void clearFaults() { faults = Faults(); }

// ------------------------------------------------------------------ util ----
static int failures = 0, checks = 0;
static void check(bool condition, const char *what) {
	++checks;
	std::printf("%s: %s\n", condition ? "PASS" : "FAIL", what);
	if (!condition) ++failures;
}

struct Entry {
	std::string name;
	bool dir = false;
};
static const std::string &nameOf(const Entry &e) { return e.name; }

static std::vector<Entry> entries(std::initializer_list<const char *> names) {
	std::vector<Entry> out;
	for (const char *n : names) out.push_back({n, false});
	return out;
}
static std::vector<std::string> names(const std::vector<Entry> &list) {
	std::vector<std::string> out;
	for (const Entry &e : list) out.push_back(e.name);
	return out;
}
static std::vector<std::string> strings(std::initializer_list<const char *> list) {
	return std::vector<std::string>(list.begin(), list.end());
}
static std::string slurp(const std::string &path) {
	std::string s;
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f) return s;
	char b[4096];
	size_t n;
	while ((n = std::fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
	std::fclose(f);
	return s;
}
static bool exists(const std::string &path) { return access(path.c_str(), F_OK) == 0; }

// The browser's own sequence for a folder with a Back tile: scan, global sort,
// hand-made order if the folder has one, then ".." in front.
static std::vector<Entry> browse(std::vector<Entry> globallySorted, Store &store, const std::string &folder, bool back) {
	std::vector<std::string> saved;
	if (store.get(folder, saved)) applySaved(globallySorted, saved, nameOf);
	if (back) globallySorted.insert(globallySorted.begin(), Entry{"..", true});
	return globallySorted;
}

static std::string scratch;
static std::string iniPath() { return scratch + "/extras/gameorder.ini"; }
static void freshCard() {
	std::remove(iniPath().c_str());
	std::remove((iniPath() + ".tmp").c_str());
	std::remove((iniPath() + ".bak").c_str());
	rmdir((scratch + "/extras").c_str());
}

// ================================================================ Part 1 ====
static void partListing() {
	std::printf("\n== Part 1: the listing ==\n");
	{
		auto list = entries({"a.nds", "b.nds", "c.nds", "d.nds"});   // alphabetical, say
		applySaved(list, strings({"c.nds", "a.nds", "d.nds", "b.nds"}), nameOf);
		check(names(list) == strings({"c.nds", "a.nds", "d.nds", "b.nds"}), "listing: a saved order replaces the global sort completely");
	}
	{
		auto recentFirst = entries({"d.nds", "b.nds", "a.nds", "c.nds"});   // the same folder under Recent
		applySaved(recentFirst, strings({"c.nds", "a.nds", "d.nds", "b.nds"}), nameOf);
		check(names(recentFirst) == strings({"c.nds", "a.nds", "d.nds", "b.nds"}),
		      "listing: the hand-made order is the same whatever the global sort handed in");
	}
	{
		auto list = entries({"a.nds", "new2.nds", "b.nds", "new1.nds", "c.nds"});   // two copied on since
		applySaved(list, strings({"c.nds", "b.nds", "a.nds"}), nameOf);
		check(names(list) == strings({"c.nds", "b.nds", "a.nds", "new2.nds", "new1.nds"}),
		      "listing: entries the order does not know follow it, still in the global sort's order");
	}
	{
		auto list = entries({"a.nds", "c.nds"});
		applySaved(list, strings({"gone.nds", "c.nds", "c.nds", "a.nds", "b.nds"}), nameOf);
		check(names(list) == strings({"c.nds", "a.nds"}), "listing: names no longer there are skipped, a repeated name counts once");
	}
	{
		auto list = entries({"a.nds", "b.nds"});
		applySaved(list, {}, nameOf);
		check(names(list) == strings({"a.nds", "b.nds"}), "listing: a folder with no saved order keeps the global sort");
	}
	{
		std::vector<Entry> list = {{"..", true}, {"x.nds"}, {"y.nds"}};
		check(namesOf(list, nameOf) == strings({"x.nds", "y.nds"}), "listing: the Back tile is never part of a saved order");
	}
	check(savedOrderApplies(true, false) && savedOrderApplies(true, true),
	      "listing: in the library view a hand-made order applies under every global sort");
	check(savedOrderApplies(false, true) && !savedOrderApplies(false, false),
	      "listing: outside it the stock rule stands - only under the Custom sort");
	{
		// A big folder whose global order is reversed: the rank sort holds up and
		// the result is exactly the saved order.
		std::vector<Entry> list;
		std::vector<std::string> saved;
		for (int i = 0; i < 600; ++i) saved.push_back("g" + std::to_string(i) + ".nds");
		for (int i = 599; i >= 0; --i) list.push_back({saved[i]});
		applySaved(list, saved, nameOf);
		check(names(list) == saved, "listing: 600 entries come back in exactly the saved order");
	}
}

// ================================================================ Part 2 ====
static void partStorage() {
	std::printf("\n== Part 2: per-folder storage ==\n");
	clearFaults();
	freshCard();
	CardStore store;
	store.setPath(iniPath());
	std::vector<std::string> got;
	check(!store.get("sd:/roms/nds", got) && got.empty(), "storage: a card with no order file has no hand-made orders");
	check(store.save("sd:/roms/nds", strings({"b.nds", "a.nds", "c.nds"})), "storage: a folder's order saves (the extras folder is made if missing)");
	check(store.save("sd:/roms/gba", strings({"z.gba", "y.gba"})), "storage: a second folder's order saves");
	check(store.get("sd:/roms/nds", got) && got == strings({"b.nds", "a.nds", "c.nds"}), "storage: the first folder still has exactly its own order");
	check(store.get("sd:/roms/gba", got) && got == strings({"z.gba", "y.gba"}), "storage: the second folder has exactly its own order");
	check(!store.has("sd:/roms") && !store.has("sd:/roms/nds/sub"), "storage: folders nobody arranged have none, parents and children included");
	check(store.save("sd:/roms/nds", strings({"c.nds", "b.nds", "a.nds"})), "storage: arranging a folder again replaces its order");

	CardStore restart;
	restart.setPath(iniPath());
	check(restart.get("sd:/roms/nds", got) && got == strings({"c.nds", "b.nds", "a.nds"}), "storage: after a restart the folder's latest order is read back");
	check(restart.get("sd:/roms/gba", got) && got == strings({"z.gba", "y.gba"}), "storage: after a restart the other folder is untouched");
	const std::string file = slurp(iniPath());
	check(file.find("[ORDER]") != std::string::npos && file.find("sd:/roms/nds = c.nds:b.nds:a.nds") != std::string::npos,
	      "storage: the file keeps the stock format ([ORDER], path = names joined by ':') the other themes read");
	size_t sections = 0;
	for (size_t at = file.find("[ORDER]"); at != std::string::npos; at = file.find("[ORDER]", at + 1)) ++sections;
	check(sections == 1, "storage: one [ORDER] section however many folders are saved");

	// Round trip through the browser's own sequence, with a Back tile.
	auto globalOrder = entries({"a.nds", "b.nds", "c.nds"});
	auto shown = browse(globalOrder, restart, "sd:/roms/nds", true);
	check(names(shown) == strings({"..", "c.nds", "b.nds", "a.nds"}), "storage: the folder opens in its hand-made order, Back in front");
	auto other = browse(entries({"q.nds", "p.nds"}), restart, "sd:/roms/other", true);
	check(names(other) == strings({"..", "q.nds", "p.nds"}), "storage: a folder nobody arranged opens in the global sort");
}

// ================================================================ Part 3 ====
static void partReset() {
	std::printf("\n== Part 3: reset ==\n");
	clearFaults();
	freshCard();
	CardStore store;
	store.setPath(iniPath());
	store.save("sd:/roms/nds", strings({"b.nds", "a.nds"}));
	store.save("sd:/roms/gba", strings({"z.gba", "y.gba"}));
	check(store.reset("sd:/roms/nds"), "reset: forgetting a folder's order succeeds");
	check(!store.has("sd:/roms/nds"), "reset: the folder has no hand-made order any more");
	std::vector<std::string> got;
	check(store.get("sd:/roms/gba", got) && got == strings({"z.gba", "y.gba"}), "reset: the other folder keeps its order");
	CardStore restart;
	restart.setPath(iniPath());
	check(!restart.has("sd:/roms/nds") && restart.has("sd:/roms/gba"), "reset: a restart agrees - one forgotten, one kept");
	check(names(browse(entries({"a.nds", "b.nds"}), restart, "sd:/roms/nds", false)) == strings({"a.nds", "b.nds"}),
	      "reset: the folder opens in the global sort again");
	const std::string before = slurp(iniPath());
	const int opensBefore = faults.writeOpens;
	check(store.reset("sd:/roms/nds") && slurp(iniPath()) == before && faults.writeOpens == opensBefore,
	      "reset: resetting a folder with no order is a no-op that writes nothing");
}

static void partAside() {
	std::printf("\n== an order put aside ==\n");
	clearFaults();
	freshCard();
	CardStore store;
	store.setPath(iniPath());
	const auto inForce = [](const std::string &f) { CardStore again; again.setPath(iniPath()); return again.has(f) && !again.aside(f); };
	const std::string f = "sd:/roms/nds", other = "sd:/roms/gba";
	store.save(f, strings({"b.nds", "a.nds"})); store.save(other, strings({"z.gba", "y.gba"}));
	const std::string before = slurp(iniPath());
	uint32_t was = store.revision();
	store.putAside(f, true);
	check(store.aside(f) && store.has(f) && !store.aside(other) && store.revision() != was && slurp(iniPath()) == before, "aside: while it is chosen only the memory knows");
	store.putAside(f, false);
	check(store.keepAside(f) && slurp(iniPath()) == before, "aside: taken back, nothing is written");
	store.putAside(f, true);
	check(store.keepAside(f) && !inForce(f) && inForce(other), "aside: kept, a restart says so");
	std::vector<std::string> got;
	check(store.get(f, got) && got == strings({"b.nds", "a.nds"}), "aside: the order itself is still there");
	store.putAside(f, false);
	check(store.keepAside(f) && inForce(f) , "aside: My order again");
	store.putAside(f, true); store.keepAside(f);
	check(store.save(f, strings({"a.nds", "b.nds"})) && inForce(f), "aside: an order laid anew is in force");
	store.putAside(f, true); store.keepAside(f);
	check(store.reset(f) && !store.aside(f) && slurp(iniPath()).find("nds =") == std::string::npos, "aside: a reset leaves neither");
}

// ================================================================ Part 4 ====
static std::vector<Entry> numbered(int n, bool back) {
	std::vector<Entry> list;
	if (back) list.push_back({"..", true});
	for (int i = 0; list.size() < (size_t)n; ++i) list.push_back({"e" + std::to_string(i)});
	return list;
}

static void partCarry() {
	std::printf("\n== Part 4: the carry ==\n");
	// The Back tile.
	check(Carry::check(0, 10, true) == Carry::Lift::BackTile, "carry: the Back tile cannot be lifted");
	check(Carry::check(0, 10, false) == Carry::Lift::Ok, "carry: slot 0 lifts when it is not the Back tile");
	check(Carry::check(10, 10, true) == Carry::Lift::Nothing && Carry::check(-1, 10, true) == Carry::Lift::Nothing,
	      "carry: an empty slot has nothing to lift");
	{
		Carry c;
		check(c.begin(0, 10, true) == Carry::Lift::BackTile && !c.active(), "carry: a refused lift leaves nothing carried");
	}
	{
		Carry c;
		c.begin(3, 10, true);
		while (c.step(-1)) {}
		check(c.target == 1 && !c.canStep(-1), "carry: stepping left stops at slot 1 - the Back tile is never displaced");
		c.follow(0);
		check(c.target == 1, "carry: a cursor that ran onto the Back tile's slot is pulled back to slot 1");
		while (c.step(+1)) {}
		check(c.target == 9 && !c.canStep(+1), "carry: stepping right stops at the last entry");
	}
	{
		Carry c;
		c.begin(0, 10, false);
		check(!c.canStep(-1) && c.canStep(+1), "carry: without a Back tile, slot 0 is the row's left end");
	}
	// Pages: 95 entries including Back -> pages 0..2, the last one partial.
	{
		Carry c;
		c.begin(45, 95, true);   // page 1, slot 5
		check(c.page() == 1 && c.slot() == 5, "carry: lifted on page 1, slot 5");
		while (c.step(-1)) {}
		check(c.slot() == 0 && c.page() == 1 && !c.canStep(-1), "carry: Left stops at the page's first slot (L turns the page)");
		c.turn(-1);
		check(c.page() == 0 && c.slot() == 1, "carry: L onto the first page lands after the Back tile, never on it");
		check(!c.canTurn(-1) && !c.turn(-1) && c.target == 1, "carry: L on the first page goes nowhere");
		c.turn(+1);
		c.turn(+1);
		check(c.page() == 2 && c.slot() == 0, "carry: R lands on the next page's first slot");
		while (c.step(+1)) {}
		check(c.target == 94 && c.slot() == 14, "carry: on the partial last page Right stops at the last entry");
		check(!c.canTurn(+1), "carry: R on the last page goes nowhere");
		// ... and B puts it back exactly where it came from.
		c.cancel();
		check(c.target == c.origin && c.page() == 1 && c.slot() == 5 && !c.moved(),
		      "carry: cancel after steps and page turns puts it back on its own page and slot");
		auto listing = numbered(95, true);
		const auto before = names(listing);
		int saves = 0;
		const Drop r = drop(listing, c, nameOf, [&](const std::vector<std::string> &) { ++saves; return true; });
		check(r == Drop::Unmoved && saves == 0 && names(listing) == before, "carry: a cancelled carry saves nothing and changes nothing");
	}
	{
		// Exactly 81 entries with Back: position 80 is the only slot of page 2.
		Carry c;
		c.begin(79, 81, true);
		check(c.canTurn(+1), "carry: a page that only the carried entry can fill is still reachable");
		c.turn(+1);
		check(c.page() == 2 && c.slot() == 0 && c.target == 80 && !c.canStep(+1) && !c.canStep(-1), "carry: ...and it is a row of one");
	}
	{
		// A successful drop moves the entry and saves the whole order, Back excluded.
		auto listing = numbered(6, true);   // .., e0..e4
		Carry c;
		c.begin(1, (int)listing.size(), true);   // e0
		c.step(+1); c.step(+1); c.step(+1);    // gap after e3
		std::vector<std::string> savedNames;
		const Drop r = drop(listing, c, nameOf, [&](const std::vector<std::string> &n) { savedNames = n; return true; });
		check(r == Drop::Saved && names(listing) == strings({"..", "e1", "e2", "e3", "e0", "e4"}), "carry: a drop puts the entry where the gap was");
		check(savedNames == strings({"e1", "e2", "e3", "e0", "e4"}), "carry: the saved order is the whole folder, without the Back tile");
	}
	{
		// Random walks: the Back tile is always first, the listing always a
		// permutation, and a cancel always restores it exactly.
		unsigned seed = 12345;
		auto rnd = [&seed](unsigned n) { seed = seed * 1103515245u + 12345u; return (seed >> 16) % n; };
		bool backFirst = true, permutation = true, cancelExact = true;
		for (int trial = 0; trial < 3000; ++trial) {
			const int n = 2 + (int)rnd(130);
			const bool back = rnd(2) == 0;
			auto listing = numbered(n, back);
			const auto original = names(listing);
			Carry c;
			const int from = (int)rnd((unsigned)n);
			if (c.begin(from, n, back) != Carry::Lift::Ok) continue;
			for (int k = 0; k < 40; ++k) {
				const unsigned what = rnd(5);
				if (what == 0) c.turn(-1);
				else if (what == 1) c.turn(+1);
				else if (what == 2) c.step(-1);
				else if (what == 3) c.step(+1);
				else c.follow((int)rnd((unsigned)n + 3) - 1);
				if (back && c.target == 0) backFirst = false;
			}
			if (rnd(3) == 0) {
				c.cancel();
				if (drop(listing, c, nameOf, [](const std::vector<std::string> &) { return true; }) != Drop::Unmoved || names(listing) != original)
					cancelExact = false;
				continue;
			}
			drop(listing, c, nameOf, [](const std::vector<std::string> &) { return true; });
			if (back && listing.front().name != "..") backFirst = false;
			auto a = names(listing), b = original;
			std::sort(a.begin(), a.end());
			std::sort(b.begin(), b.end());
			if (a != b) permutation = false;
		}
		check(backFirst, "carry: 3000 random carries never put anything in front of the Back tile");
		check(permutation, "carry: 3000 random drops never lose or duplicate an entry");
		check(cancelExact, "carry: every random cancel leaves the listing exactly as it was");
	}
}

// ================================================================ Part 5 ====
static void partFailure() {
	std::printf("\n== Part 5: failure ==\n");
	const std::string folder = "sd:/roms/nds";
	auto setUp = [&](Store &store) {
		clearFaults();
		freshCard();
		store.setPath(iniPath());
		store.save(folder, strings({"b.nds", "a.nds", "c.nds"}));
		store.save("sd:/roms/gba", strings({"z.gba", "y.gba"}));
	};
	auto shown = [&](Store &store) { return names(browse(entries({"a.nds", "b.nds", "c.nds"}), store, folder, true)); };
	const auto previous = strings({"..", "b.nds", "a.nds", "c.nds"});

	// A locked card: every open for write fails.
	{
		CardStore store;
		setUp(store);
		const std::string before = slurp(iniPath());
		auto listing = browse(entries({"a.nds", "b.nds", "c.nds"}), store, folder, true);
		Carry c;
		c.begin(1, (int)listing.size(), true);
		c.step(+1); c.step(+1);
		faults.refuseWrites = true;
		const Drop r = drop(listing, c, nameOf, [&](const std::vector<std::string> &n) { return store.save(folder, n); });
		faults.refuseWrites = false;
		check(r == Drop::SaveFailed, "locked card: the drop reports the failed save");
		check(names(listing) == previous, "locked card: the listing is exactly the previous order");
		check(shown(store) == previous, "locked card: the store still answers with the previous order");
		check(slurp(iniPath()) == before, "locked card: the file is byte for byte what it was");
		CardStore restart;
		restart.setPath(iniPath());
		check(shown(restart) == previous, "locked card: after a restart the folder opens in the previous order");
	}
	// A card that fills up half way through the write: CIniFile reports
	// success, the read-back does not match, and the old file is put back.
	{
		CardStore store;
		setUp(store);
		const std::string before = slurp(iniPath());
		auto listing = browse(entries({"a.nds", "b.nds", "c.nds"}), store, folder, true);
		Carry c;
		c.begin(3, (int)listing.size(), true);
		c.step(-1);
		faults.armShort = 20;
		const Drop r = drop(listing, c, nameOf, [&](const std::vector<std::string> &n) { return store.save(folder, n); });
		check(r == Drop::SaveFailed, "card full mid-write: caught by the read-back although the card said it saved");
		check(names(listing) == previous, "card full mid-write: the listing is exactly the previous order");
		check(slurp(iniPath()) == before, "card full mid-write: the file is byte for byte what it was");
		CardStore restart;
		restart.setPath(iniPath());
		std::vector<std::string> got;
		check(shown(restart) == previous && restart.get("sd:/roms/gba", got) && got == strings({"z.gba", "y.gba"}),
		      "card full mid-write: after a restart every folder is as it was");
	}
	// The card keeps failing, so even putting the file back fails: the menu
	// still shows the previous order for as long as it runs.
	{
		CardStore store;
		setUp(store);
		auto listing = browse(entries({"a.nds", "b.nds", "c.nds"}), store, folder, true);
		Carry c;
		c.begin(1, (int)listing.size(), true);
		c.step(+1);
		faults.everyShort = 20;
		const Drop r = drop(listing, c, nameOf, [&](const std::vector<std::string> &n) { return store.save(folder, n); });
		faults.everyShort = -1;
		check(r == Drop::SaveFailed && names(listing) == previous && shown(store) == previous,
		      "card failing twice: the failure is still reported and this session keeps the previous order");
	}
	// A save that lands but cannot be proved (a folder path the stock format
	// cannot hold: '=' ends the key), and then the card gives out, so the old
	// file cannot be put back either. The card's file is then not what the
	// menu shows. When the card works again, the next save must start from the
	// orders the menu has, not from that file - or the unproved line stays.
	{
		CardStore store;
		setUp(store);
		store.save("sd:/roms/snes", strings({"m.sfc", "k.sfc"}));
		const std::string before = slurp(iniPath());
		faults.failWritesFrom = faults.writeOpens + 5;   // the save's own writes land (folder, new file, two renames, removal); the put-back's do not
		const bool failed = !store.save("sd:/roms/a=b", strings({"y.nds", "x.nds"}));
		clearFaults();
		check(failed && slurp(iniPath()) != before,
		      "card giving out after a save it cannot prove: the put-back is refused, the card's file is not the menu's (the premise)");
		check(shown(store) == previous && !store.has("sd:/roms/a=b"), "card giving out: this session still shows the previous orders");
		const bool saved = store.save("sd:/roms/gba", strings({"y.gba", "z.gba"}));   // the card works again
		CardStore restart;
		restart.setPath(iniPath());
		std::vector<std::string> nds, gba, snes;
		restart.get(folder, nds);
		restart.get("sd:/roms/gba", gba);
		restart.get("sd:/roms/snes", snes);
		check(saved && nds == strings({"b.nds", "a.nds", "c.nds"}) && gba == strings({"y.gba", "z.gba"}) && snes == strings({"m.sfc", "k.sfc"}) &&
		          slurp(iniPath()).find("a=b") == std::string::npos,
		      "card giving out, then a good save: after a restart nds, gba and snes all have their orders, and nothing of the unproved save");
	}
	// The same kind of trouble on a card with no order file yet: the
	// half-written new file cannot be removed, and must not become the order
	// file, nor where the next save starts.
	{
		clearFaults();
		freshCard();
		CardStore store;
		store.setPath(iniPath());
		const std::string whole = "[ORDER]\r\nsd:/roms/nds = b.nds:a.nds\r\n";
		faults.armShort = (long)whole.find(" = ") + 4;   // "sd:/roms/nds = b.n": a name cut short
		faults.pinFolderOnWrite = true;
		const bool failed = !store.save(folder, strings({"b.nds", "a.nds"}));
		clearFaults();
		check(failed && exists(iniPath() + ".tmp") && !exists(iniPath()),
		      "fresh card failing twice: the half-written new file could not be removed, and is not the order file (the premise)");
		const bool saved = store.save("sd:/roms/gba", strings({"z.gba", "y.gba"}));
		CardStore restart;
		restart.setPath(iniPath());
		std::vector<std::string> gba;
		check(saved && !restart.has(folder) && restart.get("sd:/roms/gba", gba) && gba == strings({"z.gba", "y.gba"}) && !exists(iniPath() + ".tmp"),
		      "fresh card failing twice, then a good save: no half-saved order survives a restart, and nothing is left beside the file");
	}
	// The card takes every byte but refuses the final write, which only
	// fclose() reports. A read-back cannot tell - on the console it reads what
	// the card's cache holds - so the close has to.
	{
		CardStore store;
		setUp(store);
		const std::string before = slurp(iniPath());
		faults.refuseNextClose = true;
		const bool saved = store.save(folder, strings({"c.nds", "b.nds", "a.nds"}));
		const bool closeRefused = !faults.refuseNextClose;
		faults.refuseNextClose = false;
		check(closeRefused && !saved && shown(store) == previous && slurp(iniPath()) == before,
		      "card refuses the final write: reported, and the file and the order are as they were");
	}
	// A brand-new card: the order file did not exist yet and the first write
	// fails half way - nothing is left behind.
	{
		clearFaults();
		freshCard();
		CardStore store;
		store.setPath(iniPath());
		faults.armShort = 5;
		check(!store.save(folder, strings({"b.nds", "a.nds"})) && !exists(iniPath()) && !exists(iniPath() + ".tmp") && !store.has(folder),
		      "first save half-written: reported, and no stray half file is left on the card");
	}
	// The file is there but cannot be read when saving: it is not overwritten.
	{
		CardStore store;
		setUp(store);
		const std::string before = slurp(iniPath());
		faults.refuseReads = true;
		const bool saved = store.save(folder, strings({"c.nds", "b.nds", "a.nds"}));
		faults.refuseReads = false;
		check(!saved && slurp(iniPath()) == before && shown(store) == previous,
		      "unreadable file: the save refuses rather than overwrite every other folder's order");
	}
	// The file could not be read at boot. A later save starts from the card,
	// not from the empty copy, so the other folders survive it.
	{
		CardStore boot;
		setUp(boot);
		CardStore store;
		store.setPath(iniPath());
		faults.refuseReads = true;
		check(!store.has(folder), "boot read failed: no hand-made orders are shown (the global sort, not a wrong order)");
		faults.refuseReads = false;
		check(store.save("sd:/roms/snes", strings({"m.sfc", "k.sfc"})), "boot read failed: a later save works");
		std::vector<std::string> got;
		check(store.get(folder, got) && got == strings({"b.nds", "a.nds", "c.nds"}) && store.get("sd:/roms/gba", got),
		      "boot read failed: the save kept every other folder's order");
	}
	// The same, and the player moves a tile in a folder that HAS an order: the
	// row was made without it, so what is asked for is the plain sort with one
	// tile moved. That is not saved over the hand-made order.
	{
		CardStore boot;
		setUp(boot);
		const std::string before = slurp(iniPath());
		CardStore store;
		store.setPath(iniPath());
		faults.refuseReads = true;
		std::vector<std::string> got;
		check(!store.get(folder, got) && got.empty(), "boot read failed: the row is made without the folder's order");
		faults.refuseReads = false;
		const uint32_t rowMadeAt = store.revision();
		const std::vector<std::string> plainMoved = strings({"b.nds", "c.nds", "a.nds"});
		check(!store.save(folder, plainMoved) && slurp(iniPath()) == before,
		      "boot read failed: a row made without the folder's order is not saved over it");
		check(!store.save(folder, plainMoved) && slurp(iniPath()) == before, "boot read failed: nor at the second try with the same row");
		check(store.has(folder) && !store.save(folder, plainMoved) && slurp(iniPath()) == before, "boot read failed: nor after somebody asked whether there is an order");
		check(store.revision() != rowMadeAt, "boot read failed: the refused save makes the row anew the next time");
		check(store.get(folder, got) && got == strings({"b.nds", "a.nds", "c.nds"}), "boot read failed: the row made anew has the hand-made order");
		check(store.save(folder, plainMoved) && store.get(folder, got) && got == plainMoved, "boot read failed: and what is moved in that one is saved");
	}
	// A folder without an order may be arranged all the same, more than once.
	{
		CardStore boot;
		setUp(boot);
		CardStore store;
		store.setPath(iniPath());
		faults.refuseReads = true;
		std::vector<std::string> got;
		store.get("sd:/roms/snes", got);
		faults.refuseReads = false;
		check(store.save("sd:/roms/snes", strings({"m.sfc", "k.sfc"})) && store.save("sd:/roms/snes", strings({"k.sfc", "m.sfc"})) && store.get("sd:/roms/snes", got) && got == strings({"k.sfc", "m.sfc"}),
		      "boot read failed: a folder without an order is arranged twice in one row");
	}
	// Reset on a locked card: nothing is forgotten.
	{
		CardStore store;
		setUp(store);
		const std::string before = slurp(iniPath());
		faults.refuseWrites = true;
		const bool reset = store.reset(folder);
		faults.refuseWrites = false;
		check(!reset && store.has(folder) && slurp(iniPath()) == before, "reset on a locked card: reported, and the order is kept");
	}
	// A folder whose path the stock format cannot hold ('=' ends the key):
	// the save is caught as failed instead of silently losing the order.
	{
		CardStore store;
		setUp(store);
		const std::string before = slurp(iniPath());
		check(!store.save("sd:/roms/a=b", strings({"y.nds", "x.nds"})) && !store.has("sd:/roms/a=b") && slurp(iniPath()) == before,
		      "unstorable folder path: reported as a failed save, file untouched");
	}
}

// ================================================================ Part 6 ====
static void partStylus() {
	std::printf("\n== Part 6: the stylus ==\n");
	check(rowTouchOffset(10) == -2 && rowTouchOffset(60) == -1 && rowTouchOffset(128) == 0 && rowTouchOffset(180) == 1 && rowTouchOffset(240) == 2,
	      "stylus: a hold lifts the tile under it (the same zones a tap uses)");
	check(rowTouchOffset(95) == -1 && rowTouchOffset(96) == 0 && rowTouchOffset(159) == 0 && rowTouchOffset(160) == 1,
	      "stylus: the selected tile's zone is 96..159");
	check(rowTouchOffset(33) == -2 && rowTouchOffset(34) == -1 && rowTouchOffset(221) == 1 && rowTouchOffset(222) == 2,
	      "stylus: just beside a tile is still that tile, up to the middle of the gap");
	check(HoldLiftVblanks >= 22 && HoldLiftVblanks <= 26, "stylus: a hold lifts after about 0.4 s");
	{
		TouchDrag d;
		d.begin(128);
		int steps = 0;
		for (int x = 128; x <= 200; ++x) steps += d.want(x);
		check(steps == 1, "stylus: a 72px drag along the row steps once per 38px");
		for (int x = 200; x >= 128; --x) steps += d.want(x);
		check(steps == 0, "stylus: dragging back the same way steps back");
	}
	{
		TouchDrag d;
		d.begin(128);
		int right = 0;
		for (int i = 0; i < 10; ++i) right += d.want(250) > 0;
		check(right == 10, "stylus: held at the right edge it keeps asking to step (the step's own time paces it)");
		int left = 0;
		for (int i = 0; i < 5; ++i) left += d.want(5) < 0;
		check(left == 5, "stylus: the left edge the same");
	}
	{
		TouchDrag d;
		d.begin(12);   // lifted from the far-left tile
		int moved = 0;
		for (int i = 0; i < 30; ++i) moved += d.want(12) != 0;
		check(moved == 0, "stylus: a tile lifted at the edge does not run off on its own");
		d.want(60);
		check(d.want(10) < 0, "stylus: ...but once the stylus has been away, the edge steps");
	}
	{
		// Nudge and shake: small, and they come to rest.
		bool small = true, rest = true;
		for (uint32_t a = 0; a < 40; ++a) {
			if (std::abs(nudgeOffset(a)) > 4 || std::abs(backShakeOffset(a)) > 4) small = false;
			if (a >= NudgeFrames && nudgeOffset(a) != 0) rest = false;
			if (a >= BackShakeFrames && backShakeOffset(a) != 0) rest = false;
		}
		check(small && rest && nudgeOffset(NudgeFrames - 1) == 0 && backShakeOffset(BackShakeFrames - 1) == 0,
		      "feedback: the end nudge and the Back shake stay within 4px and end at rest");
	}
}

// ================================================================ Part 7 ====
// Which keys are down on each frame.
struct Script {
	std::vector<unsigned> down;
	unsigned at(uint32_t t) const { return t < down.size() ? down[t] : 0; }
	// `key` down for `on` frames from `from`.
	Script &press(unsigned key, uint32_t from, uint32_t on) {
		if (down.size() < from + on) down.resize(from + on, 0);
		for (uint32_t t = from; t < from + on; ++t) down[t] |= key;
		return *this;
	}
	// `n` taps, `on` frames down and `off` up, from `from`. Returns the frame
	// the last one is let go.
	uint32_t taps(unsigned key, int n, uint32_t on, uint32_t off, uint32_t from = 2) {
		uint32_t t = from;
		for (int i = 0; i < n; ++i, t += on + off) press(key, t, on);
		return t - off;
	}
};

constexpr unsigned KeyA = 1u << 0, KeyB = 1u << 1, KeyX = 1u << 10, KeyY = 1u << 11;
constexpr unsigned CarryButtons = KeyA | KeyB | KeyX | KeyY;

struct Outcome {
	int steps = 0, bumps = 0, turns = 0;
	CarryEnd end = CarryEnd::None;
	int target = -1;
	uint32_t lastStepAt = 0;
	unsigned overflowed = 0;
	bool leftover = false;   // keys still queued, for Browse, once the carry has ended
};

// The carry loop now (fileBrowse.cpp carryRun): bgOperations() waits for a
// VBlank, then the pass takes the button latch and one key from the queue
// (navInputPoll() samples once more, then pops) and acts through CarryKeys. A
// step blocks the loop for `stepFrames`, a page turn for `turnFrames`. The
// queue and the latch are sampled at every VBlank throughout, as
// navInputVBlank() does, with the real NavDpad and NavKeyLatch.
static Outcome carryNow(const Script &pad, Carry carry, uint32_t stepFrames, uint32_t turnFrames, uint32_t frames) {
	NavDpad dpad;
	NavKeyLatch buttons;
	dpad.reset(pad.at(0), 0);
	buttons.arm(CarryButtons, pad.at(0));
	CarryKeys keys;
	Outcome o;
	uint32_t busyUntil = 0;
	for (uint32_t t = 0; t < frames; ++t) {
		const unsigned down = pad.at(t);
		dpad.sample(down, t);
		buttons.sample(down);
		if (o.end != CarryEnd::None || t < busyUntil) continue;
		const unsigned pressed = buttons.take(down);
		CarryEnd asked = CarryEnd::None;
		if (pressed & KeyB) asked = CarryEnd::Cancelled;
		else if (pressed & (KeyA | KeyX)) asked = CarryEnd::Dropped;
		else if (pressed & KeyY) asked = CarryEnd::HidePrompt;
		dpad.sample(down, t);
		const unsigned key = dpad.pop(t);
		const bool repeat = dpad.lastRepeat();
		uint32_t cost = 0;
		o.end = keys.pass(asked, key, repeat, carry,
		    [&](unsigned &k, bool &r) { k = dpad.pop(t); r = dpad.lastRepeat(); return k != 0; },
		    [&](CarryMove m) {
			    if (m.kind == CarryMove::Step) { carry.step(m.dir); ++o.steps; o.lastStepAt = t; cost += stepFrames; }
			    else if (m.kind == CarryMove::Turn) { carry.turn(m.dir); ++o.turns; cost += turnFrames; }
			    else if (m.kind == CarryMove::Bump) ++o.bumps;
		    });
		busyUntil = t + 1 + cost;
	}
	o.target = carry.target;
	o.overflowed = dpad.dropped();
	o.leftover = dpad.pending();
	return o;
}

// The carry loop as it was (ea3cdb8af): scanKeys(), bgOperations() waits a
// VBlank, then the keys scanned before the wait are acted on. An arrow runs
// moveCursor(), which slides for nine VBlanks, waits four more after its first
// step, scans again and keeps stepping while the arrow is still down; a page
// turn fades for `turnFrames`. Nothing samples the pad in between.
static Outcome carryBefore(const Script &pad, Carry carry, uint32_t turnFrames, uint32_t frames) {
	Outcome o;
	unsigned previous = pad.at(0);
	for (uint32_t t = 0; t < frames && o.end == CarryEnd::None;) {
		const unsigned now = pad.at(t);
		const unsigned pressed = now & ~previous;
		previous = now;
		t += 1;
		if (pressed & KeyB) o.end = CarryEnd::Cancelled;
		else if (pressed & (KeyA | KeyX)) o.end = CarryEnd::Dropped;
		else if (pressed & KeyY) o.end = CarryEnd::HidePrompt;
		else if (pressed & (KeyLeft | KeyRight)) {
			const int dir = (pressed & KeyLeft) ? -1 : +1;
			for (bool first = true;; first = false) {
				if (!carry.step(dir)) { ++o.bumps; break; }
				++o.steps;
				t += 9 + (first ? 4 : 0);
				previous = pad.at(t);
				if (!(previous & (dir < 0 ? KeyLeft : KeyRight))) break;
			}
		} else if (pressed & (KeyL | KeyR)) {
			if (carry.turn((pressed & KeyL) ? -1 : +1)) { ++o.turns; t += turnFrames; }
			else ++o.bumps;
		}
	}
	o.target = carry.target;
	return o;
}

static void partKeys() {
	std::printf("\n== Part 7: the keys ==\n");
	check(KeyRight == NavDpad::Right && KeyLeft == NavDpad::Left && KeyUp == NavDpad::Up && KeyDown == NavDpad::Down
	          && KeyR == NavDpad::Next && KeyL == NavDpad::Prev,
	      "keys: the carry reads the queue's own bits (Right, Left, Up, Down, R, L)");
	auto roomy = [] { Carry c; c.begin(45, 95, true); return c; };   // page 1, slot 5: room both ways
	{
		Script pad;
		pad.taps(KeyRight, 6, 3, 3);
		const Outcome now = carryNow(pad, roomy(), 10, 25, 400);
		const Outcome before = carryBefore(pad, roomy(), 25, 400);
		std::printf("      six Right taps, ten a second: %d steps now, %d in the loop as it was\n", now.steps, before.steps);
		check(now.steps == 6 && now.target == 51 && !now.overflowed,
		      "keys: six quick Right taps move the entry six slots, though each step slides for ten frames");
		check(before.steps < 6, "keys: ...the loop as it was moved it fewer (the review's finding, reproduced)");
	}
	{
		// Every rhythm a thumb taps at, every step length the menu has.
		bool every = true, lostBefore = false;
		for (uint32_t on = 2; on <= 6; ++on)
			for (uint32_t off = 2; off <= 8; ++off)
				for (int n = 1; n <= 8; ++n)
					for (uint32_t step = 8; step <= 13; ++step) {
						Script pad;
						pad.taps(KeyRight, n, on, off);
						const Outcome now = carryNow(pad, roomy(), step, 25, 600);
						if (now.steps != n || now.target != 45 + n || now.overflowed || now.leftover) every = false;
						if (carryBefore(pad, roomy(), 25, 600).steps != n) lostBefore = true;
					}
		check(every, "keys: taps 2-6 frames down and 2-8 up, 1 to 8 of them, steps of 8-13 frames: every tap is exactly one step");
		check(lostBefore, "keys: ...the loop as it was lost taps across the same range");
	}
	{
		Script pad;
		const uint32_t last = pad.taps(KeyRight, 3, 3, 3);
		pad.press(KeyA, last + 1, 4);
		const Outcome now = carryNow(pad, roomy(), 10, 25, 400);
		const Outcome before = carryBefore(pad, roomy(), 25, 400);
		check(now.end == CarryEnd::Dropped && now.target == 48 && !now.leftover,
		      "keys: Right, Right, Right, A - quicker than the steps - drops three slots over, with nothing left over for Browse");
		check(!(before.end == CarryEnd::Dropped && before.target == 48), "keys: ...the loop as it was did not");
	}
	{
		Script pad;
		pad.press(KeyRight, 2, 3);
		pad.press(KeyA, 6, 3);   // down and up again while the step slides
		const Outcome now = carryNow(pad, roomy(), 10, 25, 200);
		const Outcome before = carryBefore(pad, roomy(), 25, 200);
		check(now.end == CarryEnd::Dropped && now.target == 46, "keys: an A tapped while a step slides by drops, once that step is done");
		check(before.end == CarryEnd::None, "keys: ...the loop as it was never saw that A");
	}
	{
		// Four fast taps, then B while two of them are still queued.
		Script pad;
		const uint32_t last = pad.taps(KeyRight, 4, 2, 2);
		pad.press(KeyB, last + 1, 4);
		const Outcome now = carryNow(pad, roomy(), 10, 25, 400);
		check(now.end == CarryEnd::Cancelled && now.steps == 2 && !now.leftover,
		      "keys: taps, then B: put back, and the taps queued before B go with it (none left to move Browse's cursor)");
	}
	{
		Script pad;
		const uint32_t last = pad.taps(KeyRight, 4, 2, 2);
		pad.press(KeyY, last + 1, 4);
		const Outcome now = carryNow(pad, roomy(), 10, 25, 400);
		check(now.end == CarryEnd::HidePrompt && now.steps == 2 && !now.leftover,
		      "keys: taps, then Y: put back for the prompt, nothing left over");
	}
	{
		Script pad;
		pad.press(KeyRight, 2, 60);
		const Outcome now = carryNow(pad, roomy(), 10, 25, 300);
		check(now.steps >= 4 && now.lastStepAt < 62 && now.target == 45 + now.steps,
		      "keys: holding Right keeps stepping at the queue's pace and stops when it is let go");
	}
	{
		Carry c;
		c.begin(47, 49, true);   // page 1, slot 7; the last entry is 48, slot 8
		Script pad;
		pad.press(KeyRight, 2, 80);
		pad.taps(KeyRight, 2, 3, 3, 100);
		const Outcome now = carryNow(pad, c, 10, 25, 300);
		check(now.steps == 1 && now.bumps == 3 && now.target == 48,
		      "keys: a held Right runs into the row's end with one bump, then leans quietly; each new tap bumps again");
	}
	{
		Carry c;
		c.begin(5, 200, true);   // page 0 of 5
		Script pad;
		pad.taps(KeyR, 2, 3, 3);
		const Outcome now = carryNow(pad, c, 10, 25, 300);
		const Outcome before = carryBefore(pad, c, 25, 300);
		check(now.turns == 2 && now.target == 80, "keys: R, R while the first page turn fades: two pages over");
		check(before.turns < 2, "keys: ...the loop as it was turned one");
	}
	{
		CarryKeys keys;
		Carry c;
		c.begin(5, 10, true);
		check(keys.move(KeyDown, false, c).kind == CarryMove::Drop && keys.move(KeyUp, false, c).kind == CarryMove::None,
		      "keys: Down puts the entry down; Up is the loop's own");
		// In the row above, where Up took it, Down is the way back: never a move of the file.
		keys.above = true;
		unsigned waiting[2] = {KeyRight, KeyDown};
		int left = 2, acted = 0;
		auto next = [&](unsigned &k, bool &r) { k = left ? waiting[2 - left--] : 0; r = false; return k != 0; };
		auto act = [&](CarryMove) { ++acted; };
		check(keys.pass(CarryEnd::None, KeyDown, false, c, next, act) == CarryEnd::Cancelled && !left && !acted,
		      "keys: Down in the row above brings the entry back, and nothing queued behind it reaches Browse");
		check(keys.pass(CarryEnd::Dropped, 0, false, c, next, act) == CarryEnd::Dropped,
		      "keys: A in the row above, before any other key, moves it there");
		left = 2; acted = 0;
		unsigned first = 0; bool repeat = false;
		next(first, repeat);
		check(keys.pass(CarryEnd::Dropped, first, repeat, c, next, act) == CarryEnd::Cancelled && acted == 1,
		      "keys: a Down waiting before that A is still the way back");
		Carry b;
		b.begin(1, 10, true);
		check(keys.move(KeyLeft, false, b).kind == CarryMove::Bump, "keys: Left at slot 1 bumps - the Back tile's slot is a row end");
	}
}

int main(int argc, char **argv) {
	if (argc < 2) { std::printf("usage: %s <scratch-dir>\n", argv[0]); return 2; }
	scratch = argv[1];
	partListing();
	partStorage();
	partReset();
	partAside();
	partCarry();
	partFailure();
	partStylus();
	partKeys();
	std::printf("\n%d checks, %d failed\n", checks, failures);
	if (failures) { std::printf("FAIL: reordering\n"); return 1; }
	std::printf("PASS: reordering\n");
	return 0;
}

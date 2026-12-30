// The order file's own saves (a reorder drop, Reset this folder's order),
// proved against power cuts: the REAL order store (navFolderOrderStore.h) over
// the file operations' FAT simulator and power switch (nav_file_ops_test.cpp,
// FatSim and PowerIo - included below, not copied), over real files.
//
// Every save is run once whole, then again with the power cut before each of
// its card writes and half way through each file write, then the console is
// "booted": a new store reads the card. After every cut:
//   - gameorder.ini holds the old orders or the new ones, whole - never a mix,
//     never missing or empty where there was a file before;
//   - the store answers the same;
//   - no gameorder.ini.tmp or .bak is left on the card;
//   - a second boot changes nothing, and the next save goes through.
// The boot's own clean-up is cut at each of its writes and booted again.
// Then the cuts FatFs cannot promise against (SAFETY.md section 7): a rename
// that lands under neither name or both, a removal that frees the chain but
// keeps the entry, a new file whose entry lands before its data - the order
// file must still read as old or new, nothing the owner kept destroyed.
//
// Driven by nav_order_save_test.py, which also rebuilds this against copies of
// the store with a rule broken - the old in-place save first - and each must
// FAIL here.

#define main navFileOpsTestMain
#include "nav_file_ops_test.cpp"
#undef main

namespace {

const std::string OrderPath = "sd:/_nds/TWiLightMenu/extras/gameorder.ini";
const char *const Folders[] = {"sd:/roms/nds", "sd:/roms/gba", "sd:/roms/snes", "sd:/after"};

std::vector<std::string> L(std::initializer_list<const char *> l) {
	std::vector<std::string> v;
	for (const char *s : l) v.push_back(s);
	return v;
}

// What the card's order file says: its lines as CIniFile keeps them, or
// "no file". Read straight from the card, not through the store.
struct Version {
	bool there = false;
	std::vector<std::string> lines;
	bool operator==(const Version &o) const { return there == o.there && lines == o.lines; }
};
Version onCard(const std::string &base) {
	Version v;
	FatSim sim(base);
	Info i;
	if (!sim.info(OrderPath, i) || !i.exists) return v;
	std::string bytes;
	sim.read(OrderPath, bytes);
	IniText t;
	t.parse(bytes);
	v.there = true;
	v.lines = t.lines();
	return v;
}
std::string describe(const Version &v) {
	if (!v.there) return "(no file)";
	std::string s;
	for (const std::string &l : v.lines) s += l + " | ";
	return s.empty() ? "(empty file)" : s;
}
// What the store answers for every folder the test uses.
typedef std::map<std::string, std::vector<std::string>> Answers;
Answers answersOf(NavFolderOrder::Store &store) {
	Answers a;
	for (const char *f : Folders) store.get(f, a[f]);
	return a;
}
Answers answersOf(const Version &v) {
	NavFolderOrder::OrderIni ini;
	std::string text;
	for (const std::string &l : v.lines) text += l + "\r\n";
	ini.parse(text);
	Answers a;
	for (const char *f : Folders) ini.GetStringVector("ORDER", f, a[f], ':');
	return a;
}
bool leftovers(const std::string &base, std::string &which) {
	FatSim sim(base);
	Info t, b;
	sim.info(tmpOf(OrderPath), t);
	sim.info(bakOf(OrderPath), b);
	which = std::string(t.exists ? " .tmp" : "") + (b.exists ? " .bak" : "");
	return t.exists || b.exists;
}

// ------------------------------------------------------------ the cards -----
void emptyCard(const std::string &base) {
	hostRemoveTree(base);
	hostMkdirs(base + "/card-sd/_nds/TWiLightMenu");
	hostMkdirs(base + "/card-sd/roms/nds");
}
// Saved by the store itself (so the file ends in the replace's check line).
void storeCard(const std::string &base) {
	emptyCard(base);
	FatSim sim(base);
	NavFolderOrder::Store s;
	s.setIo(&sim);
	s.setPath(OrderPath);
	s.save("sd:/roms/nds", L({"b.nds", "a.nds", "c.nds"}));
	s.save("sd:/roms/gba", L({"z.gba", "y.gba"}));
	s.save("sd:/roms/snes", L({"m.sfc", "k.sfc"}));
}
// Saved in place by another theme's CIniFile: stock bytes, no check line.
void stockCard(const std::string &base) {
	emptyCard(base);
	hostWrite(base + "/card-sd/_nds/TWiLightMenu/extras/gameorder.ini",
	          "[ORDER]\r\nsd:/roms/nds = b.nds:a.nds:c.nds\r\nsd:/roms/gba = z.gba:y.gba\r\n");
}

// ------------------------------------------------------------ the saves -----
struct Save {
	const char *name;
	std::function<void(const std::string &)> card;
	std::function<bool(NavFolderOrder::Store &)> run;
};
std::vector<Save> saves() {
	std::vector<Save> s;
	// Longer than the order it replaces: an in-place rewrite of it needs no
	// truncation, so only a power cut can spoil it (the negative control).
	s.push_back({"a reorder drop", storeCard,
	             [](NavFolderOrder::Store &st) { return st.save("sd:/roms/nds", L({"c.nds", "a.nds", "b.nds", "d.nds"})); }});
	s.push_back({"Reset this folder's order", storeCard, [](NavFolderOrder::Store &st) { return st.reset("sd:/roms/gba"); }});
	s.push_back({"a reorder drop over a file another theme saved", stockCard,
	             [](NavFolderOrder::Store &st) { return st.save("sd:/roms/gba", L({"y.gba", "z.gba"})); }});
	s.push_back({"the first reorder on a card with no order file", emptyCard,
	             [](NavFolderOrder::Store &st) { return st.save("sd:/roms/nds", L({"b.nds", "a.nds"})); }});
	return s;
}

// Run the save with the power cut at write `at` (or not at all).
struct Run {
	bool saved = false;
	std::vector<Call> calls;
};
Run runSave(const Save &sv, const std::string &base, int at, Cut how) {
	sv.card(base);
	FatSim sim(base);
	PowerIo power(sim, at, how);
	NavFolderOrder::Store st;
	st.setIo(&power);
	st.setPath(OrderPath);
	std::vector<std::string> shown;
	st.get("sd:/roms/nds", shown);   // the menu reads before it saves
	Run r;
	r.saved = sv.run(st);
	r.calls = power.calls;
	return r;
}

// Boot: a new store reads the card. `at`: cut the boot's own clean-up there.
std::vector<Call> bootAt(const std::string &base, int at = -1) {
	FatSim sim(base);
	PowerIo power(sim, at, Cut::Before);
	NavFolderOrder::Store st;
	st.setIo(&power);
	st.setPath(OrderPath);
	std::vector<std::string> names;
	st.get("sd:/roms/nds", names);
	return power.calls;
}

// Everything a boot after a cut must leave. Empty when all holds.
std::string judge(const std::string &base, const Version &before, const Version &after, bool damagedAllowed) {
	FatSim sim(base);
	NavFolderOrder::Store st;
	st.setIo(&sim);
	st.setPath(OrderPath);
	const Answers shown = answersOf(st);   // the boot: settles, then reads
	const Version now = onCard(base);
	if (!(now == before) && !(now == after))
		return "the order file is neither the old one nor the new one: " + describe(now) + " (old: " + describe(before) + " new: " +
		       describe(after) + ")";
	if (before.there && !now.there) return "the order file is gone";
	if (shown != answersOf(now)) return "the store answers something other than the card's file";
	if (anyCorrupt(snapshot(base))) return "a file the owner kept was destroyed (its clusters were freed and reused)";
	std::string which;
	const bool left = leftovers(base, which);
	const Err settled = settleReplace(sim, OrderPath);
	if (settled == Err::Damaged) {
		if (!damagedAllowed) return "the replace's names share their clusters after an ordinary cut";
		// Two names on one chain: only a disk check parts them. Nothing is
		// removed, and nothing more is written to the order file meanwhile.
		NavFolderOrder::Store next;
		next.setIo(&sim);
		next.setPath(OrderPath);
		if (next.save("sd:/after", L({"q.nds"}))) return "a save went ahead over names that share their clusters";
		if (!(onCard(base) == now)) return "a refused save changed the order file";
		return "";
	}
	if (left) return "left on the card after the boot:" + which;
	const Tree once = snapshot(base);
	bootAt(base);
	if (firstDifference(once, snapshot(base)) != "") return "a second boot changed the card: " + firstDifference(once, snapshot(base));
	NavFolderOrder::Store next;
	next.setIo(&sim);
	next.setPath(OrderPath);
	if (!next.save("sd:/after", L({"q.nds"}))) return "the next save after the boot failed";
	NavFolderOrder::Store restart;
	restart.setIo(&sim);
	restart.setPath(OrderPath);
	Answers want = answersOf(now);
	want["sd:/after"] = L({"q.nds"});
	if (answersOf(restart) != want) return "the next save lost or changed another folder's order";
	return "";
}

void powerCutsFor(const Save &sv, const std::string &scratch) {
	const std::string base = scratch + "/card";
	// Whole, with nothing cut.
	sv.card(base);
	const Version before = onCard(base);
	const Run whole = runSave(sv, base, -1, Cut::None);
	const Version after = onCard(base);
	std::string which;
	check(whole.saved && !(after == before) && !leftovers(base, which),
	      std::string(sv.name) + ": saves whole, nothing left over (" + std::to_string(whole.calls.size()) + " card writes)");
	{
		sv.card(base);
		NavFolderOrder::Store st;
		FatSim sim(base);
		st.setIo(&sim);
		st.setPath(OrderPath);
		std::vector<std::string> dummy;
		st.get("sd:/roms/nds", dummy);
		sv.run(st);
		NavFolderOrder::Store restart;
		restart.setIo(&sim);
		restart.setPath(OrderPath);
		check(answersOf(restart) == answersOf(after) && answersOf(st) == answersOf(after),
		      std::string(sv.name) + ": the store answers what the card says, before and after a restart");
	}

	// The power cut before each write and half way through each file write,
	// and then the boot's own clean-up cut at each of its writes.
	int cuts = 0, bootCuts = 0;
	std::string firstFail;
	for (size_t k = 0; k < whole.calls.size(); ++k) {
		for (Cut how : cutsFor(whole.calls[k].kind, false)) {
			const std::string label = std::string("write ") + std::to_string(k) + " (" + whole.calls[k].kind + " " + nameOf(whole.calls[k].a) +
			                          "), " + cutName(how);
			runSave(sv, base, (int)k, how);
			++cuts;
			const std::string bad = judge(base, before, after, false);
			if (!bad.empty() && firstFail.empty()) firstFail = label + ": " + bad;
			runSave(sv, base, (int)k, how);
			const std::vector<Call> bootWrites = bootAt(base);
			for (size_t j = 0; j < bootWrites.size(); ++j) {
				runSave(sv, base, (int)k, how);
				bootAt(base, (int)j);
				++bootCuts;
				const std::string bad2 = judge(base, before, after, false);
				if (!bad2.empty() && firstFail.empty())
					firstFail = label + ", then the boot cut at its write " + std::to_string(j) + ": " + bad2;
			}
		}
	}
	totalCuts += cuts + bootCuts;
	check(firstFail.empty(), std::string(sv.name) + ": power cuts: " + std::to_string(cuts) + " cuts in the save and " +
	                             std::to_string(bootCuts) + " in the boot's clean-up, each boot reads the old order file or the new one" +
	                             (firstFail.empty() ? "" : " - " + firstFail));

	// Inside one card call (SAFETY.md section 7).
	int inside = 0;
	std::string insideFail;
	for (size_t k = 0; k < whole.calls.size(); ++k) {
		if (whole.calls[k].kind == 'm') continue;   // a new extras folder: pre-existing, the store has always made it
		for (Cut how : cutsFor(whole.calls[k].kind, true)) {
			runSave(sv, base, (int)k, how);
			++inside;
			const std::string bad = judge(base, before, after, how == Cut::Both);
			if (!bad.empty() && insideFail.empty())
				insideFail = std::string("write ") + std::to_string(k) + " (" + whole.calls[k].kind + " " + nameOf(whole.calls[k].a) + "), " +
				             cutName(how) + ": " + bad;
		}
	}
	totalCuts += inside;
	check(insideFail.empty(), std::string(sv.name) + ": cuts inside a card call: " + std::to_string(inside) +
	                              ", the order file still old or new, nothing destroyed" + (insideFail.empty() ? "" : " - " + insideFail));
}

// The bytes the store writes are the bytes CIniFile writes (before the check
// line), and it reads what CIniFile reads.
void bytesLikeCIniFile(const std::string &scratch) {
	const std::string path = scratch + "/real.ini";
	bool same = true;
	const std::vector<std::vector<std::string>> orders = {
	    L({"a.nds"}), L({"b.nds", "a.nds", "c.nds"}), L({"x y.nds", "z.nds"}), L({})};
	NavFolderOrder::OrderIni ours;
	hostWrite(path, "; a comment\r\n[OTHER]\r\nk = v\r\n\r\n[ORDER]\r\n  sd:/old = q.nds  \r\n");
	ours.LoadIniFile(path);
	for (size_t i = 0; i < orders.size(); ++i) {
		std::vector<std::string> o = orders[i];
		ours.SetStringVector("ORDER", "sd:/f" + std::to_string(i % 2), o, ':');
		if (i == 3) ours.erase("ORDER", "sd:/old");
		NavFolderOrder::OrderIni real = ours;
		std::remove(path.c_str());
		real.SaveIniFile(path);
		const std::string theirs = hostRead(path);
		NavFolderOrder::OrderIni back;
		back.parse(withTrailer(ours.text()));
		NavFolderOrder::OrderIni loaded;
		loaded.LoadIniFile(path);
		if (ours.text() != theirs || back.lines() != loaded.lines()) {
			std::printf("  differs after edit %zu:\n---\n%s---\n%s---\n", i, theirs.c_str(), ours.text().c_str());
			same = false;
		}
	}
	check(same, "bytes: the store writes exactly what CIniFile::SaveIniFile() writes, and reads what LoadIniFile() reads");
}

// The store's own card access on this machine's files: a replace, with no
// stray file and no in-place write.
void cardIo(const std::string &scratch) {
	const std::string dir = scratch + "/cardio";
	hostRemoveTree(dir);
	hostMkdirs(dir);
	const std::string path = dir + "/extras/gameorder.ini";
	NavFolderOrder::Store st;
	st.setPath(path);
	const bool first = st.save("sd:/roms/nds", L({"b.nds", "a.nds"}));
	struct stat one;
	stat(path.c_str(), &one);
	const bool second = st.save("sd:/roms/nds", L({"a.nds", "b.nds"}));
	struct stat two;
	stat(path.c_str(), &two);
	NavFolderOrder::Store restart;
	restart.setPath(path);
	std::vector<std::string> got;
	restart.get("sd:/roms/nds", got);
	check(first && second && got == L({"a.nds", "b.nds"}) && hostList(dir + "/extras") == L({"gameorder.ini"}) && one.st_ino != two.st_ino,
	      "the card's own Io: each save is a new file put in the old one's place, nothing left beside it");
	NavFolderOrder::CardIo io;
	const std::string kept = hostRead(path);
	check(io.create(path, "x") == Err::Exists && io.rename(dir + "/extras", path) == Err::Exists && hostRead(path) == kept,
	      "the card's own Io: never opens an existing file to write it, never renames over one");
}

} // namespace

int main(int argc, char **argv) {
	setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc < 2) {
		std::fprintf(stderr, "usage: %s <scratch-dir>\n", argv[0]);
		return 2;
	}
	const std::string scratch = argv[1];
	std::printf("== the bytes ==\n");
	bytesLikeCIniFile(scratch);
	cardIo(scratch);
	std::printf("\n== every save, then a power cut at every write ==\n");
	for (const Save &sv : saves()) powerCutsFor(sv, scratch);
	std::printf("\n%d power cuts in all, %d failed check(s)\n", totalCuts, failures);
	if (failures) {
		std::printf("FAIL: the order file's saves\n");
		return 1;
	}
	std::printf("PASS: the order file's saves survive a power cut at every write\n");
	return 0;
}

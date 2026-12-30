// A deleted game goes into Deleted, comes back, or makes room (navFileOps.h), on the real FatFs (fat_cut.h), and the power goes
// at any sector. After the menu's next start every save and every other game is whole, byte for byte, the deleted game lies in its
// row or in Deleted, and the card's own table is sound; or the menu says what a computer must look at. Then the menu is made to
// remove all it may from Deleted, and still nothing else is harmed.
#include <climits>
#include "fat_cut.h"
#include "navFileOpsSession.h"
using namespace NavFileOps;

// The menu's card adapter (navFileOpsCard.cpp), straight on FatFs.
struct FfIo : Io {
	static Err err(FRESULT r) { return r == FR_OK ? Err::Ok : r == FR_EXIST ? Err::Exists : r == FR_NO_FILE || r == FR_NO_PATH ? Err::Missing : r == FR_DENIED ? Err::Full : Err::Failed; }
	static std::string at(const std::string &p) { return isRoot(p) ? "/" : p.substr(3); }
	bool info(const std::string &p, Info &o) override {
		o = Info(); if (isRoot(p)) { o.exists = o.dir = true; return true; }
		FF_FILINFO i; const FRESULT r = f_stat(at(p).c_str(), &i); if (r == FR_NO_FILE || r == FR_NO_PATH) return true; if (r != FR_OK) return false;
		o.exists = true; o.dir = i.fattrib & AM_DIR; o.size = o.dir ? 0 : i.fsize; o.hidden = i.fattrib & AM_HID;
		FF_FIL f; if (!o.dir && f_open(&f, at(p).c_str(), FA_READ) == FR_OK) { o.id = f.obj.sclust; f_close(&f); }
		return true;
	}
	bool list(const std::string &p, std::vector<DirEntry> &o) override {
		o.clear(); FF_DIR d; FF_FILINFO i; if (f_opendir(&d, at(p).c_str()) != FR_OK) return false;
		FRESULT r; while ((r = f_readdir(&d, &i)) == FR_OK && i.fname[0]) o.push_back({i.fname, bool(i.fattrib & AM_DIR), bool(i.fattrib & AM_HID)});
		f_closedir(&d); return r == FR_OK;
	}
	bool read(const std::string &p, std::string &b) override { Info i; if (!info(p, i) || !i.exists) return false; b = slurp(at(p)); if (b == "(none)") b.clear(); return b.size() == i.size; }
	bool freeBytes(uint64_t &o) override { o = UINT64_MAX; return true; }   // as on the console: not asked
	Err makeDir(const std::string &p) override { return err(f_mkdir(at(p).c_str())); }
	Err removeDir(const std::string &p) override { return err(f_unlink(at(p).c_str())); }
	Err remove(const std::string &p) override { return err(f_unlink(at(p).c_str())); }
	Err rename(const std::string &a, const std::string &b) override { Info i; if (!info(b, i)) return Err::Failed; return i.exists ? Err::Exists : err(f_rename(at(a).c_str(), at(b).c_str())); }
	Err setHidden(const std::string &, bool) override { return Err::Failed; }
	Err put(const std::string &p, BYTE mode, uint32_t off, const std::string &b) {
		FF_FIL f; UINT n = 0; FRESULT r = f_open(&f, at(p).c_str(), mode); if (r != FR_OK) return err(r);
		r = f_lseek(&f, off); if (r == FR_OK) r = f_write(&f, b.data(), b.size(), &n);
		const FRESULT c = f_close(&f); return r != FR_OK ? err(r) : n != b.size() ? Err::Full : err(c);
	}
	Err create(const std::string &p, const std::string &b) override { return put(p, FA_WRITE | FA_CREATE_NEW, 0, b); }
	Err overwrite(const std::string &p, uint32_t off, const std::string &b) override { return put(p, FA_WRITE, off, b); }
};

static std::string bytes(size_t n, int seed) { std::string s; s.reserve(n); for (size_t i = 0; i < n; ++i) s += (char)((i * 2654435761u + seed * 977) >> 11); return s; }
static const std::string N = "sd:/roms/nds", Home = N + "/Zelda.nds", There = "sd:/Deleted/Zelda.nds", NewSave = N + "/saves/New game.sav";
static const std::string Game = bytes(100000, 1), Second = bytes(120000, 2), New = bytes(110000, 7);
static std::map<std::string, std::string> keep;   // what no operation here may ever touch
static Context context() { Context c; c.gameExtensions = {".nds"}; c.files = NoteFiles::on("sd:"); return c; }
static std::string at(const std::string &p) { return slurp(FfIo::at(p)); }

static Recovery start() {   // the menu's next start
	FfIo io; const Context ctx = context(); FollowNotes notes(io, ctx.files);
	return recover(io, notes, "sd:", [&](const Plan &p) { Planner q(io, ctx); return q.moveAllOut(p.to, nameOf(p.from), p.insideOrder); });
}
static Result away(const char *game) { FfIo io; const Context ctx = context(); FollowNotes notes(io, ctx.files); std::vector<std::string> gone; return putAway(io, notes, ctx, N, game, "", gone); }
static Result back(const char *name) {
	FfIo io; const Context ctx = context(); FollowNotes notes(io, ctx.files); Planner p(io, ctx); const Outcome o = p.putBack("sd:", name);
	Result r; r.kind = Result::Refused; r.refusal = o.refusal; if (o.refusal) return r; Runner run(io, notes); return run.run(o.plan);
}
static Result oldest() { FfIo io; const Context ctx = context(); FollowNotes notes(io, ctx.files); return removeOldest(io, notes, ctx, "sd:"); }
static std::vector<std::string> made;
static Err newSave() {   // a game that is started for the first time gets its save
	FfIo io; const Context ctx = context(); FollowNotes notes(io, ctx.files); made.clear();
	return withRoom(io, notes, ctx, "sd:", New.size(), [&] { const Err e = io.create(NewSave, New); if (e == Err::Full) io.remove(NewSave); return e; }, made);
}

// The card's own table: every file and folder has a chain of clusters that belongs to it alone. "" when it is so.
// A removal that is cut inside its flush can leave a piece of the entry, under a short name ("NAV-LI~1.BAK"), as every removal on a
// FAT card can: `pieces` counts them. The menu knows no such name and never touches them.
static unsigned long pieces = 0, halfMade = 0;   // halfMade: the new save itself, cut while it was made, as any new file on a FAT card
static std::string unsound() {
	std::map<DWORD, std::string> owner; std::string why;
	auto next = [](DWORD c) { BYTE b[512]; disk_read(0, b, fs.fatbase + c / 128, 1); DWORD v; memcpy(&v, b + c % 128 * 4, 4); return v & 0x0FFFFFFF; };
	auto chain = [&](DWORD c, const std::string &name) {
		for (int left = 100000; c >= 2 && c < 0x0FFFFFF8 && left; --left) {
			auto in = owner.emplace(c, name); if (!in.second) { why = name + " and " + in.first->second + " share data"; return; }
			c = next(c); if (c < 2) { why = name + " lies on clusters that count as free"; return; }
		}
	};
	std::function<void(const std::string &)> walk = [&](const std::string &d) {
		FF_DIR dir; FF_FILINFO i; if (f_opendir(&dir, d.empty() ? "/" : d.c_str()) != FR_OK) { why = d + " cannot be opened"; return; }
		if (!d.empty()) chain(dir.obj.sclust, d);
		while (why.empty() && f_readdir(&dir, &i) == FR_OK && i.fname[0]) {
			const std::string p = d + "/" + i.fname; if (i.fattrib & AM_DIR) { walk(p); continue; }
			if (!strncmp(i.fname, "filler", 6)) continue;   // hundreds of megabytes that nobody touches
			FF_FIL f; if (f_open(&f, p.c_str(), FA_READ) != FR_OK) { why = p + " cannot be opened"; break; }
			const auto was = owner; chain(f.obj.sclust, p); f_close(&f);
			if (!why.empty() && p.find("~1.") != std::string::npos) { ++pieces; owner = was; why.clear(); }
			if (!why.empty() && p == FfIo::at(NewSave)) { ++halfMade; owner = was; why.clear(); }
		}
		f_closedir(&dir);
	};
	walk(""); return why;
}

struct Case { const char *name; std::function<void()> before; std::function<bool()> op; std::function<std::string()> right; bool full; };   // right: "" when the card is as before or as asked

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IOLBF, 0);
	const bool quick = argc > 1, ahead = quick && !strcmp(argv[1], "--start"), every = ahead || (quick && !strcmp(argv[1], "--first"));   // --first: every cut of the first case, none after; --start: of the last
	std::mt19937 rng(20261225);
	static BYTE work[FF_MAX_SS * 64]; const FF_MKFS_PARM opt = {FM_FAT32, 2, 0, 0, 4096};
	if (f_mkfs("", &opt, work, sizeof work) != FR_OK) { printf("FAIL: mkfs\n"); return 1; }
	mount(); for (const char *d : {"/_nds", "/_nds/TWiLightMenu", "/_nds/TWiLightMenu/extras", "/roms", "/roms/nds", "/roms/nds/saves"}) f_mkdir(d);
	keep = {{N + "/Mario Kart DS.nds", bytes(30000, 3)}, {N + "/saves/Mario Kart DS.sav", bytes(8192, 4)}, {N + "/saves/Zelda.sav", bytes(65536, 5)}, {N + "/saves/Rayman DS.sav", bytes(512, 6)}};
	for (auto &k : keep) put(FfIo::at(k.first), k.second);
	put(FfIo::at(Home), Game); put(FfIo::at(N + "/Rayman DS.nds"), Second);
	const std::string order = "[ORDER]\r\nsd:/roms/nds = Rayman DS.nds:Zelda.nds:Mario Kart DS.nds\r\n", recent = "[RECENT]\r\n0 = sd:/roms/nds/Zelda.nds\r\n1 = sd:/roms/nds/Mario Kart DS.nds\r\n";
	put("/_nds/TWiLightMenu/extras/gameorder.ini", order); put("/_nds/TWiLightMenu/nav-library.ini", recent);
	settle(); const Card first = under;
	auto notes = [&] { return slurp("/_nds/TWiLightMenu/extras/gameorder.ini") == order && slurp("/_nds/TWiLightMenu/nav-library.ini") == recent; };
	auto oneOf = [&]() -> std::string {   // the game is whole, in one place, and its lines wait for it
		const std::string h = at(Home), d = at(There);
		return (h == Game) + (d == Game) != 1 || (h == "(none)") + (d == "(none)") != 1 ? "the game is not whole in one place" : notes() ? "" : "its lines in the row and in Recent have changed";
	};
	auto orGone = [&](bool second) -> std::string { const std::string d = at(There); return d != Game && d != "(none)" ? "half a game in Deleted" : second && at("sd:/Deleted/Rayman DS.nds") != Second ? "the younger one is harmed" : ""; };
	const Case all[] = {
		{"the first game is deleted", [] {}, [] { return away("Zelda.nds").kind == Result::Done; }, oneOf, false},
		{"another game is deleted", [] { away("Rayman DS.nds"); }, [] { return away("Zelda.nds").kind == Result::Done; }, oneOf, false},
		{"a game comes back", [] { away("Zelda.nds"); }, [] { return back("Zelda.nds").kind == Result::Done; }, oneOf, false},
		{"on a full card a game is deleted", [] { away("Rayman DS.nds"); }, [] { return away("Zelda.nds").kind == Result::Done; }, oneOf, true},
		{"on a full card a game comes back", [] { away("Zelda.nds"); }, [] { return back("Zelda.nds").kind == Result::Done; }, oneOf, true},
		{"the oldest goes for good", [] { away("Zelda.nds"); away("Rayman DS.nds"); }, [] { return oldest().kind == Result::Done; }, [&] { return orGone(true); }, false},
		{"on a full card a new save needs room", [] { away("Zelda.nds"); away("Rayman DS.nds"); }, [] { return newSave() == Err::Ok && made.size() == 2; }, [&] { return orGone(false); }, true},
		{"a start makes the journal ahead of need", [] {}, [] { FfIo io; return Journal(io, "sd:").prepare() == Err::Ok; }, oneOf, false},
	};
	for (const Case &c : all) {
		if (ahead && &c != &all[sizeof all / sizeof *all - 1]) continue;
		under = first; card.clear(); mount(); c.before(); if (c.full) fill();
		check(unsound().empty(), std::string(c.name) + ": the card is sound before");
		settle(); mount(); events.clear();
		const bool done = c.op(); const std::vector<Event> ev = events; mount();
		check(done && c.right().empty() && unsound().empty(), std::string(c.name) + ": done, " + std::to_string(ev.size()) + " sectors and flushes" + (done ? " " : " NOT DONE ") + c.right() + unsound());
		for (const bool inOrder : {true, false}) {
			auto landing = [inOrder](const std::vector<Event> &ev) { std::vector<Event> l; for (const Event &e : ev) { l.push_back(e); if (inOrder && !e.flush) l.push_back(Event{true, 0, {}}); } return l; };
			const std::vector<Event> list = landing(ev);
			unsigned long cards = 0, again = 0, bad = 0, told = 0, lost = 0; std::string why; pieces = halfMade = 0;
			std::function<void(const Card &, size_t, bool, bool)> one = [&](const Card &cut, size_t k, bool nest, bool before) {   // before: the start that was cut had found it already
				++(nest ? cards : again);
				auto wrong = [&](const std::string &x) { ++bad; if (why.empty()) why = " - cut at " + std::to_string(k) + " of " + std::to_string(list.size()) + (nest ? ": " : " (a second cut): ") + x; };
				auto harm = [&]() -> std::string { for (auto &x : keep) if (at(x.first) != x.second) return x.first + " is harmed"; return ""; };
				card = cut; mount(); events.clear();
				const Recovery r = start(); const std::vector<Event> rep = landing(events); mount();
				const bool says = before || r.kind == Recovery::Anomaly || r.kind == Recovery::Unfinished;
				told += says; lost += r.kind == Recovery::Anomaly && r.anomaly == State::Lost; if (r.kind == Recovery::Unfinished && r.settleError != Err::Damaged) wrong("the start gives up: " + say(r));
				std::string x = harm(); if (x.empty() && !says) { x = c.right(); if (x.empty()) x = unsound(); }
				if (!x.empty()) return wrong(x);
				if (!says) { if (start().kind != Recovery::Nothing) return wrong("a second start still finds something to do"); mount(); }
				if (!says && at(There) == Game && at(Home) == "(none)") {   // and it can come back
					const Card now = card; const bool came = back("Zelda.nds").kind == Result::Done; mount(); x = !came || at(Home) != Game ? "the way back is lost" : harm(); if (x.empty()) x = unsound();
					card = now; mount(); if (!x.empty()) return wrong(x);
				}
				// The menu removes all it may; what the player sees in a row is still whole.
				const std::string row = at(Home), row2 = at(N + "/Rayman DS.nds");
				for (int i = 0; i < 5 && oldest().kind == Result::Done; ++i) {}
				mount(); x = harm();
				if (x.empty() && (at(Home) != row || at(N + "/Rayman DS.nds") != row2)) x = "making room destroyed a game in a row";
				if (!x.empty()) return wrong(x);
				if (!nest || quick) return;
				unsigned long all = 0; const std::mt19937 same = rng; cuts(cut, rep, rng, 1, [](const Card &, size_t) {}, [&] { ++all; return false; });
				rng = same; std::mt19937 pick((unsigned)cards); cuts(cut, rep, rng, 1, [&](const Card &c2, size_t) { one(c2, k, false, says); }, [&] { return pick() % all < 2; });
			};
			unsigned long all = 0; const std::mt19937 same = rng; cuts(Card(), list, rng, 1, [](const Card &, size_t) {}, [&] { ++all; return false; });
			const unsigned long most = every ? all : quick ? 250 : 1500; rng = same; std::mt19937 pick(1);   // a new file of 32 KB alone makes thousands
			cuts(Card(), list, rng, 1, [&](const Card &cut, size_t k) { one(cut, k, true, false); }, [&] { return pick() % all < most; });
			check(!bad, std::string(c.name) + (inOrder ? ", sectors land in order: " : ", sectors between two flushes land in any order: ") + std::to_string(cards) + " cards after a cut, " + std::to_string(again) + " after a second one: " +
			      std::to_string(bad) + " wrong, " + std::to_string(told) + " times a computer must look, and the menu says so (" + std::to_string(lost) + " of them: under neither name), " + std::to_string(pieces) + " times a piece of a removed entry stays, " + std::to_string(halfMade) + " times the new save itself is not sound" + why);
		}
		if (every) break;
	}
	printf("%s: a deleted game is in its row or in Deleted at every power cut\n", failures ? "FAIL" : "PASS"); return failures != 0;
}

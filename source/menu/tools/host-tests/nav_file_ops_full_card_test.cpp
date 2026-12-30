// The file operations on a card without room, on a read-only folder, and on folders a Mac has opened: a card in memory with
// clusters of 32 KB (a file or folder made takes some, a rename none), a cut-off or refused change, and the starts of the menu after it.
#include <cstdio>
#include <map>
#include "navFileOpsSession.h"
using namespace NavFileOps;
struct Node { bool dir = false, readonly = false; std::string bytes; uint32_t id = 0; };
struct Card : Io {
	std::map<std::string, Node> n; long room = 1000; uint32_t next = 10;
	static long need(size_t s) { return (long)((s + 32767) / 32768); }
	bool info(const std::string &p, Info &o) override { o = Info(); if (isRoot(p)) { o.exists = o.dir = true; return true; } auto i = n.find(p); if (i == n.end()) return true; o.exists = true; o.dir = i->second.dir; o.size = i->second.bytes.size(); o.id = i->second.id; return true; }
	bool list(const std::string &f, std::vector<DirEntry> &o) override { o.clear(); for (auto &e : n) if (parentOf(e.first) == folderForm(f)) o.push_back({nameOf(e.first), e.second.dir, false}); return true; }
	bool read(const std::string &p, std::string &b) override { auto i = n.find(p); if (i == n.end()) return false; b = i->second.bytes; return true; }
	bool freeBytes(uint64_t &o) override { o = ~0ull; return true; }
	Err makeDir(const std::string &p) override { if (n.count(p)) return Err::Exists; if (room < 1) return Err::Full; --room; dir(p); return Err::Ok; }
	Err removeDir(const std::string &p) override { auto i = n.find(p); if (i == n.end()) return Err::Missing; std::vector<DirEntry> l; list(p, l); if (!l.empty()) return Err::NotEmpty; if (i->second.readonly) return Err::Locked; n.erase(i); ++room; return Err::Ok; }
	Err rename(const std::string &a, const std::string &b) override { if (n.count(b)) return Err::Exists; std::map<std::string, Node> m; bool hit = false; for (auto &e : n) { if (e.first == a || e.first.compare(0, a.size() + 1, a + "/") == 0) { m[b + e.first.substr(a.size())] = e.second; hit = true; } else m[e.first] = e.second; } n = m; return hit ? Err::Ok : Err::Missing; }
	Err remove(const std::string &p) override { auto i = n.find(p); if (i == n.end()) return Err::Missing; if (i->second.readonly) return Err::Locked; room += need(i->second.bytes.size()); n.erase(i); return Err::Ok; }
	Err setHidden(const std::string &, bool) override { return Err::Ok; }
	Err create(const std::string &p, const std::string &b) override { if (n.count(p)) return Err::Exists; if (need(b.size()) > room) { file(p, ""); return Err::Full; } room -= need(b.size()); file(p, b); return Err::Ok; }
	Err overwrite(const std::string &p, uint32_t at, const std::string &b) override { auto i = n.find(p); if (i == n.end()) return Err::Missing; auto &s = i->second.bytes; if (s.size() < at + b.size()) s.resize(at + b.size()); s.replace(at, b.size(), b); return Err::Ok; }
	void dir(const std::string &p) { Node d; d.dir = true; d.id = next++; n[p] = d; }
	void file(const std::string &p, const std::string &b) { Node f; f.id = next++; f.bytes = b; n[p] = f; }
};
static int bad; static void is(bool ok, const std::string &what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); bad += !ok; }
static Context context() { Context c; c.gameExtensions = {".nds", ".gba"}; c.files = NoteFiles::on("sd:"); return c; }
static const std::string Lib = "sd:/_nds/TWiLightMenu/nav-library.ini";
static Card card() {
	Card c; for (const char *d : {"sd:/_nds", "sd:/_nds/TWiLightMenu", "sd:/_nds/TWiLightMenu/extras", "sd:/roms", "sd:/roms/Sub", "sd:/roms/saves"}) c.dir(d);
	c.file(journalPath("sd:"), std::string(JournalBytes, '\0')); c.file("sd:/roms/A.nds", std::string(100000, 'a')); c.file("sd:/roms/B.nds", std::string(100000, 'b')); c.file("sd:/roms/saves/A.sav", std::string(8192, 's'));
	c.file(Lib, "[RECENT]\r\n0 = sd:/roms/A.nds\r\n"); return c;
}
static bool opens(Card &c) {
	auto x = context(); FollowNotes notes(c, x.files);
	auto r = recover(c, notes, "sd:", [&](const Plan &p) { return Planner(c, x).moveAllOut(p.to, p.name, p.insideOrder); });
	return r.settleError == Err::Ok && r.kind != Recovery::Unfinished && r.kind != Recovery::Anomaly;
}
static Result::Kind go(Card &c, const Outcome &o, int cutAfter = -1) {
	if (o.refusal) return Result::Refused;
	auto x = context(); FollowNotes notes(c, x.files); Runner r(c, notes);
	if (cutAfter < 0) return r.run(o.plan).kind;
	if (r.start(o.plan)) while (cutAfter-- > 0 && r.next()) {}
	return Result::Unfinished;
}
static bool idle(Card &c) { auto x = context(); return !Planner(c, x).deleteGame("sd:/roms", "B.nds").refusal; }
int main() {
	for (int room : {0, 1, 2}) {
		Card c = card(); c.dir("sd:/roms/Sub/saves"); c.room = room; auto x = context(); const auto k = go(c, Planner(c, x).move("sd:/roms", "A.nds", "sd:/roms/Sub"));
		is(k == Result::Done && c.n.count("sd:/roms/Sub/A.nds") && c.n.count("sd:/roms/Sub/saves/A.sav"), "a move with " + std::to_string(room) + " clusters free: done, the save too");
		is(opens(c) && opens(c), "   the menu opens afterwards"); is(idle(c), "   and the next change is allowed");
		is(!c.n.count(Lib + ".tmp") && c.n.count(Lib) && !c.n[Lib].bytes.empty(), "   Recent's file is whole");
	}
	{ Card c = card(); c.room = 0; auto x = context(); const auto k = go(c, Planner(c, x).move("sd:/roms", "A.nds", "sd:/roms/Sub"));
	  is(k == Result::Undone && c.n.count("sd:/roms/A.nds") && c.n.count("sd:/roms/saves/A.sav") && opens(c) && idle(c), "no room for the saves folder a move needs: put back, and the menu opens"); }
	for (int cut = 0; cut < 5; ++cut) { Card c = card(); c.dir("sd:/roms/Sub/saves"); c.room = 0; auto x = context(); go(c, Planner(c, x).move("sd:/roms", "A.nds", "sd:/roms/Sub"), cut);
	  is(opens(c) && idle(c) && c.n.count("sd:/roms/A.nds") + c.n.count("sd:/roms/Sub/A.nds") == 1 && c.n.count("sd:/roms/saves/A.sav") + c.n.count("sd:/roms/Sub/saves/A.sav") == 1, "the power off after " + std::to_string(cut) + " changes on a full card: the menu opens, game and save once each"); }
	for (int cut : {-1, 1, 2, 3}) { Card c = card(); c.file("sd:/roms/Sub/._old.nds", "m"); c.n["sd:/roms/Sub"].readonly = true; auto x = context(); const auto k = go(c, Planner(c, x).deleteFolder("sd:/roms", "Sub"), cut);
	  is((cut >= 0 || (k == Result::Undone && idle(c))) && opens(c) && idle(c) && c.n.count("sd:/roms/Sub"), "a read-only folder with a leftover, " + (cut < 0 ? std::string("not cut") : "power off after " + std::to_string(cut)) + ": it stays, the menu opens"); }
	for (int up : {0, 1}) { Card c = card(); for (const char *p : {"sd:/roms/Sub/.DS_Store", "sd:/roms/Sub/._.DS_Store"}) c.file(p, "x"); c.dir("sd:/roms/Sub/saves"); c.file("sd:/roms/Sub/saves/.DS_Store", "x"); c.file("sd:/roms/Sub/saves/._gone.sav", "x"); if (up) c.file("sd:/roms/.DS_Store", "up");
	  Card d = c; auto x = context(); is(go(c, Planner(c, x).deleteFolder("sd:/roms", "Sub")) == Result::Done && !c.n.count("sd:/roms/Sub") && opens(c), "a folder a Mac has opened is empty: deleted");
	  d.remove("sd:/roms/Sub/saves/._gone.sav"); d.file("sd:/roms/Sub/C.nds", "c"); d.file("sd:/roms/Sub/saves/C.sav", "s");
	  is(Planner(d, x).deleteFolder("sd:/roms", "Sub").refusal.contents.files == 0, "   with a game in it: no \"other file\" is counted");
	  is(go(d, Planner(d, x).moveAllOut("sd:/roms", "Sub")) == Result::Done && d.n.count("sd:/roms/C.nds") && d.n.count("sd:/roms/saves/C.sav") && !d.n.count("sd:/roms/Sub") && opens(d) && d.n.count("sd:/roms/.DS_Store") == (size_t)up, "   everything moved out, the folder gone"); }
	// Which leftovers of a switched-off menu open it read-only: none, unless two names share one file's data.
	for (const char *f : {"nav-library.ini", "extras/gameorder.ini", "extras/recentlyplayed.ini", "extras/timesplayed.ini", "nav-settings-follow.ini"})
		for (int left = 0; left < 8; ++left) {
			Card c = card(); const std::string p = std::string("sd:/_nds/TWiLightMenu/") + f; c.n.erase(p);
			if (left & 1) c.file(p, "[RECENT]\r\n"); if (left & 2) c.file(p + ".tmp", left & 4 ? withTrailer("[RECENT]\r\n") : "[REC"); if (left & 4) c.file(p + ".bak", "[RECENT]\r\n");
			if (!opens(c) || !idle(c)) is(false, "a save of " + std::string(f) + " cut off, leftovers " + std::to_string(left));
		}
	is(true, "a note file's save cut off at any step (5 files, 8 leftovers): the menu opens as usual");
	{ Card c = card(); auto x = context(); is(opens(c) && go(c, Planner(c, x).move("sd:/roms", "B.nds", "sd:/roms/Sub")) == Result::Done && opens(c) && opens(c), "switched off after a finished change, or without one: opens as usual"); }
	{ Card c = card(); c.file(Lib + ".tmp", "x"); c.n[Lib + ".tmp"].id = c.n[Lib].id; is(!opens(c), "two names on one file's data: read-only until a computer has parted them"); }
	{ Card c = card(); auto x = context(); go(c, Planner(c, x).move("sd:/roms", "A.nds", "sd:/roms/Sub"), 2); c.n.erase("sd:/roms/A.nds"); c.n.erase("sd:/roms/Sub/A.nds"); is(!opens(c) && opens(c), "a game lost in a cut-off change: read-only and told once, as usual the next time"); }
	{ Card c = card(); c.file("sd:/roms/Sub/notes.txt", "mine"); auto x = context(); is(Planner(c, x).deleteFolder("sd:/roms", "Sub").refusal.why == Why::NotEmpty, "a file of the player's still keeps its folder"); }
	{ Card c = card(); c.file("sd:/roms/.Dot.nds", "d"); c.file("sd:/roms/saves/.Dot.sav", "its save"); auto x = context();
	  is(go(c, Planner(c, x).rename("sd:/roms", ".Dot.nds", "Dot.nds")) == Result::Done && c.n.count("sd:/roms/Dot.nds") && c.n["sd:/roms/saves/Dot.sav"].bytes == "its save" && !c.n.count("sd:/roms/saves/.Dot.sav"), "a game hidden by its dot is shown: its save goes with it"); }
	printf("%s\n", bad ? "RESULT: FAIL" : "RESULT: PASS"); return bad != 0;
}

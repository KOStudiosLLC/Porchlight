// The tiles beside the page, read ahead (navPageAhead.cpp): whatever happens to the card or the settings, a tile given from memory
// is the one a fresh reading would give, and at rest both neighbours are there. The card, the listing and getGameInfo() are played.
#include <cassert>
#include <cstring>
#include <cstdlib>
#include <map>
#include <random>
#include "stubs.h"
#include "navPageAhead.h"
#include "slotRecord.h"
using namespace std;
sNDSBannerSlot bnriconTile[41];
#define X(table) decltype(table) table;
SLOT_FACTS(X)
#undef X
bool bnriconisDSi[41], infoFound[41]; const char16_t *cachedTitle[41];
bool navSlotReady[40]; int PAGENUM = 0;
char *fake_heap_end = nullptr; size_t heapNow = 4u << 20; string shut;      // shut: a file the card does not open just now
Settings theSettings; System theSystem;
struct File { int id; u32 size, time; };
map<string, File> card; map<string, int> pictures;            // the folder; icons/
int cardUse = 0;
vector<DirEntry> row;
Settings &ms() { return theSettings; }
System &sys() { return theSystem; }
int access(const char *path, int) {
	++cardUse;
	const string p(path), n = p.substr(p.rfind('/') + 1);
	return n.size() > 4 && n.substr(n.size() - 4) == ".bin" && pictures.count(n.substr(0, n.size() - 4)) ? 0 : -1;
}
int aheadAsked = 0; bool navGameAhead(const char *, u16 sum) { static u16 last = 0; if (sum == last) return false; last = sum; ++cardUse; ++aheadAsked; return true; }
bool navEntryServes(int) { return false; }
bool knowNames = false; bool navIconKnownAbsent(const char *name) { return knowNames && !pictures.count(name); }
bool navIndexAheadHas(const char *, const char *name, u32) { return !strcmp(name, "g001.nds"); }      // the catalogue has this one
NavGameLocation::NavGameLocation(const string &path) : was(theSettings.romfolder[0]), ok(true) { theSettings.romfolder[0] = path.substr(0, path.rfind('/')); }
NavGameLocation::~NavGameLocation() { theSettings.romfolder[0] = was; }
bool navFolderInfoResident(const char *) { return false; }
bool navFolderIconAhead(const char *) { ++cardUse; return true; }
int truth(const string &name) {                                // what reading it now gives
	const auto f = card.find(name);
	if (f == card.end()) return -1;
	const int in = theSettings.romfolder[0].find("/New") != string::npos ? 5000000 : 0;      // another folder: other files of the same names
	return in + f->second.id * 100 + theSettings.game * 10 + theSettings.secondaryDevice + (theSettings.showCustomIcons && pictures.count(name) ? 1000000 : 0);
}
void getGameInfo(bool, const char *name, int num, bool, bool) {
	++cardUse; isValid[num] = shut != name;
	romVersion[num] = 0; a7mbk6[num] = isValid[num] ? truth(name) : -7; bnriconTile[num].titles[0][0] = 7; cachedTitle[num] = (char16_t *)bnriconTile[num].titles[0]; infoFound[num] = true;
}
void slotKeep(int s, SlotRecord &to) { to.banner = bnriconTile[s]; to.a7mbk6 = a7mbk6[s]; to.isHomebrew = false; to.headerCRC = u16(a7mbk6[s]); memcpy(to.gameTid, "ABCE", 5); }
void slotGive(const SlotRecord &from, int s) { bnriconTile[s] = from.banner; a7mbk6[s] = from.a7mbk6; }

void list() {                                                    // the listing is built anew
	vector<DirEntry> now;
	for (const DirEntry &e : row) if (const auto f = card.find(e.name); f != card.end()) now.push_back({e.name, e.isDirectory, "", f->second.size, f->second.time});
	for (const auto &f : card) { bool there = false; for (const DirEntry &e : now) there |= e.name == f.first; if (!there) now.push_back({f.first, f.first[0] == 'd', "", f.second.size, f.second.time}); }
	row = now;
}
int hits = 0, reads = 0, given = 0;
void fill() {
	for (int i = 0; i < 40; ++i) {
		navSlotReady[i] = false;
		const int at = PAGENUM * 40 + i;
		if (at >= (int)row.size()) continue;
		if (NavPageAhead::take(row, at, i)) { ++hits; ++given; assert((int)a7mbk6[i] == truth(row[at].name)); }
		else { ++reads; getGameInfo(false, row[at].name.c_str(), i, false, false); }
		navSlotReady[i] = true;
	}
}
int rest() { int steps = 0; for (;; ++steps) { const int was = cardUse; const bool used = NavPageAhead::step(row); assert(cardUse - was <= 1); if (!used) break; assert(steps < 200); } return steps; }
void turn(int way) { if (PAGENUM + way < 0 || (PAGENUM + way) * 40 >= (int)row.size()) return; NavPageAhead::leave(row, PAGENUM + way); PAGENUM += way; fill(); }
void wrote(const string &name) { NavPageAhead::noteChange(("sd:/roms/" + name).c_str()); }

int main() {
	mt19937 random(5);
	auto pick = [&](int n) { return int(random() % unsigned(n)); };
	auto fresh = [&](int folders = 0) {
		NavPageAhead::drop(); card.clear(); row.clear(); pictures.clear(); theSettings = {}; PAGENUM = 0;
		for (int i = 0; i < 170; ++i) { char n[24]; snprintf(n, sizeof(n), i < folders ? "d%03d" : "g%03d.nds", i); card[n] = {i + 1, 100, 200}; }   // all of one size and date
		list(); fill();
	};
	// At rest both neighbours are there, and the page left stands ready for the way back even without a rest.
	fresh(); rest(); hits = 0; turn(1); assert(hits == 5);
	assert(aheadAsked > 0);                                       // and which game stands first there has been asked
	hits = 0; turn(-1); assert(hits == 5);
	turn(1); rest(); hits = 0; turn(1); assert(hits == 5);
	hits = 0; turn(-1); assert(hits == 5);
	rest(); hits = 0; turn(-1); assert(hits == 5);
	assert(rest() > 0 || PAGENUM == 0); assert(rest() == 0);      // once done, it is done
	// Broken off in the middle of a tile by a jump to another page: it is read another time.
	for (int n = 1; n < 40; ++n) { fresh(); PAGENUM = 1; fill(); for (int k = n; k--;) NavPageAhead::step(row); PAGENUM = 4; fill(); rest(); PAGENUM = 1; fill(); rest(); hits = 0; turn(-1); assert(hits == 5); }
	// One at a time: rename, move, delete, a new order, a setting, a picture in icons/, the file's own save. Then both ways.
	for (int kind = 0; kind < 8; ++kind) for (int round = 0; round < 40; ++round) {
		fresh(); PAGENUM = 1 + pick(2); fill(); for (int n = pick(60); n--;) NavPageAhead::step(row);
		const int at = (PAGENUM + (pick(2) ? 1 : -1)) * 40 + pick(5);
		const string a = row[at].name, b = row[pick(row.size())].name;
		if (kind == 0) { swap(card[a], card[b]); wrote(a); wrote(b); }                        // two names change places, nothing else to see
		if (kind == 1) { card[a] = {900 + round, 100, 200}; wrote(a); }                       // another file of the same name moved in
		if (kind == 2) { card.erase(a); wrote(a); list(); }
		if (kind == 3) { const int other = pick(row.size()); if (other / 40 != PAGENUM) swap(row[at], row[other]); }   // only the order: nothing is written about the files
		if (kind == 4) ++theSettings.game;
		if (kind == 5) { pictures[a] = 1; NavPageAhead::noteChange("sd:/_nds/twilightmenu/icons/x.bin"); }
		if (kind == 6) { card[a].id = 700; NavPageAhead::noteChange("sd:/_nds/twilightmenu/gamesettings/x.ini"); }
		if (kind == 7) { theSettings.romfolder[0] = "sd:/other"; for (auto &f : card) f.second.id += 300; }
		if (pick(2)) for (int n = pick(60); n--;) NavPageAhead::step(row);
		const int home = PAGENUM; turn(1); if (PAGENUM != home) turn(-1); turn(-1);
	}
	// A file that did not open once, read ahead or at the turn: it is asked again, and its tile is its own.
	for (int ahead = 0; ahead < 2; ++ahead) {
		fresh(); shut = row[42].name;
		if (ahead) rest();
		turn(1); if (!ahead) turn(-1);
		if (ahead) assert((int)a7mbk6[2] == -7);
		shut.clear(); if (ahead) turn(-1);
		hits = 0; turn(1); assert(hits == 4 && (int)a7mbk6[2] == truth(row[42].name));
	}
	// Everything mixed, a key in the middle of any step.
	fresh(83);
	for (int n = 0; n < 60000; ++n) {
		const string a = row[pick(row.size())].name;
		switch (pick(24)) {
			case 0: case 1: case 2: turn(1); break;
			case 3: case 4: case 5: turn(-1); break;
			case 6: if (!pick(8)) { swap(row[pick(row.size())], row[pick(row.size())]); NavPageAhead::drop(); fill(); } break;
			case 7: if (!pick(8) && row.size() > 130) { card.erase(a); wrote(a); list(); PAGENUM = min<int>(PAGENUM, (row.size() - 1) / 40); fill(); } break;
			case 8: if (!pick(8)) { card["n" + to_string(n) + ".nds"] = {n % 9000, 100, 200}; wrote("n"); list(); fill(); } break;
			case 9: if (!pick(8)) { theSettings.game = pick(3); fill(); } break;
			case 10: if (!pick(6)) {                                 // whatever was broken off before, a rest makes both sides whole
				rest(); const int from = PAGENUM, way = pick(2) ? 1 : -1; hits = 0; turn(way);
				int games = 0; for (int k = PAGENUM * 40; k < min(PAGENUM * 40 + 5, (int)row.size()); ++k) games += !row[k].isDirectory;
				if (PAGENUM != from) assert(hits == games);
			} break;
			default: NavPageAhead::step(row);
		}
	}
	// The menu's own writes change no tile; everything else might.
	fresh(); rest(); NavPageAhead::noteChange("sd:/_nds/twilightmenu/settings.ini"); NavPageAhead::noteChange("sd:/twlmenu++.log"); hits = 0; turn(1); assert(hits == 5);
	rest(); NavPageAhead::noteChange(nullptr); hits = 0; turn(1); assert(hits == 0);
	// The folder the row rests on: its first tiles are there when it opens, whatever was written, set or listed between; and only there.
	knowNames = true;
	auto inside = [&](bool on) { theSettings.romfolder[0] = on ? "sd:/roms/New/" : "sd:/roms"; NavPageAhead::drop(); PAGENUM = 0; };
	auto opens = [&] { inside(true); hits = 0; fill(); const int got = hits; inside(false); return got; };
	for (int round = 0; round < 400; ++round) {
		fresh(); inside(false); NavPageAhead::rests();
		if (round % 3 == 0) pictures["g003.nds"] = 1;
		if (round % 5 == 0) shut = "g004.nds";
		const int at = round % 2 ? 2 : 0;
		NavPageAhead::within("sd:/roms/New", row, at, 0, 6);
		const int before = aheadAsked;
		if (round % 7) rest(); else for (int n = pick(6); n--;) NavPageAhead::step(row);
		assert(theSettings.romfolder[0] == "sd:/roms");
		shut.clear();
		const int whole = 5 - (round % 3 == 0) - (round % 5 == 0);              // six shown, one of them the catalogue's
		if (round % 7) assert(aheadAsked > before);
		const int what = round % 8;
		if (what == 1) { card["g002.nds"].id = 800; NavPageAhead::noteChange("sd:/roms/new/g002.nds"); }
		if (what == 2) { theSettings.game = 2; }
		if (what == 3) { swap(row[0], row[5]); }
		if (what == 4) { card["g000.nds"] = {801, 101, 200}; list(); }
		if (what == 5) { NavPageAhead::rests(); }
		if (what == 6) { inside(false); hits = 0; for (int i = 0; i < 6; ++i) if (NavPageAhead::take(row, i, i)) assert((int)a7mbk6[i] == truth(row[i].name)); }
		const int got = opens();
		if (round % 7 && (what == 0 || what == 6 || what == 7)) { assert(got == whole); assert(opens() == whole); }
		if (what == 1 || what == 2 || what == 5) assert(got == 0);
		if (round % 7 && what == 1) { NavPageAhead::within("sd:/roms/New", row, at, 0, 6); rest(); assert(opens() == 5 - (round % 3 == 0)); }
	}
	// Too little memory for it: read as ever, and the page's own go on.
	fresh(); inside(false); NavPageAhead::rests(); heapNow = 500 << 10; NavPageAhead::within("sd:/roms/New", row, 0, 0, 6); rest(); assert(opens() == 0); heapNow = 4u << 20;
	knowNames = false; NavPageAhead::rests(); fresh();
	// Memory became short: at the next listing the room is given back, and every page is read as ever.
	heapNow = 100 << 10; NavPageAhead::drop(); fill(); rest(); hits = 0; const int from = PAGENUM; turn(PAGENUM ? -1 : 1); assert(PAGENUM != from && hits == 0);
	heapNow = 4u << 20; rest(); hits = 0; turn(PAGENUM ? -1 : 1); assert(hits == 0);
	printf("PASS tiles beside the page: %d given from memory, %d read\n", given, reads);
}

// Which game a slot's file really is, for everything kept by ID. The rule and its reasons: include/navGameIdentity.h.
#include "navGameIdentity.h"
#include "navBeside.h"
#include "navArtwork.h"
#include "navFacts.h"
#include "navGameKey.h"
#include "navKeptNames.h"
#include "ownBox.h"
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include "common/inifile.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "gamePreview.h"
#include "iconTitle.h"
#include "navPageAheadRule.h"
#include "navKeptNames.h"
#include "navTrace.h"   // navTicks
#include "ndsheaderbanner.h"

using namespace NavGameIdentity;
unsigned navPageNow();   // fileBrowse.cpp: another number for each page that is listed
extern bool navSlotReady[40];

namespace {
List list;
bool listRead = false;
size_t listed = 0;                                                           // of the list, what copies.txt says; the rest was found out here
struct Known { char id[4]; u16 sum; u8 kind; bool set; Is is; u8 asked, own, version, english; signed char cover; };   // a bit for each Kept: asked, own; version (asked), english; cover beside it: 0 not asked
Known known[40], *last = known;                                              // a slot's answer, kept until something it rests on changes (navGameForget, navGameNoteChange)
u32 besides[16];                                                              // covers beside a game, the last few asked for: the path's mark; its lowest bit: there
#ifdef HOME_GUEST
constexpr unsigned SaidMost = 8;
#else
constexpr unsigned SaidMost = 96;                                             // a whole page (navGameNamesAhead), and what is looked at beside it
#endif
struct Said { char id[4]; bool second, set; std::string title; } said[SaidMost];     // what the card has on record under an ID, the last few asked for
unsigned saidNext = 0;
bool guessed = false;                                                        // the last answer (navGameGuessed)

std::string facts(const std::string &name) {
	return std::string(ms().secondaryDevice ? "fat:" : "sd:") + "/_nds/TWiLightMenu/gameinfo/" + name;
}
void readList() {
	listRead = true;
	FILE *f = fopen(facts("copies.txt").c_str(), "rb");
	if (!f) return;
	char line[160];
	while (fgets(line, sizeof(line), f)) list.line(line);
	fclose(f);
	listed = list.size();
}
// Two files to ask, and a page that is still being read asks about the same game after every tile.
const Said *recorded(const char *id) {
	for (const Said &s : said) if (s.set && !memcmp(s.id, id, 4) && s.second == ms().secondaryDevice) return &s;
	return nullptr;
}
// The facts file stays open: in a folder of many files its opening alone took three refreshes, for every game anew.
FILE *pack = nullptr;
bool packOfSecond = false;
void packShut() { if (pack) fclose(pack); pack = nullptr; }
const std::string &recordOf(const char *id) {
	if (const Said *s = recorded(id)) return s->title;
	const std::string bare(id, 4);
	CIniFile info(facts(bare + ".ini"));
	Said &s = said[saidNext++ % SaidMost];
	s.title = info.GetString("GAME", "TITLE", "");
	if (s.title.empty()) { NavFacts::Record known; if (navFactsAsk(bare, "", known)) s.title = known.field[NavFacts::Title]; }
	memcpy(s.id, id, 4); s.second = ms().secondaryDevice; s.set = true;
	return s.title;
}
// 0: it has no icon, or cannot be read.
u16 iconOf(const std::string &path) {
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return 0;
	u32 at = 0;
	u8 icon[IconBytes];
	const bool read = !fseek(f, 0x68, SEEK_SET) && fread(&at, 4, 1, f) == 1 && at && !fseek(f, at + 0x20, SEEK_SET) && fread(icon, 1, sizeof(icon), f) == sizeof(icon);
	fclose(f);
	return read ? iconSum(icon) : 0;
}
// Not listed: a file added since the list was made, or a card without one. A few small reads, when something is about to
// be looked up by ID, so never while the row is moving.
Is judge(const char *id, u16 sum, const std::string &title, int slot, const std::string &path) {
	const std::string record = recordOf(id);
	const auto twin = [&](int i) { return i != slot && !bnrRomType[i] && !isHomebrew[i] && !memcmp(gameTid[i], id, 4) && headerCRC[i] != sum && !navSlotFile(i).empty(); };
	if (namesAnother(id, record, title)) {
		u16 original = list.icon(id);
		for (int i = 0; !original && i < 40; ++i) if (twin(i) && !namesAnother(id, record, navFileOpsTitle(i))) original = iconOf(navSlotPath(i));
		return borrowed(record, title, original ? iconOf(path) : 0, original);
	}
	// Two files here with one ID and no word on which is which: the one whose file name says more than the game's name.
	const auto game = words(record.empty() ? title : record);
	const int own = foreign(words(plainName(path.substr(path.rfind('/') + 1))), game);
	for (int i = 0; own && i < 40; ++i) if (twin(i) && foreign(words(plainName(navSlotFile(i))), game) < own) return Is::Copy;
	return Is::Own;
}
// The originals judged lately. The list keeps copies only, so an original was judged again, some sixty sectors, each time
// the selection came back to it. What it was judged by is in the mark: the card, the file, its title, and the page's other files with its ID and theirs.
u32 owns[16];
unsigned ownNext = 0;
u32 ownMark(const char *id, u16 sum, const std::string &title, int slot, const std::string &path) {
	u32 h = 2166136261u;
	const auto add = [&](const void *p, size_t n) { for (const u8 *b = (const u8 *)p; n--; ) h = (h ^ *b++) * 16777619u; };
	const u8 card = ms().secondaryDevice;   // each card has its own word on what a game is called
	add(&card, 1); add(id, 4); add(&sum, sizeof(sum)); add(path.data(), path.size()); add(title.data(), title.size());
	for (int i = 0; i < 40; ++i) if (i != slot && !bnrRomType[i] && !isHomebrew[i] && !memcmp(gameTid[i], id, 4)) {
		const std::string file = navSlotFile(i) + '\n' + navFileOpsTitle(i);
		add(&i, sizeof(i)); add(&headerCRC[i], sizeof(headerCRC[i])); add(file.data(), file.size());
	}
	return h | 1;   // 0: nothing there
}
// Is something of this kind kept under "ID-sum"?
__attribute__((optimize("Os"))) bool keptApart(const char *apart, Kept what) {      // (it waits for the card, not for its own code)
	const std::string twl = "/_nds/TWiLightMenu/", key = apart, bucket = std::string(1, gamePreviewBucket(apart)) + "/" + key;
	const std::string menu = std::string(ms().secondaryDevice ? "fat:" : "sd:") + twl, running = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + twl;
	const auto there = [](const std::string &path) { return access(path.c_str(), F_OK) == 0; };
	switch (what) {
		case Kept::Case: return there(menu + "caseart/" + key + ".bin");
		case Kept::Inside: return there(menu + "caseinside/" + key + ".bin");
		case Kept::Cover: return there(running + "boxart/" + key + ".png");
		case Kept::Text: return there(menu + "gameinfo/" + key + ".ini");
		case Kept::Clip: return there(running + "preview/" + bucket);
		case Kept::Sound: return there(running + "gamesfx/" + bucket + ".wav") || there(running + "gamesfx/" + bucket + ".raw");
	}
	return false;
}
// The cover beside a game is its box: no case made from the original's scans goes over it. Asked in every frame of
// Details and at each step of the row, so the card only once for a path as long as the page is the same.
// ask: false: -1 where only the card could say.
int coverIsBeside(const std::string &path, bool ask = true) {
	static unsigned nextOne, page;
	if (path.empty()) return 0;
	if (page != navPageNow()) { page = navPageNow(); memset(besides, 0, sizeof(besides)); }
	u32 mark = 2166136261u;
	for (const char c : path) mark = (mark ^ (u8)c) * 16777619u;
	mark |= 1;
	for (const u32 a : besides) if ((a | 1) == mark && a) return a & 1;
	if (!ask) return -1;
	const bool there = access(path.c_str(), F_OK) == 0;
	besides[nextOne++ % 16] = there ? mark : mark & ~1u;
	return there;
}
// Is that file there? What the menu knows by heart costs nothing. -1: only the card could say, and it is not to be asked.
int lies(const char *key, Kept what, bool ask) {
	const bool cover = what == Kept::Cover;
	char path[96];
	keptPath(path, sizeof(path), (cover ? sys().isRunFromSD() : !ms().secondaryDevice) ? "sd" : "fat", cover ? "boxart" : what == Kept::Case ? "caseart" : "caseinside", key, cover ? ".png" : ".bin");
	const int said = NavKeptNames::says(path);
	return said && ask ? access(path, F_OK) == 0 : said;
}
// In English? If that is wished and there is such a file, and also if there is nothing else (navArtwork.h). -1 as above.
int englishOf(const char (&key)[KeySize], Kept what, bool original, bool ask) {
	char english[KeySize]; memcpy(english, key, KeySize); inEnglish(english);
	const int there = lies(english, what, ask);
	return there > 0 && original ? lies(key, what, ask) == 0 : there;
}
constexpr bool drawnTwice(Kept what) { return what == Kept::Case || what == Kept::Inside || what == Kept::Cover; }
// What the slot's game is, into `last`. mayGuess: if only the card can say and the row moves, it is what it says it is, for now.
void know(int slot, bool mayGuess = false) {
	const char *id = gameTid[slot];
	const u8 kind = bnrRomType[slot] ? 2 + bnrRomType[slot] : isHomebrew[slot];
	const u16 sum = headerCRC[slot];
	last = &known[slot]; guessed = false;
	if (last->set && !memcmp(last->id, id, 4) && last->kind == kind && (kind || last->sum == sum)) return;
	Is is = Is::Unknown;
	if (!kind && idUsable(id)) {
		if (!listRead) readList();
		is = list.find(id, sum);
		if (is == Is::Unknown) {
			const std::string path = navSlotPath(slot), title = navFileOpsTitle(slot);
			const u32 mark = ownMark(id, sum, title, slot, path);
			for (const u32 o : owns) if (o == mark) is = Is::Own;
			if (const Said *const record = recorded(id); is == Is::Unknown && mayGuess && (!record || namesAnother(id, record->title, title)) && navRowMoves()) { guessed = true; is = Is::Own; }   // (names another: then icons are read)
			if (is == Is::Unknown) {
				is = judge(id, sum, title, slot, path);
				if (is != Is::Own) list.set(id, sum, is);
				else owns[ownNext++ % 16] = mark;
			}
		}
	}
	memcpy(last->id, id, 4); last->sum = sum; last->kind = kind; last->is = is; last->asked = last->own = last->version = last->english = 0; last->cover = 0;
	last->set = navSlotReady[slot] && !guessed;     // half read or guessed: said, not kept
}
}

bool navGameAhead(const char *id, u16 sum) {
	if (!idUsable(id) || recorded(id)) return false;
	const bool asked = !listRead;
	if (asked) readList();
	if (list.find(id, sum) != Is::Unknown) return asked;
	recordOf(id);
	return true;
}
bool navGameNamesAhead(int from, int way, int reach, u32 us) {
	if (!listRead) { readList(); return true; }
	if (NavKeptNames::readDetails()) return true;          // which games have a file of their own there: else each look for one goes through the whole folder
	const bool moves = navRowMoves();
#ifdef HOME_GUEST
	if (moves) return false;                               // (it keeps a few answers of the card's only: what is asked on the way would be asked again and again)
#endif
	u64 done = 0;
	const auto asks = [&](int slot) {
		if (slot < 0 || slot >= 40 || done >> slot & 1 || !navSlotReady[slot] || bnrRomType[slot] || isHomebrew[slot]) return false;
		const Known &k = known[slot];                      // first what costs nothing: a page that is all known is gone over in every pass (it took 11 ms)
		if (k.set && !memcmp(k.id, gameTid[slot], 4) && !k.kind && k.sum == headerCRC[slot] && (k.cover || moves)) return false;
		return idUsable(gameTid[slot]) && (!moves || !recorded(gameTid[slot])) && !navSlotFile(slot).empty();
	};
	const auto next = [&] { for (int k = 0; k <= reach; ++k) { if (asks(from + k * way)) return from + k * way; if (asks(from - k * way)) return from - k * way; } return -1; };
	int slot = next();
	if (slot < 0) return false;
	const u32 since = navTicks();
	do {
		if (list.find(gameTid[slot], headerCRC[slot]) == Is::Unknown) recordOf(gameTid[slot]);
		navGameKey(slot, Kept::Case);
		done |= 1ull << slot;
	} while ((slot = next()) >= 0 && navTicksToUs(navTicks() - since) < us);
	return true;
}
void navGameForget() { for (Known &k : known) k.set = false; }
void navGameNoteChange(const char *path) {
	if (!navGameMinds(path)) return;
	navGameForget(); memset(besides, 0, sizeof(besides)); memset(owns, 0, sizeof(owns)); list.cut(listed);   // (an original was judged by what the card had on record)
	for (Said &s : said) s.set = false;
	if (navGameListWritten(path)) {
		list = {}; listRead = false; listed = 0;
		packShut();
	}
}

const char *navGameKey(int slot, Kept what) {
	static char out[KeySize];
	out[0] = 0;
	if (slot < 0 || slot >= 40) { guessed = false; return out; }
	know(slot, what == Kept::Case);
	// Another console's game: its code means nothing among DS games, whatever it spells.
	if (last->kind > 1) { key(out, last->id, last->kind, false, Is::Other); return out; }
	const u8 bit = 1 << (int)what;
	if (last->is == Is::Copy && !(last->asked & bit) && what == Kept::Case && navRowMoves()) guessed = true;   // whether a changed copy has a case of its own is on the card, too
	else if (last->is == Is::Copy && !(last->asked & bit)) {
		key(out, last->id, last->sum, false, last->is, true);
		last->asked |= bit;
		if (keptApart(out, what)) last->own |= bit;
	}
	if (what == Kept::Case && !last->cover) {
		const int beside = coverIsBeside(navSlotBeside(slot, NavBeside::Cover), !navRowMoves());
		if (beside < 0) guessed = true;
		else last->cover = beside ? 1 : -1;
	}
	const bool apart = (last->own & bit) || (what == Kept::Case && last->cover > 0);
	key(out, last->id, last->sum, last->kind, last->is, apart);
	if (!out[0] || !drawnTwice(what)) return out;
	int english = last->version & bit ? (last->english & bit) != 0 : -1;
	if (english < 0) {
		const bool moves = navRowMoves();
		english = englishOf(out, what, NavArtwork::original(last->id, last->sum), !moves);
		if (english < 0) guessed = true;
		else if (!moves && !guessed) { last->version |= bit; if (english) last->english |= bit; }
	}
	if (english > 0) inEnglish(out);
	return out;
}

bool NavArtwork::both(int slot) {
	if (slot < 0 || slot >= 40 || bnrRomType[slot]) return false;
	if (isHomebrew[slot]) return OwnBox::twice(navSlotPath(slot));
	for (const Kept what : {Kept::Case, Kept::Inside, Kept::Cover}) {
		char plain[KeySize], english[KeySize];
		snprintf(plain, sizeof(plain), "%s", keptId(navGameKey(slot, what))); memcpy(english, plain, KeySize); inEnglish(english);
		if (plain[0] && lies(english, what, true) > 0 && lies(plain, what, true) > 0) return true;
	}
	return false;
}

bool navGameGuessed() { return guessed; }

bool navGameWithoutArt(int slot, const char *key) {
	const std::string file = navSlotFile(slot);
	return *key && !file.empty() && file.size() < 60 && navSlotBeside(slot, NavBeside::Cover).empty() && !lies(key, Kept::Case, false) && !lies(key, Kept::Cover, false) && !lies(file.c_str(), Kept::Cover, false);
}

bool navCoverMayBeEnglish(int slot) {
	if (slot < 0 || slot >= 40 || bnrRomType[slot] || isHomebrew[slot] || !idUsable(gameTid[slot]) || NavArtwork::original(gameTid[slot], headerCRC[slot])) return false;
	for (const bool apart : {false, true}) {
		char name[KeySize];
		key(name, gameTid[slot], headerCRC[slot], false, Is::Own, apart); inEnglish(name);
		if (lies(name, Kept::Cover, false)) return true;
	}
	return false;
}

bool navGameChanged(int slot) {
	if (slot < 0 || slot >= 40) return false;
	know(slot);
	return last->is == Is::Copy;
}

void navGameKeyOf(const std::string &path, const std::string &title, char *box, char *inside) {
	box[0] = inside[0] = 0;
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return;
	char id[4] = {};
	u32 at[4] = {}, sig[4] = {};   // where the program lies: file, start, memory; "BIG" starts 0x800 into main memory (iconTitle.cpp)
	u16 sum = 0;
	const bool read = !fseek(f, 12, SEEK_SET) && fread(id, 1, 4, f) == 4 && !fseek(f, 0x20, SEEK_SET) && fread(at, 4, 3, f) == 3
	                  && !fseek(f, 0x15E, SEEK_SET) && fread(&sum, 2, 1, f) == 1
	                  && !fseek(f, at[0] + (memcmp(id, "BIG", 3) ? at[1] - at[2] : 0x800 - (at[2] & 0xFFFFFF)), SEEK_SET) && fread(sig, 4, 4, f) == 4;
	fclose(f);
	if (!read || !idUsable(id) || !commercial(sig, id)) return;
	if (!listRead) readList();
	Is is = list.find(id, sum);
	if (is == Is::Unknown) is = judge(id, sum, title, -1, path);
	for (const Kept what : {Kept::Case, Kept::Inside}) {
		char out[KeySize];
		key(out, id, sum, false, is, true);
		const bool apart = (is == Is::Copy && keptApart(out, what)) || (what == Kept::Case && coverIsBeside(NavBeside::file(path, NavBeside::Cover)));
		key(out, id, sum, false, is, apart);
		if (out[0] && englishOf(out, what, NavArtwork::original(id, sum), true) > 0) inEnglish(out);
		memcpy(what == Kept::Case ? box : inside, out, sizeof(out));
	}
}

bool navFactsAsk(const std::string &id, const std::string &title, NavFacts::Record &out) {
	if (pack && packOfSecond != ms().secondaryDevice) packShut();
	if (!pack) { pack = fopen(facts("library.pack").c_str(), "rb"); packOfSecond = ms().secondaryDevice; }
	FILE *const file = pack;
	if (!file) return false;
	fseek(file, 0, SEEK_END);
	const u32 size = ftell(file);
	const auto read = [file](u32 at, u8 *to, u32 bytes) { return fseek(file, at, SEEK_SET) == 0 && fread(to, 1, bytes, file) == bytes; };
	const bool found = (id.size() == 4 && NavFacts::find(read, size, NavFacts::idKey(id.c_str()), false, out))
	                   || (!title.empty() && NavFacts::find(read, size, NavFacts::titleKey(title), true, out));
	return found;
}

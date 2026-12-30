// Which game each slot is, kept (navGameIdentity.cpp): on a card without a list, going to and fro in a row asks the card nothing, and
// after every rename, move, delete, new order and changed setting the answer is the one a menu just started would give.
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include "stubs.h"
#include "navArtwork.h"
#include "navGameIdentity.h"
#include "navGameKey.h"
#include "navKeptNames.h"
#include "ownBox.h"
#include "navBeside.h"
#include "navFacts.h"
using namespace std;
namespace fs = std::filesystem;
char gameTid[41][5]; u16 headerCRC[41]; int bnrRomType[41]; bool isHomebrew[41], navSlotReady[40]; unsigned navPageNow() { return 1; }   // the page stays: only what is heard may clear a cover's answer
Settings theSettings; System theSystem; Settings &ms() { return theSettings; } System &sys() { return theSystem; }
int asked = 0, records = 0; string root;
bool moves = false; bool navRowMoves() { return moves; }
#undef fopen
#undef access
FILE *playedOpen(const char *path, const char *mode) { ++asked; return fopen((root + (path + 3)).c_str(), mode); }
int detailsPieces = 0; bool NavKeptNames::readDetails() { return detailsPieces > 0 && detailsPieces--; }
u32 clockTicks = 0; u32 navTicks() { return clockTicks += 1000; } u32 navTicksToUs(u32 t) { return t; }
int playedAccess(const char *path, int) { ++asked; return fs::exists(root + (path + 3)) ? 0 : -1; }
char gamePreviewBucket(const char *s) { return *s; }
bool knows = true; int NavKeptNames::says(const char *path) { return !knows ? -1 : fs::exists(root + (path + 3)); }      // the names in the menu's folders, by heart or not yet
bool allAsMade = false; string originalOf; bool NavArtwork::original(const char *id, u16) { return allAsMade || (id && string(id, 4) == originalOf); } bool OwnBox::twice(const string &path) { return path.find("Twice") != string::npos; }
string CIniFile::GetString(const char *, const char *key, const char *none) { ifstream f(root + (path.c_str() + 3)); ++asked; ++records; string l; while (getline(f, l)) if (l.rfind(string(key) + " = ", 0) == 0) return l.substr(strlen(key) + 3); return none; }

struct Game { string file, id, title[2]; u16 sum; int icon; };
vector<Game> folder;             // the card, in the row's order
vector<Game> page;               // what the slots were read as
string titleOf(int i) { return i < (int)page.size() ? page[i].title[theSettings.game] : ""; }
string navFileOpsTitle(int i) { return titleOf(i); }
string navSlotFile(int i) { return i >= 0 && i < (int)page.size() && navSlotReady[i] ? page[i].file : ""; }
string navSlotPath(int i) { return "sd:/roms/" + navSlotFile(i); }
string navSlotBeside(int i, uint8_t kind) { const string f = navSlotFile(i); return f.empty() ? f : NavBeside::file("sd:/roms/" + f, kind); }
void put(const string &path, const string &text) { fs::create_directories(fs::path(root + path).parent_path()); ofstream(root + path, ios::binary) << text; }
void lay(const Game &g) { string r(0x400, 0); r[0x68] = 0; r[0x69] = 1; for (int i = 0; i < 0x220; ++i) r[0x120 + i] = char(g.icon + i); put("/roms/" + g.file, r); }
void heard(const string &path) { string p = "sd:" + path; for (char &c : p) c = tolower(c); navGameNoteChange(p.c_str()); }
void read() {                    // the page's slots anew, as getFileInfo() and the streaming do it
	navGameForget(); page = folder;
	fill(begin(navSlotReady), end(navSlotReady), false);
	for (int i = 0; i < (int)page.size(); ++i) { strcpy(gameTid[i], page[i].id.c_str()); headerCRC[i] = page[i].sum; bnrRomType[i] = 0; isHomebrew[i] = false; navGameForget(); navSlotReady[i] = true; }
}
string all() { string out; for (int i = 0; i < (int)page.size(); ++i) for (int k = 0; k < 6; ++k) out += string(navGameKey(i, Kept(k))) + ' '; return out; }
string fresh() { navGameNoteChange(nullptr); return all(); }     // as if just started
#define SAME do { const string kept = all(); assert(kept == fresh()); } while (0)

int main() {
	root = (fs::temp_directory_path() / ("kept-" + to_string(getpid()))).string();
	auto info = [&](const string &id, const string &title) { put("/_nds/TWiLightMenu/gameinfo/" + id + ".ini", "[GAME]\nTITLE = " + title + "\n"); };
	mt19937 random(3);
	auto start = [&] {
		fs::remove_all(root); folder.clear(); theSettings = {}; navGameNoteChange(nullptr);
		info("CPUE", "Sample: Silver Version"); info("A2DE", "New Super Mario Bros."); info("ACBE", "Castlevania: Portrait of Ruin");
		folder = {{"Sample - Silver Version (USA).nds", "CPUE", {"Sample Silver Version", "Sample Silver"}, 0x1111, 1},
			{"Sample Renegade Silver v1.3.nds", "CPUE", {"Sample Silver Version", "Sample Silver"}, 0x2222, 1},
			{"New Super Mario Bros. (USA).nds", "A2DE", {"New Super Mario Bros.", "New Super Mario Bros."}, 0x3333, 2},
			{"Castlevania (USA).nds", "ACBE", {"Castlevania: Portrait of Ruin", "Castlevania Rondo of Ruin"}, 0x4444, 3},
			{"Other.nds", "AAAE", {"Other", "Other"}, 0x5555, 4}, {"Newer Mario.nds", "A2DE", {"Newer Super Mario Bros. DS", "Newer Super Mario Bros. DS"}, 0x6666, 5}};
		for (const Game &g : folder) lay(g);
		read();
	};
	start(); all(); asked = 0;
	const string row = all(); assert(asked == 0); (void)row;                        // to and fro: nothing
	for (int n = 0; n < 200; ++n) navGameKey(random() % page.size(), Kept(random() % 6));
	assert(asked == 0);
	// A page still being read: every tile that comes in may change who is a copy, and the card is not asked again for that.
	start(); all(); records = 0; read(); all(); assert(!records);
	// The games a page key lands on: asked ahead of time, nothing is left to ask when they stand there.
	start(); page.clear(); assert(navGameAhead("AAAE", 0x5555) && !navGameAhead("AAAE", 0x5555) && !navGameAhead("####", 1));
	{ asked = 0; strcpy(gameTid[0], "AAAE"); headerCRC[0] = 0x5555; page = {folder[4]}; navGameForget(); navGameKey(0, Kept::Clip); assert(asked == 0); }
	// What the card has on record is written anew.
	start(); { all(); put("/_nds/TWiLightMenu/caseart/A2DE-3333.bin", "x"); info("A2DE", "Something Else"); heard("/_nds/TWiLightMenu/gameinfo/A2DE.ini"); assert(all().find("A2DE-3333") != string::npos); SAME; }
	// The other card has its own.
	start(); { all(); theSettings.secondaryDevice = true; navGameForget(); records = 0; all(); assert(records); }
	start(); const string before = all(); assert(before.find("CPUE-") == string::npos);  // the changed copy has nothing of its own yet

	// Something of its own is laid down for the changed copy.
	put("/_nds/TWiLightMenu/caseart/CPUE-2222.bin", "x"); heard("/_nds/TWiLightMenu/caseart/CPUE-2222.bin");
	assert(all() != before); SAME;
	// Rename: the changed copy takes the plain name and the original the longer one; which is which turns round.
	start(); all(); swap(folder[0].file, folder[1].file); lay(folder[0]); lay(folder[1]);
	put("/_nds/TWiLightMenu/caseart/CPUE-1111.bin", "x"); put("/_nds/TWiLightMenu/caseart/CPUE-2222.bin", "x");
	{ const string was = all(); heard("/roms/" + folder[0].file); read(); assert(all() != was); SAME; }
	// Moved away or deleted: without its original beside it the copy is nobody's copy.
	for (const bool moved : {false, true}) {
		start(); put("/_nds/TWiLightMenu/caseart/CPUE-2222.bin", "x"); heard("/_nds/TWiLightMenu/caseart/x.bin");
		assert(all().find("CPUE-2222") != string::npos);
		const string f = folder[0].file;
		if (moved) { fs::create_directories(root + "/roms/New"); fs::rename(root + "/roms/" + f, root + "/roms/New/" + f); heard("/roms/New/" + f); } else fs::remove(root + "/roms/" + f);
		heard("/roms/" + f); folder.erase(folder.begin()); read();
		assert(all().find("CPUE-2222") == string::npos); SAME;
	}
	// A new order: the slots change places, nothing is written about the games.
	start(); all(); reverse(folder.begin(), folder.end()); navGameForget(); page = folder;
	for (int i = 0; i < (int)page.size(); ++i) { strcpy(gameTid[i], page[i].id.c_str()); headerCRC[i] = page[i].sum; }
	SAME;
	// A setting: the titles in another language, the page read anew.
	start(); put("/_nds/TWiLightMenu/caseart/ACBE-4444.bin", "x"); { const string was = all(); theSettings.game = 1; read(); assert(all() != was); SAME; }
	// A cover put beside a game.
	start(); { const string was = all(); put("/roms/Other.menu.png", "x"); heard("/roms/Other.menu.png"); assert(all() != was); SAME; }
	// The list of who is who comes to the card.
	start(); { all(); put("/_nds/TWiLightMenu/gameinfo/copies.txt", "AAAE 5555 other\n"); heard("/_nds/TWiLightMenu/gameinfo/copies.txt"); assert(all().find("AAAE-5555") != string::npos); SAME; }
	// The menu's own writes cost no question.
	start(); all(); asked = 0; heard("/_nds/TWiLightMenu/settings.ini"); heard("/_nds/TWiLightMenu/preview.log"); all(); assert(asked == 0);
	// Asked about while a page is still being read, an answer is not kept.
	start(); put("/roms/Other.menu.png", "x"); heard("/roms/Other.menu.png");
	navSlotReady[4] = false; navGameKey(4, Kept::Case); navSlotReady[4] = true; assert(all().find("AAAE-5555") != string::npos); SAME;
	// While the row moves the card is asked nothing for the case: a game at its word, and told so; right as soon as it rests, and nothing of the guess is kept.
	start(); put("/_nds/TWiLightMenu/caseart/CPUE-2222.bin", "x"); heard("/_nds/TWiLightMenu/caseart/CPUE-2222.bin"); navGameKey(4, Kept::Case); asked = 0; moves = true;
	assert(!strcmp(navGameKey(1, Kept::Case), "CPUE") && navGameGuessed() && !asked);
	assert(!strcmp(navGameKey(4, Kept::Case), "AAAE") && !navGameGuessed() && !asked);      // known already: no guess
	navGameForget(); asked = 0; assert(!strcmp(navGameKey(4, Kept::Case), "AAAE") && !navGameGuessed() && !asked);   // a slot was filled: what the card said of this one still stands
	navGameKey(1, Kept::Text); assert(asked && !navGameGuessed());                             // everything else is asked as ever
	// The whole page's names ahead: the answers are those of asking one by one, and a row that moves then asks nothing and guesses nothing, but
	// for a file that names another game than its record: its icon would have to be read.
	const auto ahead = [&](int from, int way, int reach, u32 us) { int n = 0; while (navGameNamesAhead(from, way, reach, us)) assert(++n < 60); return n; };
	const auto cases = [&] { string out; for (int i = 0; i < (int)page.size(); ++i) { out += string(navGameKey(i, Kept::Case)) + ' '; } return out; };
	for (const u32 us : {1u, 100000u}) for (const int from : {0, 3, 5}) for (const int way : {1, -1}) {
		moves = false; start(); put("/_nds/TWiLightMenu/caseart/CPUE-2222.bin", "x"); put("/_nds/TWiLightMenu/caseart/A2DE-6666.bin", "x"); fresh(); const string right = cases();
		navGameNoteChange(nullptr); assert(ahead(from, way, 39, us)); asked = 0; assert(cases() == right && !asked); assert(!navGameNamesAhead(from, way, 39, us) && !asked); SAME;
		navGameNoteChange(nullptr); ahead(from, way, 39, us); asked = 0; moves = true; assert(cases() == right && !navGameGuessed() && !asked);
		// asked for while the row moves: the records only; nothing is judged that needs an icon or a look for a case of its own
		moves = false; navGameNoteChange(nullptr); moves = true; ahead(from, way, 39, us); asked = records = 0; navGameKey(0, Kept::Case); navGameKey(4, Kept::Case); assert(!asked && !records);   // (a guess still: whether a cover lies beside the game is on the card)
		navGameKey(5, Kept::Case); assert(navGameGuessed() && !asked); moves = false; navGameKey(0, Kept::Case); navGameKey(4, Kept::Case); assert(!records); assert(cases() == right); SAME;
	}
	// The folder of details is known before the first name is asked for.
	start(); navGameNoteChange(nullptr); detailsPieces = 3; navGameNamesAhead(0, 1, 39, 1); records = 0; assert(navGameNamesAhead(0, 1, 39, 1) && navGameNamesAhead(0, 1, 39, 1) && navGameNamesAhead(0, 1, 39, 1) && !records); assert(navGameNamesAhead(0, 1, 39, 1) && records == 1);
	// Only as far as asked; and a file of words that comes later is seen.
	start(); navGameNoteChange(nullptr); ahead(0, 1, 1, 100000); records = 0; navGameKey(1, Kept::Case); assert(!records); navGameKey(3, Kept::Case); assert(records);
	start(); navGameNoteChange(nullptr); ahead(0, 1, 39, 100000); info("AAAE", "Something Else"); heard("/_nds/TWiLightMenu/gameinfo/AAAE.ini"); ahead(0, 1, 39, 100000); assert(string(navGameKey(4, Kept::Case)) == "AAAE-5555"); SAME;
	start(); navGameForget(); fill(begin(navSlotReady), end(navSlotReady), false); ahead(0, 1, 39, 100000); assert(!navGameNamesAhead(0, 1, 39, 1)); read();
	// Known to be a changed copy, and only the card could say whether it has a case of its own: not asked at a step either.
	moves = false; put("/_nds/TWiLightMenu/caseart/CPUE-2222.bin", "x"); all(); navGameForget(); asked = 0; moves = true; assert(!strcmp(navGameKey(1, Kept::Case), "CPUE") && navGameGuessed() && !asked);
	navGameNoteChange(nullptr); navGameKey(1, Kept::Case); moves = false;
	assert(!strcmp(navGameKey(1, Kept::Case), "CPUE-2222") && !navGameGuessed()); SAME;
	// Artwork that is there twice: the key says "en/" where the English one is meant. Box, inside and flat cover each by itself, words and clips never.
	const string art = "/_nds/TWiLightMenu/", en = art + "en/";
	const auto key = [](int slot, Kept what) { return string(navGameKey(slot, what)); };
	start(); for (const string &f : {art + "caseart/AAAE.bin", en + "caseart/AAAE.bin", art + "caseinside/AAAE.bin", en + "boxart/AAAE.png", en + "gameinfo/AAAE.ini"}) put(f, "x"); all(); heard("/_nds/TWiLightMenu/en/caseart/AAAE.bin");
	assert(key(4, Kept::Case) == "en/AAAE" && key(4, Kept::Inside) == "AAAE" && key(4, Kept::Cover) == "en/AAAE" && key(4, Kept::Text) == "AAAE" && key(4, Kept::Clip) == "AAAE" && key(0, Kept::Case) == "CPUE"); SAME;
	all(); asked = 0; all(); assert(!asked && NavArtwork::both(4) && !NavArtwork::both(0) && !NavArtwork::both(-1) && !NavArtwork::both(40));
	// As it was made, for this game or for all: but what is there only in English is shown all the same.
	for (const bool all4 : {false, true}) { allAsMade = all4; originalOf = all4 ? "" : "AAAE"; navGameForget(); assert(key(4, Kept::Case) == "AAAE" && key(4, Kept::Inside) == "AAAE" && key(4, Kept::Cover) == "en/AAAE"); }
	allAsMade = false; originalOf = "ACBE"; navGameForget(); assert(key(4, Kept::Case) == "en/AAAE"); originalOf = "";
	fs::remove(root + art + "caseart/AAAE.bin"); heard(art + "caseart/AAAE.bin"); assert(key(4, Kept::Case) == "en/AAAE" && !NavArtwork::both(4));
	// A changed copy with a box of its own has that in English or not at all; without one it goes with the original.
	put(en + "caseart/CPUE.bin", "x"); heard(en + "caseart/CPUE.bin"); assert(key(0, Kept::Case) == "en/CPUE" && key(1, Kept::Case) == "en/CPUE");
	put(en + "caseinside/CPUE.bin", "x"); heard(en + "caseinside/CPUE.bin"); assert(key(0, Kept::Inside) == "en/CPUE" && key(0, Kept::Text) == "CPUE" && key(0, Kept::Clip) == "CPUE" && key(0, Kept::Sound) == "CPUE");
	put(art + "caseart/CPUE-2222.bin", "x"); heard(art + "caseart/CPUE-2222.bin"); assert(key(0, Kept::Case) == "en/CPUE" && key(1, Kept::Case) == "CPUE-2222");
	put(en + "caseart/CPUE-2222.bin", "x"); heard(en + "caseart/CPUE-2222.bin"); assert(key(1, Kept::Case) == "en/CPUE-2222"); SAME;
	// While the row moves: at once out of what is known by heart; where it is not known yet the card is not asked, and that is said.
	navGameForget(); moves = true; asked = 0; assert(key(4, Kept::Case) == "en/AAAE" && !navGameGuessed() && !asked);
	knows = false; navGameForget(); assert(key(4, Kept::Case) == "AAAE" && navGameGuessed() && !asked); moves = false; assert(key(4, Kept::Case) == "en/AAAE" && !navGameGuessed()); knows = true; SAME;
	// The flat cover of a step: may it be an English one? Never from the card, known game or not; under the ID or under "ID-sum"; not known yet is yes, and what is wished as it was made is no.
	{ const auto may = [] { asked = 0; const bool yes = navCoverMayBeEnglish(4); assert(!asked); return yes; };
	  start(); navGameNoteChange(nullptr); moves = true; for (int i = 0; i < (int)page.size(); ++i) { asked = 0; assert(!navCoverMayBeEnglish(i) && !asked); }   // twenty new tiles opened the card twenty times
	  put(en + "caseart/AAAE.bin", "x"); assert(!may()); put(en + "boxart/AAAE.png", "x"); assert(may()); allAsMade = true; assert(!may()); allAsMade = false;
	  fs::remove(root + en + "boxart/AAAE.png"); assert(!may()); put(en + "boxart/AAAE-5555.png", "x"); assert(may()); fs::remove(root + en + "boxart/AAAE-5555.png"); knows = false; assert(may());
	  isHomebrew[4] = true; assert(!may()); isHomebrew[4] = false; bnrRomType[4] = 1; assert(!may()); bnrRomType[4] = 0; assert(!navCoverMayBeEnglish(-1) && !navCoverMayBeEnglish(40)); knows = true; moves = false; }
	start(); for (const string &f : {art + "caseart/AAAE.bin", en + "caseart/AAAE.bin"}) put(f, "x"); heard("/_nds/TWiLightMenu/en/caseart/AAAE.bin"); all();
	// Another machine's game and a program without a code have nothing by ID. A program says itself what it brings.
	bnrRomType[4] = 1; navGameForget(); assert(key(4, Kept::Case).compare(0, 3, "en/") && !NavArtwork::both(4)); bnrRomType[4] = 0; isHomebrew[4] = true; navGameForget(); assert(key(4, Kept::Case).empty() && !NavArtwork::both(4));
	page[4].file = "Twice.nds"; assert(NavArtwork::both(4));
	{ using namespace NavGameIdentity; char p[96]; keptPath(p, sizeof p, "sd", "manuals", "en/CPUE-2222", "/007.bin"); assert(!strcmp(p, "sd:/_nds/TWiLightMenu/en/manuals/CPUE-2222/007.bin") && !strcmp(keptId("en/YTKJ"), "YTKJ") && !strcmp(keptId("ENKJ"), "ENKJ"));
	  keptPath(p, sizeof p, "fat", "caseart", "YTKJ", ".bin"); assert(!strcmp(p, "fat:/_nds/TWiLightMenu/caseart/YTKJ.bin")); char k[KeySize] = "CPUE-2222"; inEnglish(k); inEnglish(k); assert(!strcmp(k, "en/CPUE-2222")); char e[KeySize] = ""; inEnglish(e); assert(!e[0]); }
	fs::remove_all(root);
	puts("PASS which game a slot is: kept while nothing changes, asked again after everything that could change it");
}

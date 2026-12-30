// A game's options and its buttons, as they would be read. A menu and a card that only keep count.
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include "../../../universal/source/tilepage/tileAsk.cpp"
#include "language.h"
#define STRING(what, def) std::string STR_##what = def;
#include "language.inl"
#undef STRING
#include "pages/pageOptions.cpp"
#include "pages/pageButtons.cpp"
#include <cstdio>
#include <cstdlib>
#include <deque>
#define CHECK(c) do { if (!(c)) { printf("FAILED %s, line %d: %s\n  %s\n", test, __LINE__, #c, page().c_str()); exit(1); } } while (0)
#define IS(want) do { if (page() != (want)) { printf("FAILED %s, line %d\n  is   %s\n  want %s\n", test, __LINE__, page().c_str(), std::string(want).c_str()); exit(1); } } while (0)
int perGameSettings_language, perGameSettings_dsPhatColors, perGameSettings_dsiMode, perGameSettings_boostCpu, perGameSettings_cardReadDMA, perGameSettings_asyncCardRead, perGameSettings_boostVram, perGameSettings_remappedKeys[12];
static const char *test = ""; static std::string page();
static OptionsSays game; static Wishes card; static int loads, saves; static bool unread, full, ownLetters; static OptionsPage::Why reason;
bool OptionsPage::load(const std::string &f, OptionsSays &to) { if (f != "g.nds") abort(); ++loads; if (unread) return false; card.put(); to = game; return true; }
bool OptionsPage::save(const std::string &f) { if (f != "g.nds") abort(); ++saves; if (full) return false; card.take(); return true; }
OptionsPage::Why OptionsPage::why() { return reason; }
static bool twice = false, original = false; static int turned = 0;
static bool canGroup = false; static int picked = 0;
const char *OptionsPage::genre(int by) {
    if (!canGroup) return nullptr;
    picked = (picked + 17 + by) % 17;
    return picked == 0 ? "Auto" : picked == 16 ? "Other games" : "Action & Shooters";
}
bool OptionsPage::artTwice() { return twice; } bool OptionsPage::artOriginal() { return original; } void OptionsPage::artTurn() { original = !original; ++turned; }
bool OptionsPage::shows(std::u16string_view t) { for (const char16_t c : t) if (c > 0x7F && !ownLetters) return false; return true; }
static std::string plain(std::u16string_view t) {                  // the buttons' signs as <A>
	std::string o; for (const char16_t c : t) if (c >= 0xE000 && c < 0xE006) (o += "<") += std::string(1, "ABXYLR"[c - 0xE000]) + ">"; else if (c < 0x80) o += char(c); else if (c < 0x800) (o += char(0xC0 | c >> 6)) += char(0x80 | (c & 63)); else ((o += char(0xE0 | c >> 12)) += char(0x80 | (c >> 6 & 63))) += char(0x80 | (c & 63));
	return o;
}
std::u16string pageWords(std::string_view t) { for (const char c : t) if (c & 0x80) abort(); return std::u16string(t.begin(), t.end()); }
std::u16string TileHost::wordOk() { return u"OK"; }
std::u16string TileHost::wordBack() { return u"Back"; }
int TileHost::wide(std::u16string_view t, bool) { return 6 * t.size(); }
static TileTable *up = nullptr; static int at = 0; static std::deque<TileEvent> told;
int TilePage::line() { return at; }
bool TilePage::stands() { return true; }
void TilePage::again(int) {}
bool TilePage::turning() { return false; }
bool TileHost::pageOpen(TileTable &t, int, int line, int dir) { CHECK(up || dir); up = &t; at = line; return true; }
TileEvent TileHost::pagePass() { if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { up = nullptr; }
void TileHost::sound(TileDid) {}
static std::string one(int i) {                                    // Word=Value(second line)[bar]; ~ it turns, * in the frame's colour, - pale, > the arrow
	TileLine l; up->line(i, l); std::string o = plain(l.word); if (!l.value.empty()) o += (l.arrow ? ">" : "=") + plain(l.value);
	if (l.turns) o += "~";
	if (l.on) o += "*";
	if (l.pale) o += "-";
	if (!l.say.empty()) o += "(" + plain(l.say) + ")";
	return o + "[" + plain(l.does) + "]";
}
static std::string page() { if (!up) return "-"; std::string o = plain(up->title) + "/" + plain(up->name); for (int i = 0; i < up->lines(); ++i) o += " | " + one(i); return o + " | " + plain(up->back); }
static int find(const char *word) { for (int i = 0; i < up->lines(); ++i) { TileLine l; up->line(i, l); if (plain(l.word) == word) return i; } printf("FAILED %s: no line %s\n  %s\n", test, word, page().c_str()); exit(1); }
static bool key(TileDid d, const char *word = nullptr) { TileEvent e; e.did = d; e.line = at = word ? find(word) : at; told.push_back(e); return TilePages::pass(); }
static std::string at_(const char *word) { return one(find(word)); }
static bool press(const char *w) { return key(TileDid::Press, w); }
static bool back() { return key(TileDid::Back); }
constexpr u8 bit(OptionLine l) { return 1 << l; }
static void begin(const char *n) {                                 // a DS game with everything there is, nothing changed
	if (TilePages::isOpen()) TilePages::drop();
	test = n; game = OptionsSays(); game.there = 255; loads = saves = 0; unread = full = false; ownLetters = true; reason = OptionsPage::Card; twice = original = false; turned = 0;
	card.v[OptLanguage] = -2; for (int i = 1; i < OptLines; ++i) card.v[i] = i == OptButtons ? 0 : -1;
	for (int i = 0; i < 12; ++i) card.keys[i] = i;
}
static void open() { if (!TilePages::open(optionsPage("g.nds", u"Paper Boat"))) { printf("FAILED %s: it does not open\n", test); exit(1); } }
static void half() { game.half = game.dsi = true; }                 // a game for both consoles
int main() {
	begin("a DS game"); open();
	IS("Options/Paper Boat | Language=English~[Change] | Change buttons[Open] | Original DS colors=Off[Turn on] | Run in=DS mode~[Change] | CPU speed=67 MHz (DS)~[Change] | Faster loading=On*[Turn off] | Background loading=Off[Turn on] | VRAM mode=DS mode~[Change] | Back");
	CHECK(!back() && loads == 1 && !saves && TilePages::out() == 0);        // nothing changed: the card is left alone

	begin("artwork that is there twice"); twice = true; game.paused = true; open(); CHECK(one(1) == "Artwork=English~[Change]" && up->lines() == 9 && one(8).rfind("VRAM mode=", 0) == 0);      // no wish for a start: it says nothing of one, and saves nothing in the game's options
	press("Artwork"); CHECK(at_("Artwork") == "Artwork=Original~[Change]" && turned == 1); key(TileDid::Less, "Artwork"); CHECK(at_("Artwork") == "Artwork=English~[Change]" && turned == 2); key(TileDid::More, "Artwork"); CHECK(!back() && !saves && original);
	begin("a program with nothing but artwork"); twice = true; game.there = 0; open(); CHECK(up->lines() == 1 && one(0) == "Artwork=English~[Change]");
	begin("a game for both consoles"); half(); open();
	IS("Options/Paper Boat | Language=English~[Change] | Change buttons[Open] | Original DS colors=Off[Turn on] | Run in=DSi mode~[Change] | CPU speed=133 MHz (DSi)-(DSi mode always uses this)[] | Faster loading=On*[Turn off] | Background loading=Off[Turn on] | VRAM mode=DSi mode-(DSi mode always uses this)[] | Back");
	press("Run in"); CHECK(at_("Run in") == "Run in=DS mode~(No DSi features)[Change]" && at_("CPU speed") == "CPU speed=67 MHz (DS)~[Change]" && at_("VRAM mode") == "VRAM mode=DS mode~[Change]" && perGameSettings_dsiMode == 0);
	key(TileDid::Less, "Run in"); CHECK(at_("Run in") == "Run in=DSi mode~[Change]" && perGameSettings_dsiMode == -1); CHECK(!back() && !saves);     // there and back is no change
	begin("a DS game into DSi mode"); open(); key(TileDid::More, "Run in"); CHECK(perGameSettings_dsiMode == 2 && at_("CPU speed") == "CPU speed=133 MHz (DSi)-(DSi mode always uses this)[]" && at_("VRAM mode") == "VRAM mode=DS mode~[Change]");
	press("CPU speed"); key(TileDid::More, "CPU speed"); CHECK(perGameSettings_boostCpu == -1); press("Run in"); CHECK(perGameSettings_dsiMode == -1); CHECK(!back() && !saves);
	begin("a 1 from an older menu is no DSi mode for a DS game"); card.v[OptRunIn] = 1; open(); CHECK(at_("Run in") == "Run in=DS mode~[Change]"); press("Run in"); CHECK(perGameSettings_dsiMode == 2); press("Run in"); CHECK(perGameSettings_dsiMode == 1);

	begin("what a list forbids"); half(); game.fixed = bit(OptCpu) | bit(OptRunIn) | bit(OptBackground); card.v[OptBackground] = 1; open();
	CHECK(at_("CPU speed") == "CPU speed=67 MHz (DS)-(Can't be changed for this game)[]" && at_("Run in") == "Run in=DS mode-(Can't be changed for this game)[]" && at_("Background loading") == "Background loading=Off-(Can't be changed for this game)[]");
	CHECK(at_("VRAM mode") == "VRAM mode=DS mode~[Change]");              // it runs in DS mode, whatever is kept
	for (const char *w : {"CPU speed", "Run in", "Background loading"}) { press(w); key(TileDid::Less, w); key(TileDid::More, w); }
	CHECK(perGameSettings_asyncCardRead == 1 && perGameSettings_boostCpu == -1 && perGameSettings_dsiMode == -1); CHECK(!back() && !saves);

	begin("paused"); half(); game.paused = true; game.fixed = bit(OptBackground); card.v[OptRunIn] = 0; open();
	IS("Options/Paper Boat | Language=English~(Takes effect when the game restarts)[Change] | Change buttons(Takes effect when the game restarts)[Open] | Original DS colors=Off(Takes effect when the game restarts)[Turn on] | Run in=DS mode~(Takes effect when the game restarts)[Change] | CPU speed=67 MHz (DS)~(Takes effect when the game restarts)[Change] | Faster loading=On*(Takes effect when the game restarts)[Turn off] | Background loading=Off-(Can't be changed for this game)[] | VRAM mode=DS mode~(Takes effect when the game restarts)[Change] | Back");
	press("Change buttons"); CHECK(one(0) == "<A>><A>~(Takes effect when the game restarts)[Change]" && one(12) == "Reset buttons-(Takes effect when the game restarts)[]");
	press("<A>"); CHECK(one(3) == "<Y>><Y>~(No button is set to <A>)[Change]");

	begin("a program"); game.homebrew = true; game.there = bit(OptLanguage) | bit(OptRunIn) | bit(OptCpu) | bit(OptVram); card.v[OptRunIn] = 0; open();
	IS("Options/Paper Boat | Language=English~[Change] | Run in=DS mode~[Change] | CPU speed=67 MHz (DS)~[Change] | VRAM mode=DS mode~[Change] | Back");
	press("Run in"); CHECK(perGameSettings_dsiMode == 1); press("Run in"); CHECK(perGameSettings_dsiMode == 0);
	begin("a DSi program"); game.homebrew = game.half = game.dsi = true; game.there = bit(OptLanguage) | bit(OptRunIn) | bit(OptCpu) | bit(OptVram); card.v[OptRunIn] = 1; open();
	press("Run in"); CHECK(perGameSettings_dsiMode == 0 && at_("Run in") == "Run in=DS mode~(No DSi features)[Change]"); CHECK(!back() && saves == 1 && card.v[OptRunIn] == 0);
	begin("one line alone"); game.there = bit(OptLanguage); open(); IS("Options/Paper Boat | Language=English~[Change] | Back");
	begin("no line at all"); game.there = 0; open(); IS("Options/Paper Boat | Back"); press(nullptr); key(TileDid::More); CHECK(!back());

	begin("the languages"); open();
	{ std::string all; for (int i = 0; i < 8; ++i) { const std::string l = at_("Language"); (all += l.substr(9, l.find("~") - 9)) += " "; key(TileDid::More, "Language"); } CHECK(all == "English Français Deutsch Italiano Español 日本語 中文 한국어 "); CHECK(perGameSettings_language == -2); }
	key(TileDid::Less, "Language"); CHECK(perGameSettings_language == 7); press("Language"); CHECK(perGameSettings_language == -2); press("Language"); press("Language"); CHECK(perGameSettings_language == 3 && !saves); CHECK(!back() && saves == 1 && card.v[OptLanguage] == 3);
	begin("letters that lack them"); ownLetters = false; card.v[OptLanguage] = 0; open(); CHECK(at_("Language") == "Language=Japanese~[Change]"); key(TileDid::Less, "Language"); CHECK(at_("Language") == "Language=Spanish~[Change]"); key(TileDid::Less, "Language"); CHECK(at_("Language") == "Language=Italiano~[Change]");
	begin("German for all games, the console is French"); game.language = 3; game.console = 2; open(); CHECK(at_("Language") == "Language=Deutsch~[Change]"); card.v[OptLanguage] = -1; begin("the console's own"); game.language = 3; game.console = 2; card.v[OptLanguage] = -1; open(); CHECK(at_("Language") == "Language=Français~[Change]");
	press("Language"); CHECK(perGameSettings_language == -2); key(TileDid::Less, "Language"); CHECK(perGameSettings_language == -1);
	begin("a language nobody has"); card.v[OptLanguage] = 44; open(); CHECK(at_("Language") == "Language=English~[Change]");
	begin("the flashcard's own program"); half(); game.kernel = true; game.console = 5; open(); CHECK(at_("Language") == "Language=English~[Change]"); press("Run in"); CHECK(at_("Language") == "Language=Español-(Can't be changed for this game)[]");

	begin("the original colours bring the fast clock"); game.fast = true; open(); press("Original DS colors"); CHECK(at_("Original DS colors") == "Original DS colors=On*[Turn off]" && at_("CPU speed") == "CPU speed=133 MHz (DSi)~[Change]" && perGameSettings_boostCpu == -1);
	press("CPU speed"); CHECK(at_("CPU speed") == "CPU speed=67 MHz (DS)~[Change]" && perGameSettings_boostCpu == 0); CHECK(!back() && saves == 1 && card.v[OptCpu] == 0 && card.v[OptColours] == 1);
	begin("other colours for all games"); game.fast = game.table = true; open(); CHECK(at_("CPU speed") == "CPU speed=133 MHz (DSi)~[Change]");
	begin("a wish that says the same as all games"); card.v[OptLoading] = 1; open(); press("Faster loading"); CHECK(perGameSettings_cardReadDMA == 0); press("Faster loading"); CHECK(perGameSettings_cardReadDMA == 1); CHECK(!back() && !saves);
	begin("back to what all games have"); card.v[OptLoading] = 0; open(); CHECK(at_("Faster loading") == "Faster loading=Off[Turn on]"); press("Faster loading"); CHECK(perGameSettings_cardReadDMA == -1); CHECK(!back() && saves == 1 && card.v[OptLoading] == -1);

    begin("a genre is independent of launch settings"); canGroup = true; open();
    CHECK(at_("Genre") == "Genre=Auto~[Change]");
    key(TileDid::Less, "Genre"); CHECK(at_("Genre") == "Genre=Other games~[Change]");
    press("Genre"); CHECK(picked == 0); press("Genre"); CHECK(picked == 1);
    CHECK(!back() && !saves); canGroup = false;
	begin("the buttons"); open(); press("Change buttons");
	IS("Change buttons/Paper Boat | <A>><A>~[Change] | <B>><B>~[Change] | <X>><X>~[Change] | <Y>><Y>~[Change] | <L>><L>~[Change] | <R>><R>~[Change] | Up>Up~[Change] | Down>Down~[Change] | Left>Left~[Change] | Right>Right~[Change] | START>START~[Change] | SELECT>SELECT~[Change] | Reset buttons-[] | Back");
	press("Reset buttons"); key(TileDid::More, "Reset buttons"); CHECK(card.stand());
	key(TileDid::Less, "<A>"); CHECK(one(0) == "<A>>SELECT~*(No button is set to <A>)[Change]" && one(12) == "Reset buttons(No button is set to <A>)[Reset]" && perGameSettings_remappedKeys[0] == 2);
	key(TileDid::More, "SELECT"); CHECK(one(11) == "SELECT><A>~*[Change]" && one(12) == "Reset buttons[Reset]" && perGameSettings_remappedKeys[2] == 0);      // two changed places, none is missing
	press("Up"); CHECK(one(0) == "<A>>SELECT~*(No button is set to Up)[Change]" && perGameSettings_remappedKeys[6] == 7); CHECK(back() && !saves && at == 1 && page().rfind("Options/", 0) == 0);
	press("Change buttons"); press("Reset buttons"); CHECK(at == 12 && one(12) == "Reset buttons-[]" && one(0) == "<A>><A>~[Change]"); back(); CHECK(!back() && !saves);
	begin("a button changed and nothing else"); open(); press("Change buttons"); press("START"); back(); CHECK(!back() && saves == 1 && card.keys[3] == 2);
	begin("a button nobody has"); card.keys[0] = 44; card.keys[1] = -3; open(); press("Change buttons"); CHECK(one(0) == "<A>><A>~[Change]" && one(12) == "Reset buttons-[]"); press("<A>"); CHECK(perGameSettings_remappedKeys[0] == 1);

	begin("the card takes nothing"); full = true; card.v[OptCpu] = 0; open(); press("CPU speed"); press("Change buttons"); press("<A>"); back(); CHECK(perGameSettings_boostCpu == -1 || perGameSettings_boostCpu == 1); CHECK(back() && saves == 1);
	IS("Couldn't save your changes/Check your SD card on a computer | Try again[OK] | Back"); CHECK(card.stand());       // nobody can start with what is not kept
	press("Try again"); CHECK(saves == 2 && card.stand()); reason = OptionsPage::Full; press("Try again"); IS("Couldn't save your changes/SD card full | Try again[OK] | Back");
	CHECK(back() && at_("CPU speed") == "CPU speed=67 MHz (DS)~[Change]" && card.stand()); CHECK(!back() && saves == 3 && card.v[OptCpu] == 0);
	begin("the second time it does"); full = true; open(); press("Original DS colors"); back(); full = false; press("Try again"); CHECK(saves == 2 && card.v[OptColours] == 1 && at_("Original DS colors") == "Original DS colors=On*[Turn off]"); CHECK(!back() && saves == 2);
	begin("the reasons"); full = true; open();
	for (const auto &r : {std::pair{OptionsPage::Damaged, "This game's options are damaged"}, {OptionsPage::Slots, "256 games have their own options"}, {OptionsPage::Unsure, "Your changes may not be saved"}, {OptionsPage::Away, "Close the paused game first"}}) { reason = r.first; press("VRAM mode"); back(); IS(std::string("Couldn't save your changes/") + r.second + " | Try again[OK] | Back"); back(); }

	begin("they cannot be read"); unread = true; reason = OptionsPage::Damaged; open(); IS("Couldn't load options/This game's options are damaged | Try again[OK] | Back"); press("Try again"); CHECK(loads == 2 && plain(up->title) == "Couldn't load options");
	unread = false; press("Try again"); CHECK(loads == 3 && at_("Language") == "Language=English~[Change]"); CHECK(!back());
	begin("and B leaves"); unread = true; open(); CHECK(!back() && !saves);
	TilePages::drop(); printf("ok\n");
}

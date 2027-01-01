#include <iterator>
// "Your DSi" and its lists: what stands there, and that every line saves what today's Settings saves. The menu around them only keeps count;
// settings.ini is the real one, by the real twlmenusettings.cpp and inifile.cpp, on a card folder. today.h is cut from Settings' own source.
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <set>
#include "source/pages/yourDsi.h"
#include "source/navArtwork.h"
#include "source/navLibrary.h"
#include "source/navInput.h"
#include "source/language.h"
#include "source/graphics/FontGraphic.h"
#include "common/dldiInternal.h"
#include "common/inifile.h"
#include "common/twlmenusettings.h"
#include "tileAsk.h"
#define STRING(what, def) std::string STR_##what = def;
#include "language.inl"
#undef STRING
#include "today.h"
static const char *test = ""; static std::string page(); static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s\n    | %s\n", test, __LINE__, #c, page().c_str()); if (++bad > 60) exit(1); } } while (0)
#define SAYS(want) do { if (page() != (want)) { printf("FAILED %s line %d:\n    is   %s\n    want %s\n", test, __LINE__, page().c_str(), want); if (++bad > 60) exit(1); } } while (0)

// ---- the console and the card
static Personal person; Personal *PersonalData = &person; static Dldi dldi; Dldi *io_dldi_data = &dldi; bool useTwlCfg = false;
bool sdFound() { return true; } bool flashcardFound() { return false; } bool bothSDandFlashcard() { return false; }
unsigned held = 0; unsigned keysHeld() { return held; }
static int refuses = 0;                                             // errno of a card that takes nothing
FILE *spy_fopen(const char *p, const char *m) { if (refuses && m[0] != 'r') { errno = refuses; return nullptr; } if (refuses && strchr(m, '+')) { errno = refuses; return nullptr; } return std::fopen(p, m); }
static void put(const char *p, const std::string &s) { FILE *f = std::fopen(p, "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
static std::string get(const char *p) { std::string s; FILE *f = std::fopen(p, "rb"); if (!f) return "(none)"; int c; while ((c = getc(f)) != EOF) s += (char)c; fclose(f); return s; }
static const char *const S = "sd:/_nds/TWiLightMenu/settings.ini";
static std::string line(const std::string &key) { std::string t = get(S); size_t a = t.find("\n" + key + " = "); if (a == t.npos) return "(none)"; a += key.size() + 4; return t.substr(a, t.find_first_of("\r\n", a) - a); }

// ---- the menu around the pages
static bool browseGames = true, art = false; static int libWrites = 0, browseTurned = 0; static bool libFull = false, libDirty = false;
static int grouping;
const char *navLibraryGroupLabel() { const char *g[]={"My folders","Genre","A to Z","All games"}; return g[grouping]; }
void navLibraryGroupTurn(int by) { grouping=(grouping+(by<0?3:1))%4; libDirty=true; }
bool navLibraryBrowseGames() { return browseGames; } bool navLibraryCaseArt() { return art; } bool navLibraryNoRoom() { return libDirty && libFull; }
void navLibraryBrowseSet(bool g) { if (g != browseGames) { browseGames = g; libDirty = true; ++browseTurned; } }
static int opensOn = 0; int navLibraryOpensOn(int to) { if (to >= 0 && to != opensOn) { opensOn = to; libDirty = true; } return opensOn; }
static bool asMade = false; bool NavArtwork::originals() { return asMade; } void NavArtwork::choose(bool o) { asMade = o; libDirty = true; }
void navLibraryCaseArtSet(bool a) { if (a != art) { art = a; libDirty = true; } }
static bool chip = true; static int light = 2, lightSets = 0;
bool navBrightnessThere() { return chip; } void navBrightnessAsk() {} int navBrightness() { return light; } void navBrightnessSet(int to) { light = to; ++lightSets; }
static int musics = 0, films = 0, later = 0, saves = 0; static bool cardIsFree = true, systemThere = true; static NavOrder::Here row;
void themeLiveMusic() { ++musics; } void themeLiveService(bool, bool, bool, bool) {}
bool YourDsi::cardFree() { return cardIsFree; } void YourDsi::filmStops() { ++films; } void YourDsi::writeLater() { ++later; } bool YourDsi::systemSettingsThere() { return systemThere; }
bool YourDsi::write(bool alone) { ++saves; const bool ok = ms().saveSettings(); if (!alone && libDirty) { if (libFull) return false; ++libWrites; libDirty = false; } return ok; }
static std::set<int> todays; static YourDsi::Slot slotIs = YourDsi::Slot::In; static bool answers = true; static int asked = 0;
bool YourDsi::offers(Out l) { return todays.count(l); } static bool folderHere = true; bool YourDsi::newFolderHere() { return folderHere; } YourDsi::Slot YourDsi::slot() { return slotIs; } std::string YourDsi::slotOther() { return STR_YD_FLASHCARD; }
bool YourDsi::slotAnswers() { ++asked; if (!answers) slotIs = Slot::None; return answers; }
NavOrder::By YourDsi::sort(int by) {                                // fileBrowse.cpp, navOrderChoose()
	const NavOrder::By to = NavOrder::step(NavOrder::offered(row), NavOrder::inForce(row, ms().sortMethod), by);
	if (by) { ms().sortMethod = TWLSettings::TSortMethod(NavOrder::method(to, ms().sortMethod)); if (row.mine) row.aside = to != NavOrder::By::Mine; }
	return to;
}
static std::string ahead = "-", used; static int fits = -1; static bool fitsNow = true, circle = true, comes = true;
void themeAhead(const std::string &n) { ahead = n; } int themeFits(const std::string &) { return fits; } bool themeFitsNow(const std::string &) { return fitsNow; }
bool themeCircleCan() { return circle; } bool themeUseNow(const std::string &n) { if (!circle || !comes) return false; used = "now " + n; return true; } void themeUse(const std::string &n) { used = "later " + n; }
static FontGraphic small{0x17F}, thin{0xFF}; FontGraphic *smallFont = &small, *compactFont = &thin;
std::u16string pageWords(std::string_view t) {                      // as FontGraphic::utf8to16, up to three bytes
	std::u16string o; for (size_t i = 0; i < t.size();) { const u8 c = t[i]; const auto n = [&](int k) { return i + k < t.size() ? t[i + k] & 63 : 0; }; if (c < 0x80) { if (c) o += c; ++i; } else if (c < 0xE0) { o += char16_t((c & 31) << 6 | n(1)); i += 2; } else { o += char16_t((c & 15) << 12 | n(1) << 6 | n(2)); i += 3; } }
	return o; }
static std::string plain(const std::u16string &t) { std::string o; for (char16_t c : t) if (c < 0x80) o += char(c); else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); } else { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } return o; }
std::u16string TileHost::wordOk() { return u"OK"; } std::u16string TileHost::wordBack() { return u"Back"; } int TileHost::wide(std::u16string_view t, bool) { return 6 * int(t.size()); }
static TileTable *up = nullptr; static int at = 0, agains = 0, noMemory = 0; static bool rest = true; static std::deque<TileEvent> told;
int TilePage::line() { return at; } bool TilePage::stands() { return rest; } bool TilePage::turning() { return false; } void TilePage::again(int) { ++agains; }
bool TileHost::pageOpen(TileTable &t, int, int l, int dir) { CHECK(up || dir); if (noMemory) { --noMemory; return false; } up = &t; at = l; return true; }
TileEvent TileHost::pagePass() { if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { up = nullptr; }
void TileHost::sound(TileDid) {}

static int rowNew = 0; void YourDsi::rowIsAnew() { ++rowNew; } TileGo YourDsi::more() { return TileGo::open(tileSay(u"more", u"")); }      // pageMore.cpp
static bool fresh = false; bool YourDsi::newsUnread() { return fresh; } TileGo YourDsi::newsOpens() { fresh = false; return TileGo::open(tileSay(u"news", u"")); } std::string YourDsi::newsOf() { return "Beta 6"; }      // the same
static std::string one(int i) { TileLine l; up->line(i, l); std::string o = plain(l.word); if (!l.value.empty()) o += "=" + plain(l.value) + (l.on ? "*" : "") + (l.turns ? "~" : ""); if (!l.say.empty()) o += "(" + plain(l.say) + ")"; return o + "[" + plain(l.does) + "]"; }
static std::string page() { if (!up) return "-"; std::string o = plain(up->title) + "/" + plain(up->name) + "/" + plain(up->back); for (int i = 0; i < up->lines() && i < 90; ++i) o += " | " + one(i); return o; }
static int find(const std::string &word) {
	if (!up) { printf("FAILED %s: no page is open, looking for \"%s\"\n", test, word.c_str()); exit(1); } for (int i = 0; i < up->lines(); ++i) { TileLine l; up->line(i, l); if (plain(l.word) == word) return i; } printf("FAILED %s: no line \"%s\" in %s\n", test, word.c_str(), page().c_str()); exit(1); }
static std::string at_(const std::string &word) { return one(find(word)); }
static bool key(TileDid d, int l = 0) { TileEvent e; e.did = d; e.line = l; at = l; told.push_back(e); return TilePages::pass(); }
static bool press(const std::string &w) { return key(TileDid::Press, find(w)); }
static bool more(const std::string &w, int n = 1) { bool r = true; for (; n > 0; --n) r = key(TileDid::More, find(w)); for (; n < 0; ++n) r = key(TileDid::Less, find(w)); return r; }
static bool back() { return key(TileDid::Back, at); }
static void pass(int n) { while (n--) TilePages::pass(); }

static const std::string plainCard = "[SRLOADER]\r\nROM_FOLDER = sd:/roms/\r\nLANGUAGE = 1\r\nTITLELANGUAGE = 1\r\nTHEME = 0\r\nDSI_THEME = white\r\nDSI_MUSIC = 3\r\nGAME_PREVIEW = 1\r\nGAME_SFX = 2\r\nMY_OWN_LINE = stays\r\n\r\n[NDS-BOOTSTRAP]\r\nLANGUAGE = 1\r\n";
static void begin(const char *n, const std::string &card = plainCard) {
	test = n; if (TilePages::isOpen()) TilePages::drop(); refuses = 0; put(S, card); ms() = TWLSettings(); ms().loadSettings(); logoSkip = {};
	browseGames = true; art = libFull = libDirty = false; chip = systemThere = cardIsFree = rest = circle = comes = fitsNow = true; light = 2; row = {}; fits = -1; ahead = "-"; used.clear(); held = 0;
	opensOn = asked = 0; slotIs = YourDsi::Slot::In; answers = folderHere = true; todays = {YourDsi::Menu, YourDsi::Card, YourDsi::Manual, YourDsi::More};
	libWrites = browseTurned = lightSets = musics = films = later = saves = noMemory = 0; YourDsi::parts = {}; person.language = 1; told.clear();
}
static void open(std::unique_ptr<TileSheet> p = YourDsi::page()) { if (!TilePages::open(std::move(p))) { printf("FAILED %s: it does not open\n", test); exit(1); } }

// One card, once through the page and once through Settings: the same bytes.
static void both(const char *name, const std::string &card, const std::function<void()> &here, const std::function<void()> &today, bool other = true) {
	begin(name, card); open(); here(); if (TilePages::isOpen()) back(); const std::string a = get(S); CHECK(!TilePages::isOpen());
	begin(name, card); today(); ms().saveSettings(); const std::string b = get(S);
	begin(name, card); ms().saveSettings(); const std::string nothing = get(S);
	test = name; if (a != b) { size_t i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) ++i; i = a.rfind('\n', i); i = i == a.npos ? 0 : i; printf("FAILED %s: not what Settings writes\n    here  ...%.90s\n    today ...%.90s\n", name, a.substr(i, 90).c_str(), b.substr(i, 90).c_str()); ++bad; }
	if (other == (b == nothing)) { printf("FAILED %s: the test itself changes %s\n", name, other ? "nothing" : "something"); ++bad; }
}

// Settings' order, and the one language that has only the older lines at the end (pageLanguages.cpp)
static int place(const Lang *l) {
	int at = int(l - settingsLanguages), ryukyuan = 0; while (settingsLanguages[ryukyuan].is != TWLSettings::ELangRyukyuan) ++ryukyuan;
	return at == ryukyuan ? int(std::size(settingsLanguages)) - 1 : at - (at > ryukyuan);
}

int main() {
	setvbuf(stdout, nullptr, _IONBF, 0);
	for (const char *d : {"sd:", "sd:/_nds", "sd:/_nds/TWiLightMenu", "sd:/_nds/TWiLightMenu/extras", "sd:/_nds/TWiLightMenu/dsimenu", "sd:/_nds/TWiLightMenu/dsimenu/themes", "sd:/roms"}) mkdir(d, 0777);
	const auto T = [](const std::string &n) { return "sd:/_nds/TWiLightMenu/dsimenu/themes/" + n; };
	const auto theme = [&](const std::string &n) { mkdir(T(n).c_str(), 0777); };
	typedef TWLSettings W;
	theme("white");

	begin("as it comes"); open();
	SAYS("Your DSi//Back | Theme=white[Open] | Brightness=3 / 5~[Change] | Menu music=On*[Turn off] | Game previews=Gameplay~[Change] | Preview sound=On*[Turn off] | Artwork=English~[Change] | Startup screen=Porchlight~[Change] | Open to=Recent~[Change] | Language=English(Also used in some games)[Open] | Clock=12-hour~[Change] | Group by=My folders~[Change] | Sort by=Name~[Change] | Show in folders=Games~[Change] | Hidden games=Hide~[Change] | New folder[Create] | Game card[Play] | Manual[Open] | DSi Menu[Open] | DSi System Settings[Open] | More settings[Open] | Reset settings[Reset]");
	{ const std::string was = get(S); CHECK(!back() && !saves && !later && get(S) == was); }                                              // looked at, nothing written
	begin("all that can be there"); static int waiting = 2, upd = 2; YourDsi::parts.paused = [] { return waiting; }; YourDsi::parts.pausedPage = [] { return tileSay(u"paused", u""); }; YourDsi::parts.updates = [] { return upd; }; YourDsi::parts.updatesChoose = [](int to) { upd = to; };
	open(); CHECK(page().rfind("Your DSi//Back | Paused games=2[Open] | Theme=", 0) == 0 && up->lines() == 23 && at_("Automatic updates") == "Automatic updates=On~[Change]");
	more("Automatic updates"); CHECK(upd == 1 && at_("Automatic updates") == "Automatic updates=Ask first~[Change]"); more("Automatic updates"); CHECK(upd == 0); more("Automatic updates"); CHECK(upd == 2); more("Automatic updates", -1); CHECK(upd == 0);
	press("Paused games"); SAYS("paused//Back"); waiting = 0; back(); CHECK(up->lines() == 22 && one(0) == "Theme=white[Open]"); waiting = 2;
	{	// an update: the first line, and one way to its page
		static YourDsi::Parts::News is; static bool there; const auto with = [](const char *n, bool t, YourDsi::Parts::News what, bool server) { begin(n); there = t; is = std::move(what); YourDsi::parts.news = [](YourDsi::Parts::News &to) { to = is; return there; }; YourDsi::parts.server = server; open(); };
		with("an update waits", true, {u"0.3", u"", u""}, true); CHECK(one(0) == "Update available=0.3[Open]" && page().find("Check for updates") == std::string::npos); more("Clock"); CHECK(!press("Update available") && TilePages::out() == YourDsi::Update && line("SHOW_12H_CLOCK") == "0" && !later);
		with("an update waits, the card refuses", true, {u"0.3", u"", u""}, true); more("Clock"); refuses = EIO; CHECK(press("Update available")); SAYS("Couldn't save your changes/Check your SD card on a computer/Back | Try again[OK]"); refuses = 0;
		with("nothing new, a server", false, {}, true); CHECK(one(0) == "Theme=white[Open]" && at_("Check for updates") == "Check for updates[Open]" && !press("Check for updates") && TilePages::out() == YourDsi::Update && !saves);
		with("nothing new, no server", false, {}, false); CHECK(one(0) == "Theme=white[Open]" && page().find("pdate") == std::string::npos);
		// an update has gone in: "What's new" is the first line until it has been opened once, behind a version that waits
		fresh = true; with("what's new", false, {}, true); CHECK(one(0) == "What's new=Beta 6[Open]" && one(1) == "Theme=white[Open]"); CHECK(press("What's new")); SAYS("news//Back"); back(); CHECK(one(0) == "Theme=white[Open]" && page().find("What's new") == std::string::npos);
		fresh = true; with("what's new, and the next one waits", true, {u"0.3", u"", u""}, true); CHECK(one(0) == "Update available=0.3[Open]" && one(1) == "What's new=Beta 6[Open]"); fresh = false;
		with("a damaged file", true, {u"", u"Update file is damaged", u"Copy it to your SD card again"}, true); CHECK(one(0) == "Couldn't install update[Open]" && at_("Check for updates") == "Check for updates[Open]"); CHECK(press("Couldn't install update")); SAYS("Update file is damaged/Copy it to your SD card again/Back"); back(); CHECK(TilePages::isOpen());
		with("one that may be tried again", true, {u"", u"SD card full", u"Free up 12 MB", true}, false); press("Couldn't install update"); SAYS("SD card full/Free up 12 MB/Back | Try again[OK]"); CHECK(!key(TileDid::Press, 0) && TilePages::out() == YourDsi::Update);
	}
	begin("a 3DS, a region nobody knows"); chip = systemThere = false; ms().consoleModel = decltype(ms().consoleModel)(2); open(); CHECK(up->lines() == 19 && at_("3DS HOME Menu") == "3DS HOME Menu[Open]" && page().find("Brightness") == std::string::npos && page().find("System") == std::string::npos);

	// ---- what a line saves
	const std::string chosen = "[SRLOADER]\r\nLANGUAGE = 1\r\nDSI_SPLASH = 2\r\nDSI_SPLASH_AUTO_SKIP = 0\r\nPORCHLIGHT_SPLASH = 1\r\nDSI_MUSIC = 2\r\nSORT_METHOD = 4\r\nSHOW_12H_CLOCK = 0\r\n", never = "[SRLOADER]\r\nLANGUAGE = 1\r\nDSI_SPLASH = 1\r\nDSI_SPLASH_AUTO_SKIP = 0\r\n", neverOff = "[SRLOADER]\r\nDSI_SPLASH = 0\r\nDSI_SPLASH_AUTO_SKIP = 0\r\n";
	both("clock", plainCard, [] { more("Clock"); CHECK(at_("Clock") == "Clock=24-hour~[Change]"); }, [] { ms().show12hrClock = false; });
	both("clock, there and back", plainCard, [] { more("Clock"); more("Clock", -1); }, [] {}, false);
	both("music off", plainCard, [] { press("Menu music"); CHECK(at_("Menu music") == "Menu music=Off[Turn on]" && musics == 1); }, [] { ms().dsiMusic = W::EMusicOff; });
	both("music off and on: the shop's tune is not lost", chosen, [] { press("Menu music"); more("Menu music"); }, [] {}, false);
	both("music on, on a card without", "[SRLOADER]\r\nDSI_MUSIC = 0\r\n", [] { press("Menu music"); }, [] { ms().dsiMusic = W::EMusicTheme; });
	both("previews without sound", plainCard, [] { press("Preview sound"); CHECK(at_("Preview sound") == "Preview sound=Off[Turn on]" && !libDirty && films == 1); }, [] { ms().gameSfx = 0; });
	both("previews that play once keep that", "[SRLOADER]\r\nGAME_PREVIEW = 1\r\nGAME_SFX = 1\r\n", [] { press("Preview sound"); more("Preview sound"); more("Game previews", 3); }, [] {}, false);
	both("the case", plainCard, [] { more("Game previews"); CHECK(at_("Game previews") == "Game previews=Box~[Change]" && art && page().find("Preview sound") == std::string::npos && at == find("Game previews")); }, [] { ms().gamePreview = 0; });
	both("the cover", plainCard, [] { more("Game previews", -1); CHECK(at_("Game previews") == "Game previews=Cover~[Change]" && !art); }, [] { ms().gamePreview = 0; });
	both("previews on again, they were off", "[SRLOADER]\r\nGAME_PREVIEW = 0\r\nGAME_SFX = 0\r\n", [] { CHECK(at_("Game previews") == "Game previews=Cover~[Change]"); more("Game previews"); CHECK(at_("Game previews") == "Game previews=Gameplay~[Change]" && at_("Preview sound") == "Preview sound=Off[Turn on]"); }, [] { ms().gamePreview = 1; });
	for (bool had : {false, true}) { begin("once round, the case or the cover is as it was"); art = had; open(); more("Game previews", 3); back(); CHECK(art == had && ms().gamePreview == 1); }
	begin("artwork"); open(); more("Artwork"); CHECK(asMade && at_("Artwork") == "Artwork=Original~[Change]"); back(); CHECK(libWrites == 1 && asMade); open(); more("Artwork", -1); CHECK(!asMade); back();
	begin("what it opens to"); open(); more("Open to"); CHECK(at_("Open to") == "Open to=Folders~[Change]"); more("Open to"); CHECK(at_("Open to") == "Open to=Where you left off~[Change]" && opensOn == 2); more("Open to"); CHECK(!opensOn); more("Open to", -1); back(); CHECK(opensOn == 2 && libWrites == 1);

	// ---- the lines that lead out of the menu: all is written first
	static const struct { const char *word; int out; } ways[] = {{"DSi Menu", YourDsi::Menu}, {"Game card", YourDsi::Card}, {"Manual", YourDsi::Manual}, {"GBA mode", YourDsi::Gba}};
	for (const auto &way : ways) {
		begin(way.word); todays.insert(YourDsi::Gba); open(); CHECK(!press(way.word) && TilePages::out() == way.out && !saves && get(S) == plainCard);
		begin(way.word); todays.insert(YourDsi::Gba); open(); more("Clock"); CHECK(!press(way.word) && TilePages::out() == way.out && line("SHOW_12H_CLOCK") == "0" && !later);
		begin(way.word); todays.insert(YourDsi::Gba); open(); more("Clock"); refuses = EIO; CHECK(press(way.word)); SAYS("Couldn't save your changes/Check your SD card on a computer/Back | Try again[OK]"); back(); CHECK(!press(way.word) && TilePages::out() == way.out); refuses = 0;
		begin(way.word); todays.clear(); open(); CHECK(page().find(way.word) == std::string::npos);
	}
	begin("more settings"); open(); more("Clock"); CHECK(press("More settings") && !saves); SAYS("more//Back"); back(); CHECK(at == find("More settings")); back(); CHECK(saves == 1);
	both("hidden games", plainCard, [] { more("Hidden games"); CHECK(at_("Hidden games") == "Hidden games=Show~[Change]"); }, [] { ms().showHidden = true; }); CHECK(rowNew == 1);
	begin("GBA"); todays.insert(YourDsi::Gba); open(); CHECK(at_("GBA mode") == "GBA mode[Start]");
	begin("the card goes out and in"); open(); slotIs = YourDsi::Slot::None; agains = 0; pass(1); CHECK(agains == 1 && at_("Game card") == "Game card=Not found[]"); TileLine none; up->line(find("Game card"), none); CHECK(none.pale); CHECK(press("Game card") && !asked); slotIs = YourDsi::Slot::In; pass(1); CHECK(at_("Game card") == "Game card[Play]"); agains = 0; pass(9); CHECK(!agains);
	begin("a card that does not answer"); answers = false; open(); more("Clock"); CHECK(press("Game card") && asked == 1 && at_("Game card") == "Game card=Not found[]" && !saves);
	begin("a new folder"); open(); more("Clock"); CHECK(!press("New folder") && TilePages::out() == YourDsi::NewFolder && later && !saves); folderHere = false; open(); CHECK(page().find("New folder") == std::string::npos); TilePages::drop();
	begin("two cards"); slotIs = YourDsi::Slot::Other; open(); CHECK(at_("Flashcard") == "Flashcard[Open]" && !press("Flashcard") && TilePages::out() == YourDsi::Card && !asked);
	begin("SELECT closes it as the menu does it"); open(); YourDsi::front = false; pass(1); CHECK(YourDsi::front); more("Clock"); TilePages::drop(); CHECK(later && !saves && !TilePages::isOpen()); open(); press("Theme"); YourDsi::front = false; pass(1); CHECK(!YourDsi::front); TilePages::drop();
	for (const std::string &card : {never, neverOff, chosen, plainCard, std::string("[SRLOADER]\r\nPORCHLIGHT_SPLASH = 0\r\nDSI_SPLASH = 3\r\nDSI_SPLASH_AUTO_SKIP = 0\r\n")}) {
		// Settings has two lines for it: the DSi's picture, by number, and Porchlight's own. From each answer to each other one, and on over all of them.
		static int first; begin("startup", card); first = ms().dsiSplash > 0 ? ms().dsiSplash : ms().dsiSplashOnCard > 0 ? ms().dsiSplashOnCard : 1;
		const auto now = [] { return ms().porchlightSplash ? ms().dsiSplash ? 2 : 0 : ms().dsiSplash ? 1 : 3; }; static int from; from = now(); static const char *const words[] = {"Porchlight", "DSi", "Both", "None"};
		for (int n = 1; n < 4; ++n) for (int way : {1, -1}) {
			static int steps, to; steps = way > 0 ? n : n - 4; to = (from + n) % 4; const std::string name = std::string("startup, from ") + words[from] + " to " + words[to] + " on " + card.substr(11, 30); static std::string keep; keep = name;
			both(keep.c_str(), card, [] { more("Startup screen", steps); CHECK(at_("Startup screen") == std::string("Startup screen=") + words[to] + "~[Change]"); },
			     [] { for (int s = 0; s != steps; s += steps > 0 ? 1 : -1) { const int k = (from + s + (steps > 0 ? 1 : -1) + 4) % 4, logo = k == 1 || k == 2 ? first : 0; if (ms().dsiSplash != logo) { ms().dsiSplash = logo; introLogoChanged(0, logo); } ms().porchlightSplash = k == 0 || k == 2; } });
		}
		static std::string card_; card_ = card; both("startup, once round", card_, [] { more("Startup screen", 4); }, [] {}, false);
	}
	both("one screen: Porchlight's picture cannot play", "[SRLOADER]\r\nMACRO_MODE = 1\r\nDSI_SPLASH = 0\r\n", [] { CHECK(at_("Startup screen") == "Startup screen=None~[Change]"); more("Startup screen"); CHECK(at_("Startup screen") == "Startup screen=DSi~[Change]"); }, [] { ms().dsiSplash = 1; introLogoChanged(0, 1); });
	const int method[] = {0, 1, 2}; for (int n = 1; n < 3; ++n) { static int steps, to; steps = n; to = method[n]; both("sort", plainCard, [] { more("Sort by", steps); }, [] { ms().sortMethod = W::TSortMethod(to); }); }
	both("sort by custom, nothing laid by hand: looked at only", chosen, [] { CHECK(at_("Sort by") == "Sort by=Name~[Change]"); more("Clock"); }, [] { ms().show12hrClock = true; });
	begin("sort, a folder laid by hand"); row = {true, false, true}; open(); CHECK(at_("Sort by") == "Sort by=Custom~[Change]"); std::string round; for (int i = 0; i < 5; ++i) { more("Sort by"); round += at_("Sort by").substr(8, 5); } CHECK(round == "Name~RecenMost File Custo" && line("SORT_METHOD") == "(none)"); back(); CHECK(line("SORT_METHOD") == "3");
	begin("grouping"); open();
 for(const auto v: {"Genre","A to Z","All games","My folders"}) { more("Group by"); CHECK(at_("Group by")==std::string("Group by=")+v+"~[Change]"); }
 more("Group by",-1); CHECK(grouping==3); more("Group by"); back(); CHECK(libWrites==1);
 begin("folders"); open(); more("Show in folders"); CHECK(at_("Show in folders") == "Show in folders=All files~(Includes hidden games)[Change]"); more("Show in folders", -1); more("Show in folders"); back(); CHECK(!browseGames && libWrites == 1);

	// ---- languages: every one, on a card where the games have their own
	begin("languages"); open(); press("Language"); CHECK(up->lines() == 35 && at == find("English") && one(0) == "Same as DSi=English(The menu will restart)[Use]" && at_("English") == "English=In use*[]" && at_("한국어") == "한국어(The menu will restart)[Use]");
	CHECK(key(TileDid::Press, find("English")) && !saves); back(); CHECK(at_("Language") == "Language=English(Also used in some games)[Open]");
	person.language = 3; ms().guiLanguage = ms().gameLanguage = ms().titleLanguage = W::ELangDefault; press("Language"); CHECK(at == 0 && one(0) == "Same as DSi=Deutsch*[]"); back(); CHECK(at_("Language").rfind("Language=Deutsch(", 0) == 0);
	for (const Lang &l : settingsLanguages) {
		static const Lang *now; now = &l; const int i = place(now);
		begin("languages, as in Settings"); open(YourDsi::languages().page); CHECK(up->lines() == 35); TileLine t; up->line(i, t); std::string is = plain(t.word), want = i ? l.name : "Same as DSi"; if (l.is == W::ELangKazakh) is.erase(0, 2), want.erase(0, 2); if (is != want) { printf("FAILED language %d: %s, in Settings %s\n", i, is.c_str(), want.c_str()); ++bad; }
		static const std::string old = "[SRLOADER]\r\nLANGUAGE = 27\r\nTITLELANGUAGE = 0\r\n\r\n[NDS-BOOTSTRAP]\r\nLANGUAGE = 0\r\n";
		both(("language " + l.name).c_str(), old, [] { press("Language"); CHECK(!key(TileDid::Press, place(now)) && TilePages::out() == YourDsi::Again); }, [] { ms().guiLanguage = W::TLanguage(now->is); ms().gameLanguage = ms().titleLanguage = W::languageForGames(ms().guiLanguage); });
	}
	begin("the games have another language", "[SRLOADER]\r\nLANGUAGE = 1\r\nTITLELANGUAGE = 1\r\n\r\n[NDS-BOOTSTRAP]\r\nLANGUAGE = 0\r\n"); open(YourDsi::languages().page); CHECK(at_("English") == "English=In use*(The menu will restart)[Use]"); CHECK(!press("English") && ms().gameLanguage == 1);

	// ---- a card that takes nothing
	for (int why : {ENOSPC, EIO}) {
		const char *const says = why == ENOSPC ? "Couldn't save your changes/SD card full/Leave anyway | Try again[OK]" : "Couldn't save your changes/Check your SD card on a computer/Leave anyway | Try again[OK]"; const std::string sayB = std::string(says).replace(std::string(says).find("Leave anyway"), 12, "Back");
		begin("refused on the way out"); open(); more("Clock"); refuses = why; CHECK(back()); SAYS(says); CHECK(get(S) == plainCard && later); CHECK(key(TileDid::Press, 0)); SAYS(says); refuses = 0; CHECK(!key(TileDid::Press, 0) && line("SHOW_12H_CLOCK") == "0" && TilePages::out() == 0);
		begin("refused, and left"); open(); more("Clock"); refuses = why; back(); CHECK(!back() && later && !ms().show12hrClock && get(S) == plainCard);
		begin("refused, no memory for the message"); open(); more("Clock"); refuses = why; noMemory = 1; back(); CHECK(TilePages::isOpen()); CHECK(!back() && later);
		begin("refused while it lies still"); open(); more("Clock"); refuses = why; pass(200); CHECK(saves == 1 && page().rfind("Your DSi", 0) == 0); back(); SAYS(says); refuses = 0; key(TileDid::Press, 0); CHECK(line("SHOW_12H_CLOCK") == "0");
		begin("refused, then the console's settings"); open(); more("Clock"); refuses = why; pass(60); CHECK(press("DSi System Settings")); SAYS(sayB.c_str()); CHECK(back() && at_("Clock") == "Clock=24-hour~[Change]"); CHECK(!press("DSi System Settings") && TilePages::out() == YourDsi::System);
		begin("the same, and the card takes it after all"); open(); more("Clock"); refuses = why; press("DSi System Settings"); refuses = 0; CHECK(!key(TileDid::Press, 0) && TilePages::out() == YourDsi::System && line("SHOW_12H_CLOCK") == "0" && !later);
		begin("refused, a language"); open(); press("Language"); refuses = why; CHECK(press("Deutsch")); SAYS(sayB.c_str()); CHECK(ms().guiLanguage == 1 && ms().gameLanguage == 1); key(TileDid::Press, 0); SAYS(sayB.c_str()); back(); CHECK(at_("Deutsch") == "Deutsch(The menu will restart)[Use]" && at_("English") == "English=In use*[]"); refuses = 0; CHECK(!press("Deutsch") && line("LANGUAGE") == "3");
		begin("refused, the reset"); open(); more("Clock"); press("Reset settings"); refuses = why; CHECK(key(TileDid::Press, 1)); SAYS(why == ENOSPC ? "Couldn't reset settings/SD card full/Back" : "Couldn't reset settings/Check your SD card on a computer/Back"); CHECK(back()); refuses = 0; CHECK(!ms().unread); back(); CHECK(line("SHOW_12H_CLOCK") == "0");
	}
	begin("the list is full, the settings are not"); open(); more("Show in folders"); libFull = true; back(); SAYS("Couldn't save your changes/SD card full/Leave anyway | Try again[OK]");
	begin("written while it lies still"); open(); more("Clock"); pass(10); held = 1; pass(50); CHECK(!saves); held = 0; cardIsFree = false; pass(50); CHECK(!saves); cardIsFree = true; pass(1); CHECK(saves == 1 && line("SHOW_12H_CLOCK") == "0"); pass(100); back(); CHECK(saves == 1);

	// ---- the reset
	begin("the reset, not wanted"); open(); more("Clock"); press("Reset settings"); SAYS("Reset settings?/Your games and saves won't change/Back | Cancel[OK] | Reset[OK]"); key(TileDid::Press, 0); CHECK(at == find("Reset settings")); back(); CHECK(line("SHOW_12H_CLOCK") == "0");
	begin("the reset", plainCard.substr(0, 12) + "SAVE_LOCATION = 1\r\n" + plainCard.substr(12)); open(); more("Clock"); press("Reset settings"); CHECK(!key(TileDid::Press, 1) && TilePages::out() == YourDsi::Fresh); { const std::string fresh = get(S); CHECK(fresh.find("SAVE_LOCATION = 1") != fresh.npos && fresh.find("CLOCK") == fresh.npos && fresh.find("DSI_THEME") == fresh.npos); CHECK(!later && !ms().saveSettings() && get(S) == fresh); }

	// ---- brightness: a scale with two ends, kept by the console
	begin("brightness"); open(); more("Brightness", 2); CHECK(light == 4 && at_("Brightness") == "Brightness=5 / 5~[Change]"); more("Brightness"); CHECK(light == 4 && lightSets == 2); more("Brightness", -9); CHECK(light == 0 && lightSets == 6); light = 3; agains = 0; pass(1); CHECK(agains == 1 && at_("Brightness") == "Brightness=4 / 5~[Change]"); back(); CHECK(!saves);
	begin("brightness not known yet"); light = -1; open(); CHECK(at_("Brightness") == "Brightness[Change]"); more("Brightness"); CHECK(!lightSets); light = 1; pass(1); CHECK(at_("Brightness") == "Brightness=2 / 5~[Change]");

	// ---- themes
	begin("one theme"); open(); press("Theme"); SAYS("Theme//Back | white=In use*[]"); CHECK(films == 1); pass(100); CHECK(ahead == "-"); CHECK(key(TileDid::Press, 0) && used.empty() && !saves); back(); CHECK(at_("Theme") == "Theme=white[Open]"); back();
	theme("ポケモン"); theme("Zelda ★ Night"); theme("a name that is much too long for any tile and goes on and on until nobody reads it"); theme(".hidden"); theme("Café"); put(T("a file.txt").c_str(), "x");
	begin("names"); open(); press("Theme"); SAYS("Theme//Back | a name that is much too long for any tile and goes on and on until nobody reads it[Use] | Café[Use] | white=In use*[] | Zelda Night[Use] | Theme 5[Use]"); CHECK(at == 2);
	at = 3; pass(19); CHECK(ahead == "-"); rest = false; pass(1); rest = true; pass(21); CHECK(ahead == "Zelda ★ Night"); fits = 1; agains = 0; pass(5); CHECK(!agains); CHECK(!key(TileDid::Press, 3) && TilePages::out() == YourDsi::Theme && used == "now Zelda ★ Night" && ahead != "" && !saves);
	begin("it needs the restart"); open(); press("Theme"); at = 4; pass(21); CHECK(ahead == "ポケモン"); fits = 0; agains = 0; pass(3); CHECK(agains == 1 && one(4) == "Theme 5(The menu will restart)[Use]" && one(3) == "Zelda Night[Use]"); CHECK(!key(TileDid::Press, 4) && TilePages::out() == YourDsi::Again && line("DSI_THEME") == "ポケモン" && used.empty());
	begin("no room for it: said first, done with the next press"); comes = false; open(); press("Theme"); CHECK(key(TileDid::Press, 1) && one(1) == "Café(The menu will restart)[Use]" && !saves && used.empty()); CHECK(!key(TileDid::Press, 1) && TilePages::out() == YourDsi::Again && line("DSI_THEME") == "Café");
	begin("A before it is known, and it does not fit"); fitsNow = false; open(); press("Theme"); CHECK(key(TileDid::Press, 1) && one(1) == "Café(The menu will restart)[Use]");
	begin("no circle here"); circle = false; open(); press("Theme"); CHECK(!key(TileDid::Press, 1) && TilePages::out() == YourDsi::Theme && used == "later Café");
	begin("looked at and left"); open(); press("Theme"); at = 1; pass(25); CHECK(ahead == "Café"); back(); CHECK(ahead == "" && at_("Theme") == "Theme=white[Open]"); back();
	begin("refused, a theme"); open(); more("Clock"); press("Theme"); fits = 0; at = 1; pass(25); refuses = ENOSPC; CHECK(key(TileDid::Press, 1)); SAYS("Couldn't save your changes/SD card full/Back | Try again[OK]"); CHECK(ms().dsi_theme == "white"); back(); refuses = 0; CHECK(one(2) == "white=In use*[]"); back(); back(); CHECK(line("DSI_THEME") == "white" && line("SHOW_12H_CLOCK") == "0");
	both("a theme, as Settings", plainCard, [] { press("Theme"); fits = 0; at = 1; pass(25); key(TileDid::Press, 1); }, [] { ms().dsi_theme = "Café"; });
	begin("no folder of that name: the built-in look shows, and it is called Default", "[SRLOADER]\r\nDSI_THEME = dark\r\n"); open(); CHECK(at_("Theme") == "Theme=Default[Open]"); press("Theme"); CHECK(at_("Default") == "Default=In use*[]" && at == find("Default") && page().find("dark") == std::string::npos);
	begin("a name with no letter we have, in use", "[SRLOADER]\r\nDSI_THEME = ポケモン\r\n"); open(); CHECK(one(0) == "Theme[Open]");
	for (int i = 0; i < 75; ++i) theme("Theme pack " + std::to_string(i));
	begin("eighty"); open(); press("Theme"); CHECK(up->lines() == 80 && at == find("white")); CHECK(back() && at == 0); back();
	begin("no memory for the list"); open(); noMemory = 1; press("Theme"); CHECK(page().rfind("Your DSi", 0) == 0);
	if (TilePages::isOpen()) TilePages::drop();
	printf(bad ? "%d FAILED\n" : "ok\n", bad); return bad != 0;
}

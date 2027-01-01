// "More settings", opened from "Your DSi" (yourDsi.h), and the pages out of it. Every line that was in Settings and is not on "Your DSi" itself: the same
// keys, in the same files, with the same values. Not in Home yet.
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
#include "yourDsi.h"
#include "tileAsk.h"
#include "common/bootstrapsettings.h"
#include "common/colorTableRead.h"
#include "common/firmFile.h"
#include "common/flashcard.h"
#include "common/gbarunner2settings.h"
#include "common/inifile.h"
#include "common/legacyFifoCompat.h"
#include "common/logging.h"
#include "common/lumaAutoboot.h"
#include "common/settingsInput.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "myDSiMode.h"
#include "pageNews.h"
#include "pageWords.h"
#include "tileTextPage.h"
#include "updateWords.h"
#include "../graphics/ThemeConfig.h"
#include "../iconTitle.h"
#include "../language.h"
#include "../navInput.h"
#include "../navLibrary.h"
#include "../themeLive.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <new>
#include <optional>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

extern bool widescreenFound;
extern volatile u32 vblankCount;
namespace {
using namespace YourDsi;
typedef TWLSettings T;
typedef std::vector<std::string> Names;
std::u16string w(const std::string &s) { return pageWords(s); }

// ---- what waits to be written
enum Where : u8 { Menu = 1, Games = 2, Gba = 4 };        // the menu's file, the loader's, the GBA player's
struct Due { u8 files = 0; bool refused = false, told = false; } due;
bool otherRow;                                         // other games are to be seen, once the row is back
// What the row behind the page was made with. Another photo setting or font: the theme once more (themeLive.h); the others: the row is read again.
struct Behind {
	std::string look; std::array<int, 2> icons, row;
	static Behind now() {
		return {std::string(ms().showPhoto && tc().renderPhoto() ? "photo" : "") + (ms().useThemeFont ? "" : "/" + ms().font),
		        {ms().showCustomIcons, ms().animateDsiIcons}, {ms().showDirectories, ms().hideEmptyBoxes}};
	}
};
std::optional<Behind> rowWas;                          // since the page came
std::optional<int> limitedWas;                         // since the menu started: only a program that starts takes it
void look() { filmStops(); themeLookAhead(Behind::now().look != rowWas->look); }    // beside a film it would never be ready
GBAR2Settings &gba() { return gs(); }
Kept keepAll() {
	if (!(due.files & (Menu | Games | Gba))) return Kept::Yes;
	const Kept k = keep(true);
	if (k != Kept::Yes) return k;
	errno = 0;
	if ((due.files & Games) && !bs().saveSettings()) return errno == ENOSPC ? Kept::Full : Kept::No;
	if (due.files & Gba) gba().saveSettings();
	due = {};
	return Kept::Yes;
}
void changed(u8 where) { due.files |= where & (Menu | Games | Gba); due.refused = due.told = false; }

struct Page : TileSheet {
	int still = 0;
	Page(const std::string &t) { title = w(t); back = w(STR_BACK); }
	bool pass() override {
		const bool free = cardFree();
		themeLiveService(free, !keysHeld(), false);
		still = keysHeld() || !TilePage::stands() ? 0 : still + 1;
		if (due.files && !due.refused && free && still >= 20) due.refused = keepAll() != Kept::Yes;       // a card that refuses is asked again on the way out
		return false;
	}
};

// ---- one line
struct Answer { int is; const std::string *word; const char *plain = nullptr; std::u16string say() const { return word ? w(*word) : w(plain); } };
struct Line {
	enum Kind : u8 { Switch, Turns, Lists, Opens, Does } kind = Switch;
	const std::string *word = nullptr;
	bool *yes = nullptr; int *is = nullptr;             // whose value it is
	u8 where = Menu;
	std::vector<Answer> of;
	const std::string *(*say)(int) = nullptr;           // the second line: only what one cannot know
	void (*then)() = nullptr;
	std::u16string (*value)() = nullptr;
	TileGo (*open)() = nullptr;
	int now() const { return yes ? *yes : *is; }
	int at() const { for (size_t i = 0; i < of.size(); ++i) if (of[i].is == now()) return i; return -1; }
	void set(int to) const { if (yes) *yes = to; else *is = to; if (then) then(); changed(where); }
};
struct Pick final : Page {                              // one of several, each on its own tile: what nobody should go through by accident
	const Line l;
	Pick(const Line &line) : Page(*line.word), l(line) {}
	int lines() override { return l.of.size(); }
	void line(int i, TileLine &to) override {
		to.word = l.of[i].say(); to.on = i == l.at(); if (l.say) if (const std::string *const s = l.say(l.of[i].is)) to.say = w(*s);
		if (to.on) to.value = w(STR_YD_IN_USE); else to.does = w(STR_TP_USE);
	}
	TileGo press(int i) override { l.set(l.of[i].is); return TileGo::back(); }
};
struct Lines final : Page {
	std::vector<Line> all; bool first = false;
	void (*fill)(Lines &);
	Lines(const std::string &t, void (*f)(Lines &)) : Page(t), fill(f) {}
	~Lines() {
		if (!first || !due.files) return;
		filmStops(); if (keepAll() != Kept::Yes) writeLater();
	}
	void comes() override { all.clear(); fill(*this); }
	int lines() override { return all.size(); }
	// ---- what a page is made of
	Line &add(Line::Kind k, const std::string &word, u8 where) { Line l; l.kind = k; l.word = &word; l.where = where; all.push_back(l); return all.back(); }
	void yes(const std::string &word, bool &v, u8 where = Menu, const std::string *(*say)(int) = nullptr, void (*then)() = nullptr) { Line &l = add(Line::Switch, word, where); l.yes = &v; l.say = say; l.then = then; }
	template <class V> void turns(const std::string &word, V &v, std::vector<Answer> of, u8 where = Menu, const std::string *(*say)(int) = nullptr, void (*then)() = nullptr, Line::Kind kind = Line::Turns) {
		static_assert(sizeof(V) == sizeof(bool) || sizeof(V) == sizeof(int));       // some of the settings' enums are one byte: the type says it, not the caller
		Line &l = add(kind, word, where); if constexpr (sizeof(V) == sizeof(bool)) l.yes = reinterpret_cast<bool *>(&v); else l.is = reinterpret_cast<int *>(&v);
		l.of = std::move(of); l.say = say; l.then = then;
	}
	template <class V> void lists(const std::string &word, V &v, std::vector<Answer> of, u8 where = Menu, const std::string *(*say)(int) = nullptr) { turns(word, v, std::move(of), where, say, nullptr, Line::Lists); }
	void opens(const std::string &word, TileGo (*open)(), std::u16string (*value)() = nullptr, const std::string *(*say)(int) = nullptr) { Line &l = add(Line::Opens, word, 0); l.open = open; l.value = value; l.say = say; }
	// ---- and what it does
	void line(int i, TileLine &to) override {
		const Line &l = all[i]; to.word = w(*l.word); const int at = l.kind == Line::Opens ? 0 : std::max(0, l.at());
		if (l.say && l.kind != Line::Lists) if (const std::string *const s = l.say(l.kind == Line::Opens ? 0 : l.now())) to.say = w(*s);
		switch (l.kind) {
		case Line::Switch: to.on = l.now(); to.value = w(to.on ? STR_ON : STR_OFF); to.does = w(to.on ? STR_TP_TURN_OFF : STR_TP_TURN_ON); break;
		case Line::Turns: to.value = l.of[at].say(); to.does = w(STR_TP_CHANGE); to.turns = true; break;
		case Line::Lists: to.value = l.of[at].say(); to.does = w(STR_TP_OPEN); break;
		default: if (l.value) to.value = l.value(); to.does = w(STR_TP_OPEN);
		}
	}
	bool turn(int i, int by) override {
		const Line &l = all[i];
		if (l.kind == Line::Switch) l.set(!l.now());
		else if (l.kind == Line::Turns) { const int n = l.of.size(); l.set(l.of[(std::max(0, l.at()) + by + n) % n].is); }
		else return false;
		still = 0; return true;
	}
	TileGo press(int i) override {
		const Line l = all[i];
		if (l.kind == Line::Lists) return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) Pick(l)), std::max(0, l.at()));
		if (l.kind == Line::Opens) return l.open();
		turn(i, 1); return {};
	}
	static TileGo leaveSaved() {                       // back, once all is written; the message stands in the page's place
		const Kept k = keepAll();
		if (k == Kept::Yes) return TileGo::back();
		auto p = notSaved(k, w(STR_YD_LEAVE), leaveSaved);
		return p ? TileGo::instead(std::move(p)) : TileGo::back();
	}
	TileGo closes() override { return first && due.files ? leaveSaved() : TileGo::back(); }
};
TileGo page(const std::string &title, void (*fill)(Lines &)) { return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) Lines(title, fill))); }
template <const std::string *S> const std::string *says(int) { return S; }

// ---- files on the card, one of them in use
const char *root() { return sys().isRunFromSD() ? "sd:" : "fat:"; }
std::string at(const char *path) { return std::string(root()) + path; }
Names found(const std::string &folder, const char *end) {
	Names all;
	if (DIR *const d = opendir(folder.c_str())) {
		while (const dirent *const e = readdir(d)) {
			const size_t n = strlen(e->d_name), m = strlen(end);
			if (e->d_name[0] == '.' || (m && (n <= m || strcasecmp(e->d_name + n - m, end)))) continue;
			all.emplace_back(e->d_name);
		}
		closedir(d);
	}
	std::sort(all.begin(), all.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
	return all;
}
bool same(const std::string &a, const std::string &b) { return !strcasecmp(a.c_str(), b.c_str()); }      // the card makes no difference between them
struct Files : Page {
	Names names, words; int set = -1;                   // words: what stands on the tile, where it is not the name
	Files(const std::string &t) : Page(t) {}
	int lines() override { return names.size(); }
	void line(int i, TileLine &to) override {
		to.word = w(words[i]); to.on = i == set;
		if (to.on) to.value = w(STR_YD_IN_USE); else to.does = w(STR_TP_USE);
	}
	void take(const std::string &name, const std::string &word, bool is) { if (is) set = names.size(); names.push_back(name); words.push_back(word); }
	static TileGo open(Files *p) { const int l = p ? std::max(0, p->set) : 0; return TileGo::open(std::unique_ptr<TileSheet>(p), l); }
	TileGo again(std::function<void()> undo) {          // the menu reads it as it starts, and starts now. Not written: as it was, and a message
		changed(Menu); const Kept k = keepAll();
		if (k == Kept::Yes) return TileGo::leave(Again);
		undo();
		return TileGo::open(notSaved(k, w(STR_BACK), [] { return TileGo::back(); }));
	}
};
struct Font final : Files {
	Font() : Files(STR_MO_FONT) {
		take("", STR_TH_THEME, ms().useThemeFont);
		for (const std::string &n : found(at("/_nds/TWiLightMenu/extras/fonts"), "")) take(n, n, !ms().useThemeFont && same(n, ms().font));
	}
	TileGo press(int i) override {
		ms().useThemeFont = !i; if (i) ms().font = names[i];
		look(); changed(Menu);
		return TileGo::back();
	}
};
// The color filter is a file of its own, beside the filters: its name in it, no file without one.
std::string filterFile() { return at("/_nds/colorLut/currentSetting.txt"); }
std::string filterNow() {
	char t[128] = {};
	if (FILE *const f = fopen(filterFile().c_str(), "rb")) { fread(t, 1, sizeof t - 1, f); fclose(f); }
	return t;
}
bool filterSet(const std::string &name) {
	const std::string file = filterFile();
	if (name.empty()) return !remove(file.c_str()) || access(file.c_str(), F_OK);
	FILE *const f = fopen(file.c_str(), "wb"); if (!f) return false;
	const bool whole = fwrite(name.data(), 1, name.size(), f) == name.size(); firmFile(f, file.c_str());
	return !fclose(f) && whole;
}
struct Filter final : Files {
	Filter() : Files(STR_MO_FILTER) {
		const std::string now = filterNow(); take("", STR_OFF, now.empty());
		for (std::string n : found(at("/_nds/colorLut"), ".lut")) { struct stat st; const bool whole = !stat(at(("/_nds/colorLut/" + n).c_str()).c_str(), &st) && st.st_size == 0x10000; n.resize(n.size() - 4); if (whole && !same(n, "Default")) take(n, n, same(n, now)); }      // that one changes nothing: "Off"
		if (set < 0) set = 0;                          // its file is gone: the menu shows none
	}
	void line(int i, TileLine &to) override { Files::line(i, to); if (!to.on) to.say = w(STR_YD_RESTARTS); }
	TileGo press(int i) override {
		errno = 0; const std::string was = names[set]; filmStops();
		if (!filterSet(names[i])) { const Kept k = errno == ENOSPC ? Kept::Full : Kept::No; filterSet(was); return TileGo::open(notSaved(k, w(STR_BACK), [] { return TileGo::back(); })); }
		return again([was] { filterSet(was); });
	}
};
struct Picture final : Files {                          // Unlaunch's
	Picture() : Files(STR_MO_BACKGROUND) { for (const std::string &n : found("sd:/_nds/TWiLightMenu/unlaunch/backgrounds", ".gif")) take(n, n, same(n, ms().unlaunchBg)); }
	void line(int i, TileLine &to) override { Files::line(i, to); to.say = w(STR_MO_BACKGROUND_WHY); }
	TileGo press(int i) override { ms().unlaunchBg = names[i]; changed(Menu); return TileGo::back(); }
};

// ---- the buttons one holds in a game
std::u16string buttons(u32 keys) {
	constexpr struct { u32 key; const char16_t *sign; } all[] = {{KEY_L, u"\uE004"}, {KEY_R, u"\uE005"}, {KEY_UP, u"UP"}, {KEY_DOWN, u"DOWN"}, {KEY_LEFT, u"LEFT"}, {KEY_RIGHT, u"RIGHT"},
		{KEY_START, u"START"}, {KEY_SELECT, u"SELECT"}, {KEY_A, u"\uE000"}, {KEY_B, u"\uE001"}, {KEY_X, u"\uE002"}, {KEY_Y, u"\uE003"}};
	std::u16string t;
	for (const auto &k : all) if (keys & k.key) { if (!t.empty()) t += u' '; t += k.sign; }
	return t;
}
struct Hold final : Page {                              // the tile shows what is held; after a second it is taken
	static constexpr u32 Any = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_START | KEY_SELECT;
	const bool swap; u32 held = 0, since = 0; bool stays = false;      // stays: what was taken, or refused, stands until every button is up
	std::u16string said;
	Hold(bool s) : Page(s ? STR_MO_SWAP_BUTTONS : STR_MO_HOME_BUTTONS), swap(s) {}
	int &is() const { return swap ? bs().screenSwapHotkey : bs().bootstrapHotkey; }
	static const std::string &user(u16 action) {
		return action == NavArb::ActGameHome ? STR_MO_USED_HOME : action == NavArb::ActGameScreenSwap ? STR_MO_USED_SWAP : action == NavArb::ActGameReturnToMenu ? STR_MO_USED_MENU : action == NavArb::ActGameReset ? STR_MO_RESTART : STR_MO_USED_VOLUME;
	}
	static bool some(u32 k) { return k & (k - 1); }
	int lines() override { return 1; }
	void line(int, TileLine &to) override { to.word = buttons(some(held) ? held : is()); to.say = said.empty() ? w(STR_MO_HOLD) : said; }
	TileGo closes() override { return some(keysHeld() & Any) ? TileGo() : TileGo::back(); }      // B may be one of them
	bool pass() override {
		Page::pass();
		const u32 k = keysHeld() & Any;
		if (stays) { if (!k) { stays = false; held = 0; return true; } return false; }
		if (k != held) { const bool shows = some(k) || some(held); held = k; since = vblankCount; if (some(k)) said.clear(); return shows; }
		if (!some(k) || vblankCount - since < 60) return false;
		stays = true;
		NavArb::Row rows[SettingsInput::MaxGameRows]; int home = -1, other = -1;
		const unsigned n = SettingsInput::gameHotkeyRows(rows, SettingsInput::MaxGameRows, bs().bootstrapHotkey, bs().screenSwapHotkey, &home, &other);
		if (const int by = SettingsInput::gameHotkeyClash(rows, n, k, swap ? other : home, SettingsInput::hotkeyConditions(bs().preciseVolumeControl)); by != -1) { said = by < 0 ? w(STR_MO_HOLD) : tileNamed(w(STR_MO_USED), w(user(rows[by].action)), 226); TileHost::sound(TileDid::Bump); return true; }
		is() = k; changed(Games); said = w(STR_MO_BUTTONS_SET); TileHost::sound(TileDid::Press);
		return true;
	}
};

// ---- the second lines
const std::string *filterSays(int) { return &STR_MO_FILTER_WHY; }
const std::string *savesSay(int is) { return is == T::EGamesFolder ? &STR_MO_SAVES_SLOTS : &STR_MO_SAVES_STAY; }
const std::string *startSays(int is) { return is == T::EDirect ? &STR_MO_CARD_START_WHY : &STR_MO_CARD_START_HOME; }
const std::string *emulatorsSay(int dsMode) { return dsMode ? nullptr : &STR_MO_RUN_IN_WHY; }
const std::string *regionSays(int is) { return is == T::ERegionDefault ? &STR_MO_REGION_WHY : nullptr; }

void lights() { fifoSendValue32(FIFO_USER_02, 0x4C540000 | (ms().wifiLed ? 0x1300 : 0x1200) | (ms().powerLedColor ? 0xFF : 0)); }       // as at the menu's start
bool there(const char *path) { return !access(at(path).c_str(), F_OK); }
bool dsi() { return ms().consoleModel < 2; }             // and no 3DS
bool lights3() { return dsiFeatures() && !sys().i2cBricked() && dsi(); }
bool oldGba() { return !there("/_nds/TWiLightMenu/emulators/GBARunner3.nds"); }
bool emulators() { return there("/_nds/TWiLightMenu/addons/Virtual Console"); }
const std::string &sdName() { return ms().showMicroSd ? STR_YD_MICRO_SD : STR_YD_SD_CARD; }

const std::string *changesSay(int is) { return is == 2 ? &STR_MO_MENU_CHANGES_WHY : nullptr; }
void fillUnlaunch(Lines &p) {
	p.opens(STR_MO_BACKGROUND, [] { return Files::open(new (std::nothrow) Picture); }, [] { return w(ms().unlaunchBg.substr(0, ms().unlaunchBg.rfind('.'))); }, says<&STR_MO_BACKGROUND_WHY>);
	p.turns(STR_MO_MENU_CHANGES, ms().removeLauncherPatches, {{0, &STR_OFF}, {1, &STR_MO_FULL}, {2, &STR_DEFAULT}}, Menu, changesSay);
}
bool &hiya() { static bool is; return is; }              // hiyaCFW starts Porchlight, by a file of its own
const char *const HiyaFile = "sd:/hiya/autoboot.bin";
void hiyaSet() {                                         // as Settings did it
	static const u8 file[32] = {0x54, 0x4c, 0x4e, 0x43, 0x01, 0x18, 0x87, 0xeb, 0x41, 0x4c, 0x52, 0x53, 0x04, 0x00, 0x03, 0x00, 0x41, 0x4c, 0x52, 0x53, 0x04, 0x00, 0x03, 0x00, 0x17};
	if (!hiya()) { if (remove(HiyaFile) && !access(HiyaFile, F_OK)) hiya() = true; return; }
	FILE *const f = fopen(HiyaFile, "wb"); if (!f) { hiya() = false; return; }
	fwrite(file, 1, sizeof file, f); firmFile(f, HiyaFile); fclose(f);
	CIniFile ini("sd:/hiya/settings.ini"); ini.SetInt("HIYA-CFW", "TITLE_AUTOBOOT", 1); ini.SaveIniFile("sd:/hiya/settings.ini");
}
void photos(Lines &p) {
	const bool shared = !access("sd:/shared1", F_OK);
	p.turns(shared ? STR_MO_NAND_AT : STR_MO_PHOTOS_AT, bs().sdNand, {{true, &sdName()}, {false, shared ? &STR_SYSTEM : &STR_MO_NAND}}, Games);
}
const char *const Luma = "sd:/luma/config.ini";          // a 3DS
TileGo luma() {
	filmStops();
	if (!lumaAutobootDsi(Luma)) return TileGo::open(tileSay(w(STR_YD_NOT_SAVED), why(Kept::No)));
	return TileGo::open(tileSay(w(STR_MO_LUMA_SET), w(STR_MO_LUMA_BACK)));
}
void limited() {                                         // Settings' defaultExitHandler()
	if (sys().arm7SCFGLocked() || ms().limitedMode <= 0) return;
	*(vu32 *)0x02FFFD0C = ms().limitedMode == 2 ? 0x4E44544C : ms().limitedMode == 3 ? 0x6D44544C : 0x4D44544C;
	*(vu32 *)0x020007F0 = 0x4D44544C;
}
void fillAdvanced(Lines &p) {
	const bool sd = sdFound();
	if (sd) p.turns(STR_MO_CARD_NAME, ms().showMicroSd, {{true, &STR_YD_MICRO_SD}, {false, &STR_YD_SD_CARD}});
	p.yes(STR_MO_CUSTOM_ICONS, ms().showCustomIcons, Menu); p.yes(STR_MO_ANIMATED_ICONS, ms().animateDsiIcons, Menu);
	p.yes(STR_MO_REGION_FREE, ms().useRomRegion);
	p.lists(STR_MO_LOADER, ms().bootstrapFile, {{1, &STR_NIGHTLY}, {0, &STR_RELEASE}}, Menu, says<&STR_MO_LOADER_WHY>);
	if (sd && dsi()) p.lists(STR_MO_MENU_FILE, ms().launcherApp, {{-1, &STR_NONE}, {0, nullptr, "00000000.app"}, {1, nullptr, "00000001.app"}, {2, nullptr, "00000002.app"}, {3, nullptr, "00000003.app"}, {4, nullptr, "00000004.app"},
		{5, nullptr, "00000005.app"}, {6, nullptr, "00000006.app"}, {7, nullptr, "00000007.app"}, {8, nullptr, "00000008.app"}, {9, nullptr, "launcher.dsi"}}, Menu, says<&STR_MO_MENU_FILE_WHY>);
	if (sd) {
		std::vector<Answer> of; if (dsi()) of.push_back({T::ERegionDefault, &STR_MO_REGION_AUTO});
		for (const Answer &a : {Answer{T::ERegionJapan, &STR_MO_JAPAN}, {T::ERegionUSA, &STR_MO_USA}, {T::ERegionEurope, &STR_MO_EUROPE}, {T::ERegionAustralia, &STR_MO_AUSTRALIA}, {T::ERegionChina, &STR_MO_CHINA}, {T::ERegionKorea, &STR_MO_KOREA}}) of.push_back(a);
		p.lists(STR_MO_CONSOLE_REGION, ms().sysRegion, std::move(of), Menu, regionSays);
	}
	if (sd && isDSiMode() && !sys().arm7SCFGLocked()) { p.yes(STR_MO_SCFG, ms().slot1SCFGUnlock); p.yes(STR_MO_SD_IN_SLOT, ms().slot1AccessSD); p.yes(STR_MO_SLOT_ACCESS, ms().secondaryAccess, Menu, says<&STR_MO_SLOT_ACCESS_WHY>); }
	if (sd && ms().consoleModel == 0) fillUnlaunch(p);
	if (isDSiMode() && dsi() && !access("sd:/hiya", F_OK)) { hiya() = !access(HiyaFile, F_OK); p.turns(STR_MO_START_WITH, hiya(), {{true, nullptr, "Porchlight"}, {false, &STR_YD_DSI_MENU}}, 0, nullptr, hiyaSet); }
	if (ms().dsiSplash > 0) { p.yes(STR_MO_SKIP_SPLASH, ms().dsiSplashAutoSkip); p.yes(STR_MO_ANNIVERSARY, ms().dsiSplashEasterEggs); }
	if (!navLibraryEnabled() || !navLibraryBrowseGames()) p.turns(STR_MO_FOLDERS, ms().showDirectories, {{true, &STR_MO_SHOW}, {false, &STR_MO_HIDE}}, Menu, says<&STR_MO_FOLDERS_WHY>);
	if (!navLibraryEnabled()) p.turns(STR_MO_EMPTY, ms().hideEmptyBoxes, {{false, &STR_MO_SHOW}, {true, &STR_MO_HIDE}}, Menu);
	if (sd && !flashcardFound()) photos(p);
	if (widescreenFound) p.turns(STR_MO_ASPECT, ms().wideScreen, {{true, nullptr, "16:10"}, {false, nullptr, "4:3"}});
	if (!access(Luma, F_OK)) p.opens(STR_MO_LUMA, luma);
	// ---- only while they are set to something else than what everybody has, to put it back
	if (lights3() && bs().dmaromreadled != BootstrapSettings::ELEDSame) p.turns(STR_MO_LIGHT_TWO, bs().dmaromreadled, {{BootstrapSettings::ELEDSame, &STR_MO_LIGHT_SAME}, {BootstrapSettings::ELEDNone, &STR_NONE},
		{BootstrapSettings::ELEDWifi, &STR_MO_WIFI}, {BootstrapSettings::ELEDPower, &STR_MO_POWER}, {BootstrapSettings::ELEDCamera, &STR_MO_CAMERA}}, Games);
	if (sys().dsiWramAccess() && !sys().dsiWramMirrored()) p.yes(STR_MO_FILTER_SPEED, ms().boostCpuForClut);
	if (bs().b4dsMode) p.turns(STR_MO_LIKE_A_DS, bs().b4dsMode, {{0, &STR_OFF}, {1, &STR_MO_4MB}, {2, &STR_MO_8MB}}, Games);
	if (ms().limitedMode && isDSiMode() && sd && !flashcardFound()) p.turns(STR_MO_LIMITED, ms().limitedMode, {{0, &STR_OFF}, {1, &STR_MO_GENERAL}, {2, nullptr, "Memory Pit"}}, Menu, nullptr, limited);
}
void fillTrouble(Lines &p) {
	const bool sd = sdFound(), open = !sys().arm7SCFGLocked();
	if (isDSiMode() && sd && open) {
		std::vector<Answer> of{{T::EReboot, &STR_MO_RESTART}, {T::EDirect, &STR_DIRECT}}; if (ms().consoleModel == 0) of.push_back({T::EUnlaunch, nullptr, "Unlaunch"});
		p.turns(STR_MO_CARD_START, ms().slot1LaunchMethod, std::move(of), Menu, startSays);
	}
	if (isDSiMode() && ms().consoleModel == 0 && sd) p.yes(STR_MO_SD_WARNING, ms().sdRemoveDetect, Menu, says<&STR_MO_SD_WARNING_WHY>);
	if (sd) p.turns(STR_MO_HOMEBREW, ms().btsrpBootloaderDirect, {{true, &STR_DIRECT}, {false, nullptr, "nds-bootstrap"}}, Menu, says<&STR_MO_HOMEBREW_WHY>);
	if (sd && dsiFeatures() && (!isDSiMode() || open)) p.yes(STR_MO_SLEEP, ms().forceSleepPatch);
	if (dsiFeatures()) p.turns(STR_MO_GAME_REGION, ms().gameRegion, {{T::ERegionDefault, &STR_SYSTEM}, {T::ERegionJapan, &STR_MO_JAPAN}, {T::ERegionUSA, &STR_MO_USA}, {T::ERegionEurope, &STR_MO_EUROPE},
		{T::ERegionAustralia, &STR_MO_AUSTRALIA}, {T::ERegionChina, &STR_MO_CHINA}, {T::ERegionKorea, &STR_MO_KOREA}});
	if (ms().consoleModel == 0 && sd && open) p.turns(STR_MO_DSIWARE, ms().dsiWareBooter, {{1, nullptr, "nds-bootstrap"}, {0, nullptr, "Unlaunch"}});
	p.yes(STR_MO_LOADING_INFO, bs().debug, Games); p.yes(STR_MO_MENU_LOG, ms().logging, Menu, says<&STR_MO_MENU_LOG_AT>, logInit); p.yes(STR_MO_GAME_LOG, bs().logging, Games, says<&STR_MO_GAME_LOG_AT>);
	p.opens(STR_MO_ADVANCED, [] { return page(STR_MO_ADVANCED, fillAdvanced); });
}
void fillGba(Lines &p) {
	p.yes(STR_MO_GBA_SPEED, gba().mainMemICache, Gba); p.yes(STR_MO_GBA_EXTRA, gba().wramICache, Gba);
	p.turns(STR_MO_GBA_START, gba().skipIntro, {{false, &STR_ON}, {true, &STR_OFF}}, Gba);
	p.turns(STR_MO_GBA_SCREEN, gba().bottomScreenPrefered, {{true, &STR_MO_BOTTOM}, {false, &STR_MO_TOP}}, Gba);
	p.yes(STR_MO_GBA_BORDER, gba().frame, Gba); p.yes(STR_MO_GBA_CENTER, gba().centerMask, Gba); p.yes(STR_MO_GBA_COLORS, gba().gbaColors, Gba);
}
void fillEmulators(Lines &p) {
	const std::vector<Answer> two{{T::EColSegaS8DS, nullptr, "S8DS"}, {T::EColSegaColecoDS, nullptr, "ColecoDS"}}; const bool locked = sys().arm7SCFGLocked();
	p.turns(STR_MO_COLECO, ms().colEmulator, two);
	if (!(isDSiMode() && sdFound() && locked)) p.turns(STR_MO_GENESIS, ms().mdEmulator, {{T::EMegaDriveJenesis, nullptr, "jEnesisDS"}, {T::EMegaDrivePico, nullptr, "PicoDriveTWL"}, {T::EMegaDriveHybrid, &STR_MO_HYBRID}});
	p.turns(STR_MO_SG, ms().sgEmulator, two);
	if (isDSiMode() && sdFound() && !locked) p.turns(STR_MO_RUN_IN, ms().smsGgInRam, {{true, &STR_DS_MODE}, {false, &STR_DSI_MODE}}, Menu, emulatorsSay);
}
// The menu's programs from one card to the other. A file is copied beside the old one and takes its place whole; this menu's own is the last, and it starts again then.
struct Copy final : Page {
	std::vector<std::string> files; std::string from, to; size_t done = 0; int which = -1; bool failed = false, ends = false; FILE *in = nullptr, *out = nullptr;
	static constexpr size_t Piece = 0x8000; std::unique_ptr<char[]> piece;       // a little at a refresh: what moves above goes on
	Copy() : Page(STR_MO_COPY) {}
	~Copy() { if (out) stop(false); }
	bool busy() const { return !from.empty(); }
	int lines() override { return 2; }
	void line(int i, TileLine &to) override {
		to.word = w(i ? STR_MO_COPY_FROM : STR_MO_COPY_TO); if (!busy()) to.does = w(STR_MO_COPY_DOES);
		if (busy()) { to.say = w(STR_MO_COPYING); if (i == which) to.value = w(std::to_string(done + 1) + " / " + std::to_string(files.size())); }
		else if (ends) to.say = w(failed ? STR_MO_COPY_NOT : STR_MO_COPIED);
	}
	TileGo press(int i) override {
		filmStops(); from = i ? "fat:" : "sd:"; to = i ? "sd:" : "fat:"; which = i; done = 0; failed = ends = false; files.clear();
		const std::string menu = "/_nds/TWiLightMenu/";
		for (const char *n : {"3dssplash", "imageview", "main", "manual", "slot1launch", "settings"}) files.push_back(menu + n + ".srldr");
		for (const char *n : {"nds-bootstrap-release.nds", "release-bootstrap.ver", "nds-bootstrap-nightly.nds", "nightly-bootstrap.ver"}) files.push_back(std::string("/_nds/") + n);
		if (DIR *const d = opendir((from + menu).c_str())) {
			while (const dirent *const e = readdir(d)) if (const std::string n = e->d_name; n.size() > 10 && n[0] != '.' && !strcasecmp(n.c_str() + n.size() - 10, "menu.srldr") && !same(n, "dsimenu.srldr")) files.push_back(menu + n);
			closedir(d);
		}
		files.push_back(menu + "dsimenu.srldr");
		files.erase(std::remove_if(files.begin(), files.end(), [this](const std::string &n) { return access((from + n).c_str(), F_OK); }), files.end());
		piece.reset(new (std::nothrow) char[Piece]);
		if (files.empty() || !piece) { from.clear(); failed = ends = true; }
		return {};
	}
	TileGo closes() override { return busy() ? TileGo() : TileGo::back(); }
	void stop(bool whole) {                              // this file is at its end. Not whole: the old one stays
		const std::string old = to + files[done], beside = old + ".new"; fclose(in); in = nullptr;
		firmFile(out, beside.c_str()); whole = !ferror(out) && whole; whole = !fclose(out) && whole; out = nullptr;
		if (!whole || (remove(old.c_str()) && !access(old.c_str(), F_OK))) { remove(beside.c_str()); failed = true; }
		else if (rename(beside.c_str(), old.c_str())) failed = true;      // the whole copy stays beside its place
	}
	bool pass() override {
		Page::pass(); if (!busy() || !TilePage::stands()) return false;
		if (!out) {
			in = fopen((from + files[done]).c_str(), "rb"); out = in ? fopen((to + files[done] + ".new").c_str(), "wb") : nullptr;
			if (!out) { if (in) fclose(in); in = nullptr; failed = true; }
		}
		else if (const size_t n = fread(piece.get(), 1, Piece, in); ferror(in) || fwrite(piece.get(), 1, n, out) != n) stop(false);
		else if (n < Piece) stop(true); else return false;
		if (out) return true;
		if (++done < files.size() && !failed) return true;
		const bool own = to == root() && done > files.size() - 1 && !failed; from.clear(); ends = true; piece.reset();
		if (own) { filmStops(); keepAll(); YourDsi::goes(Again); }      // the program that runs has been replaced
		return true;
	}
};
void fillFlashcard(Lines &p) {
	if (sdFound()) {
		p.yes(STR_MO_DSIWARE_TO_SD, ms().dsiWareToSD);
		photos(p);
	}
	std::vector<Answer> of{{T::ENdsBootstrap, nullptr, "nds-bootstrap"}}; if (ms().kernelUseable) of.push_back({T::EKernel, &STR_KERNEL}); of.push_back({T::EPicoLoader, nullptr, "pico"});
	p.turns(STR_MO_GAME_LOADER, ms().fcGameLoader, std::move(of));
	if (oldGba()) p.turns(STR_MO_DLDI, ms().gbar2DldiAccess, {{true, nullptr, "ARM7"}, {false, nullptr, "ARM9"}}, Menu, says<&STR_MO_DLDI_WHY>);
	if (sdFound()) p.opens(STR_MO_COPY, [] { return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) Copy)); });
}

// ---- another menu
struct Style final : Page {
	static constexpr struct { int is; const std::string *word; } all[] = {{T::EThemeDSi, nullptr}, {T::ETheme3DS, &STR_MO_3DS}, {T::EThemeSaturn, &STR_MO_SATURN}, {T::EThemeHBL, &STR_MO_HBL}, {T::EThemeR4, &STR_MO_R4}, {T::EThemeWood, &STR_MO_WOOD}, {T::EThemeGBC, &STR_MO_GBC}};
	Style() : Page(STR_MO_STYLE) {}
	int lines() override { return 8; }
	void line(int i, TileLine &to) override {
		if (i == 7) { to.word = w(STR_MO_ONE_SCREEN); to.value = w(STR_OFF); to.does = w(STR_TP_TURN_ON); to.say = w(STR_MO_ONE_SCREEN_WHY); return; }
		to.word = all[i].word ? w(*all[i].word) : u"Porchlight"; to.on = !i;
		if (to.on) to.value = w(STR_YD_IN_USE); else to.does = w(STR_TP_USE);
	}
	static TileGo go(std::function<void()> undo) {
		const std::string program = at(ms().theme == T::EThemeWood ? "/_nds/TWiLightMenu/akmenu.srldr" : ms().theme == T::EThemeR4 || ms().theme == T::EThemeGBC ? "/_nds/TWiLightMenu/r4menu.srldr" : "/_nds/TWiLightMenu/dsimenu.srldr");
		if (access(program.c_str(), F_OK)) { undo(); return TileGo::instead(notSaved(Kept::No, w(STR_BACK), [] { return TileGo::back(); })); }      // else every start would end there
		changed(Menu | Games); const Kept k = keepAll();
		if (k == Kept::Yes) return TileGo::leave(Another);
		undo();
		return TileGo::instead(notSaved(k, w(STR_BACK), [] { return TileGo::back(); }));
	}
	TileGo press(int i) override {
		if (i == 7) return TileGo::open(tileAsk(w(STR_MO_ONE_SCREEN_ASK), u"", w(STR_FO_CANCEL), w(STR_TP_TURN_OFF), [] { ms().macroMode = true; return go([] { ms().macroMode = false; }); }));
		return TileGo::open(tileAsk(tileNamed(w(STR_MO_STYLE_ASK), w(*all[i].word), 226), w(STR_MO_STYLE_WHY), w(STR_FO_CANCEL), w(STR_TP_CHANGE), [i] {
			const T::TTheme was = ms().theme; ms().theme = T::TTheme(all[i].is); return go([was] { ms().theme = was; }); }));
	}
};

// ---- About
std::string version() {                                  // the one that runs, the second line of what the menu writes for Settings (porchSays.h); "": none was ever installed that way
	char t[64] = {}; bool is = false;
	if (FILE *const f = fopen("/_nds/TWiLightMenu/update/news.txt", "rb")) { is = fgets(t, sizeof t, f) && fgets(t, sizeof t, f); fclose(f); }
	t[strcspn(t, "\r\n")] = 0;
	return is ? t : "";
}
std::string filterIs, versionIs;                       // for the first page, read once as it comes
std::unique_ptr<TileSheet> news() { return sheetNews("/_nds/TWiLightMenu/update/whatsnew.bin", version(), ""); }
TileGo credits() {                                       // the names as TWiLight Menu++'s own credits give them (README.md)
	static constexpr char text[] = "# Porchlight\nMade by KO Studios\nBased on TWiLight Menu++ and nds-bootstrap\n# TWiLight\u00A0Menu++\nRocket Robz, chyyran, Pk11, DieGo, lifehackerhansol, NightScript, asiekierka\n"
		"# nds-bootstrap\nahezard, shutterbug2000, Rocket Robz\n# ";
	const std::string all = text + STR_MO_LICENSE + "\nGNU General Public License, version 3";
	std::unique_ptr<TileTextSheet> p(new (std::nothrow) TileTextSheet);
	if (!p || !p->read.take(all.data(), all.size(), u"")) return {};
	p->title = w(STR_MO_CREDITS); p->back = w(STR_BACK); p->icon = -1; p->second = false;
	return TileGo::open(std::move(p));
}
void fillAbout(Lines &p) {
	if (!version().empty() && news()) p.opens(STR_MO_NEW, [] { return TileGo::open(news()); }, [] { return Words::of(version().c_str()); });
	p.opens(STR_MO_CREDITS, credits);
}

void fillMore(Lines &p) {
	filterIs = filterNow(); versionIs = version();
	const bool sd = sdFound();
	p.yes(STR_MO_LOCK, ms().preventDeletion);
	if (sd && isDSiMode()) p.yes(STR_MO_AUTOSTART, ms().autostartSlot1);
	p.yes(STR_MO_PHOTO, ms().showPhoto, Menu, says<&STR_MO_PHOTO_WHY>, look);
	p.opens(STR_MO_FILTER, [] { return Files::open(new (std::nothrow) Filter); }, [] { return w(filterIs.empty() ? STR_OFF : filterIs); }, filterSays);
	p.opens(STR_MO_FONT, [] { return Files::open(new (std::nothrow) Font); }, [] { return w(ms().useThemeFont ? STR_TH_THEME : ms().font); });
	if (lights3() && isDSiMode()) p.turns(STR_MO_POWER_LIGHT, ms().powerLedColor, {{true, &STR_MO_PURPLE}, {false, &STR_MO_BLUE}}, Menu, nullptr, lights);
	if (lights3()) p.yes(STR_MO_VOLUME, bs().preciseVolumeControl, Games, says<&STR_MO_VOLUME_WHY>);
	if (isDSiMode() && !sys().i2cBricked()) p.yes(STR_MO_WIFI, ms().wifiLed, Menu, says<&STR_MO_WIFI_WHY>, lights);
	p.opens(STR_MO_HOME_BUTTONS, [] { return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) Hold(false))); }, nullptr, says<&STR_MO_HOME_BUTTONS_WHY>);
	p.opens(STR_MO_SWAP_BUTTONS, [] { return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) Hold(true))); });      // which they are, stands there: four signs beside this name put the whole page into the narrow letters
	p.turns(STR_MO_SOUND, ms().soundFreq, {{1, nullptr, "47.61 kHz"}, {0, nullptr, "32.73 kHz"}}, Menu | Games);
	if (lights3()) p.turns(STR_MO_LIGHT, bs().romreadled, {{BootstrapSettings::ELEDNone, &STR_NONE}, {BootstrapSettings::ELEDWifi, &STR_MO_WIFI}, {BootstrapSettings::ELEDPower, &STR_MO_POWER}, {BootstrapSettings::ELEDCamera, &STR_MO_CAMERA}}, Games);
	p.yes(STR_MO_AGE, ms().esrbRatingScreen);
	p.lists(STR_MO_SAVES, ms().saveLocation, {{T::ESavesFolder, &STR_MO_SAVES_FOLDER}, {T::EGamesFolder, &STR_MO_SAVES_GAME}, {T::ETWLMFolder, &STR_MO_SAVES_PORCHLIGHT}}, Menu, savesSay);
	if (ms().saveRelocation == T::ELocaOnNDSCart && sd && !sys().arm7SCFGLocked()) p.turns(STR_MO_SAVES_CARD, ms().saveRelocation, {{1, &sdName()}, {0, &STR_MO_GAME_CARD}});
	if (ms().showMainMenu) p.turns(STR_MO_CLASSIC_FONT, ms().dsClassicCustomFont, {{false, &STR_DEFAULT}, {true, &STR_MO_CUSTOM}});
	if (oldGba()) p.opens(STR_MO_GBA, [] { if (!(due.files & Gba)) gba().loadSettings(); return page(STR_MO_GBA, fillGba); });
	if (emulators()) p.opens(STR_MO_EMULATORS, [] { return page(STR_MO_EMULATORS, fillEmulators); });
	if (flashcardFound()) p.opens(STR_MO_FLASHCARD, [] { return page(STR_MO_FLASHCARD, fillFlashcard); });
	p.opens(STR_MO_TROUBLE, [] { return page(STR_MO_TROUBLE, fillTrouble); });
	p.opens(STR_MO_STYLE, [] { return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) Style)); }, [] { return std::u16string(u"Porchlight"); });
	p.opens(STR_MO_ABOUT, [] { return page(STR_MO_ABOUT, fillAbout); }, [] { return w(versionIs); });
}
} // namespace
// An update has gone in: the first page says "What's new" until that has been opened once. The word in front of news.txt says so; "old" is as long as "now", and nothing else in the file moves.
bool YourDsi::newsUnread() {
	char t[4] = {}; if (FILE *const f = fopen("/_nds/TWiLightMenu/update/news.txt", "rb")) { if (fread(t, 1, 4, f) != 4) t[0] = 0; fclose(f); }
	return !memcmp(t, "now\n", 4) && news();
}
TileGo YourDsi::newsOpens() {
	if (FILE *const f = fopen("/_nds/TWiLightMenu/update/news.txt", "r+b")) { fwrite("old", 1, 3, f); fclose(f); }
	return TileGo::open(news());
}
// What an update's notice opens (navHudNotice.h).
std::unique_ptr<TileSheet> YourDsi::offer() {
	Parts::News n; if (!parts.news || !parts.news(n)) return nullptr;
	const bool waits = n.what.empty(); std::unique_ptr<TileSheet> p;
	if (waits) p = sheetNews("/_nds/TWiLightMenu/update/whatsnew.bin", version(), n.file);      // (a page of text, always)
	if (!p) {                                          // why not; or it was copied to the card, and its news come with the install
		const std::u16string say = waits ? u"Porchlight " + n.version + u" can be installed now." : n.why; std::string t;
		for (const char16_t c : say) if (c < 0x80) t += char(c); else { if (c < 0x800) t += char(0xC0 | c >> 6); else { t += char(0xE0 | c >> 12); t += char(0x80 | (c >> 6 & 63)); } t += char(0x80 | (c & 63)); }
		std::unique_ptr<TileTextSheet> q(new (std::nothrow) TileTextSheet); if (!q || !q->read.take(t.data(), t.size(), nullptr, true)) return nullptr;
		p = std::move(q);
	}
	p->title = waits ? w(STR_YD_UPDATE) : n.what; p->back = w(STR_BACK); p->icon = -1; p->second = false;
	if (waits || n.again) { auto &t = static_cast<TileTextSheet &>(*p); t.page.does = waits ? std::u16string(u"Update now") : w(STR_TP_TRY_AGAIN); t.then = [] { return TileGo::under(Take); }; }
	return p;
}
std::string YourDsi::newsOf() { return Words::called(version().c_str()); }

TileGo YourDsi::more() {
	if (!rowWas) rowWas = Behind::now();
	if (!limitedWas) limitedWas = ms().limitedMode;
	Lines *const p = new (std::nothrow) Lines(STR_YD_MORE, fillMore); if (p) p->first = true;
	return TileGo::open(std::unique_ptr<TileSheet>(p));
}
void YourDsi::rowIsAnew() { otherRow = !otherRow; }              // twice changed is as it was
bool YourDsi::closed(bool themeComes) {
	if (!rowWas) return false;
	const Behind was = std::move(*rowWas), is = Behind::now();
	rowWas.reset();
	if (!themeComes && *limitedWas != ms().limitedMode) return true;
	if (is.icons != was.icons) navFolderIconsForget();
	otherRow |= is.icons != was.icons || is.row != was.row;
	if (themeComes || is.look == was.look) return false;     // another theme is made with all of it anyway
	if (!themeLookFits()) return true;
	themeLookAnew();
	return false;
}
bool YourDsi::rowDue() { return otherRow; }
bool YourDsi::rowAnew() { return std::exchange(otherRow, false); }
#endif

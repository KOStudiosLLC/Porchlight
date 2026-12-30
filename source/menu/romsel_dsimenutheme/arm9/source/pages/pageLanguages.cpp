// The list of languages (yourDsi.h): each in its own words, in Settings' order, but for 琉球諸語: it has only the older lines, the rest is English, so it stands last. The six that DS games know go along for them, as there.
#ifdef WIDE_TILES
#include "yourDsi.h"
#include "common/homeGuestFixed.h"
#include "common/twlmenusettings.h"
#include "pageWords.h"
#include "../language.h"
#include <iterator>
#include <new>

extern bool useTwlCfg;
namespace {
using namespace YourDsi;
std::u16string w(const std::string &s) { return pageWords(s); }
typedef TWLSettings L;
const struct { s8 is; const char16_t *name; } all[] = {
	{L::ELangIndonesian, u"Bahasa Indonesia"}, {L::ELangCatalan, u"Català"}, {L::ELangCzech, u"Čeština"}, {L::ELangDanish, u"Dansk"}, {L::ELangGerman, u"Deutsch"},
	{L::ELangEnglish, u"English"}, {L::ELangSpanish, u"Español"}, {L::ELangFrench, u"Français"}, {L::ELangItalian, u"Italiano"}, {L::ELangHungarian, u"Magyar"},
	{L::ELangDutch, u"Nederlands"}, {L::ELangNorwegian, u"Norsk"}, {L::ELangPolish, u"Polski"}, {L::ELangPortuguese, u"Português (Portugal)"},
	{L::ELangPortugueseBrazil, u"Português (Brasil)"}, {L::ELangRomanian, u"Română"}, {L::ELangFinnish, u"Suomi"}, {L::ELangSwedish, u"Svenska"},
	{L::ELangVietnamese, u"Tiếng Việt"}, {L::ELangTurkish, u"Türkçe"}, {L::ELangValencian, u"Valencià"}, {L::ELangGreek, u"Ελληνικά"}, {L::ELangBulgarian, u"Български"},
	{L::ELangRussian, u"Русский"}, {L::ELangUkrainian, u"Українська"}, {L::ELangHebrew, u"עברית"}, {L::ELangArabic, u"العربية"}, {L::ELangChineseS, u"中文 (简体)"},
	{L::ELangChineseT, u"中文 (繁體)"}, {L::ELangJapanese, u"日本語"}, {L::ELangKorean, u"한국어"}, {L::ELangKazakh, u"Қазақша"}, {L::ELangGalician, u"Galego"},
	{L::ELangRyukyuan, u"琉球諸語"}};

struct List final : TileSheet {
	List() { title = w(STR_LANGUAGE); back = w(STR_BACK); }
	static int of(int i) { return i ? all[i - 1].is : int(L::ELangDefault); }                 // the first line: what the console is set to
	static int set() { for (int i = 0; i <= int(std::size(all)); ++i) if (of(i) == ms().guiLanguage) return i; return -1; }
	// On an old card the games may have been given another one. Then the line in use can be taken again for them, as in Settings.
	static bool whole() { const auto g = TWLSettings::languageForGames(ms().guiLanguage); return ms().gameLanguage == g && ms().titleLanguage == g; }
	int lines() override { return 1 + std::size(all); }
	void line(int i, TileLine &to) override {
		to.on = i == set();
		to.word = i ? all[i - 1].name : w(STR_YD_SAME_AS_DSI);
		if (!i) to.value = languageName(-1); else if (to.on) to.value = w(STR_YD_IN_USE);
		if (!to.on || !whole()) { to.does = w(STR_TP_USE); to.say = w(STR_YD_RESTARTS); }                 // the words are read when the menu starts
	}
	TileGo press(int i) override {
		Start to = Start::now();
		to.gui = of(i); to.game = to.title = TWLSettings::languageForGames(L::TLanguage(to.gui));
		return to.go();
	}
};
} // namespace

TileGo YourDsi::languages() { return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) List), std::max(0, List::set())); }
std::u16string YourDsi::languageName(int language) {
	if (language < 0) language = useTwlCfg ? *(u8 *)HG_RELOC(0x02000406) : PersonalData->language;        // as getGuiLanguage()
	for (const auto &l : all) if (l.is == language) return l.name;
	return languageName(L::ELangEnglish);              // as getGuiLanguageString()
}
#endif

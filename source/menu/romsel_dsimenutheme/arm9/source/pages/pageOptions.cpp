// One game's options (pageOptions.h).
#ifdef WIDE_TILES
#include "pageOptions.h"
#include "pageWords.h"
#include "tileAsk.h"
#include "defaultSettings.h"
#include "../language.h"
#include "../perGameSettings.h"
#include <cstring>
#include <new>
namespace {
int *const vars[OptLines] = {&perGameSettings_language, nullptr, &perGameSettings_dsPhatColors, &perGameSettings_dsiMode, &perGameSettings_boostCpu, &perGameSettings_cardReadDMA, &perGameSettings_asyncCardRead, &perGameSettings_boostVram};
struct Wishes {                                                    // the variables this page and the one of the buttons change
	int v[OptLines], keys[12];
	void take() { for (int i = 0; i < OptLines; ++i) v[i] = vars[i] ? *vars[i] : 0; memcpy(keys, perGameSettings_remappedKeys, sizeof keys); }
	void put() const { for (int i = 0; i < OptLines; ++i) if (vars[i]) *vars[i] = v[i]; memcpy(perGameSettings_remappedKeys, keys, sizeof keys); }
	bool stand() const { Wishes now; now.take(); return !memcmp(this, &now, sizeof now); }
};
std::unique_ptr<TileSheet> refused(const std::string &what, std::function<TileGo()> again) {
	const std::string *const reasons[] = {&STR_NOTE_UNMADE_WHY, &STR_NOTE_FULL, &STR_TO_DAMAGED, &STR_TO_SLOTS, &STR_TO_UNSURE, &STR_TO_AWAY};     // as OptionsPage::Why counts
	return tileSay(pageWords(what), pageWords(*reasons[OptionsPage::why()]), pageWords(STR_TP_TRY_AGAIN), std::move(again));
}

struct Page final : TileSheet {
	static constexpr int Languages = 8;
	const std::string file;
	const OptionsSays says; Wishes old, now;                         // as they are on the card; the ones it has not taken
	OptionLine what[OptLines + 2]; int count = 0;

	Page(std::string f, std::u16string n, const OptionsSays &s) : file(std::move(f)), says(s) {
		old.take();
		const bool art = OptionsPage::artTwice();
		for (int l = 0; l < OptLines; ++l) { if (says.there >> l & 1) what[count++] = OptionLine(l); if (l == OptLanguage && art) what[count++] = OptArtwork; }      // the artwork stands behind the language
#ifndef HOME_GUEST
        if (OptionsPage::genre(0)) what[count++] = OptGenre;
#endif
		title = pageWords(STR_TP_OPTIONS); back = pageWords(STR_BACK); name = std::move(n);
	}
	bool changes(OptionLine l) const { return (says.there & ~says.fixed) >> l & 1; }
	// What counts at a start when this number is kept for the line.
	int counts(OptionLine l, int kept) const {
		switch (l) {
			case OptLanguage: return kept >= 0 && kept < Languages ? kept : kept == -1 ? says.console : says.language;
			case OptRunIn: return kept == -1 ? says.dsi : kept >= (says.homebrew || says.half ? 1 : 2);      // a DS game goes into DSi mode only with a 2
			default: return kept == -1 ? shared(l) : kept != 0;
		}
	}
	int shared(OptionLine l) const {                               // the game has no wish of its own
		switch (l) {
			case OptLanguage: return says.language;
			case OptColours: return DEFAULT_PHAT_COLORS;
			case OptRunIn: return says.dsi;
			case OptCpu: return says.fast && (says.table || (changes(OptColours) && counts(OptColours, *vars[OptColours]))) ? 1 : DEFAULT_BOOST_CPU;
			case OptLoading: return DEFAULT_CARD_READ_DMA;
			case OptBackground: return DEFAULT_ASYNC_CARD_READ;
			default: return DEFAULT_BOOST_VRAM;
		}
	}
	bool dsiMode() const { return changes(OptRunIn) && counts(OptRunIn, *vars[OptRunIn]); }
	bool dsiKeeps(OptionLine l) const { return (l == OptCpu || (l == OptVram && says.half)) && dsiMode(); }
	bool never(OptionLine l) const { return says.fixed >> l & 1 || (l == OptLanguage && says.kernel && !dsiMode()); }
	int value(OptionLine l) const { return never(l) ? (l == OptLanguage ? says.console : 0) : dsiKeeps(l) ? 1 : counts(l, *vars[l]); }
	// The number for a value: the one it was read with, else "no wish of its own" where that comes to the same.
	int number(OptionLine l, int value) const {
		if (counts(l, old.v[l]) == value) return old.v[l];
		if (l == OptRunIn) return !says.homebrew && value == shared(l) ? -1 : !value ? 0 : says.homebrew || says.half ? 1 : 2;
		return value == shared(l) ? l == OptLanguage ? -2 : -1 : value;
	}

	static std::u16string language(int n) {                        // in its own words where the letters have them
		static const char16_t *const own[Languages] = {u"\u65E5\u672C\u8A9E", u"English", u"Fran\u00E7ais", u"Deutsch", u"Italiano", u"Espa\u00F1ol", u"\u4E2D\u6587", u"\uD55C\uAD6D\uC5B4"};
		static const std::string *const other[Languages] = {&STR_JAPANESE, &STR_ENGLISH, &STR_FRENCH, &STR_GERMAN, &STR_ITALIAN, &STR_SPANISH, &STR_CHINESE, &STR_KOREAN};
		return OptionsPage::shows(own[n]) ? std::u16string(own[n]) : pageWords(*other[n]);
	}
	int lines() override { return count; }
	void line(int i, TileLine &to) override {
		static const std::string *const words[OptLines] = {&STR_LANGUAGE, &STR_TO_BUTTONS, &STR_TO_COLOURS, &STR_RUN_IN, &STR_TO_CPU, &STR_TO_LOADING, &STR_TO_BACKGROUND, &STR_TO_VRAM};
		const OptionLine l = what[i];
#ifndef HOME_GUEST
        if (l == OptGenre) {
            to.word = u"Genre"; to.value = pageWords(OptionsPage::genre(0));
            to.turns = true; to.does = pageWords(STR_TP_CHANGE); return;
        }
#endif
		if (l == OptArtwork) { to.word = pageWords(STR_ARTWORK); to.value = pageWords(OptionsPage::artOriginal() ? STR_ARTWORK_ORIGINAL : STR_ENGLISH); to.turns = true; to.does = pageWords(STR_TP_CHANGE); return; }
		to.word = pageWords(*words[l]);
		if (says.paused) to.say = pageWords(STR_TO_RESTART);
		if (l == OptButtons) { to.does = pageWords(STR_TP_OPEN); return; }
		const int v = value(l); const bool switches = l == OptColours || l == OptLoading || l == OptBackground;
		to.value = l == OptLanguage ? language(v) : pageWords(l == OptCpu ? v ? STR_TO_133 : STR_TO_67 : switches ? v ? STR_ON : STR_OFF : v ? STR_DSI_MODE : STR_DS_MODE);
		if (never(l) || dsiKeeps(l)) { to.pale = true; to.say = pageWords(never(l) ? STR_TO_NEVER : STR_TO_DSI_KEEPS); return; }
		if (switches) { to.on = v; to.does = pageWords(v ? STR_TP_TURN_OFF : STR_TP_TURN_ON); return; }
		to.turns = true; to.does = pageWords(STR_TP_CHANGE);
		if (l == OptRunIn && !v && says.half && !says.paused) to.say = pageWords(STR_TO_NO_DSI);
	}
	bool turn(int i, int by) override {
		static const u8 round[Languages] = {1, 2, 3, 4, 5, 0, 6, 7};      // the languages one after the other
		const OptionLine l = what[i]; if (l == OptArtwork) { OptionsPage::artTurn(); return true; }
#ifndef HOME_GUEST
        if (l == OptGenre) { OptionsPage::genre(by); return true; }
#endif
		if (l == OptButtons || never(l) || dsiKeeps(l)) return false;
		int v = value(l);
		if (l == OptLanguage) { int at = 0; while (round[at] != v) ++at; v = round[(at + by + Languages) % Languages]; } else v = !v;
		*vars[l] = number(l, v);
		return true;
	}
	TileGo press(int i) override {
		if (what[i] == OptButtons) return TileGo::open(buttonsPage(name, says.paused));
		turn(i, 1); return {};
	}
	// What was changed goes to the card. Not taken: a message over the page, on which the old values stand again, and only its tile takes up the new ones once more.
	bool keep() { if (OptionsPage::save(file)) return true; now.take(); old.put(); return false; }
	TileGo again() { now.put(); if (!keep()) return TileGo::instead(notSaved()); old.take(); return TileGo::back(); }
	std::unique_ptr<TileSheet> notSaved() { return refused(STR_TO_NOT_SAVED, [this] { return again(); }); }
	TileGo closes() override { return old.stand() || keep() ? TileGo::back() : TileGo::open(notSaved()); }
};
} // namespace
std::unique_ptr<TileSheet> optionsPage(std::string file, std::u16string name) {
	OptionsSays says;
	if (OptionsPage::load(file, says)) return std::unique_ptr<TileSheet>(new (std::nothrow) Page(std::move(file), std::move(name), says));
	return refused(STR_TO_UNREAD, [file, name] { return TileGo::instead(optionsPage(file, name)); });
}
#endif

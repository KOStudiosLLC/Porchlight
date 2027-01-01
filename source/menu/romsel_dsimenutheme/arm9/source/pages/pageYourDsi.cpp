// "Your DSi" (yourDsi.h).
#ifdef WIDE_TILES
#include "yourDsi.h"
#include "tileAsk.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "pageWords.h"
#include "../language.h"
#include "../gameCase.h"
#include "../navArtwork.h"
#include "../navInput.h"
#include "../navLibrary.h"
#include "../themeLive.h"
#include <cerrno>
#include <new>

YourDsi::Parts YourDsi::parts;
bool YourDsi::front = false;
namespace {
using namespace YourDsi;
#if HOME_UPDATES
// "Automatic updates" in Home: the menu looks for updates (porchlight/porchUpdates.twl.cpp), here the choice is only kept. Without the pointers of Parts: those need code outside this page, and Home has no room to spare.
bool updatesLine() { return true; }
int updatesNow() { return (int)ms().updates; }
void updatesChosen(int n) { ms().updates = n; }
#else
bool updatesLine() { return parts.updates && parts.updatesChoose; }
int updatesNow() { return parts.updates(); }
void updatesChosen(int n) { parts.updatesChoose(n); }
#endif
std::u16string w(const std::string &s) { return pageWords(s); }

TileGo leaveSaved() {                                  // back, once all is written. The message stands in the page's place: B there leads out
	const Kept k = keep();
	if (k == Kept::Yes) return TileGo::back();
	writeLater();                                      // the menu tries it again by itself
	auto p = notSaved(k, w(STR_YD_LEAVE), leaveSaved);
	return p ? TileGo::instead(std::move(p)) : TileGo::back();
}
int round(int at, int by, int n) { return ((at + by) % n + n) % n; }

struct Page final : TileSheet {
	enum Line : u8 { Update, WhatsNew, Paused, Themes, Brightness, Music, Previews, Sound, Artwork, Startup, OpensOn, Language, Clock, Updates, Check, Group, Sort, Folders, Hidden, Folder, GameCard, GbaMode, Booklet, DsiMenu,
#ifndef HOME_GUEST
		Twilight,
#endif
		SystemSettings, MoreSettings, Reset, All };
	u8 at[All]; int n = 0, still = 0, bright = -1; Slot card = Slot::None;
#ifndef HOME_GUEST
    int turnLine = -1, turnShift = 0;
#endif
    bool due = false, refused = false, told = false;   // a choice is not on the card yet; the card has refused it once; and that has been said
	// What was set when the page opened. An answer that has no word of its own here is not lost by looking through the others.
	const struct { int music, preview, sfx, splash; bool art; } had{
		ms().dsiMusic ? int(ms().dsiMusic) : int(TWLSettings::EMusicTheme), ms().gamePreview, ms().gameSfx ? ms().gameSfx : 2,
		ms().dsiSplash > 0 ? ms().dsiSplash : ms().dsiSplashOnCard > 0 ? ms().dsiSplashOnCard : 1, navLibraryCaseArt()};
	struct { bool ours = false, was = false; } skip;
	Parts::News news; bool newsThere = false;
#ifndef HOME_GUEST
	bool unread = false;                               // "What's new", after an update
	bool other = false;                                // the TWiLight Menu++ from before is on the card
#endif
	std::string theme;                                 // the one that shows

	Page() { title = w(STR_YD_YOUR_DSI); back = w(STR_BACK); }
	~Page() { if (due) writeLater(); }

	bool there(int l) const {
		switch (l) {
		case Update: return newsThere;
#ifdef HOME_GUEST
		case WhatsNew: return false;
#else
		case WhatsNew: return unread;
#endif
		case Paused: return parts.paused && parts.paused() > 0;
		case Brightness: return navBrightnessThere();
		case Sound: return ms().gamePreview;           // the clip's
		case Updates: return updatesLine();
		case Check: return parts.server && !(newsThere && news.what.empty());      // the same page as "Update available"
		case SystemSettings: return systemSettingsThere();
#ifdef HOME_GUEST
		case Group: case Hidden: return false;
#endif
		case Folder: return newFolderHere();
		case GameCard: return offers(YourDsi::Card);
		case GbaMode: return offers(YourDsi::Gba);
		case Booklet: return offers(YourDsi::Manual);
		case DsiMenu: return offers(YourDsi::Menu);
#ifndef HOME_GUEST
		case Twilight: return other;
#endif
		case MoreSettings: return offers(YourDsi::More);
		default: return true;
		}
	}
	void lay() { n = 0; for (int l = 0; l < All; ++l) if (there(l)) at[n++] = l; }
	void comes() override {
#ifndef HOME_GUEST
		unread = newsUnread(); other = parts.twilight && parts.twilight(0);
#endif
		news = {}; newsThere = parts.news && parts.news(news); lay(); navBrightnessAsk(); bright = navBrightness(); card = slot(); theme = themeStands();
	}
	int lines() override { return n; }

	// ---- the clip, the game case, the cover
	static int preview() { return ms().gamePreview ? 0 : gameCaseAvailable() && navLibraryCaseArt() ? 1 : 2; }
	void previews(int by) {
		int to = preview();
		do to = round(to, by, 3); while (to == 1 && !gameCaseAvailable());
		ms().gamePreview = to ? 0 : had.preview ? had.preview : 1;
		navLibraryCaseArtSet(to ? to == 1 : had.art);  // the clip leaves that answer as it was
	}
	// ---- Porchlight, DSi, Both, None
#ifdef HOME_GUEST
	static bool porchlight() { return sys().isRunFromSD() && !ms().macroMode; }       // where it can play (the game in front may be in DS mode)
#else
	static bool porchlight() { return isDSiMode() && sys().isRunFromSD() && !ms().macroMode; }       // where it can play
#endif
	static int startup() { const bool dsi = ms().dsiSplash; return porchlight() && ms().porchlightSplash ? (dsi ? 2 : 0) : dsi ? 1 : 3; }
	void startup(int to) {
		const bool dsi = to == 1 || to == 2, was = ms().dsiSplash;
		ms().dsiSplash = dsi ? had.splash : 0;
		if (porchlight()) ms().porchlightSplash = to == 0 || to == 2;
		if (dsi == was || ms().splashChosen || skip.ours == dsi) return;     // Settings' introLogoChanged(): with the first choice of the DSi's picture it goes on by itself
		if (dsi) skip.was = ms().dsiSplashAutoSkip;
		ms().dsiSplashAutoSkip = dsi ? true : skip.was;
		skip.ours = dsi;
	}

	void line(int i, TileLine &to) override {
		const auto is = [&](const std::string &word, std::u16string value, const std::string &does, bool turns = false) { to.word = w(word); to.value = std::move(value); to.does = w(does); to.turns = turns; };
		const auto one = [](int which, std::initializer_list<const std::string *> of) { return w(**(of.begin() + which)); };
		switch (at[i]) {
		case Update: is(STR_YD_UPDATE, news.version, STR_TP_OPEN); if (!news.what.empty()) { to.word = w(STR_YD_NO_UPDATE); to.value.clear(); } break;
#ifndef HOME_GUEST
		case WhatsNew: is(STR_MO_NEW, w(newsOf()), STR_TP_OPEN); break;
#endif
		case Paused: is(STR_YD_PAUSED, w(std::to_string(parts.paused())), STR_TP_OPEN); break;
		case Themes: is(STR_TH_THEME, themeName(theme, 0), STR_TP_OPEN); break;
		case Brightness: is(STR_YD_BRIGHTNESS, bright < 0 ? u"" : w(std::to_string(bright + 1) + " / 5"), STR_TP_CHANGE, true); break;
		case Music: is(STR_YD_MUSIC, w(ms().dsiMusic ? STR_ON : STR_OFF), ms().dsiMusic ? STR_TP_TURN_OFF : STR_TP_TURN_ON); to.on = ms().dsiMusic; break;
		case Previews: is(STR_YD_PREVIEWS, one(preview(), {&STR_YD_GAMEPLAY, &STR_YD_CASE, &STR_YD_COVER}), STR_TP_CHANGE, true); break;
		case Artwork: is(STR_ARTWORK, w(NavArtwork::originals() ? STR_ARTWORK_ORIGINAL : STR_ENGLISH), STR_TP_CHANGE, true); break;
		case Sound: is(STR_YD_PREVIEW_SOUND, w(ms().gameSfx ? STR_ON : STR_OFF), ms().gameSfx ? STR_TP_TURN_OFF : STR_TP_TURN_ON); to.on = ms().gameSfx; break;
		case Startup: is(STR_YD_STARTUP, one(startup(), {&STR_YD_PORCHLIGHT, &STR_YD_DSI, &STR_YD_BOTH, &STR_NONE}), STR_TP_CHANGE, true); break;
		case OpensOn: is(STR_YD_OPEN_TO, one(navLibraryOpensOn(), {&STR_YD_TO_RECENT, &STR_YD_TO_FOLDERS, &STR_YD_TO_LAST}), STR_TP_CHANGE, true); break;
		case Language: is(STR_LANGUAGE, languageName(ms().guiLanguage), STR_TP_OPEN); to.say = w(STR_YD_GAMES_TOO); break;
		case Clock: is(STR_YD_CLOCK, w(ms().show12hrClock ? STR_YD_12_HOUR : STR_YD_24_HOUR), STR_TP_CHANGE, true); break;
		case Updates: is(STR_YD_UPDATES, one(2 - updatesNow(), {&STR_ON, &STR_YD_ASK_FIRST, &STR_OFF}), STR_TP_CHANGE, true); break;
		case Check: is(STR_YD_CHECK, u"", STR_TP_OPEN); break;
		case Group:
#ifndef HOME_GUEST
            is("Group by", w(navLibraryGroupLabel()), STR_TP_CHANGE, true);
            to.valueShift = turnShift;
#endif
            break;
        case Sort: is(STR_YD_SORT, one(int(sort(0)), {&STR_YD_CUSTOM, &STR_YD_NAME, &STR_YD_RECENT, &STR_YD_MOST, &STR_YD_TYPE}), STR_TP_CHANGE, true); break;
		case Folders: is(STR_YD_FOLDERS, w(navLibraryBrowseGames() ? STR_YD_GAMES : STR_YD_ALL_FILES), STR_TP_CHANGE, true); if (!navLibraryBrowseGames()) to.say = w(STR_YD_HIDDEN_TOO); break;
#ifndef HOME_GUEST
		case Hidden: is(STR_YD_HIDDEN, w(ms().showHidden ? STR_MO_SHOW : STR_MO_HIDE), STR_TP_CHANGE, true); break;
#endif
		case Folder: is(STR_FO_NEW_FOLDER, u"", STR_YD_CREATE); break;
		case GameCard:
			if (card == Slot::Other) is(slotOther(), u"", STR_TP_OPEN);
			else if (card == Slot::In) is(STR_YD_CARD, u"", STR_TP_PLAY);
			else { is(STR_YD_CARD, w(STR_YD_NO_CARD), std::string()); to.pale = true; }
			break;
		case GbaMode: is(STR_YD_GBA, u"", STR_SAY_START); break;
		case Booklet: is(STR_OPEN_MANUAL, u"", STR_TP_OPEN); break;
		case DsiMenu: is(ms().consoleModel < 2 ? STR_YD_DSI_MENU : STR_3DS_HOME_MENU, u"", STR_TP_OPEN); break;
#ifndef HOME_GUEST
		case Twilight: is(STR_YD_TWILIGHT, u"", STR_TP_OPEN); break;
#endif
		case SystemSettings: is(STR_YD_SYSTEM, u"", STR_TP_OPEN); break;
		case MoreSettings: is(STR_YD_MORE, u"", STR_TP_OPEN); break;
		case Reset: is(STR_YD_RESET, u"", STR_TP_RESET); break;
		}
	}
	bool turn(int i, int by) override {
		switch (at[i]) {
		case Brightness: {                             // a scale has two ends; the console keeps it itself
			const int to = bright + by;
			if (bright < 0 || to < 0 || to > 4) return false;
			navBrightnessSet(bright = to);
			return true; }
		case Music: ms().dsiMusic = TWLSettings::TDSiMusic(ms().dsiMusic ? 0 : had.music); themeLiveMusic(); filmStops(); break;         // its sound would lie over what was just turned on
		case Previews: previews(by); filmStops(); lay(); break;          // the one above is still the old answer
		case Artwork: NavArtwork::choose(!NavArtwork::originals()); break;
		case Sound: ms().gameSfx = ms().gameSfx ? 0 : had.sfx; filmStops(); break;
		case OpensOn: navLibraryOpensOn(round(navLibraryOpensOn(), by, 3)); break;
		case Startup: {
			int to = startup();
			do to = round(to, by, 4); while (!porchlight() && (to == 0 || to == 2));
			startup(to); break; }
		case Clock: ms().show12hrClock = !ms().show12hrClock; break;
		case Updates: updatesChosen(2 - round(2 - updatesNow(), by, 3)); break;
		#ifndef HOME_GUEST
        case Group:
            navLibraryGroupTurn(by); lay();
            turnLine = i; turnShift = by < 0 ? -8 : 5;
            break;
#endif
        case Sort: sort(by); break;
		case Folders: navLibraryBrowseSet(!navLibraryBrowseGames()); break;
#ifndef HOME_GUEST
		case Hidden: ms().showHidden = !ms().showHidden; rowIsAnew(); break;
#endif
		default: return false;
		}
		due = true; refused = told = false; still = 0;
		return true;
	}
	TileGo reset() {                                   // asked and answered. This page stands under the question
		errno = 0;
		if (ms().resetSettings()) {
			due = false; ms().unread = true;           // what is in memory is the old card's: nothing writes it over the new one any more
			return TileGo::leave(Fresh);
		}
		auto p = tileSay(w(STR_YD_NOT_RESET), why(errno == ENOSPC ? Kept::Full : Kept::No));
		return p ? TileGo::instead(std::move(p)) : TileGo::back();
	}
	TileGo leaves(int out) {                           // the menu goes, so all has to be written
		const Kept k = due ? keep() : Kept::Yes;
		if (k == Kept::Yes || told) { due = false; return TileGo::under(out); }
		told = refused = true;                         // said once; the next A goes there all the same
		return TileGo::open(notSaved(k, w(STR_BACK), [this, out] { if (keep() != Kept::Yes) return TileGo::back(); due = false; return TileGo::under(out); }));
	}
#ifndef HOME_GUEST
	TileGo switches() {                                // the rest happens when the screens are black (fileBrowse.cpp, leaveToUpdates)
		if (due && keep() == Kept::Yes) due = false;
		return TileGo::under(YourDsi::Twilight);
	}
#endif
	TileGo press(int i) override {
		switch (at[i]) {
		case Update:
			if (news.what.empty()) return leaves(YourDsi::Update);
			return TileGo::open(news.again ? tileSay(news.what, news.why, w(STR_TP_TRY_AGAIN), [this] { return leaves(YourDsi::Update); }) : tileSay(news.what, news.why));
#ifndef HOME_GUEST
		case WhatsNew: return newsOpens();
#endif
		case Check: return leaves(YourDsi::Update);
		case Paused: return parts.pausedPage ? TileGo::open(parts.pausedPage()) : TileGo::leave(YourDsi::PausedGames, true);
		case Themes: return themes();
		case Language: return languages();
		case Music: case Sound: turn(i, 1); return {};
		case Folder: return TileGo::leave(YourDsi::NewFolder, true);           // it comes into the row
		case GameCard:
			if (card == Slot::In && !slotAnswers()) { card = slot(); TileHost::sound(TileDid::Bump); return {}; }      // now the line says so
			return leaves(YourDsi::Card);
		case GbaMode: return leaves(YourDsi::Gba);
		case Booklet: return leaves(YourDsi::Manual);
		case DsiMenu: return leaves(YourDsi::Menu);
#ifndef HOME_GUEST
		case Twilight:
			return TileGo::open(tileAsk(w(STR_YD_TWILIGHT_ASK), w(STR_YD_TWILIGHT_WHY), w(STR_FO_CANCEL), w(STR_YD_TWILIGHT_GO), [this] {
				if (!parts.paused || parts.paused() <= 0) return switches();
				return TileGo::instead(tileAsk(w(STR_YD_TWILIGHT_GAMES), w(STR_YD_TWILIGHT_LOST), w(STR_FO_CANCEL), w(STR_ASK_CLOSE_DO), [this] { return switches(); }));
			}));
#endif
		case SystemSettings: return leaves(YourDsi::System);
#ifdef HOME_GUEST
		case MoreSettings: return leaves(YourDsi::More);
#else
		case MoreSettings: return more();
#endif
		case Reset: return TileGo::open(tileAsk(w(STR_YD_RESET_ASK), w(STR_YD_RESET_WHY), w(STR_FO_CANCEL), w(STR_TP_RESET), [this] { return reset(); }));
		default: return {};
		}
	}
	TileGo closes() override {
		if (!due) return TileGo::back();
		due = false;
		return leaveSaved();
	}
	bool pass() override {
        front = true;
#ifndef HOME_GUEST
        if (turnShift) {
            turnShift = turnShift * 3 / 4;
            TilePage::again(turnLine);
        }
#endif
		const bool free = cardFree();
		themeLiveService(free, !keysHeld(), false);    // the music that was turned on, the sounds of a theme that has just come
		still = keysHeld() || !TilePage::stands() ? 0 : still + 1;
		if (due && !refused && free && still >= 20) { refused = keep() != Kept::Yes; due = refused; }        // a card that refuses is asked again on the way out
		const int b = navBrightness();                 // SELECT and the volume keys change it too
		const Slot c = slot();                         // a card goes in or out
		if (b == bright && c == card) return false;
		bright = b; card = c;
		return true;
	}
};
} // namespace

std::unique_ptr<TileSheet> YourDsi::page() { return std::unique_ptr<TileSheet>(new (std::nothrow) Page); }

int YourDsi::moreLine(TileSheet &of) { of.comes(); const Page &p = static_cast<Page &>(of); for (int i = 0; i < p.n; ++i) if (p.at[i] == Page::MoreSettings) return i; return 0; }

YourDsi::Kept YourDsi::keep(bool settingsAlone) {
	errno = 0;
	if (write(settingsAlone)) return Kept::Yes;
	return errno == ENOSPC || (!settingsAlone && navLibraryNoRoom()) ? Kept::Full : Kept::No;
}
std::u16string YourDsi::why(Kept k) { return w(k == Kept::Full ? STR_NOTE_FULL : STR_NOTE_UNMADE_WHY); }
std::unique_ptr<TileSheet> YourDsi::notSaved(Kept k, std::u16string back, std::function<TileGo()> again) {
	auto p = tileSay(w(STR_YD_NOT_SAVED), why(k), w(STR_TP_TRY_AGAIN), std::move(again));
	if (p) p->back = std::move(back);
	return p;
}
YourDsi::Start YourDsi::Start::now() { return {ms().dsi_theme, ms().guiLanguage, ms().gameLanguage, ms().titleLanguage}; }
void YourDsi::Start::set() const {
	typedef TWLSettings::TLanguage L;
	ms().dsi_theme = theme; ms().guiLanguage = L(gui); ms().gameLanguage = L(game); ms().titleLanguage = L(title);
}
TileGo YourDsi::Start::go(bool said) const {
	const Start was = now(), to = *this;
	to.set();
	const Kept k = keep(true);
	if (k == Kept::Yes) return TileGo::leave(Again);
	was.set();                                         // it would start with the old one: nothing here says otherwise
	auto p = notSaved(k, w(STR_BACK), [to] { return to.go(true); });
	return said ? TileGo::instead(std::move(p)) : TileGo::open(std::move(p));
}
#endif

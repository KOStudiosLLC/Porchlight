// The menu's questions and messages on the lower screen (pageAsk.h, universal/include/tileAsk.h).
#ifdef WIDE_TILES
#pragma GCC optimize ("Os")      // asked for once a page; its room counts, also in Home
#include "pageAsk.h"
#include "../language.h"
#include "../graphics/FontGraphic.h"
#include "../graphics/launchCard.h"
#include "../graphics/navFooter.h"
#include "../navDialogInput.h"
#include "../sound.h"
#include "common/twlmenusettings.h"
#include <algorithm>
#include <cstdio>
#include <new>
#include <vector>
extern void bgOperations(bool waitFrame);
extern bool showdialogbox, bannerTextShown;
#ifndef HOME_GUEST
#include "../homeSwitch.h"
extern bool fadeType, controlTopBright;
extern bool screenFadedIn();
#endif

namespace {
std::u16string words(std::string_view s) { return FontGraphic::utf8to16(s); }
// Ask: "Cancel" and the deed. Tell: a message, B goes back; with a tile, that is the way on. Must: a message without a way back.
enum Form : u8 { Ask, Tell, Must };
struct Row { Say say; Form form; const std::string *one, *two, *tile; };
constexpr const std::string *None = nullptr;
#define W(key) &STR_##key
const Row rows[] = {
	{Say::Switch, Ask, W(ASK_SWITCH), None, W(ASK_SWITCH_DO)},
	{Say::Close, Ask, W(ASK_CLOSE), None, W(ASK_CLOSE_DO)},
	{Say::Unread, Tell, W(NOTE_UNREAD), W(NOTE_UNMADE_WHY), None},
	{Say::Failed, Tell, W(NOTE_FAILED), None, None},
	{Say::SaveFailed, Tell, W(HOME_SAVE_FAILED), W(HOME_SAVE_FAILED_WHY), None},
	{Say::SaveFull, Tell, W(NOTE_FULL), W(NOTE_FULL_WHY), None},
	{Say::SaveUnmade, Tell, W(NOTE_UNMADE), W(NOTE_UNMADE_WHY), None},
	{Say::CardCheck, Tell, W(NOTE_CHECK), W(NOTE_CHECK_WHY), None},
	{Say::Gone, Tell, W(NOTE_GONE), W(NOTE_GONE_WHY), None},
	{Say::Part, Tell, W(NOTE_PART), W(NOTE_PART_WHY), None},
	{Say::CardFull, Tell, W(NOTE_FULL), None, None},
	{Say::NotClosed, Tell, W(HOME_NOT_CLOSED), W(HOME_NOT_CLOSED_WHY), None},
	{Say::Unreadable, Tell, W(NOTE_GONE), W(HOME_UNREADABLE_WHY), None},
	{Say::First, Ask, W(ASK_FIRST), None, W(ASK_CLOSE_DO)},
	{Say::FirstIn, Ask, W(ASK_FIRST), W(ASK_FIRST_IN), W(ASK_CLOSE_UNSAVED)},
	{Say::FirstAll, Ask, W(ASK_FIRST_ALL), W(SAVED_UNKNOWN), W(ASK_CLOSE_DO)},
	{Say::FirstAllIn, Ask, W(ASK_FIRST_ALL), W(ASK_FIRST_ALL_IN), W(ASK_CLOSE_UNSAVED)},
	{Say::Sixth, Ask, W(ASK_SWITCH), W(ASK_SIXTH_WHY), W(ASK_SWITCH_DO)},
	{Say::Unresumed, Tell, W(SAY_NOT_RESUMED), W(SAY_NOT_RESUMED_WHY), W(SAY_START)},
	{Say::Saving, Tell, W(SAY_SAVING), W(SAY_SAVING_WHY), None},
	{Say::Delete, Ask, W(ASK_DELETE), W(ASK_DELETE_WHY), W(FO_DELETE)},
	{Say::FolderFull, Ask, W(ASK_FOLDER), W(ASK_FOLDER_FULL), W(FO_DELETE)},
	{Say::FolderEmpty, Ask, W(ASK_FOLDER), W(ASK_FOLDER_EMPTY), W(FO_DELETE)},
	{Say::Recent, Ask, W(ASK_RECENT), W(ASK_RECENT_WHY), W(ASK_RECENT_DO)},
	{Say::Replace, Ask, W(ASK_REPLACE), None, W(ASK_REPLACE_DO)},
	{Say::NoOptions, Ask, W(ASK_OPTIONS), W(ASK_OPTIONS_WHY), W(ASK_OPTIONS_DO)},
	{Say::Cheats, Tell, W(SAY_CHEATS), W(SAY_CHEATS_WHY), W(SAY_START)},
	{Say::NewSave, Tell, W(SAY_NEW_SAVE), W(SAY_NEW_SAVE_WHY), W(SAY_START)},
	{Say::SavesHere, Tell, W(SAY_SAVES_HERE), W(SAY_SAVES_HERE_WHY), W(SAY_START)},
	{Say::DsMode, Tell, W(SAY_DS_MODE), None, W(SAY_DS_MODE_DO)},
	{Say::CardOut, Must, W(SAY_CARD_OUT), W(SAY_CARD_OUT_WHY), None},
	{Say::Restart, Must, W(SAY_FINISH), None, W(SAY_RESTART)},
	{Say::DsiMenu, Must, W(SAY_DSI_MENU), W(SAY_DSI_MENU_WHY), W(SAY_RESTART)},
	{Say::NoManual, Must, W(SAY_NO_MANUAL), None, W(SAY_RESTART)},
	{Say::NoSettings, Must, W(SAY_NO_SETTINGS), None, W(SAY_RESTART)},
	{Say::NoClassic, Must, W(SAY_NO_CLASSIC), None, W(SAY_RESTART)},
	{Say::NoGameCard, Must, W(SAY_NO_GAME_CARD), None, W(SAY_RESTART)},
	{Say::Broken, Tell, W(SAY_BROKEN), W(SAY_BROKEN_WHY), None},
	{Say::Folder, Tell, W(SAY_FOLDER), W(NOTE_UNMADE_WHY), None},
	{Say::Running, Tell, W(SAY_RUNNING), None, None},
	{Say::Unlaunch, Tell, W(SAY_UNLAUNCH), W(SAY_UNLAUNCH_WHY), None},
	{Say::NotHere, Tell, W(SAY_NOT_HERE), None, None},
	{Say::GbaBios, Tell, W(SAY_GBA), W(SAY_GBA_WHY), None},
	{Say::TooBig, Tell, W(SAY_TOO_BIG), W(SAY_TOO_BIG_WHY), None},
	{Say::NameTaken, Tell, W(WHY_NAME_TAKEN), W(WHY_NAME_THERE), None},
	{Say::SaveTaken, Tell, W(WHY_NOT_THERE), W(WHY_SAVE_TAKEN), None},
	{Say::Shared, Tell, W(WHY_SHARED), W(WHY_SHARED_BOTH), None},
	{Say::SharedName, Tell, W(WHY_NAME_NOT), W(WHY_SHARED_NAME), None},
	{Say::OtherCard, Tell, W(WHY_NOT_THERE), W(WHY_OTHER_CARD), None},
	{Say::IntoItself, Tell, W(WHY_NOT_THERE), W(WHY_ITSELF), None},
	{Say::TooDeep, Tell, W(WHY_NOT_THERE), W(WHY_DEEP), None},
	{Say::CardError, Tell, W(SAY_CARD_ERROR), W(SAY_CARD_ERROR_WHY), None},
	{Say::Locked, Tell, W(SAY_LOCKED), W(SAY_LOCKED_WHY), None},
	{Say::Fixed, Tell, W(WHY_FIXED), W(WHY_FIXED_WHY), None},
	{Say::Lost, Tell, W(WHY_LOST), None, None},
	{Say::OnlyGames, Tell, W(WHY_ONLY_GAMES), None, None},
	{Say::Busy, Tell, W(WHY_BUSY), W(WHY_BUSY_WHY), None},
	{Say::NameEmpty, Tell, W(WHY_EMPTY), None, None},
	{Say::NameLong, Tell, W(WHY_NAME_NOT), W(WHY_LONG), None},
	{Say::NameSign, Tell, W(WHY_NAME_NOT), W(WHY_SIGN), None},
	{Say::NameEnd, Tell, W(WHY_NAME_NOT), W(WHY_END), None},
	{Say::NameSpace, Tell, W(WHY_NAME_NOT), W(WHY_SPACE), None},
	{Say::NameNot, Tell, W(WHY_NAME_NOT), W(WHY_ANOTHER), None},
	{Say::NameLetters, Tell, W(WHY_NAME_NOT), W(WHY_LETTERS), None},
	{Say::NotRemoved, Tell, W(WHY_NOT_REMOVED), W(NOTE_UNMADE_WHY), None},
	{Say::Back, Tell, W(NEWS_OFF), W(NEWS_BACK), None},
	{Say::BackIn, Tell, W(NEWS_OFF), W(NEWS_BACK_IN), None},
	{Say::NextTime, Tell, W(NEWS_NEXT), W(NEWS_NEXT_WHY), None},
	{Say::SomeStay, Tell, W(NEWS_SOME), W(NEWS_SOME_WHY), None},
	{Say::Missing, Tell, W(NEWS_MISSING), W(NEWS_MISSING_WHY), None},
	{Say::Twice, Tell, W(NEWS_TWICE), W(NEWS_TWICE_WHY), None},
	{Say::Changed, Tell, W(NEWS_CHANGED), W(NEWS_CHANGED_WHY), None},
};
#undef W
static_assert(sizeof(rows) / sizeof(rows[0]) == size_t(Say::Count));

// The names, one after the other, into the places a sentence has for them; two in one sentence share the room, and a short one leaves the other what it
// does not need.
constexpr int Room = 188, Tile = 182;                         // dots in the thin letters: beside a little picture, on a tile
struct Names {
	std::u16string of[2]; int next = 0;
	std::u16string take() { return next < 2 ? std::move(of[next++]) : std::u16string(); }
	std::u16string into(const std::string *s, int room) {
		if (!s) return {};
		std::u16string t = words(*s);
		const size_t a = t.find(u"%s"), b = a == t.npos ? a : t.find(u"%s", a + 2);
		if (a == t.npos) return t;
		const std::u16string one = take();
		if (b != t.npos) {
			const std::u16string two = take();
			t.erase(b, 2);
			const int left = room - TileHost::wide(t.substr(0, a) + t.substr(a + 2), true);
			t.insert(b, tileNamed(u"%s", two, std::max(left / 2, left - TileHost::wide(one, true))));
		}
		return tileNamed(t, one, room);
	}
};
std::unique_ptr<TileSheet> make(Say what, std::string_view one, std::string_view two, const std::string *second, std::function<TileGo()> then) {
	const Row *r = nullptr;
	for (const Row &of : rows) if (of.say == what) r = &of;
	if (!r) return nullptr;
	if (!then) then = [row = r->form != Must] { return TileGo::leave(1, row); };
	Names names; names.of[0] = words(one); names.of[1] = words(two);
	std::u16string title = names.into(r->one, Room), why = second ? words(*second) : names.into(r->two, Room), tile = names.into(r->tile, Tile);
	if (r->form == Ask) return tileAsk(std::move(title), std::move(why), words(STR_FO_CANCEL), std::move(tile), std::move(then));
	auto p = tileSay(std::move(title), std::move(why), std::move(tile), std::move(then));
	if (p && r->form == Must) p->back.clear();
	return p;
}
std::string put(const std::string &s, const std::string &n) { const size_t at = s.find("%s"); return at == s.npos ? s : s.substr(0, at) + n + s.substr(at + 2); }

struct Choice final : TileSheet {
	std::vector<std::u16string> deeds; std::function<TileGo(int)> pick;
	int lines() override { return int(deeds.size()); }
	void line(int i, TileLine &to) override { to.word = deeds[i]; to.does = TileHost::wordOk(); }
	TileGo press(int i) override { return pick ? pick(i) : TileGo::leave(i + 1, true); }
};
} // namespace

std::u16string TileHost::wordOk() { return words(STR_ASK_OK); }
std::u16string TileHost::wordBack() { return words(STR_BACK); }

std::unique_ptr<TileSheet> pageSay(Say what, std::string_view one, std::string_view two, std::function<TileGo()> then) {
	return make(what, one, two, nullptr, std::move(then));
}

std::unique_ptr<TileSheet> pageWhy(const NavFileOps::Refusal &r) {
	using NavFileOps::Why; using NavFileOps::NameProblem;
	const auto say = [&](Say s, const std::string &one = {}, const std::string &two = {}) { return make(s, one, two, nullptr, {}); };
	switch (r.why) {
	case Why::None: case Why::Nothing: return nullptr;
	case Why::NameTaken: return say(Say::NameTaken, r.name, r.place);
	case Why::SaveTaken: return say(Say::SaveTaken, r.other);
	case Why::SharedSave: return say(Say::Shared, r.name, r.other);
	case Why::SharedName: return say(Say::SharedName, r.other);
	case Why::OtherCard: return say(Say::OtherCard);
	case Why::IntoItself: return say(Say::IntoItself);
	case Why::TooDeep: return say(Say::TooDeep);
	case Why::CardFull: return say(Say::CardFull);
	case Why::CardLocked: return say(Say::Locked);
	case Why::CardError: return say(Say::CardError);
	case Why::FixedList: return say(Say::Fixed, r.place);
	case Why::Gone: return say(Say::Lost, r.name);
	case Why::OnlyGames: return say(Say::OnlyGames);
	case Why::Busy: return say(Say::Busy, r.name);
	case Why::NeedsCheck: return say(Say::CardCheck);
	case Why::Unfinished: return say(Say::Restart);
	case Why::NotEmpty: {
		NavFileOps::Contents in = r.contents;
		if (in.games || in.hiddenGames || in.folders) in.saves = in.files = 0;      // they belong to the games: the folder's own page says it alike (pageFolderMenu.cpp)
		const std::string all = NavFileOps::describe(in), full = put(STR_ASK_FOLDER_FULL, all);
		return make(Say::FolderFull, r.name, {}, TileHost::wide(words(full), true) <= Room ? &full : &STR_ASK_FOLDER_ALL, {});     // a number is never cut
	}
	case Why::BadName:
		switch (r.problem) {
		case NameProblem::None: return nullptr;
		case NameProblem::Empty: return say(Say::NameEmpty);
		case NameProblem::TooLong: return say(Say::NameLong);
		case NameProblem::BadCharacter: return say(Say::NameSign);
		case NameProblem::BadEnd: return say(Say::NameEnd);
		case NameProblem::LeadingSpace: return say(Say::NameSpace);
		case NameProblem::Reserved: case NameProblem::MenuName: return say(Say::NameNot);
		case NameProblem::NotText: return say(Say::NameLetters);
		}
	}
	return nullptr;
}

std::unique_ptr<TileSheet> pageNews(const NavFileOps::Recovery &r, std::string_view whereTitle) {
	using NavFileOps::Recovery; using NavFileOps::State;
	const std::string &name = r.plan.title.empty() ? r.plan.name : r.plan.title;
	const std::string where = whereTitle.empty() ? NavFileOps::nameOf(r.where) : std::string(whereTitle);
	switch (r.kind) {
	case Recovery::Nothing: case Recovery::Finished: return nullptr;
	case Recovery::Undone: return pageSay(r.plan.op == NavFileOps::Op::MoveAllOut ? Say::BackIn : Say::Back, name);
	case Recovery::Unfinished: return pageSay(r.settleError == NavFileOps::Err::Damaged ? Say::CardCheck : Say::NextTime);
	case Recovery::Stopped: return pageSay(Say::SomeStay, r.plan.name);
	case Recovery::Anomaly: return pageSay(r.anomaly == State::Lost ? Say::Missing : r.anomaly == State::CrossLinked ? Say::Twice : Say::Changed, where);
	}
	return nullptr;
}

std::unique_ptr<TileSheet> pageNoStart(Say what, int error, bool again) {
	const std::string why = again ? STR_SAY_AGAIN_WHY : put(STR_SAY_ERROR, std::to_string(error));
	return make(what, {}, {}, &why, {});
}
#ifndef HOME_GUEST
std::unique_ptr<TileSheet> pageNoSwitch(bool old) {
	auto p = tileSay(words(STR_YD_TWILIGHT_NO), words(old ? STR_YD_TWILIGHT_OLD : STR_YD_TWILIGHT_CARD), words(STR_SAY_RESTART), [] { return TileGo::leave(1, false); });
	if (p) p->back.clear();
	return p;
}
#endif

std::string pageSaved(const LastSave &s) {
	if (s.known == LastSave::Never) return STR_SAVED_NEVER;
	if (s.known == LastSave::Failed) return STR_SAVED_FAILED;
	if (s.known != LastSave::At || s.at <= 0) return STR_SAVED_UNKNOWN;
	constexpr time_t Minute = 60, Hour = 60 * Minute, Day = 24 * Hour;
	const time_t gone = s.now - s.at, days = s.now / Day - s.at / Day;                  // the console's clock knows no zones
	if (gone >= 0) {                                                                // else the clock was set back: the date
		if (gone < Minute) return STR_SAVED_NOW;
		if (gone < 2 * Minute) return STR_SAVED_MINUTE;
		if (gone < Hour) return put(STR_SAVED_MINUTES, std::to_string(int(gone / Minute)));
		if (gone < 2 * Hour) return STR_SAVED_HOUR;
		if (!days) return put(STR_SAVED_HOURS, std::to_string(int(gone / Hour)));
		if (days == 1) return STR_SAVED_YESTERDAY;
	}
	struct tm t;
	if (!gmtime_r(&s.at, &t)) return STR_SAVED_UNKNOWN;
	std::string month = STR_SAVED_MONTHS, day = STR_SAVED_DAY;
	size_t from = 0;
	for (int i = 0; i < t.tm_mon && from != month.npos; ++i) { from = month.find(' ', from); if (from != month.npos) ++from; }
	month = from == month.npos ? std::to_string(t.tm_mon + 1) : month.substr(from, month.find(' ', from) - from);
	if (const size_t at = day.find("%d"); at != day.npos) day.replace(at, 2, std::to_string(t.tm_mday));
	if (const size_t at = day.find("%m"); at != day.npos) day.replace(at, 2, month);
	return put(STR_SAVED_DATE, day);
}

std::unique_ptr<TileSheet> pageLeave(std::string_view held, std::string_view target, const LastSave &save, std::function<TileGo()> then) {
	const std::string saved = pageSaved(save);
	return make(target.empty() ? Say::Close : Say::Switch, held, target, &saved, std::move(then));
}

std::unique_ptr<TileSheet> pageFirst(std::string_view held, bool inside, const LastSave &save, std::function<TileGo()> then) {
	const std::string saved = inside ? std::string() : pageSaved(save);
	return make(inside ? Say::FirstIn : Say::First, held, {}, inside ? nullptr : &saved, std::move(then));
}

std::unique_ptr<TileSheet> pageChoice(std::string_view title, std::string_view second, std::initializer_list<std::string_view> deeds, std::function<TileGo(int)> pick) {
	std::unique_ptr<Choice> p(new (std::nothrow) Choice);
	if (!p) return nullptr;
	p->title = words(title); p->name = words(second); p->back = TileHost::wordBack(); p->pick = std::move(pick);
	for (const std::string_view d : deeds) p->deeds.push_back(words(d));
	return p;
}

std::unique_ptr<TileSheet> pageRemove(std::string_view name, std::string_view detail, std::string_view hide, bool offerDelete, std::function<std::unique_ptr<TileSheet>()> asks) {
	const auto pick = [asks = std::move(asks)](int i) { return !i ? TileGo::leave(2, true) : asks ? TileGo::open(asks()) : TileGo::leave(1, true); };
	detail = detail.substr(0, detail.find('\n'));
	if (const size_t dot = detail.rfind('.'); dot != detail.npos && dot && detail.size() - dot <= 5 && detail.find(' ', dot) == detail.npos) detail = detail.substr(0, dot);      // the file's name as the row says it: without ".nds"
	if (detail == name) detail = {};                       // never the same words twice
	return offerDelete ? pageChoice(name, detail, {hide, STR_FO_DELETE}, pick) : pageChoice(name, detail, {hide}, pick);
}

int pageShow(std::unique_ptr<TileSheet> page, int icon, bool wrong, void (*above)()) {
	if (!page || ms().theme != TWLSettings::EThemeDSi || showdialogbox) return -1;
	page->icon = launchCardGone() ? -1 : icon;             // a start has taken the picture out of its tile: it lies on the card above
	const NavFooterListHold bar;                           // its words stand until the page's come
	NavDialogInput input(NavArb::CtxDialog);               // the pad is nobody else's; the page reads its own keys
#ifndef HOME_GUEST
	if (homeSwitchAsks()) return 0;                        // Home's Switch goes through this menu unseen: it opens at the game first, and asks there
	if (homeSwitchMenuHidden()) {                          // any other page: on two white screens nobody would see it
		homeSwitchRevealMenu();
		fadeType = controlTopBright = true;
		while (!screenFadedIn()) bgOperations(true);
	}
#endif
	if (!TilePages::open(std::move(page))) return -1;
	if (wrong) snd().playWrong();
	while (TilePages::pass()) { input.shown(); if (above) above(); bgOperations(true); while (input.take()) {} }
	bannerTextShown = false;                               // the title box is the row's again
	return TilePages::out();
}
#endif

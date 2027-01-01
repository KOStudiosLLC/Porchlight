#pragma once
// Every question and every message of the menu on the new lower screen: one row for each in pageAsk.cpp, its words in language.inl. A row says what has
// happened (or what is asked), one reason, and at most one way out. Built in with WIDE_TILES=1; where a function gives back no page, today's dialog comes.
#ifdef WIDE_TILES
#include "tileAsk.h"
#include "navFileOps.h"
#include <ctime>
#include <initializer_list>
#include <string_view>

enum class Say : u8 {
	// questions: "Cancel" in the frame, the deed below it
	Delete, FolderFull, FolderEmpty, Recent, Replace, NoOptions, Switch, Close,
	// messages with a way on
	Cheats, NewSave, SavesHere, DsMode, Unread, Failed, SaveFailed,
	// messages without a way back: the console restarts, or only POWER is left
	CardOut, Restart, DsiMenu, NoManual, NoSettings, NoClassic, NoGameCard,
	// a start that came to nothing
	SaveFull, SaveUnmade, CardCheck, Gone, Part, Broken, Folder, Running, Unlaunch, NotHere, GbaBios, TooBig,
	// a move, a name, a deletion that cannot be
	NameTaken, SaveTaken, Shared, SharedName, OtherCard, IntoItself, TooDeep, CardFull, CardError, Locked, Fixed, Lost, OnlyGames, Busy,
	NameEmpty, NameLong, NameSign, NameEnd, NameSpace, NameNot, NameLetters, NotRemoved,
	// after the power went out
	Back, BackIn, NextTime, SomeStay, Missing, Twice, Changed,
	// Home
	NotClosed, Unreadable, First, FirstIn, FirstAll, FirstAllIn, Sixth, Unresumed, Saving,
	Count
};
// The page of a row; nothing without memory. `one` and `two` go to the places for names in it, in the order they are read, shortened to their room.
// The deed of a question and the way out of a message call `then`; without it all pages close and TilePages::out() is 1.
std::unique_ptr<TileSheet> pageSay(Say, std::string_view one = {}, std::string_view two = {}, std::function<TileGo()> then = {});
// Why a change on the card cannot be, and what came of one the power cut. Nothing as well where there is nothing to say. whereTitle: as in NavFileOps::say().
std::unique_ptr<TileSheet> pageWhy(const NavFileOps::Refusal &);
std::unique_ptr<TileSheet> pageNews(const NavFileOps::Recovery &, std::string_view whereTitle = {});
// NoManual, NoSettings, NoClassic, NoGameCard: the error's number, or `again` where it helps to turn the console off and on.
std::unique_ptr<TileSheet> pageNoStart(Say, int error, bool again);
#ifndef HOME_GUEST
std::unique_ptr<TileSheet> pageNoSwitch(bool old);       // the change to the other menu of this card did not come about; old: BOOT.NDS cannot do it
#endif
// "Close Zelda?" (another game, `target`, is to start, and the held one can not stay paused) and "Close game?" (empty target). Always asked; what is known of the last save stands under it, and never
// how much would be lost.
struct LastSave { enum Known : u8 { Nobody, Never, Failed, At } known = Nobody; time_t at = 0, now = 0; };
std::unique_ptr<TileSheet> pageLeave(std::string_view held, std::string_view target, const LastSave &, std::function<TileGo()> then = {});
// "Close Zelda first": it is paused, and it (or, inside: the folder it lies in) is to be deleted, moved or renamed. The deed closes it, and the change can be asked for again.
std::unique_ptr<TileSheet> pageFirst(std::string_view held, bool inside, const LastSave &, std::function<TileGo()> then);
std::string pageSaved(const LastSave &);              // "Last saved 12 minutes ago"
// Deeds to choose from, one under the other, the first in the frame. `pick` says what comes after one of them (from 0); without it all pages close and
// out() is its number from 1.
std::unique_ptr<TileSheet> pageChoice(std::string_view title, std::string_view second, std::initializer_list<std::string_view> deeds, std::function<TileGo(int)> pick = {});
// Hide (or Show) and Delete for one thing of the row: out() is 2 for the first, 1 for the second. `asks` makes the question that comes before a deletion;
// without it there is none. offerDelete false: only the first.
std::unique_ptr<TileSheet> pageRemove(std::string_view name, std::string_view detail, std::string_view hide, bool offerDelete, std::function<std::unique_ptr<TileSheet>()> asks = {});
// For a place that waits for its answer, as today's dialogs do: the page is the first one, everything else goes on beside it, and back it comes when it has
// closed. 0: B or "Cancel"; 1 and up: the deed; -1: no page, so today's dialog has to ask (no memory, a look of the menu without wide tiles, a sheet or a page
// that is up already). icon: whose little picture stands in the title box, -1 none. wrong: with the sound for something that cannot be.
int pageShow(std::unique_ptr<TileSheet>, int icon = -1, bool wrong = false, void (*above)() = nullptr);     // above: once a refresh, what goes on over it (rowAbove)
#define PAGE_SHOW pageShow
#else
#define PAGE_SHOW(...) (-1)      // a build without them: today's dialogs ask
enum class Say : unsigned char { Sixth, Unresumed, Saving };      // (handed on with those dialogs' words)
#endif
#if defined(HOME_GUEST) && !HOME_WRITES
#define PAGE_FILES(...) (-1)     // about a change of files: this Home makes none
#else
#define PAGE_FILES PAGE_SHOW
#endif

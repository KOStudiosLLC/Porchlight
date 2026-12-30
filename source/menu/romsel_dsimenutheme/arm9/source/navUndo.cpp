#include "navUndo.h"
#if !defined(HOME_GUEST) || HOME_WRITES
#include "coldFiles.h"
#include "navBurst.h"
#include "common/stringtool.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "fileBrowse.h"
#include "graphics/FontGraphic.h"
#include "graphics/fontHandler.h"
#include "graphics/graphics.h"
#include "iconTitle.h"
#include "language.h"
#include "navFileOpsBack.h"
#include "navDialogInput.h"
#include "navGameTitle.h"
#include "navGames.h"
#include "navHoldConfirm.h"
#include "navHudNotice.h"
#include "navInput.h"
#include "navLibrary.h"
#include "navListing.h"
#include "navPowerReply.h"
#include "navThings.h"
#include "sound.h"
#include "pages/pageAsk.h"
#include <algorithm>
#include <dirent.h>
#include <fat.h>
#include <nds.h>

extern int file_count;
extern volatile u32 vblankCount;
extern touchPosition touch;
void recalculateBoxesCount();
void bgOperations(bool waitFrame, bool allowIdle = false);

namespace NavUndo {
namespace {
using NavFileOps::Op;
constexpr u32 StandsFor = 20;   // refreshes the whole question stands before A counts: two quick presses lie 9 to 15 apart
constexpr u32 FirstLine = 120; // refreshes the line says first which older one went for good, when it had to go before this deletion
constexpr int Sinks = 14;       // dots, when A has been held for it

NavFileOps::Plan offer;                     // the change B takes back
std::u16string offerWord, offerLine, wentLine;
u32 saidAt = 0;
bool tooMany = false;                       // a game was deleted: with 60 there already the oldest goes, but only when this can no longer be undone
bool leaving = false;                       // the last game went out of "Deleted": the B that closes it is no key of the player's, the line stays
bool makingRoom = false;                    // ... and that is what runs now
bool madeRoom = false;                      // ... or was the last change: it comes by itself, without a sound
std::vector<std::string> before;            // the row it was made in, by name
std::string from;                           // ... and that row's folder
NavFileOps::RowBefore was;                  // ... and the order somebody laid it in
bool onlyOrder = false;                     // it was that order that changed, and no file
bool takingBack = false;                    // the change that runs is a way back: it has none of its own
bool tooFull = false;                       // this card has no room for the folder itself: deleting is for good and asked, until the next start
volatile bool inside = false, asking = false, counting = false;
volatile int sunk = 0;

std::u16string named(const std::string &sentence, const std::string &title) { return FontGraphic::utf8to16(replaceAll(sentence, "%s", title)); }
std::string card() { return ms().secondaryDevice ? "fat:" : "sd:"; }
std::string deleted() { return NavFileOps::deletedFolder(card()); }

// Is something in it? Asked of the card once after each change.
bool something() {
	static bool is = false;
	static std::string of;
	static unsigned after = ~0u;
	static bool hiddenToo = false;
	const std::string folder = deleted();
	if (of == folder && after == navFileOpsSession().completed() && hiddenToo == (bool)ms().showHidden) return is;
	of = folder; after = navFileOpsSession().completed(); hiddenToo = ms().showHidden; is = false;
	DIR *const dir = opendir(folder.c_str());
	while (dir && !is) {
		const dirent *const e = readdir(dir);
		if (!e) break;
		if (e->d_name[0] == '.' || !NavListing::listedInRow(e->d_name, e->d_type == DT_DIR, true, {})) continue;
		is = !NavListing::hiddenFromRow(e->d_name, hiddenToo ? 0 : FAT_getAttr((folder + "/" + e->d_name).c_str()), hiddenToo);
	}
	if (dir) closedir(dir);
	return is;
}

bool powerSpeaks() {
#if MENU_POWER_TAP_REPLY
	return powerReplyActive();
#else
	return false;
#endif
}

void over() { offer = NavFileOps::Plan(); offerWord.clear(); offerLine.clear(); wentLine.clear(); onlyOrder = false; }
FILES_COLD void remember(const std::string &folder, NavFolderOrder::Store &orders) { from = folder; was.laid.clear(); orders.get(folder, was.laid); }
}   // namespace

// ---- The offer
static NavFileOps::Outcome unread() { NavFileOps::Outcome out; out.refusal = NavFileOps::refuse(NavFileOps::Why::CardError); return out; }   // the work itself is not to be had (coldFiles.h)
// (one Outcome while the planning runs: it is 300 bytes of the menu's 13.8 KB stack)
FILES_COLD static void forGoodInstead(NavFileOps::Outcome &out, const std::string &folder, const std::string &name, const std::string &title) { out = NavFileMenu::Planner().deleteGame(folder, name, title); }
FILES_COLD static NavFileOps::Outcome goes(const std::string &folder, const std::string &name, const std::string &title, bool &forGood) {
	forGood = tooFull || !navLibraryEnabled() || !(ms().showDirectories || NavGames::on());   // no room for it, or nobody would see where it lies
	NavFileOps::Outcome out = forGood ? NavFileMenu::Planner().deleteGame(folder, name, title) : NavFileMenu::Planner().putAway(folder, name, title);
	if (forGood || out.refusal.why != NavFileOps::Why::CardFull) return out;
	forGood = true;
	forGoodInstead(out, folder, name, title);
	return out;
}
FILES_GATE NavFileOps::Outcome remove(const std::string &folder, const std::string &name, const std::string &title, bool &forGood) {
	ColdFiles page;
	if (page) return goes(folder, name, title, forGood);
	forGood = false;
	return unread();
}

bool pressed(unsigned keys) {
	if (leaving) return leaving = false;
	if (!keys || (offerLine.empty() && !offered())) return false;
	if ((keys & KEY_TOUCH) && touch.py >= 171) keys = navLibraryFooterAction(touch.px);
	if (offered() && (keys & KEY_B)) return true;
	over();
	return false;
}

// Each way hands its plan straight on: one more Outcome on the way is 300 bytes of the menu's 13.8 KB stack, and the planning below takes most of it.
FILES_COLD static NavFileOps::Outcome planned(std::string &select) {
	if (offer.op == Op::PutAway) {
		select = offer.name;
		for (const auto &step : offer.steps)
			if (step.kind == NavFileOps::StepKind::Rename) return NavFileMenu::Planner().putBack(NavFileOps::parentOf(step.b), NavFileOps::nameOf(step.b), offer.title, offer.from);
	}
	if (offer.op == Op::Move) {
		// The row it stands in now is the folder's it goes back to, or, lifted out of a folder, the one that folder stands in.
		select = NavFileOps::samePath(ms().romfolder[ms().secondaryDevice], offer.to) ? NavFileOps::nameOf(offer.from) : offer.name;
		return NavFileMenu::Planner().move(offer.to, offer.name, offer.from);
	}
	if (offer.op == Op::DropCreate) {
		for (const auto &note : offer.notes)
			if (note.kind == NavFileOps::NoteKind::OrderSet && !note.list.empty()) select = note.list.back();   // the new folder's own order: the dropped one stands last
		return NavFileMenu::Planner().moveAllOut(offer.from, offer.name, {});
	}
	select = offer.name;
	return NavFileMenu::Planner().rename(offer.from, offer.insideOrder.front(), offer.name, offer.title);
}

std::string nameBefore() { return offer.op == Op::Rename ? offer.name : std::string(); }
FILES_COLD static NavFileOps::Outcome wayBack(std::string &select) {
	NavFileOps::Outcome out = planned(select);
	takingBack = !out.refusal;
	if (out.refusal) over();
	else if (offer.op == Op::Move || offer.op == Op::DropCreate || offer.op == Op::Rename) NavFileOps::onlyWhatWent(out.plan, offer, offer.op == Op::Move ? offer.name : select, was);
	return out;
}
FILES_GATE NavFileOps::Outcome back(std::string &select) {
	ColdFiles page;
	if (page) return wayBack(select);
	return unread();   // the offer stands: the card is asked again with the next B
}

FILES_COLD static void before_(const NavFileOps::Plan &plan, NavFileOps::Rows<DirEntry> &rows, NavFolderOrder::Store &orders) {
	madeRoom = false;
	if (takingBack && plan.op != Op::PutBack) {
		if (NavFileOps::samePath(from, plan.to)) rows.was = before;
	} else if (plan.op == Op::PutBack) {
		if (!offerWord.empty() && NavFileOps::samePath(from, plan.to)) rows.was = before;
		else rows.rows.erase(std::remove_if(rows.rows.begin(), rows.rows.end(), [&](const auto &row) { return NavFileOps::samePath(row.folder, plan.to); }), rows.rows.end());   // where in it nobody remembers: it is read again
	} else if (const auto *row = rows.find(plan.from)) {
		before = NavFolderOrder::namesOf(row->entries, [](const DirEntry &e) -> const std::string & { return e.name; });
		remember(plan.from, orders);
		was.toHadNone = NavFileOps::givesFirstOrder(plan, orders);
	}
}

FILES_GATE void queued(const NavFileOps::Plan &plan, NavFileOps::Rows<DirEntry> &rows, NavFolderOrder::Store &orders) {
	ColdFiles page;   // the plan was queued out of it: it is there
	if (page) before_(plan, rows, orders);
}

FILES_COLD static void after(const NavFileOps::Plan *done) {
	const NavFileOps::Plan went = navFileOpsSession().went();
	const std::u16string gone = went.name.empty() ? std::u16string() : named(STR_FO_OLDEST_GONE, went.title);
	madeRoom = makingRoom;
	makingRoom = false;
	if (!done) {
		if (!gone.empty()) { over(); offerLine = gone; }   // the deletion itself came to nothing, but that one is gone
		// The folder could not be made, on a card without a free block: the next time it is asked, and gone for good.
		const auto &tried = navFileOpsSession().plan();
		if (tried.op == Op::PutAway && navFileOpsSession().result().refusal.why == NavFileOps::Why::CardFull) tooFull = true;
		takingBack = false;
		return;
	}
	over();
	if (done->op == Op::DeleteGame || done->op == Op::RemoveDeleted) tooFull = false;   // that made room
	if (takingBack) { takingBack = false; return; }
	const std::string title = done->title.empty() ? NavGameTitle::stem(done->name) : done->title;
	if (done->op == Op::PutAway) {
		offer = *done;
		offerWord = FontGraphic::utf8to16(STR_FO_UNDO);
		offerLine = named(STR_FO_WAS_DELETED, title);
		wentLine = gone; saidAt = vblankCount;   // rare: the 61st of the last time was still there
		tooMany = true;
	} else if (madeRoom) offerLine = named(STR_FO_OLDEST_GONE, title);
	else if (!inside && (done->op == Op::Move || done->op == Op::DropCreate || (done->op == Op::Rename && done->name[0] != '.'))) {   // (a dot goes when what is hidden is shown again)
		offer = *done;
		offerWord = FontGraphic::utf8to16(STR_FO_UNDO);
	} else if (inside && (done->op == Op::PutBack || done->op == Op::Move)) offerLine = named(STR_FO_IS_BACK, title);
}
FILES_GATE void published(const NavFileOps::Plan *done) {
	sunk = 0;
	ColdFiles page;
	if (page) return after(done);
	over();   // it is done, and nothing says so: no way back is offered that could not be read either
	madeRoom = makingRoom = takingBack = false;
}

bool leaves() {
	leaving = inside && NavFileOps::samePath(ms().romfolder[ms().secondaryDevice], deleted()) && !something();
	return leaving;
}

bool makesRoom(NavFileOps::Outcome &out) {
	if (!tooMany || offered() || inside || navLibraryRecent()) return false;   // inside: nothing goes under the player's eyes, and one put back makes the room
	tooMany = false;
	return makingRoom = NavFileMenu::Planner().oneTooMany(card(), out);
}
bool quietly() { return makingRoom || madeRoom; }

FILES_GATE void ordering(const std::string &folder, NavFolderOrder::Store &orders) { over(); ColdFiles page; if (page) remember(folder, orders); }   // without it the order is not written either
void ordered() { onlyOrder = true; offerWord = FontGraphic::utf8to16(STR_FO_UNDO); }
bool backOrder(NavFolderOrder::Store &orders) {
	if (!onlyOrder) return false;
	if (was.laid.empty() ? !navOrderReset(orders, from) : !navOrderSave(orders, from, was.laid)) snd().playWrong();
	over();
	return true;
}

const std::u16string &line() { return !wentLine.empty() && vblankCount - saidAt < FirstLine ? wentLine : offerLine; }
const std::u16string &word() { return offerWord; }

// ---- "Deleted"
bool here() { return inside && !navLibraryRecent(); }
bool at(const std::string &folder) { return NavFileOps::within(folder, deleted()); }

void stands(std::vector<DirEntry> &row) {
	const std::string folder = deleted();
	row.erase(std::remove_if(row.begin(), row.end(), [&](const DirEntry &e) { return e.isDirectory && NavFileOps::samePath(e.fullPath, folder); }), row.end());
	if (!something()) return;
	row.emplace_back(NavFileOps::DeletedFolder, true, (int)row.size(), false);
	row.back().fullPath = folder;   // as one that lies elsewhere: it is not taken into the hand, renamed or hidden
	row.back().beside = 0;
}

void listed(std::vector<DirEntry> &row) {
	navBurstLeft();
	if (navLibraryRecent()) return;
	const std::string &folder = ms().romfolder[ms().secondaryDevice];
	const bool place = navLibraryEnabled() && NavGames::at() == NavGames::At::Folder;
	inside = place && at(folder);
	if (!place || !ms().showDirectories || !NavFileOps::isRoot(folder)) return;
	stands(row);
	file_count = row.size();
	recalculateBoxesCount();
}

NavFileOps::Outcome restore(const DirEntry &game, const std::string &title) {
	return NavFileMenu::Planner().putBack(ms().romfolder[ms().secondaryDevice], game.name, title, NavGames::on() ? NavGames::home() : card() + "/");
}

// In place, no sheet: the title says it, the bar and the key have the answers, and while A is held the tile goes down. B counts at once.
// The word for yes comes with the refresh from which A counts, and an A from before that one does nothing, not even later.
bool removes(const std::string &title) {
	if (const int said = PAGE_FILES(pageSay(Say::Delete, title), CURPOS); said >= 0) return said;
	constexpr u32 OtherKeys = KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_START | KEY_SELECT | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_TOUCH;
	NavDialogInput input(NavArb::CtxDialog);
	navInputEnable(false);
	over();
	offerLine = FontGraphic::utf8to16(title);
	asking = true; counting = false;
	clearText();
	const std::u16string asks = FontGraphic::utf8to16(STR_FO_FOR_GOOD);
	writeBannerText(asks, asks + u"\n" + FontGraphic::utf8to16(STR_FO_SAVE_STAYS), true);
	updateText(false);
	bool yes = false, power = powerSpeaks();
	NavHoldConfirm::State hold;
	const u32 shown = vblankCount;
	for (u32 last = shown;;) {
		if (navInputLidClosed()) break;
		bgOperations(true, false);
		const int frames = int(vblankCount - last);
		last = vblankCount;
		if (!counting && vblankCount - shown >= StandsFor) { input.shown(); counting = true; }
		const unsigned intent = input.take();
		const u32 raw = keysCurrent();
		const auto held = hold.step(raw & KEY_A, raw & OtherKeys, frames, counting);
		sunk = hold.bar * Sinks / NavHoldConfirm::HoldFrames;
		if (hold.held) navThingsHold(hold.held, NavHoldConfirm::HoldFrames);
		const bool now = powerSpeaks(), tapped = now && !power;
		power = now;
		if (held == NavHoldConfirm::Result::Confirmed) { yes = true; break; }
		if (held == NavHoldConfirm::Result::Left || intent == NavArb::ActDialogCancel || tapped) break;
	}
	if (!yes) { snd().playBack(); sunk = 0; }
	asking = counting = false;
	over();
	return yes;
}
bool asks() { return asking; }
bool counts() { return counting; }
int sinks() { return sunk; }
}
#endif

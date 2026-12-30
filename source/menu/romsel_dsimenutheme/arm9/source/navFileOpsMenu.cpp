#include "navFileOpsMenu.h"
#include "coldFiles.h"
#include "dirEntry.h"
#include "navFileOpsRows.h"
#include "navFileOpsCard.h"
#include "common/homeGuestFixed.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "common/flashcard.h"
#include "language.h"
#include "navTestFault.h"
#include "homeGuest/menuHome.h"
#include "common/homePlaces.h"
#include "quickSwapPage.h"
#if defined(HOME_GUEST) && HOME_WRITES
#include "homeGuestRuntime.h"
#include "homeGuestAbi.h"
#include "common/homeNotes.h"
#endif

std::string NavFileOps::navFileOpsDefaultFolderName() { return STR_FO_NEW_FOLDER; }

namespace {
NavFileOps::CardIo card;
NavFileOps::Context context;
std::unique_ptr<NavFileOps::FollowNotes> notes;
std::unique_ptr<NavFileOps::Session> session;
std::vector<NavFileOps::Recovery> recovered;
std::string bootDetail;
bool settingsFollowApplied=false;
bool settingsRecoveryPending=true;
}

// GAMES THAT ARE STILL OPEN: the one Home stands over, and those that wait on the card (homePlaces.h). Moved, renamed, hidden or deleted, with its save or the
// folder it lies in, such a game could not go on any more. So every plan asks here first, and is refused (Why::Busy) until the game has been closed.
static std::vector<HomeOpenGame> openGames;
static std::vector<std::string> openAsked;
#ifndef HOME_GUEST
static bool openRead;                                              // only this menu closes one while it runs: read from the card once
#endif
static void stillOpen(std::vector<std::string> paths) {
#ifdef HOME_GUEST
 openGames = homeOpenGames();
#if HOME_WRITES
 // (closed over a program whose loader empties no place: only a note says so until the menu has done it)
 openGames.erase(std::remove_if(openGames.begin(), openGames.end(), [](const HomeOpenGame &g) { return HomeNotes::shutPlace(g.number, g.turn, g.left); }), openGames.end());
#endif
 if (const auto *paused = homeMenuStayed() ? nullptr : homeMenuPausedGameInfo()) openGames.push_back({paused->ndsPath, paused->savPath, 0});
#else
 if (!openRead) { openGames = homeOpenGames(); openRead = true; }
#endif
 openAsked = std::move(paths);
 context.busy.clear();
 for (const auto &g : openGames) for (const auto *its : {&g.game, &g.save}) if (!its->empty()) context.busy.push_back(*its);
}

#if !defined(HOME_GUEST) || HOME_WRITES
FILES_COLD static bool putRight() {
 using namespace NavFileOps;
 bool safe = true;
 for (const char *device : {"sd:", "fat:"}) {
  if (device[0] == 's' ? !sdFound() : !flashcardFound()) continue;
  const auto pendingStart = notes->pending.size();
  auto result = recover(card, *notes, device, [](const Plan &part) {
   return Planner(card, context).moveAllOut(part.to, part.name, part.insideOrder);
  });
  // Continue means this first part's notes were already committed before
  // power went away; recover does not apply them again. Settings still need
  // to follow them. Duplicate followSetting applications are idempotent.
  if (result.kind == Recovery::Finished || result.kind == Recovery::Stopped)
   notes->pending.insert(notes->pending.begin() + pendingStart, result.plan.notes.begin(), result.plan.notes.end());
  // settle() can fail even when the journal is absent or already Done.
  if (result.settleError != Err::Ok) result.kind = Recovery::Unfinished;
  if (result.kind == Recovery::Unfinished || result.kind == Recovery::Anomaly) safe = false;
  recovered.push_back(result);
  if (!safe) break; // no further allocating writes after an unresolved recovery
 }
 // The note that every change writes first gets its place now, while there is room: on a full card Delete could not start for want of it.
 if (safe) Journal(card, sys().isRunFromSD() ? "sd:" : "fat:").prepare();
 return safe;
}
#endif
FILES_GATE bool navFileOpsRecover() {
 using namespace NavFileOps;
 settingsRecoveryPending=true;
 settingsFollowApplied=false;
 context.files = NoteFiles::on(sys().isRunFromSD() ? "sd:" : "fat:");
 notes.reset(new FollowNotes(card, context.files));
 session.reset(new Session(card, *notes));
#ifdef HOME_GUEST
 stillOpen({});
 // Missing identity is not permission to write: Home's card/service write
 // gates remain disabled independently of this planner's precise busy list.
#if HOME_WRITES
 // A change this Home could not finish: it was built anew for that, and puts it right as the menu does when it starts. Any other visit
 // leaves it to the menu; until then no other change begins (journalAllows).
 if (!homeMenuReopenFinishes()) return true;
 ColdFiles page;
 if (NAV_TEST_FAULT != 12 && page && putRight()) return true;
 hgSdWriteNoMore();
 return false;
#else
 return true;
#endif
#else
 return putRight();
#endif
}
NavFileOps::Io &navFileOpsIo() { return card; }
NavFileOps::Context &navFileOpsContext() { return context; }
NavFileOps::Session &navFileOpsSession() { return *session; }
bool navFileOpsUnderway() { return session && session->busy(); }
#ifdef HOME_GUEST
void navFileOpsGameClosed() { context.busy.clear(); }   // the game Home came over is closed: from here on it may be moved, renamed and deleted as any other
#endif
FILES_GATE bool navFileOpsService(bool writeQuiet, void (*committed)(const NavFileOps::Plan &)) {
#if defined(HOME_GUEST) && !HOME_WRITES
 return false;
#endif
 if (!writeQuiet || !session->busy()) return false;
 ColdFiles page;
 if (!page) return session->stopped();   // half done, it is the next start's to put right (the note on the card says what)
 const bool over = session->service(writeQuiet, context, committed);
#if defined(HOME_GUEST) && (NAV_TEST_FAULT == 11 || NAV_TEST_FAULT == 12)
 if (session->moved()) hgSdWriteNoMore();
#endif
 return over;
}
FILES_GATE bool navFileOpsBegin(const NavFileOps::Outcome &out) {
 HG_UNWRITTEN_RETURN(false);   // asked here once: what has begun is seen through to its answer, also when the card stops taking it
 ColdFiles page;
 return page && session->queue(out);
}
FILES_COLD static bool ordered(NavFolderOrder::Store &orders, const std::string &folder, const std::vector<std::string> *names, bool aside) {
 return names ? orders.save(folder, *names) : aside ? orders.keepAside(folder) : orders.reset(folder);
}
FILES_GATE bool navOrderSave(NavFolderOrder::Store &orders, const std::string &folder, const std::vector<std::string> &names) { ColdFiles page; return page && ordered(orders, folder, &names, false); }
FILES_GATE bool navOrderKeepAside(NavFolderOrder::Store &orders, const std::string &folder) { ColdFiles page; return page && ordered(orders, folder, nullptr, true); }
FILES_GATE bool navOrderReset(NavFolderOrder::Store &orders, const std::string &folder) { ColdFiles page; return page && ordered(orders, folder, nullptr, false); }
FILES_COLD static std::string saidWhole(const NavFileOps::Refusal &refusal) { return NavFileOps::say(refusal); }
FILES_GATE std::string navFileOpsSay(const NavFileOps::Refusal &refusal) {
 if (refusal.why == NavFileOps::Why::None) return {};
 ColdFiles page;
 return page ? saidWhole(refusal) : std::string("Something went wrong with the SD card. Nothing was changed.");
}
FILES_COLD static bool followed(NavFileOps::Rows<DirEntry> &rows, const NavFileOps::Plan *plan, const std::string *changed, NavFileOpsRead read) {
 return plan ? rows.committed(*plan, read) : rows.changed(*changed, read);
}
FILES_GATE bool navFileOpsRowsFollow(NavFileOps::Rows<DirEntry> &rows, const NavFileOps::Plan &plan, NavFileOpsRead read) { ColdFiles page; return page && followed(rows, &plan, nullptr, read); }
FILES_GATE bool navFileOpsRowsFollow(NavFileOps::Rows<DirEntry> &rows, const std::string &changed, NavFileOpsRead read) { ColdFiles page; return page && followed(rows, nullptr, &changed, read); }
void __attribute__((weak)) navFileOpsDidFinish(NavFileOps::Op, const char *) {}

namespace NavFileMenu {
using NavFileOps::Outcome;
// The work itself; Planner's functions below are the doors to it (coldFiles.h).
namespace {
struct Behind {
	static NavFileDisplay::Label gameName(const std::string &, const std::string &, const std::string &);
	static NavFileOps::Refusal displayRefusal(NavFileOps::Refusal, const std::string &, const std::string &, const std::string &, const std::string &);
	static Outcome createFolder(const std::string &, const std::vector<std::string> &, int);
	static Outcome dropCreate(const std::string &, const std::string &, const std::string &, const std::string &, const std::string &);
	static Outcome move(const std::string &, const std::string &, const std::string &, const std::vector<std::string> &);
	static Outcome rename(const std::string &, const std::string &, const std::string &, const std::string &);
	static Outcome deleteGame(const std::string &, const std::string &, const std::string &);
	static Outcome putAway(const std::string &, const std::string &, const std::string &);
	static bool oneTooMany(const std::string &, Outcome &);
	static Outcome putBack(const std::string &, const std::string &, const std::string &, const std::string &);
	static Outcome removeForGood(const std::string &, const std::string &, const std::string &);
	static Outcome deleteFolder(const std::string &, const std::string &);
	static Outcome moveAllOut(const std::string &, const std::string &, const std::vector<std::string> &);
	static NavFileOps::Refusal hide(const std::string &, bool);
};
}
FILES_COLD static std::string title(const std::string &path) {
 NavGameTitle::Options o;
 o.gameLanguage=ms().getGameLanguage(); o.titleLanguage=ms().getTitleLanguage();
 o.custom=ms().showCustomIcons;
 o.icons=std::string(sys().isRunFromSD() ? "sd:" : "fat:")+"/_nds/TWiLightMenu/icons";
 return NavGameTitle::read(path,o);
}
FILES_COLD static std::string gameTitle(const std::string &p, const std::string &name, std::string known = {}) {
 if (known.empty()) known=title(NavFileOps::join(p,name));
 return known.empty() ? NavGameTitle::stem(name) : known;
}
FILES_COLD NavFileDisplay::Label Behind::gameName(const std::string &p, const std::string &name, const std::string &known) {
 return NavFileDisplay::game(card,context,p,name,title,known);
}
FILES_COLD NavFileOps::Refusal Behind::displayRefusal(NavFileOps::Refusal r, const std::string &from, const std::string &to,
                                  const std::string &item, const std::string &known) {
 return NavFileDisplay::refusal(card,context,r,from,to,title,item,known);
}
FILES_COLD static Outcome display(Outcome out, const std::string &from, const std::string &to,
                       const std::string &item = {}, const std::string &known = {}) {
 out.refusal=Behind::displayRefusal(out.refusal,from,to,item,known);
 return out;
}
std::vector<HomeOpenGame> openHere() {
 std::vector<HomeOpenGame> those;
 for (const auto &g : openGames) for (const auto &path : openAsked) if (homeOpenGameIn(g, path)) { those.push_back(g); break; }
 return those;
}
std::vector<HomeOpenGame> openHere(const std::string &path) { stillOpen({path}); return openHere(); }
bool openInside() {
 for (const auto &g : openHere()) {
  bool itself = false;
  for (const auto &path : openAsked) itself = itself || NavFileOps::samePath(path, g.game) || NavFileOps::samePath(path, g.save);
  if (!itself) return true;
 }
 return false;
}
FILES_GATE std::string openTitle(const HomeOpenGame &g) {
 ColdFiles page;
 return page ? gameTitle(NavFileOps::parentOf(g.game), NavFileOps::nameOf(g.game)) : NavFileOps::nameOf(g.game);
}
bool closeOpen(const HomeOpenGame &g) {
#ifdef HOME_GUEST
#if QUICK_SWAP && defined(HOME_GUEST)
 if (!g.number) return false;                                       // the one Home stands over. Nothing is changed on the card before that one has been closed
 if (quickSwapOf(g.game) > 0) return quickSwapShut(g.game);
#if HOME_WRITES
 // The held game waits a second time, with another of its saves: the choice does not show that one, so its place is emptied by its number.
 uint32_t no = 0;
 return hgSdHop(HGA_SD_HOP_DROP, g.number, nullptr, 0, &no) && (!no || no == HOP_NO_STATE || (no == HOP_NO_GAME && HomeNotes::keepShut(g.number, g.turn, g.left)));
#else
 return false;
#endif
#else
 return false;
#endif
#else
 const bool closed = homeOpenGameClose(g);
 if (closed) homeWaitsForget(g.game, g.number);
 openGames = homeOpenGames();
 return closed;
#endif
}
FILES_COLD Outcome Behind::createFolder(const std::string &p, const std::vector<std::string> &row, int at) {
 return NavFileOps::Planner(card, context).createFolder(p, row, at);
}
FILES_COLD Outcome Behind::dropCreate(const std::string &p, const std::string &a, const std::string &b, const std::string &ta, const std::string &tb) {
 // ta/tb are banner FIRST lines: they name the new folder (sharedTitleWords).
 // A refusal names the games by those lines; hand it their files instead so
 // it is labelled like every other prompt (full title, duplicate-only detail).
 stillOpen({NavFileOps::join(p,a),NavFileOps::join(p,b)});
 Outcome out=NavFileOps::Planner(card, context).dropCreate(p, a, b, ta, tb);
 const std::string shownA=ta.empty() ? a : ta, shownB=tb.empty() ? b : tb;
 auto file=[&](std::string &n, bool preferTarget) {
  if (preferTarget && n==shownB) n=b;
  else if (n==shownA) n=a;
  else if (n==shownB) n=b;
 };
 using NavFileOps::Why;
 const Why why=out.refusal.why;
 if (why==Why::SharedSave || why==Why::Gone || why==Why::Busy || why==Why::TooDeep) file(out.refusal.name,false);
 if (why==Why::SharedSave) file(out.refusal.other,true);
 return display(out,p,p);
}
FILES_COLD Outcome Behind::move(const std::string &p, const std::string &a, const std::string &to, const std::vector<std::string> &order) {
 NavFileOps::Info info;
 std::string shown;
 const bool game=card.info(NavFileOps::join(p,a),info) && info.exists && !info.dir && NavFileOps::isGame(context,a);
 // Put into "Deleted" by hand it is deleted: its save stays, and the way back is known. A folder goes as folders do.
 if (NavFileOps::samePath(to,NavFileOps::deletedFolder(NavFileOps::deviceOf(p)))) return game ? putAway(p,a,{}) : deleteFolder(p,a);
 stillOpen({NavFileOps::join(p,a)});
 if (game) shown=gameTitle(p,a);
 return display(NavFileOps::Planner(card, context).move(p, a, to, order, shown),p,to,a,shown);
}
FILES_COLD Outcome Behind::rename(const std::string &p, const std::string &a, const std::string &b, const std::string &title) {
 stillOpen({NavFileOps::join(p,a)});
 return NavFileOps::Planner(card, context).rename(p, a, b, title);
}
FILES_COLD NavFileOps::Refusal Behind::hide(const std::string &path, bool hidden) {
 stillOpen({path});
 const auto p=NavFileOps::parentOf(path);
 return displayRefusal(NavFileOps::setHiddenChecked(card, context, path, hidden),p,p,{},{});
}
FILES_COLD Outcome Behind::deleteGame(const std::string &p, const std::string &a, const std::string &title) {
 const auto shown=gameTitle(p,a,title);
 stillOpen({NavFileOps::join(p,a)});
 return display(NavFileOps::Planner(card, context).deleteGame(p, a, shown),p,p,a,shown);
}
// These stand deepest on the menu's 13.8 KB stack: one Outcome (300 bytes) each while they plan, and what is only seldom needed in a function of its own.
FILES_COLD static __attribute__((noinline)) bool oldest(Outcome &out, NavFileOps::Planner &planner, const std::string &device, bool onlyOneTooMany) {
 NavFileOps::DeletedList list(card, device);
 if (!list.read()) return false;
 const auto games=list.games();
 if (onlyOneTooMany) {
  size_t there=0;
  NavFileOps::Info info;
  if (games.size()>NavFileOps::DeletedMost) for (const auto &g : games) there+=card.info(g.path(),info) && info.exists;
  if (there<=NavFileOps::DeletedMost) return false;
 }
 for (const auto &g : games) {
  out=planner.removeDeleted(device, g.name());
  if (!out.refusal) return true;
 }
 return false;
}
FILES_COLD static __attribute__((noinline)) void oldestGoes(Outcome &out, NavFileOps::Planner &planner, const std::string &p, const std::string &a, const std::string &shown) {
 Outcome first;
 if (!oldest(first,planner,NavFileOps::deviceOf(p),false)) return;
 out=planner.putAway(p, a, shown, true);
 out.first={first.plan};
}
FILES_COLD static __attribute__((noinline)) void asAnyOther(Outcome &out, NavFileOps::Planner &planner, const std::string &p, const std::string &a, const std::string *to, const std::string &title) {
 if (to) out=planner.move(p, a, *to, {}, title);
 else out=planner.deleteGame(p, a, title);
}
FILES_COLD static bool inDeleted(const std::string &p) { return NavFileOps::samePath(p,NavFileOps::deletedFolder(NavFileOps::deviceOf(p))); }
FILES_COLD Outcome Behind::putAway(const std::string &p, const std::string &a, const std::string &title) {
 const auto shown=gameTitle(p,a,title);
 stillOpen({NavFileOps::join(p,a)});
 NavFileOps::Planner planner(card, context);
 Outcome out=planner.putAway(p, a, shown);
 if (out.refusal.why==NavFileOps::Why::CardFull) oldestGoes(out,planner,p,a,shown);
 if (!out.first.empty()) out.first.front().title=gameTitle(out.first.front().from,out.first.front().name);   // it is named when it is gone
 out.refusal=displayRefusal(out.refusal,p,p,a,shown);
 return out;
}
FILES_COLD bool Behind::oneTooMany(const std::string &device, Outcome &out) {
 NavFileOps::Planner planner(card, context);
 if (!oldest(out,planner,device,true)) return false;
 out.plan.title=gameTitle(out.plan.from,out.plan.name);
 return true;
}
FILES_COLD Outcome Behind::putBack(const std::string &p, const std::string &a, const std::string &title, const std::string &home) {
 stillOpen({NavFileOps::join(p,a)});
 NavFileOps::Planner planner(card, context);
 const bool in=inDeleted(p);
 Outcome out=in ? planner.putBack(NavFileOps::deviceOf(p), a) : planner.move(p, a, home, {}, title);
 if (!out.refusal) out.plan.title=title;
 else if (in && out.refusal.why==NavFileOps::Why::Gone) asAnyOther(out,planner,p,a,&home,title);
 out.refusal=displayRefusal(out.refusal,p,out.refusal ? home : out.plan.to,a,title);
 return out;
}
FILES_COLD Outcome Behind::removeForGood(const std::string &p, const std::string &a, const std::string &title) {
 stillOpen({NavFileOps::join(p,a)});
 NavFileOps::Planner planner(card, context);
 const bool in=inDeleted(p);
 Outcome out=in ? planner.removeDeleted(NavFileOps::deviceOf(p), a) : planner.deleteGame(p, a, title);
 if (!out.refusal) out.plan.title=title;
 else if (in && out.refusal.why==NavFileOps::Why::Gone) asAnyOther(out,planner,p,a,nullptr,title);
 out.refusal=displayRefusal(out.refusal,p,p,a,title);
 return out;
}
FILES_COLD Outcome Behind::deleteFolder(const std::string &p, const std::string &a) {
 stillOpen({NavFileOps::join(p,a)});
 return NavFileOps::Planner(card, context).deleteFolder(p, a);
}
FILES_COLD Outcome Behind::moveAllOut(const std::string &p, const std::string &a, const std::vector<std::string> &order) {
 stillOpen({NavFileOps::join(p,a)});
 return display(NavFileOps::Planner(card, context).moveAllOut(p, a, order),NavFileOps::join(p,a),p);
}

// ---- The doors. Without the page nothing is planned: the card would not even give that.
static NavFileOps::Refusal unread() { auto r=NavFileOps::refuse(NavFileOps::Why::CardError); r.device=sys().isRunFromSD() ? "sd:" : "fat:"; return r; }
static Outcome unplanned() { Outcome out; out.refusal=unread(); return out; }
#define DOOR(CALL, ELSE) { ColdFiles page; if (!page) return ELSE; return Behind::CALL; }
FILES_GATE NavFileDisplay::Label gameName(const std::string &p, const std::string &a, const std::string &known) DOOR(gameName(p,a,known), (NavFileDisplay::Label{a,{}}))
FILES_GATE NavFileOps::Refusal displayRefusal(NavFileOps::Refusal r, const std::string &from, const std::string &to, const std::string &item, const std::string &known) DOOR(displayRefusal(r,from,to,item,known), r)
FILES_GATE NavFileOps::Refusal hide(const std::string &path, bool hidden) DOOR(hide(path,hidden), unread())
FILES_GATE Outcome Planner::createFolder(const std::string &p, std::vector<std::string> row, int at) DOOR(createFolder(p,row,at), unplanned())
FILES_GATE Outcome Planner::dropCreate(const std::string &p, const std::string &a, const std::string &b, const std::string &ta, const std::string &tb) DOOR(dropCreate(p,a,b,ta,tb), unplanned())
FILES_GATE Outcome Planner::move(const std::string &p, const std::string &a, const std::string &to, std::vector<std::string> order) DOOR(move(p,a,to,order), unplanned())
FILES_GATE Outcome Planner::rename(const std::string &p, const std::string &a, const std::string &b, const std::string &title) DOOR(rename(p,a,b,title), unplanned())
FILES_GATE Outcome Planner::deleteGame(const std::string &p, const std::string &a, const std::string &title) DOOR(deleteGame(p,a,title), unplanned())
FILES_GATE Outcome Planner::putAway(const std::string &p, const std::string &a, const std::string &title) DOOR(putAway(p,a,title), unplanned())
FILES_GATE bool Planner::oneTooMany(const std::string &device, Outcome &out) DOOR(oneTooMany(device,out), false)
FILES_GATE Outcome Planner::putBack(const std::string &p, const std::string &a, const std::string &title, const std::string &home) DOOR(putBack(p,a,title,home), unplanned())
FILES_GATE Outcome Planner::removeForGood(const std::string &p, const std::string &a, const std::string &title) DOOR(removeForGood(p,a,title), unplanned())
FILES_GATE Outcome Planner::deleteFolder(const std::string &p, const std::string &a) DOOR(deleteFolder(p,a), unplanned())
FILES_GATE Outcome Planner::moveAllOut(const std::string &p, const std::string &a, std::vector<std::string> order) DOOR(moveAllOut(p,a,order), unplanned())
}

FILES_COLD static bool follow() {
 bool changed=false;
 std::string *values[]={&ms().romPath[0],&ms().romPath[1],&ms().romfolder[0],&ms().romfolder[1],
                       &ms().defaultRomfolder[0],&ms().defaultRomfolder[1]};
 const auto &keys=NavFileOps::FileNotes::settingKeys();
 for(size_t i=0;i<keys.size();++i) {
  std::string before,after;
  const bool recorded=settingsRecoveryPending && notes->savedSettings.get("BEFORE",keys[i],before) &&
                      notes->savedSettings.get("AFTER",keys[i],after);
  if(recorded && (*values[i]==before || *values[i]==after))
   changed|=NavFileOps::FileNotes::followSavedSetting(notes->savedSettings,keys[i],*values[i]);
  else for(const auto &note:notes->pending)changed|=NavFileOps::followSetting(*values[i],note,i>=2);
 }
 // Consume the durable mapping once after boot. Live operations follow their
 // fresh notes; later navigation may deliberately reuse an old folder name.
 settingsRecoveryPending=false;
 notes->pending.clear();
 settingsFollowApplied=true;
 return changed;
}
FILES_GATE bool navFileOpsFollowSettings() {
 if (!notes) return false;
#ifdef HOME_GUEST
 if (notes->pending.empty()) return false;   // what an earlier start left is the whole menu's to follow; nothing was changed here
#endif
 ColdFiles page;
 return page && follow();
}
// Called only after TWLSettings has successfully saved these in-memory values.
// Keep the record if its acknowledgement fails; next boot settles/retries it.
FILES_COLD static bool acknowledged() { return notes->settingsSaved()==NavFileOps::Err::Ok; }
FILES_GATE bool navFileOpsSettingsSaved() {
 if(!notes || !settingsFollowApplied || (session && session->busy()))return true;
 ColdFiles page;
 if(!page || !acknowledged())return false;
 settingsFollowApplied=false;
 return true;
}
std::string navFileOpsBootDetail() { return bootDetail; }
#if !defined(HOME_GUEST) || HOME_WRITES
FILES_COLD static void bootNews(std::string &text, bool menu, std::vector<NavFileOpsNews> *news) {
 for (auto r : recovered) {
  std::string whereTitle;
  // Fatal pre-settings boot diagnostics never read settings or scan titles.
  // The menu path runs only after settings/extensions and the input UI exist.
  if (menu) {
   auto labelFor=[&](const std::string &folder, const std::string &name, const std::string &known) {
    NavFileDisplay::Label label{name,{}};
    NavFileOps::Info info;
    if (NavFileOps::isGame(context,name) && card.info(NavFileOps::join(folder,name),info) && !info.dir)
     label=NavFileMenu::gameName(folder,name,known);
    if (!label.detail.empty()) { if (!bootDetail.empty()) bootDetail+='\n'; bootDetail+=label.detail; }
    return label.title;
   };
   if (r.kind==NavFileOps::Recovery::Undone && r.plan.op!=NavFileOps::Op::MoveAllOut)
    r.plan.title=labelFor(r.plan.from,r.plan.name,r.plan.title);
   if (r.kind==NavFileOps::Recovery::Anomaly)
    whereTitle=labelFor(NavFileOps::parentOf(r.where),NavFileOps::nameOf(r.where),
      NavFileOps::nameOf(r.where)==r.plan.name ? r.plan.title : std::string());
   r.refusal=NavFileMenu::displayRefusal(r.refusal,r.plan.from,r.plan.to,r.plan.name,r.plan.title);
   if (!r.refusal.detail.empty()) { if (!bootDetail.empty()) bootDetail+='\n'; bootDetail+=r.refusal.detail; }
  }
  const auto line = NavFileOps::say(r,whereTitle);
  if (!line.empty()) { if (!text.empty()) text += '\n'; text += line; if (news) news->push_back({r, whereTitle}); }
 }
}
#endif
FILES_GATE std::string navFileOpsBootNotice(bool menu, std::vector<NavFileOpsNews> *news) {
 std::string text;
 bootDetail.clear();
#if !defined(HOME_GUEST) || HOME_WRITES
 if (!recovered.empty()) if (ColdFiles page; page) bootNews(text, menu, news);
#endif
 recovered.clear();
 // At the first page alone: the browser asks here for every folder and list it opens, and in a change of view nobody sees the sheet
 // that waits for its key. A card that takes nothing any more later on is named by each change and each start it refuses.
 static bool asked;
 if (sys().cardsAreReadOnly() && !asked) {
  if (!text.empty()) text += '\n';
  text += "You can look around, but nothing can be changed and no game started until the card has been checked on a computer.";
 }
 asked |= menu;
 return text;
}

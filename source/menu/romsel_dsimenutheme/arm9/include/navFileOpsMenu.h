#pragma once
#include "navFileOpsSession.h"
#include "navFileOpsDisplay.h"
#include "navFileOpsRows.h"
#include "navFolderOrderStore.h"
struct DirEntry;

struct HomeOpenGame;
// DSi-theme owner. Boot is called before settings and theme logging.
bool navFileOpsRecover();
NavFileOps::Io &navFileOpsIo();
NavFileOps::Context &navFileOpsContext();
NavFileOps::Session &navFileOpsSession();
bool navFileOpsFollowSettings();
struct NavFileOpsNews { NavFileOps::Recovery what; std::string where; };
std::string navFileOpsBootNotice(bool menu = false, std::vector<NavFileOpsNews> *news = nullptr);   // news: the same, one by one (pages/pageAsk.h)
std::string navFileOpsBootDetail();
bool navFileOpsService(bool writeQuiet, void (*committed)(const NavFileOps::Plan &) = nullptr);
bool navFileOpsBegin(const NavFileOps::Outcome &out);        // it is to be done: no write yet
std::string navFileOpsSay(const NavFileOps::Refusal &refusal);
// The rows Browse knows, after a part of it is on the card, or one name of it was changed.
using NavFileOpsRead = bool (*)(const std::string &path, DirEntry &entry, bool &visible);
bool navFileOpsRowsFollow(NavFileOps::Rows<DirEntry> &rows, const NavFileOps::Plan &plan, NavFileOpsRead read);
bool navFileOpsRowsFollow(NavFileOps::Rows<DirEntry> &rows, const std::string &changed, NavFileOpsRead read);
// The laid orders are written through these three; reading them is the store's own (navFolderOrderStore.h).
bool navOrderSave(NavFolderOrder::Store &orders, const std::string &folder, const std::vector<std::string> &names);
bool navOrderReset(NavFolderOrder::Store &orders, const std::string &folder);
bool navOrderKeepAside(NavFolderOrder::Store &orders, const std::string &folder);
// Successful complete operation, after the in-RAM row is published. Effects
// may provide a strong definition; the default does nothing. Never a write.
void navFileOpsDidFinish(NavFileOps::Op kind, const char *pathTo);

// Keep the read-only planner out of the animation-heavy browser translation
// unit. This cold code is built for size; carry/render code keeps its flags.
namespace NavFileMenu {
NavFileDisplay::Label gameName(const std::string &folder, const std::string &name, const std::string &known = {});
NavFileOps::Refusal displayRefusal(NavFileOps::Refusal, const std::string &source, const std::string &destination,
                                 const std::string &item = {}, const std::string &known = {});
NavFileOps::Refusal hide(const std::string &path, bool hidden);
struct Planner {
 NavFileOps::Outcome createFolder(const std::string &, std::vector<std::string>, int);
 NavFileOps::Outcome dropCreate(const std::string &, const std::string &, const std::string &, const std::string &, const std::string &);
 NavFileOps::Outcome move(const std::string &, const std::string &, const std::string &, std::vector<std::string> = {});
 NavFileOps::Outcome rename(const std::string &, const std::string &, const std::string &, const std::string & = {});
 NavFileOps::Outcome deleteGame(const std::string &, const std::string &, const std::string &);
 // Deleted (navUndo.h). putAway: with 61 there the oldest goes for good before; CardFull: that cannot be, deleteGame() is left.
 NavFileOps::Outcome putAway(const std::string &, const std::string &, const std::string &);
 // A 61st lies there, whose deletion can no longer be undone: out takes the oldest away.
 bool oneTooMany(const std::string &device, NavFileOps::Outcome &out);
 // `folder` is Deleted or one in it. A game no line is kept for (a computer put it there) goes to `home`; it is removed as any other.
 NavFileOps::Outcome putBack(const std::string &folder, const std::string &, const std::string &title, const std::string &home);
 NavFileOps::Outcome removeForGood(const std::string &folder, const std::string &, const std::string &title);
 NavFileOps::Outcome deleteFolder(const std::string &, const std::string &);
 NavFileOps::Outcome moveAllOut(const std::string &, const std::string &, std::vector<std::string>);
};
// The open games (common/homePlaces.h) among what was planned last, or in this path: the game itself, its save, or a folder that holds one, at any depth.
std::vector<HomeOpenGame> openHere();
std::vector<HomeOpenGame> openHere(const std::string &path);
bool openInside();                      // ... it is the folder they lie in that was asked about, not they themselves
std::string openTitle(const HomeOpenGame &);
bool closeOpen(const HomeOpenGame &);   // false: the card did not take it, it is open as before
}

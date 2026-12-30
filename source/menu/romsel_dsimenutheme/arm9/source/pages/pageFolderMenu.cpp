// What a folder's page asks of the menu (pageFolderMenu.h).
#ifdef WIDE_TILES
#include "pageFolderMenu.h"
#include "pageLoop.h"
#include "pageWords.h"
#include "pageAsk.h"
#include "folderCount.h"
#include "../fileBrowse.h"
#include "../graphics/tilePageMenu.h"
#include "../navDirWalk.h"
#include "../ndsheaderbanner.h"
#include "navFolderPreview.h"
#if __has_include("writePageMenu.h")
#include "writePageMenu.h"
#endif
#include "common/twlmenusettings.h"
#include <climits>
#include <cstring>
#include <new>
#include <unistd.h>
#if defined(HOME_GUEST) && HOME_WRITES
extern bool navOpenHolds(const std::string &path);                         // fileBrowse.cpp: the game that waits is in there
#endif
extern unsigned navPageNow();                                              // fileBrowse.cpp: another number for each page that is listed
namespace {
struct Asked {
	std::string parent, name;
	std::unique_ptr<NavFileOps::Outcome> renamed; bool over = false;      // over: it has its new name and the keyboard has gone, so the page goes too
	NavFileOps::Refusal full;                                              // what is in it, if there is something
	FolderSays says; bool known = false;                                   // nothing changes in it while its page is open: the card is read once
};
Asked *asked = nullptr;
struct Ahead {                                                             // read while the row rests on it (folderTilesAhead)
	enum Step : u8 { Itself, Opens, Walks, All, Asks };                // Asks: only the whole look can say it, at the press
	std::string parent, name; unsigned row = 0; DIR *dir = nullptr; FolderCount count; bool hidden = false; Step step = Itself;
	bool is(const std::string &n) const { return !name.empty() && row == navPageNow() && name == n; }
	void ends(Step s) { if (dir) closedir(dir); dir = nullptr; step = s; }
} ahead;
}
void folderTilesForget() { if (!ahead.name.empty()) { ahead.ends(Ahead::Itself); ahead.name.clear(); } }
void folderTilesAhead(const std::string &name) {
	if (!ahead.is(name)) {
		std::string here(PATH_MAX, '\0');
		if (!getcwd(&here[0], here.size())) return;
		here.resize(strlen(here.c_str()));
		ahead.ends(Ahead::Itself); ahead.parent = NavFileOps::parentOf(NavFileOps::join(here, name)); ahead.name = name; ahead.row = navPageNow(); ahead.count = FolderCount(); ahead.hidden = false;
		return;
	}
	if (tilePageAhead()) return;
	switch (ahead.step) {
	case Ahead::Itself: {
		NavFileOps::Info info;
		const bool there = navFileOpsIo().info(NavFileOps::join(ahead.parent, ahead.name), info) && info.exists && info.dir;
		ahead.hidden = info.hidden; ahead.step = there ? Ahead::Opens : Ahead::Asks;
		break; }
	case Ahead::Opens:
		ahead.dir = opendir(NavFileOps::join(ahead.parent, ahead.name).c_str()); ahead.step = ahead.dir ? Ahead::Walks : Ahead::Asks;
		break;
	case Ahead::Walks: {
		NavDirWalk walk(ahead.dir, false);
		for (int i = 0; i < 32; ++i) {
			NavDirWalk::Extra said;
			const dirent *const e = walk.next(said);
			if (!e) { ahead.ends(!errno && ahead.count.says() ? Ahead::All : Ahead::Asks); break; }
			const std::string n = e->d_name;
			if (n == "." || n == "..") continue;
			if (!said.known) { ahead.ends(Ahead::Asks); break; }      // each would have to be asked by its name
			ahead.count.entry(navFileOpsContext(), n, e->d_type == DT_DIR, said.attrs & ATTR_HIDDEN);
		}
		break; }
	default: break;
	}
}
void FolderPage::says(FolderSays &to) {
	if (asked->renamed && !asked->over) {                                  // back from the keyboard: from here on it has the new name everywhere, the card gets it behind that
		const std::string &name = asked->renamed->plan.insideOrder.front();
		asked->over = true; asked->says.name = pageWords(name); tilePageRowNamed(name);
	}
	if (asked->known) { to = asked->says; return; }
	to.name = pageWords(asked->name);
	to.rename = true; to.hide = !ms().preventDeletion;
	NavFileOps::Refusal full;
	if (ahead.step == Ahead::All && ahead.is(asked->name) && ahead.parent == asked->parent) {
		const std::string p = NavFileOps::folderForm(asked->parent);
		to.hidden = asked->name[0] == '.' || ahead.hidden; to.remove = to.hide && !NavFileOps::menuName(asked->name);
		full = NavFileOps::refuse(NavFileOps::Why::NotEmpty, asked->name); full.contents = ahead.count.in; full.device = NavFileOps::deviceOf(p);
	} else {
		NavFileOps::Info info;
		to.hidden = asked->name[0] == '.' || (navFileOpsIo().info(NavFileOps::join(asked->parent, asked->name), info) && info.hidden);
		auto out = NavFileMenu::Planner().deleteFolder(asked->parent, asked->name);      // only to be told what is in it
		to.remove = to.hide && (out.refusal.why == NavFileOps::Why::NotEmpty || !out.refusal);
		if (out.refusal.why == NavFileOps::Why::NotEmpty) full = std::move(out.refusal);
	}
	if (full) {
		NavFileOps::Contents &in = full.contents;
		if (in.games || in.hiddenGames || in.folders) in.saves = in.files = 0;      // they belong to the games
		to.holds = pageWords(NavFileOps::describe(in));
		asked->full = std::move(full);
	}
	asked->says = to; asked->known = true;
}
std::unique_ptr<TileSheet> FolderPage::question() { return asked->full ? pageWhy(asked->full) : pageSay(Say::FolderEmpty, asked->name); }
std::unique_ptr<TileSheet> FolderPage::rename() {
#if defined(HOME_GUEST) && HOME_WRITES
	if (navOpenHolds(NavFileOps::join(asked->parent, asked->name))) return nullptr;      // the row asks for that game's Close, by its name and before one has written another for the folder
#endif
#if __has_include("writePageMenu.h")
	return writeFolderPage(asked->parent, asked->name, [](const std::string &name) {
		std::unique_ptr<NavFileOps::Outcome> out(new (std::nothrow) NavFileOps::Outcome(NavFileMenu::Planner().rename(asked->parent, asked->name, name)));      // by its door: in Home the work on files is not always there (coldFiles.h)
		if (!out) return std::u16string(u" ");
		if (out->refusal) return pageWords(navFileOpsSay(out->refusal));
		asked->renamed = std::move(out);
		return std::u16string();
	});
#else
	return nullptr;
#endif
}
int folderTiles(const std::string &path, std::unique_ptr<NavFileOps::Outcome> &renamed) {
	Asked now; now.parent = NavFileOps::parentOf(path); now.name = NavFileOps::nameOf(path);
	if (now.name.empty()) return 0;
	asked = &now;
	const int picture = customIcon[CURPOS] > 0 || NavFolderPreview::hasIcon(CURPOS) ? CURPOS : -1;      // its tile's: its own or its first game's. Without one the words have the whole box
	int wants = tilesOverRow([picture] { auto page = folderPage(); if (page) page->icon = picture; return page; }, [](int) { return false; }, [] { return asked->over; });
	if (now.renamed) { wants = FolderPage::Rename; renamed = std::move(now.renamed); }
	asked = nullptr; folderTilesForget();                      // it may be another one now
	return wants;
}
#endif

#pragma once
// What is in a folder, name by name, without keeping the names: a folder may have thousands. The same numbers as NavFileOps::Planner::contents() has for a page that says
// "3 games and 1 folder". Saves and other files count only where there is no game and no folder (whose is a save?): then says() is false, and the whole look has to be taken.
#include "navFileOps.h"
struct FolderCount {
	NavFileOps::Contents in;
	void entry(const NavFileOps::Context &ctx, const std::string &name, bool dir, bool hidden) {
		using namespace NavFileOps;
		if (dir) in.folders += !sameName(name, SavesFolder) && !sameName(name, RamdisksFolder);
		else if (isGame(ctx, name)) ++(hidden || name[0] == '.' ? in.hiddenGames : in.games);
	}
	bool says() const { return in.games || in.hiddenGames || in.folders; }
};

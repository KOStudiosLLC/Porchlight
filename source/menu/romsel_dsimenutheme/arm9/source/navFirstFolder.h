#pragma once
#include <cerrno>
#include <dirent.h>
#include <string>
#include <vector>

#include "navListing.h"

// Where the games are on a card this menu has not shown anything of yet.
//
// The menu used to begin at the top of the card. There a person found "roms"
// (the folder TWiLight Menu++ brings) and had to know that the games are two
// folders further down. The first view now goes there by itself:
//   - into "roms" or "nds" when it holds more games than stand here (a few
//     tools at the top of the card are common, they are not the library);
//   - into any other folder only when it is the only way to a game at all.
// Where there is a real choice - folders by kind, by letter - it stays, so that
// nothing of the person's is passed over. A card without games opens the folder
// they belong in. Asked once: from then on the menu remembers the folder.
//
// Host-compilable: directories are read with opendir/readdir on both.
namespace NavFirstFolder {

constexpr int Enough = 64;       // more games than this in one place need no counting
constexpr int Levels = 4;        // how far down the walk goes
constexpr int Budget = 3000;     // entries read in all, whatever the card holds

// A game by its name. ".md" is more often a read-me than a cartridge, and
// pictures, films, plugins and command files are no games.
inline bool game(const char *name) {
	if (NavListing::isMegaDriveName(name)) return false;
	const int kind = NavListing::rowIconType(name);
	const size_t n = strlen(name);
	return kind != 9 && kind != 19 && kind != 20 && !(n > 5 && strcasecmp(name + n - 5, ".argv") == 0);
}

struct Place { int games = 0; std::vector<std::string> folders; };
// How much may still be read, and whether the card would not say what is in one of the folders: that one is unknown, not empty.
struct Walk { int budget; bool refused = false; };

inline Place read(const std::string &folder, int enough, Walk &walk) {
	static const std::vector<std::string_view> folders{"/"};   // no name ends so: only the row's rule for folders counts (an empty list takes every name)
	Place p;
	if (DIR *d = opendir(folder.c_str())) {
		while (p.games < enough && walk.budget > 0) {
			errno = 0;   // stays so at the end of a folder
			const dirent *e = readdir(d);
			if (!e) { walk.refused |= errno != 0; break; }
			--walk.budget;
			const bool dir = e->d_type == DT_DIR;
			if (e->d_name[0] == '.' || NavListing::startsTheCard(folder.c_str(), e->d_name, dir, false)) continue;
			if (!dir) p.games += game(e->d_name);
			else if (NavListing::listedInRow(e->d_name, true, true, folders)) p.folders.push_back(e->d_name);
		}
		closedir(d);
	} else walk.refused = true;
	return p;
}

// Games in this folder and below it, counted no further than `enough`.
inline int below(const std::string &folder, int enough, int levels, Walk &walk) {
	Place p = read(folder, enough, walk);
	for (const std::string &f : p.folders) {
		if (p.games >= enough || levels <= 0 || walk.budget <= 0) break;
		p.games += below(folder + f + "/", enough - p.games, levels - 1, walk);
	}
	return p.games;
}

// `top` is the top of the card ("sd:/"). Returns a folder with "/" at its end.
inline std::string find(const std::string &top) {
	Walk walk{Budget};
	std::string at = top;
	for (int level = 0; level < Levels; ++level) {
		const Place here = read(at, Enough, walk);
		std::string next;
		for (const std::string &f : here.folders)
			if (strcasecmp(f.c_str(), level ? "nds" : "roms") == 0
			    && below(at + f + "/", here.games + 1, Levels - level, walk) > here.games) next = f;
		if (next.empty() && !here.games) {
			int ways = 0;
			for (const std::string &f : here.folders)
				if (ways < 2 && below(at + f + "/", 1, Levels - level, walk)) { next = f; ++ways; }
			if (ways > 1) next.clear();
			if (!ways && !level && !walk.refused) {
				const std::string empty = top + "roms/nds/";
				if (DIR *d = opendir(empty.c_str())) { closedir(d); return empty; }
			}
		}
		if (next.empty()) break;
		at += next + "/";
	}
	return at;
}

// The "roms" folder at the top of the card came with TWiLight Menu++. Beside
// games that lie there, and with none in it, it is only in their way: the first
// tile of the row would be an empty folder the person never made. True when it
// was taken out; a card that would not say leaves it there. The list is kept as any other, and dropped when anything changes
// in "roms" (navListingCache.cpp), so that a game copied into it shows.
inline bool tookRoms = false;    // it was, since the start
template <class Entries> inline bool withoutEmptyRoms(const std::string &folder, Entries &rows) {
	const size_t colon = folder.find(':');
	if (colon == folder.npos || (colon + 1 < folder.size() && folder.compare(colon + 1, folder.npos, "/") != 0)) return false;
	bool games = false; auto roms = rows.end();
	for (auto e = rows.begin(); e != rows.end(); ++e) {
		if (!e->isDirectory) games = true;
		else if (strcasecmp(e->name.c_str(), "roms") == 0) roms = e;
	}
	Walk walk{300};
	if (!games || roms == rows.end() || below(folder.substr(0, colon) + ":/" + roms->name + "/", 1, Levels, walk) || walk.budget <= 0 || walk.refused) return false;
	rows.erase(roms);
	return tookRoms = true;
}

}   // namespace NavFirstFolder

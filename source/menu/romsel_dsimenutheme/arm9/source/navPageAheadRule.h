// What the menu keeps of the files it has read, and which writes to the card end that. path: whole and in small letters
// (NavListingCache::resolveForHook), null when nobody knows.
#pragma once
#include <string_view>
namespace NavKeptRule {
// Within the menu's own folder: what follows it. Elsewhere: nothing.
inline bool inside(std::string_view path, std::string_view &rest) {
	const size_t at = path.find(":/_nds/twilightmenu");
	if (at == path.npos) return false;
	rest = path.substr(at + 19);
	return true;
}
inline bool log(std::string_view p) { return p.size() > 4 && p.substr(p.size() - 4) == ".log"; }
}
// What a tile shows: every write but those of the menu for itself.
inline bool navPageAheadMinds(const char *path) {
	if (!path) return true;
	std::string_view rest;
	if (NavKeptRule::log(path)) return false;
	if (!NavKeptRule::inside(path, rest)) return true;           // a game, its save with a banner in it, the list of an order
	for (const std::string_view minded : {"/icons", "/gamesettings", "/saves"}) if (rest.substr(0, minded.size()) == minded) return true;
	return rest.size() < 2;                                      // the folder itself
}
// Which game a file is and what is kept for it (navGameIdentity.cpp): that, and everything found by a game's ID.
inline bool navGameMinds(const char *path) {
	if (navPageAheadMinds(path)) return true;
	std::string_view rest;
	if (NavKeptRule::log(path) || !NavKeptRule::inside(path, rest)) return false;
	for (const std::string_view minded : {"/en", "/caseart", "/caseinside", "/boxart", "/gameinfo", "/preview", "/gamesfx"}) if (rest.substr(0, minded.size()) == minded) return true;
	return false;
}
inline bool navGameListWritten(const char *path) { return !path || std::string_view(path).find("/gameinfo") != std::string_view::npos; }

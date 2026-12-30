#pragma once
// Where the row lies, in the words of the line over the title and of the bar's first place. Pure: nav_folder_label_test.py runs it.
#include <string>

namespace NavPlace {
// Top: the folder row (roms/nds), roms or the card itself. InFolders: a folder of the folder row. Inside: any other folder.
enum class Kind : unsigned char { Top, InFolders, Inside };

struct Parts { const char *top; std::string rest; bool folders; };   // rest: "" or "/Mario & Kirby/Classics"
inline Parts parts(std::string folder) {
	while (!folder.empty() && folder.back() == '/') folder.pop_back();
	const size_t colon = folder.find(':'), at = colon == std::string::npos ? 0 : colon + 1;
	const auto in = [&](const char *part, size_t n) { return !folder.compare(at, n, part) && (folder.size() == at + n || folder[at + n] == '/'); };
	if (in("/roms/nds", 9)) return {"Folders", folder.substr(at + 9), true};
	if (in("/roms", 5)) return {"Game systems", folder.substr(at + 5), false};
	return {"SD card", folder.substr(at), false};
}
inline Kind kind(const std::string &folder) {
	const Parts p = parts(folder);
	return p.rest.empty() ? Kind::Top : p.folders && p.rest.find('/', 1) == std::string::npos ? Kind::InFolders : Kind::Inside;
}
// onlyGames: the row there has no folder on it, so the folder row is not called after folders.
inline std::string name(const std::string &folder, bool onlyGames = false) {
	const Parts p = parts(folder);
	return (p.folders && p.rest.empty() && onlyGames ? "Games" : p.top) + p.rest;
}
}

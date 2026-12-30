#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

#include "common/inifile.h"
#include "navCatalogue.h"   // NAV_DIRINFO_MAX_ENTRIES
#include "navListing.h"

// The files the row reads to order and list a folder, beyond the folder itself.
// Shared for the same reason as navListing.h: getDirectoryContents() reads them
// for the folder the owner is in, and the folder tile reads them for a folder
// he has not opened, and the two must read them the same way - the same
// CIniFile, the same section and key, the same delimiter.
//
// The key every one of them uses is the folder's getcwd() form, e.g.
// "sd:/roms/nds/Mario & Kirby" (no trailing slash; the root is "sd:/").
namespace NavListing {

// fileBrowse.cpp's recentlyPlayedIniPath and timesPlayedIniPath. The third order
// file, gameorder.ini, holds the folders' hand-made orders and is read once by
// the order store (navFolderOrderStore.h); navListing.h's orderRow() lays it on.
struct OrderFiles {
	const std::string *recentlyPlayed;
	const std::string *timesPlayed;
	CIniFile *recentRead = nullptr, *timesRead = nullptr;   // what was read of them ahead; null: read now
};

// Recent and Most Played positions for `folder`'s entries
// (NavListing::sortTakesPositions()). Every other sort method reads nothing.
template <class E>
void applySortInputs(const OrderFiles &files, const char *folder, int sortMethod, std::vector<E> &entries) {
	if (sortMethod == SortRecent) {
		CIniFile now;
		if (!files.recentRead) now.LoadIniFile(*files.recentlyPlayed);
		CIniFile &recentlyPlayedIni = files.recentRead ? *files.recentRead : now;
		std::vector<std::string> recentlyPlayed;
		recentlyPlayedIni.GetStringVector("RECENT", folder, recentlyPlayed, ':');
		applyRecent(entries, recentlyPlayed);
	} else if (sortMethod == SortMostPlayed) {
		CIniFile now;
		if (!files.timesRead) now.LoadIniFile(*files.timesPlayed);
		CIniFile &timesPlayedIni = files.timesRead ? *files.timesRead : now;
		for (E &dirEntry : entries) {
			dirEntry.position = timesPlayedIni.HasItem(folder, dirEntry.name) ? timesPlayedIni.GetInt(folder, dirEntry.name, 0) : 0;   // (GetInt alone would write a line for each)
		}
	}
}

// A partial directory index must not hide the real contents of a folder.
// Both the row and its tile use it only if every promised name is present.
// An explicit zero is a valid list. An absent or unread count is not.
inline int dirInfoCount(CIniFile &ini) {
	if (ini.Unread()) return -1;
	const std::string text = ini.GetString("INFO", "GAMES", "");
	if (text.empty()) return -1;
	char *end;
	const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
	const long count = std::strtol(text.c_str(), &end, hex ? 16 : 10);
	if (end != text.c_str() + text.size() || count < 0 || count > NAV_DIRINFO_MAX_ENTRIES) return -1;
	for (int i = 0; i < count; ++i) {
		char key[12];
		std::snprintf(key, sizeof key, "%d", i);
		if (ini.GetString("LIST", key, "").empty()) return -1;
	}
	return (int)count;
}

inline bool dirInfoListing(const char *folder, int *itemCount, std::string *firstName) {
	std::string ini(folder);
	if (ini.empty() || ini.back() != '/') ini += '/';
	ini += "dirInfo.twlm.ini";
	if (access(ini.c_str(), F_OK) != 0) return false;
	CIniFile twlmDirInfo(ini);
	const int count = dirInfoCount(twlmDirInfo);
	if (count < 0) return false;
	*itemCount = count;
	*firstName = count ? twlmDirInfo.GetString("LIST", "0", "") : std::string();
	return true;
}

} // namespace NavListing

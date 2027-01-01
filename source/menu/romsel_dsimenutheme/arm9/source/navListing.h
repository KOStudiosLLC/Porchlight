#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <string_view>
#include <strings.h>
#include <vector>

#include "navDeletedFolder.h"
#include "navFolderOrder.h"   // the hand-made order's own rules (lane/reorder-mechanics)

// What the row lists inside a folder, and in what order. The ONE copy.
//
// getDirectoryContents() (fileBrowse.cpp) answers both questions for the folder
// the owner is standing in. The folder tile (navFolderPreview.cpp) has to answer
// them for a folder he has NOT opened yet: its picture is "the first game he
// will see when he opens it", which is only true while the two answers cannot
// differ. So neither keeps a copy - both call these, and everything that is
// not here (readdir, FAT_getAttr, the two position .ini files, the folder's
// hand-made order) is read by the caller and handed in. No setting is read
// here either: each reaches these as an argument, which is what lets
// getDirectoryContents() key its RAM listings on the settings it reads itself
// (navListingSignature()).
//
// Moved here from fileBrowse.cpp without changing a single decision: the gates
// are the old expressions, the comparators are the old predicate and the old
// two lambdas, and the position loops are the old loops. std::sort makes the
// same comparisons whatever the element type, so the tile sorting its own small
// records reaches the same order the row reaches sorting DirEntry. Since
// lane/reorder-mechanics, Custom takes no positions from gameorder.ini: that
// file is the folders' hand-made orders, applied on top of the global sort by
// orderRow() below with NavFolderOrder::applySaved().
//
// Host-compilable: the C++ standard library and <strings.h>, nothing else
// (navFolderOrder.h is the same).
namespace NavListing {

// TWLSettings::ESort*. fileBrowse.cpp pins these with static_assert.
enum SortMethod { SortAlphabetical = 0, SortRecent = 1, SortMostPlayed = 2, SortFileType = 3, SortCustom = 4 };

// libfat's ATTR_HIDDEN. fileBrowse.cpp pins it with static_assert.
constexpr int AttrHidden = 0x02;

// What the tile's scan keeps per entry: exactly the fields the comparators read.
struct Entry {
	std::string name;
	bool isDirectory = false;
	int position = 0;
	bool customPos = false;
};

// An empty list accepts every name; a macOS "._" sidecar never matches a list.
inline bool nameEndsWith(const std::string_view name, const std::vector<std::string_view> &extensionList) {
	if (name.size() == 0)
		return false;

	if (extensionList.size() == 0)
		return true;

	if (name.substr(0, 2) == "._")
		return false; // Don't show macOS's index files

	for (const std::string_view &ext : extensionList) {
		if (name.length() > ext.length() && strcasecmp(name.substr(name.length() - ext.length()).data(), ext.data()) == 0)
			return true;
	}
	return false;
}

// Gate 1: hidden by the menu. `attrs` is what FAT_getAttr() returned for the
// entry (0 when hidden files are shown, because then it is never asked). A
// failed lookup returns -1, which has the hidden bit set, so an entry whose
// attributes cannot be read is hidden - on the row and on the tile alike.
inline bool hiddenFromRow(const char *name, int attrs, bool showHidden) {
	return !showHidden && ((attrs & AttrHidden) || (name[0] == '.' && strcmp(name, "..") != 0));
}

// The way up ("..") in the library view: B goes up from anywhere, so a folder with
// something in it has no tile for it, and an empty one has it as its only tile.
// Asked of the finished list, never of the card's own entry: a Mac hides that one
// in every folder it makes, Windows does not, and the row must look the same.
template <class Entries> inline void wayUp(Entries &rows, bool below) {
	const bool there = !rows.empty() && rows.front().name == "..";
	if (there && rows.size() > 1) rows.erase(rows.begin());
	else if (rows.empty() && below) rows.insert(rows.begin(), {"..", true, 0, false});
}

// Gate 1b: what starts the console from this card - TWiLight Menu++'s own files
// and the console's folder of installed titles, known by what is in it: a folder
// of the person's own may be called "title" too - is no game of the person's. At
// the top of the card only: a program somewhere else may well be called boot.nds.
// "Show hidden files" shows them, as it does every other hidden thing. Nor is "Deleted" there (navUndo.h): it has its own place in the row.
inline bool installedTitles(const char *folder) {
	DIR *const d = opendir(folder);
	bool found = false;
	int left = 16;
	while (d && !found && left--) {
		const dirent *const e = readdir(d);
		if (!e) break;
		found = strlen(e->d_name) == 8 && strncmp(e->d_name, "000300", 6) == 0;   // 00030004 and its kind
	}
	if (d) closedir(d);
	return found;
}
inline bool startsTheCard(const char *folder, const char *name, bool isDirectory, bool showHidden) {
	const char *const colon = strchr(folder, ':');
	if (isDirectory && colon && (!colon[1] || strcmp(colon + 1, "/") == 0) && strcasecmp(name, NavFileOps::DeletedFolder) == 0) return true;
	if (showHidden || !colon || (colon[1] && strcmp(colon + 1, "/") != 0))
		return false;
#ifndef HOME_GUEST
	if (!isDirectory && strcasecmp(name, "Porchlight.nds") == 0) return true;      // the way back from the other menu (porchlight/porchOther.twl.cpp), until it is cleared away
#endif
	if (!isDirectory) {
		for (const char *const starts : {"BOOT.NDS", "ntrboot.nds", "LAUNCHER.nds", "UNLAUNCH.DSI"}) if (strcasecmp(name, starts) == 0) return true;
		return false;
	}
	return strcasecmp(name, "title") == 0 && installedTitles((std::string(folder, colon + 1 - folder) + "/" + name).c_str());
}

// Gate 2: listed at all. The Back entry ("..") is not decided here.
inline bool listedInRow(const char *name, bool isDirectory, bool showDirectories,
                        const std::vector<std::string_view> &extensionList) {
	if (showDirectories) {
		return ((isDirectory && strcmp(name, ".") != 0 && strcmp(name, "..") != 0 && name[0] != '_'
			&& strcmp(name, "saves") != 0 && strcmp(name, "ramdisks") != 0 && strcmp(name, "System Volume Information") != 0)
			|| nameEndsWith(name, extensionList));
	}
	return (!isDirectory && nameEndsWith(name, extensionList));
}

// Which icon the row draws for a file that is not a folder (bnrRomType, read
// by iconTitle.cpp's iconUpdate()): 0 is a DS ROM's own banner, every other
// value one of the theme's per-system icons. The row's own table, moved here
// unchanged so the row and the folder tile (navFolderPreview.cpp) read it from
// one place. Suffixes compare without case, and a name must be longer than one.
inline int rowIconType(const char *name) {
	struct Kind { int type; const char *ext[5]; };
	static const Kind kinds[] = {
		{0, {".nds", ".dsi", ".ids", ".srl", ".app"}}, {0, {".argv"}},
		{10, {".xex", ".atr", ".a26", ".a52", ".a78"}}, {21, {".msx"}}, {13, {".col"}}, {14, {".m5"}},
		{12, {".int"}}, {9, {".plg"}}, {19, {".avi", ".rvid", ".fv"}}, {20, {".gif", ".bmp", ".png"}},
		{1, {".agb", ".gba", ".mb"}}, {2, {".gb", ".sgb"}}, {3, {".gbc"}}, {4, {".nes"}}, {4, {".fds"}},
		{15, {".sg", ".sc"}}, {5, {".sms"}}, {6, {".gg"}}, {7, {".gen", ".md"}}, {8, {".smc"}}, {8, {".sfc"}},
		{11, {".pce"}}, {16, {".ws", ".wsc"}}, {17, {".ngp", ".ngc"}}, {18, {".dsk"}}, {22, {".min"}}, {23, {".ntrb"}},
	};
	const size_t n = std::strlen(name);
	for (const Kind &k : kinds)
		for (const char *e : k.ext) {
			if (!e) break;
			const size_t el = std::strlen(e);
			if (n > el && strcasecmp(name + n - el, e) == 0) return k.type;
		}
	return 9;   // anything else the row lists draws the plugin icon
}

// Gate 3, for files ending in .md only: listed when the header looks like a
// Mega Drive image. A file that cannot be opened is listed (the check is skipped).
inline bool isMegaDriveName(const char *name) {
	const size_t n = strlen(name);
	return n > 3 && strcasecmp(name + n - 3, ".md") == 0;
}

// `readError`, when given, is set if the verdict was not made on the file's own
// bytes: it could not be opened (listed unchecked) or a read failed (judged on
// bytes that never arrived). The verdict is the same either way. A caller that
// keeps what it lists - getDirectoryContents()'s RAM listings, navListingCache.h
// rule 5 - keeps nothing decided this way, so a one-off error lasts one visit.
inline bool megaDriveHeaderAccepted(const char *path, bool *readError = nullptr) {
	FILE *mdFile = fopen(path, "rb");
	if (!mdFile) {
		if (readError) *readError = true;
		return true;
	}
	uint8_t segaEntryPointReversed[4] = {0};
	uint8_t segaEntryPointU8[4] = {0};
	uint32_t segaEntryPoint = 0;
	fseek(mdFile, 4, SEEK_SET);
	(void)fread(&segaEntryPointReversed, 1, 4, mdFile);
	for (int i = 0; i < 4; i++) {
		segaEntryPointU8[3-i] = segaEntryPointReversed[i];
	}
	memcpy(&segaEntryPoint, segaEntryPointU8, 4);

	char segaString[5] = {0};
	fseek(mdFile, 0x100, SEEK_SET);
	(void)fread(segaString, 1, 4, mdFile);
	if (readError && ferror(mdFile)) *readError = true;
	fclose(mdFile);

	return (segaEntryPointReversed[0] == 0) && ((strcmp(segaString, "SEGA") == 0) || ((segaEntryPoint >= 8) && (segaEntryPoint < 0x3FFFFF)));
}

// ------------------------------------------------------------------- the order
// Folders without a position first, by name; then what has one (Recent), by it; then the files, by name. Every entry is in one
// of the three: a folder with a position once stood before another folder, behind it and in the middle of the files at the same
// time, and std::sort may read outside the row for that.
template <class E>
bool dirEntryBefore(const E &lhs, const E &rhs) {
	const int l = lhs.customPos ? 1 : lhs.isDirectory ? 0 : 2, r = rhs.customPos ? 1 : rhs.isDirectory ? 0 : 2;
	if (l != r) return l < r;
	if (l == 1) return lhs.position < rhs.position;
	return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
}

// Most Played: folders first, then the play count (in `position`) descending, then the name.
template <class E>
bool mostPlayedBefore(const E &lhs, const E &rhs) {
	if (!lhs.isDirectory && rhs.isDirectory)
		return false;
	else if (lhs.isDirectory && !rhs.isDirectory)
		return true;

	if (lhs.position > rhs.position)
		return true;
	else if (lhs.position < rhs.position)
		return false;
	else
		return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
}

// File type: folders first, then the extension, then the name.
template <class E>
bool fileTypeBefore(const E &lhs, const E &rhs) {
	if (!lhs.isDirectory && rhs.isDirectory)
		return false;
	else if (lhs.isDirectory && !rhs.isDirectory)
		return true;

	int extCmp = strcasecmp(lhs.name.substr(lhs.name.find_last_of('.') + 1).c_str(), rhs.name.substr(rhs.name.find_last_of('.') + 1).c_str());
	if (extCmp == 0)
		return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
	else
		return extCmp < 0;
}

// Recent: recentlyplayed.ini's list for this folder, newest first. Only a name
// that is actually listed consumes a position.
template <class E>
void applyRecent(std::vector<E> &entries, const std::vector<std::string> &recentlyPlayed) {
	int i = 0;
	for (const std::string &recentlyPlayedName : recentlyPlayed) {
		for (E &dirEntry : entries) {
			if (recentlyPlayedName == dirEntry.name) {
				dirEntry.position = i++;
				dirEntry.customPos = true;
				break;
			}
		}
	}
}

// The sorts that take positions from a file before sorting: Recent
// (recentlyplayed.ini) and Most Played (timesplayed.ini). Custom takes none any
// more - it is "folders first, by name", with the hand-made order on top.
inline bool sortTakesPositions(int sortMethod) { return sortMethod == SortRecent || sortMethod == SortMostPlayed; }

// The sort itself, once the positions for Recent or Most Played are in.
// An unknown method leaves the readdir order, as getDirectoryContents() always did.
template <class E>
void sortRow(std::vector<E> &entries, int sortMethod) {
	switch (sortMethod) {
	case SortAlphabetical:
	case SortRecent:
	case SortCustom:
		std::sort(entries.begin(), entries.end(), dirEntryBefore<E>);
		break;
	case SortMostPlayed:
		std::sort(entries.begin(), entries.end(), mostPlayedBefore<E>);
		break;
	case SortFileType:
		std::sort(entries.begin(), entries.end(), fileTypeBefore<E>);
		break;
	default:
		break;
	}
}

// Whether a folder's hand-made order is laid over the global sort (owner,
// 2026-09-22): in the DSi library view whatever the sort is, elsewhere only
// under Custom. `libraryView` is navLibraryEnabled().
inline bool savedOrderApplies(bool libraryView, int sortMethod) {
	return NavFolderOrder::savedOrderApplies(libraryView, sortMethod == SortCustom);
}

// The whole order of a listing: the global sort, then - when `saved` names
// anything - the folder's hand-made order on top of it: the entries it names
// first, in its order, and every other entry after them in the global sort's
// order (NavFolderOrder::applySaved(), host-tested in nav_reorder_test). The
// Back entry is not in `entries` yet. The row and the folder tile both come
// through here, so the tile's first game is the row's under a hand-made order
// too.
template <class E>
void orderRow(std::vector<E> &entries, int sortMethod, const std::vector<std::string> *saved) {
	sortRow(entries, sortMethod);
	if (saved && !saved->empty())
		NavFolderOrder::applySaved(entries, *saved, [](const E &e) -> const std::string & { return e.name; });
}

// What a folder's tile has to know about a finished row: how many entries it
// lists, not counting the Back entry getDirectoryContents() puts in front, and
// the first entry that is not a folder - the first game - or null.
template <class E>
void summariseRow(const std::vector<E> &row, bool backFirst, int *items, const E **firstGame) {
	int n = (int)row.size();
	if (backFirst && n > 0 && row.front().name == "..") --n;
	*items = n;
	*firstGame = nullptr;
	for (const E &e : row) {
		if (!e.isDirectory) { *firstGame = &e; break; }
	}
}

} // namespace NavListing

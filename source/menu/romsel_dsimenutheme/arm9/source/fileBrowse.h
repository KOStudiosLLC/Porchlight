/*-----------------------------------------------------------------
 Copyright (C) 2005 - 2010
	Michael "Chishm" Chisholm
	Dave "WinterMute" Murphy

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

------------------------------------------------------------------*/

#ifndef FILE_BROWSE_H
#define FILE_BROWSE_H

#include <string>
#include <vector>

#define CURPOS (ms().cursorPosition[ms().secondaryDevice])
#define PAGENUM (ms().pagenum[ms().secondaryDevice])

//#define EMULATE_FILES

bool navFolderTile(int index);
bool navBackTile(int index);   // the way out, a tile only in an empty folder: the folder above it
void navPlayedForget();   // one of the files the played orders come from was written
bool navOnlyBackHere();   // the row on the screen has nothing but the way out
bool navRowHasFolders();  // ... has a folder on it
int navRowSort();          // the sort the row stands in: File type counts as Name among games alone
bool navBelowOnlyGames(); // Browse, as it was last left, stands at a top row without any folder

bool extension(const std::string_view filename, const std::vector<std::string_view> extensions);

std::string browseForFile(const std::vector<std::string_view> extensionList);

// The picture of Home's page for the first visit over the program that is started now, while both screens show the paper of its scene; and
// when it did not start after all.
#ifndef HOME_GUEST
void homePageAhead(const std::vector<std::string_view> &extensionList, const char *program, bool bare);
void homePageAheadBack();
#else   // Home starts none
inline void homePageAhead(const std::vector<std::string_view> &, const char *, bool) {}
inline void homePageAheadBack() {}
#endif

#if PORCH_UPDATES && !defined(HOME_GUEST)
int launchUpdates(const char *how);      // updates.srldr, from black screens (the shut lid, "Your DSi"); comes back only if it did not start
#endif
#endif //FILE_BROWSE_H

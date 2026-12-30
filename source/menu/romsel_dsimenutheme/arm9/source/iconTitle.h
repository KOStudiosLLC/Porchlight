/*-----------------------------------------------------------------
 Copyright (C) 2005 - 2013
	Michael "Chishm" Chisholm
	Dave "WinterMute" Murphy
	Claudio "sverx"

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
#pragma once

#include <nds/ndstypes.h>
#include <string_view>
#include <string>
#include "navStartNote.h"

// iconKnownAbsent: neither icons/<name>.bin nor icons/<name>.png exists (navIconKnownAbsent()),
// so the two access() probes that would establish exactly that are skipped.
void getGameInfo(bool isDir, const char* name, int num, bool fromArgv = false, bool iconKnownAbsent = false);
// For a FOLDER: will getGameInfo() read nothing from the card? (Custom icons
// off, the parent entry, or its icon verdict already held in RAM.)
bool navFolderInfoResident(const char *name);
// Forget every folder icon verdict held in RAM (icons/ was written this run).
void navFolderIconsForget(void);
bool navFolderOwnIcon(const char *name, u16 *palette, u8 *tiles);   // a folder's own icon for someone without a slot; reads the card unless navFolderInfoResident()
bool navFolderIconAhead(const char *name);   // a folder's own icon, or that it has none, before its row comes; true if the card was asked
void iconUpdate(bool isDir, const char* name, int num);
// V35 two-phase entry: the provisional icon for a page slot whose metadata has
// not been read from the card yet. Deliberately the SAME two renderings
// iconUpdate() already uses for a folder and for an entry it could not read -
// a placeholder is never a new visual state here, only an existing one showing
// up before the real icon does.
void iconPlaceholder(bool isDir, int num);
// The theme's icon for a game of another console (navListing.h rowIconType()), as in a banner: 16 colours and 512 bytes of
// tiles. False: it has none.
bool systemIcon(int romType, u16 *palette, u8 *tiles);
bool iconMissing(int slot);   // a program without a picture, or with one that shows nothing: its tile and its plaque wear the "?"
bool unknownIcon(u16 *palette, u8 *tiles);   // the "?" of a game whose own picture cannot be read, the same way
#ifdef WIDE_TILES
// Where the words of the row's title box stand, for the page that takes them along (graphics/tilePageMenu.cpp): first rows, and how many.
struct NavRowTitle { std::u16string text[2], maker; s16 top = 0, high = 0, makerTop = 0, makerHigh = 0; u8 lines = 0; bool large = false; };
extern NavRowTitle navRowTitle, navRowTitleAhead;      // the second one: of the title that was written beforehand last (navTextAhead)
#endif
void titleUpdate(bool isDir, std::string_view name, int num, bool ofRow = false);   // ofRow: the row's title, whatever stands over it
// A game's name in the row's plate, on the screen at once. For the booklet, which writes it as it closes: in Home the pages' own code is not in memory then (coldPages.h ColdTilesLoan).
extern const std::string *titleOfPage;
void titlePageRow();
#ifndef HOME_GUEST
enum : unsigned char { StartSaidOptions = 1, StartSaidNewSave = 2 };   // startSaid (main.cpp)
// Why a start came to nothing, in the game's title box (navStartNote.h). False: this look has no such box, its page says it.
bool navStartNoteShows();
void navStartNoteFor(std::string_view path);   // a start of this file is asked for: the last one's note goes
void navStartFailed(NavStartWhy why);
bool navStartNoteKeep();                          // through a restart of the menu; false: the card did not take it
void navStartNoteBack();                          // ... and there it is again, once
#endif
// The chosen tile has rested and X would lift it (`lifts`: this entry can be lifted), and its title does not say so yet: write it again.
bool navLiftHintDue(bool lifts);
std::string navFileOpsTitle(int slot);      // the title panel's text, one line
bool titleTwice(int slot);   // another game on this page reads the same
std::string navGameMaker(int slot);         // its maker's line, or empty
namespace NavHomebrewTitle { struct Said; }
NavHomebrewTitle::Said navHomebrewSaid(int slot);   // what a homebrew program's banner says of it (navHomebrewTitle.h)
std::string navFileOpsTitleLine(int slot);  // the banner's first line (folder naming)
void drawIcon(int Xpos, int Ypos, int num);
void execDeferredIconUpdates();
#ifndef HG_PAINTED
// A new page, folder or order: no tile's icon is shown from a picture loaded before this (iconTitle.cpp, iconOwner()).
void iconNewListing();
#endif
// True while an icon upload for this sprite bank is queued for the VBlank
// window (loadIcon() deferred it): the bank still holds its previous picture.
bool iconUploadPending(int num);
void loadDeferredIconPalettes();
void writeBannerText(std::string_view name, std::string_view text);
void writeBannerText(std::string_view name, std::u16string text);
void writeBannerText(std::u16string name, std::u16string text, bool maker = false);

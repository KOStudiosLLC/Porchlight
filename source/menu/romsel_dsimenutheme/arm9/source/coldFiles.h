#pragma once
// THE WORK ON FILES IN HOME (moves, new folders, names, deleting, their note on the card) is no part of the program that stays
// there: 70 KB that are wanted for a few seconds in an evening. It is a cold page (coldPages.h), "files", with two rules of its own:
//  - It has no place of its own. It runs where the pictures of the case and the folder are drawn, the one room they share and leave
//    nothing in for the next picture (gameCaseInteriorRaster.h, drawingRoom()). Whoever draws next puts it out, and the next door
//    reads it again: two or three refreshes, always at the same address, so what points into it stays right.
//  - So nobody holds it but a door while its call runs: `ColdFiles page; if (!page) ...` in a function marked FILES_GATE. While one is
//    held the room is not lent: drawingRoom() answers nullptr, as it does without memory, and that picture is left out.
// In the menu all of it is ordinary code and the doors are ordinary functions.
#include "coldPages.h"

#if defined(HOME_GUEST) && HOME_WRITES
#define FILES_COLD COLD_PAGE_CODE(files)
#define FILES_GATE COLD_GATE
bool coldFilesTake();        // the page is there (read now if it was not) and stays; false: the card would not give it
void coldFilesLeave();
struct ColdFiles {
	const bool there = coldFilesTake();
	ColdFiles() = default; ColdFiles(const ColdFiles &) = delete;
	~ColdFiles() { if (there) coldFilesLeave(); }
	explicit operator bool() const { return there; }
};
#else
#define FILES_COLD
#define FILES_GATE
struct ColdFiles { explicit constexpr operator bool() const { return true; } };
#endif

#pragma once
// After gameCase.cpp: a card without the covers' file (rowCovers.h). The row shows each game's artwork or its drawn box, as
// these checks have it; the file, its reader and what makes it have row_covers_test.py.
#include "rowCovers.h"
#include "navArtwork.h"
__attribute__((weak)) unsigned NavArtwork::turns() { return 0; }   // (nobody chooses the other artwork: nav_game_kept_test.py)
unsigned navPageNow() { return 1; }
bool navGameNamesAhead(int, int, int, u32) { return false; }   // (nav_game_kept_test.py)
bool navObjectFolderOpens();   // the harness
#if defined(CASE_COVERS) && CASE_COVERS     // (gameCase.cpp: the menu, and Home)
namespace RowCovers {
bool opens() { return false; }
bool on() { return false; }
void polls() {}
bool absent() { return true; }
const Cover *have(const Name &) { return nullptr; }
void step(const Name *, int, bool, u32) {}
u32 roomStill() { return 0; }
void paint(const Cover &, u16 *, u16 *) {}
bool lacks(const Name &) { return false; }
bool inFile(const Name &) { return false; }
bool wantsFlat(const Name &) { return false; }
bool makesFlat(const Name &, const u16 *, u32) { return false; }
bool flatSeen(const Name &, const u16 *) { return false; }
void changed(const Name &, const u16 *, const u16 *) {}
bool makes(const Name &, const char *, u32) { return false; }
bool making() { return false; }
bool makesOnCard() { return false; }
void drop() {}
}
#if CASE_ROW                                // (the menu makes what the file lacks, out of flat covers too)
std::string navFlatCover(int, int) { return {}; } bool navFlatCoverComes() { return false; }
void coverLoadStart(const char *, const unsigned char *, size_t) {}
unsigned coverLoadTurn() { return 0; }
CoverLoad coverLoadStep() { return CoverLoad::Idle; }
bool coverLoadTake(CoverPixels &, unsigned &, unsigned &) { return false; }
void coverLoadCancel() {}
#endif
#endif

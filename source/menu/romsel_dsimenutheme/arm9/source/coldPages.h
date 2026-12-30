#pragma once
// Cold pages: code that is not needed on every frame lives outside the
// resident image and is loaded from the menu's own NitroFS before it is used.
//
// Why: Home runs this same menu inside a paused game, and everything resident
// must fit the Home arena (STUDY-A-MENU-AS-HOME.md section 5; the fit guard,
// home-fit-guard.py, fails a build over the line). A page costs no resident
// byte. It is linked at a fixed address outside the image: after the
// zero-filled data in the normal menu, in the lent card cache in Home. Its
// bytes are a file, nitro:/cold/<page>.bin (Home: nitro:/guest/cold/), that
// tools/cold-pages/pack-cold-pages.py writes from the linked ELF.
//
// The rules (docs: tools/cold-pages/LANE-RULE.md):
//  1. Resident code never calls or reads a page directly. It goes through a
//     gate (a COLD_GATE function), which makes sure the page is loaded first.
//     A direct reference is a link error: "prohibited cross reference from
//     .main to `...' in .cold.pages".
//  2. A page loads once per session and is never evicted, so pointers into it
//     stay valid for the rest of the session.
//  3. Pages load in the background, one 4 KB chunk per quiet Browse pass
//     (coldPageService), so the press that needs a page finds it ready. The
//     gate's own load is only the fallback; it is counted and logged as a miss.
//  4. Until its page has loaded, the page's whole address range is undefined
//     instructions: a missed gate crashes loudly at once, never runs garbage.
//
// To put a feature in a page: mark its functions COLD_PAGE_CODE(<page>), give
// its entry point a COLD_GATE wrapper that calls coldPageEnsure(), add the page
// to the ColdPage enum and to coldPages.cpp's table, add its three lines
// (__coldpage_<page>_start, its input sections, __coldpage_<page>_end) to
// .cold.pages in arm9/cold_pages_ds9.ld and arm9/cold_pages_guest.ld, and
// compile the file with -ffunction-sections -fdata-sections (arm9/Makefile,
// COLDPAGE_OBJECTS).
#include <nds/ndstypes.h>

#if defined(HOME_GUEST_HW) && defined(WIDE_TILES)
#define COLD_TILES       // the pages of wide tiles are loaded (coldTiles.cpp)
#endif

enum ColdPage : u8 {
	ColdPagePerGameSettings = 0,   // "pgs": the per-game settings screen (Y in Details)
	ColdPageOverview,             // "overview": the Details screen (A in Browse)
	ColdPageOwnBox,               // "ownbox": the pictures a program brings for its box (ownBox.h)
	ColdPageShelf,                // "shelf", Home only: the folder the row stands in (navInFolder.cpp), 7 KB. No part of what a manual borrows. Read before all others:
	                              // the linker keeps one copy of what several files have (words, templates), and what the others share with it lies here
	ColdPageTiles,                // "tiles", Home only: the pages of wide tiles, what every one of them needs (coldTiles.cpp)
#ifdef HOME_GUEST_HW
	ColdPageWhole,                // Full folder in the verified post-Close range.
#endif
	ColdPageCount,
	ColdPageFiles = ColdPageCount,   // "files", Home only: it shares its place and is read each time (coldFiles.h); none of the calls below take it
	ColdPageDsi,                  // "dsi", Home only: "Your DSi", at the end of the second place, behind the scene
	ColdPageLid,                  // "lid", Home only: the case's lid drawn ahead (caseAhead.h), in the same place as "dsi": there while the row or a game's page rests
	ColdPageCheats, ColdPageFolder, ColdPageToday,   // Home only: one place for the four ("today": the options without wide tiles), coldPageInstead() reads the one that is wanted
	ColdPageList,                 // ... and "list": SELECT's list with its Preferences, which only themes without wide tiles have. There it is read while the row rests (coldListNear)
	ColdPageCover,                // "cover", Home only: the large cover and the manual (gameCover.cpp), in the second place, coldPlaceTwo()
	ColdPageLarge,                // "large", Home only: the large cover with a page of its own (pages/coverPage.cpp, coverAbove.cpp), in the same place
	ColdPageScene,                // "scene", Home only: how a held game ends and the next one starts (homeEnding.cpp), in the same place: there while the row rests
	ColdPageSettings,             // "settings", Home only: the menu's Settings over a held game (homeGuest/homeSettings.cpp), in the second place too
	ColdPageChoice,               // "choice", Home only: quick swap's page (quickSwapPage.cpp), in the same place: there instead of the scene while other games wait
	ColdPageLook,                 // "look", Home only: works out the pages' look of a theme chosen over the held game (graphics/themeLookHome.cpp), in the second place too
#ifndef HOME_GUEST
	ColdPageStart,                // "start", the menu only: what it needs always, but not before its files are open (start_page_ds9.ld)
#endif
	ColdPageAll
};

// The section name starts with ".text." on purpose: with -ffunction-sections
// -fdata-sections GCC then puts the function's jump tables in
// ".rodata.cold.<page>", which the page takes along (a jump table left in the
// resident image would point into the page, which the linker refuses). Its
// string literals stay resident (".rodata.cold.<page>.str*"): a literal can be
// shared with resident code, and a resident pointer into a page is refused.
#define COLD_PAGE_CODE(page) __attribute__((section(".text.cold." #page), noinline))
// A gate is resident. It is the only resident code the linker lets call into
// a page (arm9/cold_pages_*.ld: NOCROSSREFS_TO .cold.pages).
#define COLD_GATE __attribute__((section(".cold.gate"), noinline))
// What runs once, at the start, or stands still as a message: small in Home, whose room beside the prepared theme is short.
#ifdef HOME_GUEST
#define SELDOM __attribute__((cold))
#else
#define SELDOM
#endif
// SELECT's list: a loaded piece in Home alone.
#ifdef COLD_TILES
#define LIST_COLD COLD_PAGE_CODE(list)
#define LIST_GATE COLD_GATE
#else
#define LIST_COLD
#define LIST_GATE
#endif

// True once the page is loaded and checked.
bool coldPageReady(ColdPage page);

// Load the page now if it is not ready yet (the fallback: it reads the rest of
// the page before returning, and counts a miss). False if the page cannot be
// loaded or checked; the gate then refuses the action and nothing changes.
bool coldPageEnsure(ColdPage page);

#ifndef HOME_GUEST
// The start page, read whole and at once by main() before anything of the menu begins. False: the menu cannot run.
bool coldPageStart();
#endif

// Background loading. With `budget` true (a quiet Browse pass that no other
// reader has used), reads one 4 KB chunk of the first page that is not ready.
// Returns true when it used the card this pass.
bool coldPageService(bool budget, bool still = true);   // still: nothing moves beside it, as a running clip would. Home reads 16 KB then

// The one of ColdPageDsi and on that is wanted now, in the place of the one that was there. It comes back to the same address, so what
// points into it is right again then. Never while an object of the other one is in use.
bool coldPageInstead(ColdPage page);
bool coldPageIs(ColdPage page);      // it is the one that is there
void coldPageAhead(ColdPage page, u32 bytes);   // so many bytes more of one that shares that place, for a key that is near
// The second place, for what is large and is seen only after a key. coldPageInstead() reads a page of it whole, now; coldPlaceTwo() says which one
// is wanted next, and the quiet passes read it (coldPageService), so that the key finds it there.
ColdPage coldPlaceTwo(ColdPage page);      // the one that was wanted before
bool coldPlaceTwoIs(ColdPage page);
enum class ColdNear : u8 { Nothing, Manual, Cover };
bool coldGameNear();                // the same: what a game's page has of its own is there; else the next piece of it is read
void coldNear(ColdNear what);        // coldTiles.cpp: a key that opens the manual or the large cover is near, or no longer
void coldListNear(bool near);        // SELECT brings the list here, not a page: the quiet passes read it
bool coldLidStep(u32 bytes);         // the same for ColdPageLid. "Your DSi", which lies there else, is in memory anyway and is there again at its key
void gameCaseLidEnds();              // gameCase.cpp: its place is another one's from now on
bool coldPlaceTwoStep(u32 bytes);    // so many bytes more of it, now. false: it is there, or cannot be read
bool coldPlaceTwoGive(ColdPage page);      // coldTiles.cpp: the same, but not away from a question or a scene that is on. true: it has the place
ColdPage coldPlaceTwoNow();
#ifdef COLD_TILES
// The second place is another one's as long as this stands.
struct ColdPlaceTwoFor {
	const ColdPage was; const bool on;
	ColdPlaceTwoFor(bool on, ColdPage page) : was(coldPlaceTwoNow()), on(on && coldPlaceTwoGive(page)) {}
	~ColdPlaceTwoFor() { if (on) coldPlaceTwoGive(was); }
	ColdPlaceTwoFor(const ColdPlaceTwoFor &) = delete; ColdPlaceTwoFor &operator=(const ColdPlaceTwoFor &) = delete;
};
void coldPlaceTwoRests();      // once a refresh while a list or a page waits for a key: now and then 4 KB of what the second place wants
// The room of the pages of wide tiles while none of them is open (120 KB in one piece): the manual's, which leaves Home the least memory of all.
// It ends when they have been read again, for whoever opened the manual may be one of them. Meanwhile every way into them says that they are not there.
struct ColdTilesLoan {
	u8 *at = nullptr; u32 bytes = 0;
	explicit ColdTilesLoan(bool wanted);
	~ColdTilesLoan();
	ColdTilesLoan(const ColdTilesLoan &) = delete; ColdTilesLoan &operator=(const ColdTilesLoan &) = delete;
};
#endif

// Counters for logs and tests.
u32 coldPageMisses(void);       // gates that had to load their page themselves
u32 coldPageFailures(void);     // pages that could not be read or checked

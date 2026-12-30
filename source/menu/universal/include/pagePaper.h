#pragma once
// The Settings and the manual are programs of their own, but to the user they are pages of the menu: the menu melts to the
// colour of their pages (homePaper.c), both screens keep it through the boot helper and the new program's start, and the
// page comes out of it. An engine without a layer shows its first colour; next to it the menu leaves a mark, and what the
// page gives back when it closes: the colours of the menu's own ground, and a word about the menu's settings.
// Closing goes the same way: the page blends into the menu's ground, and the menu opens out of that.
#include <nds.h>
#ifdef __cplusplus
extern "C" {
#endif
#define PAGE_PAPER        0x1CE7        /* what lies behind both programs' pages, the Saturn theme's Settings apart */
#define PAGE_PAPER_SATURN 0x20C5
#define PAGE_MARK_MAIN    0x4150        /* the second colour of the first engine, and of the other */
#define PAGE_MARK_SUB     0x4547
#define PAGE_GROUND       2             /* each engine's colour of the menu's ground (upper, lower), bit 15: there is one */
#define PAGE_KEEPS        3             /* of the first engine: a word the menu gets back as it was */
#define PAGE_KEEPS_AT     (HOME_THEN_GROUND_AT - 2u)    /* the same word in the path of Home's request (home_then.h), for a page the restart opens itself */
bool pagePaperOn(void);
bool pagePaperOpened(void);           // the menu has opened this page
bool pagePaperVram(void);               // main(): video memory cleared behind it; false: nothing is shown yet
bool pagePaperFade(int left);           // left: 31 (paper) ... 0 (the page); false: there is none, or no more
void pagePaperTurn(void);               // out to the paper and in again from now on, not to white
bool pagePaperClose(u16 (*colours)[256]); // the page fades out to the menu's ground from now on; false: that is not known.
                                        // With room for two palettes it is their colours that go: a page with layers on each other
void pagePaperGround(const u16 *two);   // the menu that comes has another ground (upper, lower, bit 15 on both); null: the one it left
void pagePaperLeave(void);              // the page is out: the menu's ground and the mark stay on, the handlers are off
void pagePaperSound(void);              // until the sound of closing has been heard: 16 pictures from pagePaperClose() on
void pagePaperStay(void (*handler)(void)); // the menu did not start: the page is on again, with its VBlank handler
u16 pagePaperFirst(u16 colour);         // what the first colour must be now, for a page that has this one there
u16 pagePaperFirstSub(u16 colour);      // the same for the other engine
#define PAGE_BLEND (BLEND_ALPHA | 0x1F | 0x3F << 8)     /* all layers over the paper; writing over a page's own ground comes with it */
// Home had closed its game and the console's restart opened this page itself (home_then.h, HOME_THEN_SETTINGS). The menu that
// comes after it opens on the tile Home stood on: true before it is started, false when it did not start.
void pagePaperTile(bool goes);
void vramClearBehind(void);             // vramDefault(), but for what an engine without a layer shows
#ifdef __cplusplus
}
#endif

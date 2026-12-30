#pragma once
// Both screens in the paper of the next game's scene, with no layer on them (homePaper.c).
#include <nds/ndstypes.h>
#ifdef __cplusplus
extern "C" {
#endif
bool homePaperVram(void);                       // main(): video memory cleared behind it; false: nothing is shown yet
bool homePaperOn(void);
bool homePaperCovers(void);                  // the menu is there and nobody sees it yet (homePaperHide)
bool homePaperShown(u16 colours[2]);         // the two (upper, lower) that are on both screens now, whichever way they came; false: none are
void homePaperAgain(void);                   // its handler goes on, after another one had the screens (graphics/launchStill.cpp)
bool homePaperTo(const u16 colours[2]);         // these two (upper, lower) are on and stay on
void homePaperShow(const u16 colours[2]);
void homePaperNow(const u16 colours[2]);        // both screens are these already, wholly (graphics/launchCard.cpp): as after homePaperMelt()
// As soon as the menu has faded both screens out, at the vertical blanks.
void homePaperMelt(const u16 colours[2]);
// The same for the Settings' and the manual's page, which are dark: the menu darkens on the way. Then the mark for them.
void homePaperToPage(u16 colour);
void homePaperMark(const u16 ground[2], u16 word); // the menu's own ground and a word about it, for the way back
bool homePaperKept(u16 word);                   // this start follows such a page, and the word is still the same
bool homePaperFromPage(void);                   // this start follows such a page
// A start that ends in the menu, straight after a page or after Home's Close: the menu's own ground stays on until the
// menu fades in, and it fades in out of that. Anything else that is on ends here, in white.
void homePaperStay(void);
void homePaperHide(void);                       // the same for a menu nobody is to see: the next game's colour stays until its scene (homePaperMelt)
void homePaperGround(const u16 colours[2], u16 *palettes);  // the same out of the scene of the start (startPicture.cpp): these two (upper, lower) are on; palettes: the menu's four, about to go in
u16 homePaperFirst(int engine, u16 colour);     // what an engine's first colour must be now, for a picture that has this one
void homePaperCover(void);                      // after a new word for an engine's picture
bool homePaperFade(int engine, int bright);     // SetBrightness: true: it is done, false: there is nothing to come out of
void homePaperEnd(void);                        // white, for whoever has something else to show
#ifdef __cplusplus
}
#endif

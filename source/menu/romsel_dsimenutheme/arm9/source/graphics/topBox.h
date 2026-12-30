#pragma once
#include <nds.h>
#include "../caseSwitch.h"
#include "../navBurstSwitch.h"
// Home's top screen has no layers (topSprites.h): there the processor lays the same picture at the same places, in the same refreshes (topBoxSoft.h).
#if defined(HOME_GUEST_HW) && defined(ARM9) && CASE_BODY && NAV_BURST
#define TOP_BOX_SOFT 1
#else
#define TOP_BOX_SOFT 0
#endif
// How it goes, and with CASE_BODY also how it comes: smaller into a dot (as before); down behind the hinge and up from there, as
// the sheet below opens; or aside with the row of keys, turning away as it goes. Coming, the box is drawn once, at rest, and laid
// on the layer; it lands there and stands until the stage's own picture of it is up (topBoxEnds).
enum class TopBoxWay : u8 { Shrinks, Hinge, Left, Right, Front };   // Front: it comes from the front, its cover in the place of the clip that stands there (clipFadeNarrows)
// THE BOX THAT LEAVES THE TOP SCREEN. The case is drawn and composed by the menu's main loop, one picture in two to four at
// a console's speed, and not at all while that loop puts the next row down or reads the card: a box that was stepped away
// from stood still for up to nine frames and was gone in two jumps. Its last picture goes to the second engine's free layer
// instead (BG2, 128 x 128, the 32 KB behind the theme's picture) and the VBlank handler makes it smaller, every frame.
// The case's projection is linear in its scale about one dot (stageCamera.h: arena 96, row 80), so the layer's rotation words
// give the same pictures the raster would. No memory of its own; in Home, 37 KB (topBoxSoft.h).
// Where the thing at rest is in the picture on the screen, row by row of the arena, and all that it and its shadow touch (c...). False: nothing stands there.
struct TopBoxShape { const s16 *l, *r; int x0, x1, y0, y1, cx0, cx1, cy0, cy1; };
#if NAV_BURST
// At rest the outline of the box on the screen is kept (topBoxReady, after each composite: with which commit it goes out), so that the refresh that reads a press can start
// it: from the screen onto the layer and off the picture below in that same blank (topBoxEarly, topBoxVBlankLast). `Out`
// until the menu has heard of it (topBoxTake): nothing it draws meanwhile may put the box back. topBoxBack: the press was not
// for a step after all.
struct TopBoxStage {
    const u16 *below, *theme;       // the stage's rows of 256 dots without the box: `amount`/32 of `below` over `theme`
    int amount, scale;              // scale: the box's size now, 4096 at rest
    const s16 *left, *right;        // from where to where each row of the arena is covered; or none, and all of it is within
    int x0, y0, x1, y1;             // this rectangle
    int solid;                      // the least coverage that is the box and not its shadow
    bool object;                    // a folder or a program, not a game's case
    const s16 *solidLeft = nullptr, *solidRight = nullptr;   // each row's dots that are the box itself, when its drawing knows them (then `alpha` is not read)
    bool falls = false;             // it drops off the screen's lower edge at its own size (navFolderPop.h) and does not shrink
};
void topBoxReady(u32 with, const u8 *alpha, const TopBoxStage &stage);
void topBoxUnready();
bool topBoxShape(TopBoxShape &s);
void topBoxVBlank(u32 committed);
#else
static inline void topBoxUnready() {}
static inline void topBoxVBlank(u32) {}
#endif
#if !defined(HOME_GUEST) || TOP_BOX_SOFT
// Takes the box out of the stage's picture as it stands (screen: 256 dots a row, already in the theme's colours; alpha: the
// arena, 31 where the box is) at `scale` of 4096. `after`: the commit that takes it off the picture below; with it the
// layer appears. False: nothing to take.
// `waits`: 32 KB for a box that comes while another is still on its way out; it is laid on the layer when that one is out of sight.
bool topBoxLift(const u16 *stage, const u8 *alpha, int scale, u16 *waits = nullptr);
void topBoxGo(u32 after, TopBoxWay way = TopBoxWay::Shrinks);
void topBoxCome(TopBoxWay from);   // what topBoxLift took comes in from there, beginning with the next refresh
struct TopBoxClip { const u8 *picture; const u16 *colours; const s16 *left, *right; int top, bottom; };      // 256 x 192 dots; where the box's front lies at rest, on the screen, row by row
bool topBoxToClip(const TopBoxClip &);   // the box that stands goes to the clip's place and its cover becomes that picture on the way (topBoxFrontIs() first). false: none stands there
bool topBoxIsClip();                     // it is there
void topBoxFrontIs(int midX, int midY, int wide);   // where its front lies at rest, on the screen (1/16 dot), before it comes from there
void topBoxHurry();                // a key was pressed: twice as fast
bool topBoxComes();                // it is on its way in, or stands there
bool topBoxLanded();
void topBoxEnds(u32 with);         // this commit has it on the stage
bool topBoxTurns(TopBoxWay way);   // it goes again before it had landed, or was drawn; false: it was not there
bool topBoxEarly(bool objects, TopBoxWay way = TopBoxWay::Shrinks);   // objects: a folder or a program goes too (a step; opening a folder is that folder's own act)
bool topBoxOut();
bool topBoxDue();        // it goes, and is still to be taken off the screen: nothing may be put there before
bool topBoxOutLong();
void topBoxTake();
void topBoxBack();
bool topBoxCameBack();   // asked once: its picture has to be put back on the stage
void topBoxDrop();       // off, at once
bool topBoxBusy();
bool topBoxTakes();      // free, or the one on it is only leaving: topBoxLift with `waits` may be called
void topBoxVBlankLast();   // at the handler's end: what has a tighter deadline goes first
#if TOP_BOX_SOFT
void topBoxCatch();        // after topBoxEarly() and before the stage is drawn without it: its picture is taken from there now, if that has not been done
bool topBoxHolds();        // it is laid over the stage on the screen itself: nothing else of the stage goes there meanwhile
#else
static inline void topBoxCatch() {}
constexpr bool topBoxHolds() { return false; }
#endif
#else
static inline bool topBoxLift(const u16 *, const u8 *, int, u16 * = nullptr) { return false; }
static inline void topBoxGo(u32, TopBoxWay = TopBoxWay::Shrinks) {}
static inline void topBoxCome(TopBoxWay) {}
struct TopBoxClip { const u8 *picture; const u16 *colours; const s16 *left, *right; int top, bottom; };
static inline void topBoxFrontIs(int, int, int) {}
static inline bool topBoxToClip(const TopBoxClip &) { return false; }
static inline bool topBoxIsClip() { return false; }
static inline void topBoxHurry() {}
static inline bool topBoxComes() { return false; }
static inline bool topBoxLanded() { return false; }
static inline void topBoxEnds(u32) {}
static inline bool topBoxTurns(TopBoxWay) { return false; }
static inline void topBoxVBlankLast() {}
static inline void topBoxCatch() {}
constexpr bool topBoxHolds() { return false; }
static inline bool topBoxEarly(bool, TopBoxWay = TopBoxWay::Shrinks) { return false; }
static inline bool topBoxOut() { return false; }
static inline bool topBoxDue() { return false; }
static inline bool topBoxOutLong() { return false; }
static inline void topBoxTake() {}
static inline void topBoxBack() {}
static inline bool topBoxCameBack() { return false; }
static inline void topBoxDrop() {}
static inline bool topBoxBusy() { return false; }
static inline bool topBoxTakes() { return true; }
#endif

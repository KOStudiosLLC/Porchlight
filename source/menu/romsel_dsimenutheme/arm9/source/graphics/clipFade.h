#pragma once
#include <nds.h>
// THE CLIP COMES AND GOES BY THE SCREEN'S OWN MIXER. A preview used to be blended into the stage dot by dot by the menu's main
// loop: three steps in all at a console's speed, and none before the next row was down (its last picture stood for up to
// twenty-five refreshes after a press). Now one picture of it lies on the second engine's free layer (BG2, the 32 KB behind
// the theme's picture: all 256 columns, two rows of three) over the stage, and the VBlank handler makes it more or less
// transparent and a little smaller, every refresh. The refresh that reads a press starts it.
// The stage under it is ThemeTextures' own copy, which nothing draws in while a clip has the screen.
// Home's top screen has no layers (topSprites.h): there the processor makes the same pictures (PreviewMotion::layer), in the same refreshes.
// After a Close there is a layer for the clip that goes (homeGuest/homeClipLayer.h).
#if !defined(HOME_GUEST) || defined(HOME_GUEST_HW)
#define CLIP_FADES 1
// A clip that is held becomes its game's box (Details): it goes to where the front of the box will lie, in one motion, and stands there until the box is drawn under it
// with its own cover; then it goes over into that. Its middle, ClipFadeFront dots, is a cover for a game that has none.
constexpr int ClipFadeFront = 182;
bool clipFadeFront(unsigned short *front);             // that part, 128 x 128 dots of 15 bits. From here on the clip waits for the box. false: no clip is held
int clipFadeShrunk();                                  // so many refreshes ago it set out for the box
void clipFadeOnBox(unsigned ticket);                   // the box is drawn where it goes to, with this commit (ThemeTextures::bgSubCommitSeqPending)
void clipFadeNoBox(bool stage = true);                 // there will be none: it goes as any other. stage false: but not a picture of the stage's own
bool clipFadeWaits();                                  // it waits for the box
#endif
#ifdef HOME_GUEST_HW
void clipFadeColours(const u16 *clip);
void clipFadeStands(const u16 *clip);                  // it came without the mixer: its colours, on the screen and for its way out
bool clipFadeIn(const u8 *frame);                      // 256 x 192; it stays the caller's until clipFadeLanded()
bool clipFadeLanded();                                 // asked once: the frame is up whole, as the clip's page 1
void gamePreviewClipLanded();                          // (gamePreview.cpp)
bool clipFadeOut(const u8 *page, u8 *spare, bool hold = false);        // the page alone says that one is up; spare: 32 KB until it is gone
void clipFadeOutGoesOn();
void clipFadeDrop();
bool clipFadeBusy();
bool clipFadeLeaving();
bool clipFadeDue();
unsigned clipFadeAmount();
void clipFadeTop();                                    // gamePreviewVBlank: the mixing
void clipFadeStep();                                   // first thing in the blank: the layer's step
// Right after clipFadeIn(): the box that stands on the stage comes to the player and becomes the clip (PreviewMotion::Grows), as in the menu.
namespace PreviewMotion { struct Grows; }
PreviewMotion::Grows *clipFadeGrows();                 // to be filled in, then clipFadeGrowsOn(); null: the clip is on its way already
void clipFadeGrowsOn();
int clipFadeGrowsFor();                                // so many refreshes until it is the clip; 0: no box is on its way
void clipFadeVBlank();                                 // at the handler's end: what can be made of the next picture
const u16 *clipFadeText();
// A paused game's picture becomes its box, or the box that picture, where they stand. What is on the stage now stays on the screen from here on; the other is drawn
// into the stage's copy meanwhile, and with clipFadeOnBox() the one goes over into the other. false: it can't (no room for a second stage, or the stage is another's).
bool clipFadeStage(bool back = false);                 // back: from the box, which sways: its next picture may be on its way out
void clipFadeRoomBack();                               // the first thread: that second stage's room goes back once it is over
static inline void clipFadeTextKept() {}
static inline void clipFadeTextBack() {}
#elif !defined(HOME_GUEST)
void clipFadeColours(const u16 *clip);                 // a clip's palette: its colour 0 is a hole on a layer and needs a twin
bool clipFadeIn(const u8 *frame);                      // 256 x 192, flushed; it stays the caller's until clipFadeLanded()
bool clipFadeLanded();                                 // asked once: the frame is up whole, as the clip's page A
void gamePreviewClipLanded();                          // (gamePreview.cpp) told so in the very refresh that gives it the screen: a key may leave it before anybody asks
bool clipFadeOut(const u8 *page, u8 *spare, bool hold = false);   // from the clip's page in video memory, or back from half-way in; spare: 16 KB until it goes
void clipFadeOutGoesOn();                              // `hold`: it stands until this
bool clipFadeComes();                                  // it waits for the screen
void clipFadeDrop();                                   // off, at once
bool clipFadeBusy();
bool clipFadeLeaving();
bool clipFadeDue();                                    // the stage is still to be put under it: no commit may go out before
unsigned clipFadeAmount();                             // of 32
const u16 *clipFadeText();                             // the menu's own colours while the clip's are in the hardware; or none
void clipFadeTextKept();                               // the clip's colours went in (or out) another way
void clipFadeTextBack();
void clipFadeStep();                                   // first thing in the blank
void clipFadeVBlank();
#else
static inline const u16 *clipFadeText() { return nullptr; }
static inline bool clipFadeDue() { return false; }
static inline bool clipFadeLeaving() { return false; }
static inline bool clipFadeBusy() { return false; }
static inline void clipFadeDrop() {}
static inline void clipFadeTextKept() {}
static inline void clipFadeTextBack() {}
static inline void clipFadeStep() {}
static inline void clipFadeVBlank() {}
#endif
#if defined(HOME_GUEST) && !defined(HOME_GUEST_HW)
static inline bool clipFadeWaits() { return false; }
static inline int clipFadeShrunk() { return 0; }
static inline void clipFadeOnBox(unsigned) {}
static inline void clipFadeNoBox(bool = true) {}
#endif

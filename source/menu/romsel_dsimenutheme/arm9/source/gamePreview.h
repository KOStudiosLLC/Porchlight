#pragma once
#ifndef __TWILIGHTMENU_GAMEPREVIEW__
#define __TWILIGHTMENU_GAMEPREVIEW__

#include <nds/ndstypes.h>

/*
 * Per-title top-screen preview.
 *
 * When the cursor rests on a ROM, show that title's own footage full-screen on
 * the top screen, 3DS HOME menu style. Controlled by GAME_PREVIEW in the
 * [SRLOADER] section of settings.ini (0 = off, default; 1 = on).
 *
 * Assets live in buckets, so a lookup never scans a 400-entry directory:
 *
 *     sd:/_nds/TWiLightMenu/preview/<B>/<stem>/clip.pv     (video, preferred)
 *     sd:/_nds/TWiLightMenu/preview/<B>/<stem>/0.bin, 1.bin, ...   (stills)
 *     sd:/_nds/TWiLightMenu/preview/<B>/<stem>/0.png, 1.png, ...   (stills)
 *
 * <stem> is the ROM filename without its extension. <B> is the uppercased
 * first character of <stem> when that is A-Z or 0-9, and '_' otherwise.
 * With ~400 titles that is ~15 entries per bucket instead of ~400, which is
 * the difference between a lookup costing a fraction of a frame and costing
 * several. There is no flat-path fallback: probing one would put the 400-entry
 * scan back on the hot path, which is the whole problem being solved.
 *
 * clip.pv is a "TWPV" video - see the format note in gamePreview.cpp. If a
 * title has one it is played, looped, for as long as the cursor rests. If not,
 * the still frames are used. A title with neither simply keeps the theme's
 * normal top screen.
 *
 * Everything here does AT MOST ONE blocking filesystem call per menu frame,
 * because the browse loop polls the d-pad once per iteration: an iteration
 * that blocks for 50-150ms swallows a quick tap.
 */

// Write out any per-wrap lines composed since the last stats block, and an
// optional one-line note with them. Since round 16 those lines are composed at
// the wrap and written with the 300-vblank stats block, so that a wrap costs no
// card I/O - which means a path that leaves the browse loop WITHOUT going
// through gamePreviewRelease() would take the last few with it. Above all the
// launch: the next thing to touch the card there is nds-bootstrap.
//
// Cheap when there is nothing pending: no file is opened at all.
void gamePreviewFlushLog(void);
void gamePreviewLogNote(const char *text);

// How long a single still frame stays on screen, in menu frames (~2.5 seconds).
#define GAMEPREVIEW_HOLD_FRAMES 150

// Hard cap on still frames per title, so the cache stays bounded (3 x 96KB).
#define GAMEPREVIEW_MAX_FRAMES 3

// Called from the VBlank IRQ: performs the video page flip and the one-shot
// switch into 8-bit paletted mode. Both are register writes that must land at
// the top of vblank.
void gamePreviewVBlank(void);

// Per-frame pump. Cheap when the feature is off.
void gamePreviewTick(void);

// The cursor settled on this entry. Records the stem only - all filesystem
// work is spread across later ticks, one call at a time.
void gamePreviewSelect(const char *stem);

// Cursor moved away: put the theme's own top screen back.
void gamePreviewRelease(bool animate = false, bool sameTitle = false);   // sameTitle: that it has none stays known
// The outgoing image can finish a short fade while input remains live.
void gamePreviewExitTick(bool deferFrame = false);
bool gamePreviewSuppressCover();
bool gamePreviewEarlyLeave();   // the VBlank handler: the clip starts to go in the refresh that reads the press (graphics/clipFade.h)
void gamePreviewEarlyBack();    // the press was not for a step after all
bool gamePreviewLeaving();   // its last picture stands or fades: gamePreviewExitTick()
void gamePreviewReleaseHeld();             // the picture the next release leaves stands until gamePreviewExitHold(0)
void gamePreviewExitHold(unsigned frames);   // that picture stands so long before it fades; 0: it fades from now on
bool gamePreviewCaseFallback();
extern bool gamePreviewNotNow;        // no clip for now, whatever the game has: its box stands there instead ("Your DSi" lies over the row)
bool gamePreviewNoneFor(int slot);   // no clip for this tile of the page, as far as is known without the card
void gamePreviewNoteChange(const char *path);   // a write to the card (navFsHooks.cpp): whole and in small letters, null when unknown
#ifdef HOME_GUEST
// The open case asks for the room it shares with the clips (homeRoom.h): a clip that has gone lets go of it. False: a clip
// or still is up, coming or going.
bool gamePreviewGiveRoom();
void gamePreviewTrimIdle();   // discard only caches whose last frame is off screen
#endif

// True if the preview currently owns the top screen.
bool gamePreviewOwnsTopScreen(void);
// True only while a video preview's 8-bit page is still in VRAM after release,
// waiting for the vblank that publishes its 16-bit replacement. Unlike
// gamePreviewOwnsTopScreen() this never means "a preview has the screen": it
// always clears at that handoff. Safe to read from the VBlank ISR.
bool gamePreviewWaits();                 // the upper screen is a clip's already, and nothing of it is seen yet
bool gamePreviewRestorePending(void);
bool gamePreviewHasTime();   // the clip's next picture is in memory and not due yet, with 4.6 ms at the least before it is, or a still stands: a moment for a write
// 0..32 coverage of the theme in the frame actually committed to the display.
unsigned gamePreviewDisplayedCoverage();

// True while the preview is still probing for, or loading, its first image.
// The browse loop uses this to hold the sound clip's file open back until the
// preview has stopped competing for the card.
bool gamePreviewBusy(void);

// Bucket directory character for a stem, shared with the sound clip lookup.
char gamePreviewBucket(const char *stem);

// The player's own LZ4 block decoder, so a frame the prefetch ring stages and a
// frame the player reads out of clip.pv are decoded by exactly the same code.
// Bounds-checked on both sides; returns false on a corrupt block.
bool gamePreviewLz4Frame(const u8 *src, u32 srcLen, u8 *dst, u32 dstLen);

// Put frame 0 up from a copy that is already decoded in RAM, with the clip's
// own palette, and ease in from whatever is on the top screen - no card read at
// all. Returns false when the preview is not in a state to take it, in which
// case the stock probe-and-load path runs unchanged.
bool gamePreviewPrimeFrame0(const char *stem, const u8 *frame, const u16 *pal, int fps, int frameCount);

// The vblank the rest fired on, for the rest -> first frame measurement.
void gamePreviewMarkRest(void);

#endif

// Video file/header are ready; audio may prepare before the first image is revealed.
bool gamePreviewCanPrepareAudio();
// The primed clip waits while this says so: the picture is easing in, and the clip's first sample must not be at the
// speaker before the picture can move (gamePreview.cpp).
bool gamePreviewSoundWait();

// The lid (customSleep). Nothing is released: close -> the footage plays on
// (call Service every frame of the fade with whether the held sound is silent at
// the speaker yet) and stops with the last sound heard; Black -> stopped for
// certain; Open -> it resumes on the frame it stopped on, in step with the
// sound, which picks up from the same sample (SoundControl::*Lid).
void gamePreviewLidClose();
void gamePreviewLidService(bool soundSilent);
void gamePreviewLidBlack();
void gamePreviewLidOpen();
bool gamePreviewLidHolding();   // opened, frame waiting for its sound

// Reversible launch transport; files and current frame survive until commit.
void gamePreviewBeginLaunch();
bool gamePreviewClipUp();
bool gamePreviewClipComes();          // a clip is on its way in and will be up in a moment
bool gamePreviewLaunchCard();   // the clip that is up goes onto the start's card (graphics/launchCard.h); false: none is, and nothing has begun
void gamePreviewLaunchStage();        // after launchCardGo: the stage that comes back under it, as it is to be
void gamePreviewAdvanceLaunch();
#ifdef HOME_GUEST_HW
// Home: the clip that is up goes onto the new cartridge (navEnding.h). It stops, stands as a still from the next blank on, and its picture (256 x 192) is handed
// out; `bar`: the rows above the stage as they are without it. null: none is up, and nothing has begun. The scene has the screen until the start is called back
// (gamePreviewCancelLaunch) or goes (gamePreviewFilmGoes).
bool gamePreviewFilmUp();
const u16 *gamePreviewFilm(u16 *bar, int rows);
void gamePreviewFilmGoes();
#elif defined(HOME_GUEST)
inline bool gamePreviewFilmUp() { return false; }
inline const u16 *gamePreviewFilm(u16 *, int) { return nullptr; }
inline void gamePreviewFilmGoes() {}
#endif
#ifdef HOME_GUEST_HW
// Home is put aside with a preview up (menuHome.cpp, menuHomeAside). Due: a page of the clip changes in the next
// vertical blank. Aside: the preview ends and the theme's own picture is made whole in the held copy
// (graphics/topSprites.h) at once; the vertical blank does not run the menu there, and nothing shown changes.
bool gamePreviewChangeDue();
void gamePreviewAside();
#endif
bool gamePreviewLaunchHidden();
void gamePreviewCancelLaunch();
bool gamePreviewLaunchRestored();
void gamePreviewRestoreTopAfterRefusedLaunch();
void gamePreviewCommitLaunch();

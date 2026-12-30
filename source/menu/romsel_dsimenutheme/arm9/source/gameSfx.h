#pragma once
#include <nds/ndstypes.h>
#ifndef __TWILIGHTMENU_GAMESFX__
#define __TWILIGHTMENU_GAMESFX__

/*
 * Per-title sound ("gamesfx").
 *
 * When the cursor rests on a ROM, look for a short clip belonging to that
 * title and cross-fade it over the theme's background music, 3DS HOME menu
 * style. Controlled by GAME_SFX in the [SRLOADER] section of settings.ini:
 *
 *   0 = off (default; not one byte of behaviour changes)
 *   1 = play the clip once, then fade back to the music
 *   2 = loop the clip for as long as the title stays highlighted
 *
 * The library's Preview Off also disables this soundtrack. Details and a
 * missing-preview case fallback use theme music instead of an invisible clip.
 *
 * Clips live in  sd:/_nds/TWiLightMenu/gamesfx/  and are looked up as
 * <rom filename without its extension>.wav, then .raw, then <TID>.wav/.raw.
 * A missing clip is not an error: nothing happens and the music plays on.
 *
 * Everything here is best-effort and non-blocking. No call does more than a
 * few KB of card I/O, so the menu never stalls waiting on audio.
 */

// How long the cursor must sit still before a clip starts, in menu frames.
// 24 frames at the DS's ~59.83Hz is just under 400ms.
#define GAMESFX_REST_FRAMES 24

// Per-frame pump. Safe to call unconditionally; cheap when the feature is off.
void gameSfxTick(void);

// Top the clip's ring buffer up, and nothing else. Call this before anything
// that does heavy card I/O in the same menu frame - the mixer drains the ring
// in real time whether or not the main loop is keeping up.
void gameSfxService(void);

// True while the clip is still being looked up or primed. The video preview
// pauses its read-ahead during this, so priming is never starved.
bool gameSfxPriming(void);
// Primed, and waiting for the preview's picture to be ready to move (gamePreviewSoundWait()): the
// card is free again, and the clip starts on the service after that says so.
bool gameSfxReady(void);
bool gameSfxUnderStartSound(void);   // a clip is wanted, and the menu's start-up sound comes first

// Counters for the preview.log stats block.
u32 gameSfxRefills(void);
u32 gameSfxRestarts(void);

// --- what the video preview may read ------------------------------------
// Audio is the fixed clock. NOTHING here writes to it. There is no longer any
// call by which the video can move the clip: a measured-video-timing feedback
// path is wrong by construction, because everything the main loop can sample
// carries a mixer callback of quantisation noise, so the loop chases its own
// measurement error. The clip loops on its own data length on its own clock;
// the video loops on the vblank clock; both come off the same crystal, so if
// the two lengths agree they cannot drift apart and nothing needs correcting.
u32 gameSfxStartVblank(void);   // vblankCount when the clip became audible
bool gameSfxAudible(void);      // the clip is playing or fading out
bool gameSfxSettling(void);     // still being looked up or primed
void gameSfxSetVideoMaster(bool on);  // recorded for the log only
u32 gameSfxDelivered(void);      // output samples ever queued (exact)
u32 gameSfxLoopSamples(void);    // samples queued in the last complete clip loop
u32 gameSfxClipSamples(void);    // output samples in one pass of the clip's DATA,
                                 // straight off the header - never a measurement

// The sound channel's timer divisor N, exactly as the linked maxmod computes it
// from the stream's rate, and the rate the hardware therefore really runs at
// (16756991 / N). See gameSfx.cpp for the objdump this is read from.
u32 gameSfxSoundTimer(void);
u32 gameSfxActualRate(void);

// Output samples the mixer consumes in `vblanks` frames. Exact: one vblank is
// 280095/N samples, both sides being integer dividers off the same crystal.
u32 gameSfxExpectedSamples(u32 vblanks);
u32 gameSfxStreamRate(void);     // the NOMINAL rate the stream was opened at
u32 gameSfxLatencyVblanks(void);
void gameSfxDuck(void);         // launch: half gain so the launch effect reads
u32 gameSfxStalls(void);

// The cursor settled on this entry. `stem` is the filename without extension,
// `tid` may be NULL. Starts the clip if one exists; otherwise does nothing.
void gameSfxSelect(const char *stem, const char *tid);

// The cursor moved away / the menu is leaving. Fades the clip out quickly.
void gameSfxRelease(void);

// Stop the clip and reset the mixer. Keeps the ring buffer allocated.
void gameSfxUnload(void);

// Close the clip file but let the ring play out - used on the way into a game
// launch so nothing is reading the card when nds-bootstrap takes over.
void gameSfxCloseSource(void);

#endif

void gameSfxPauseForLaunch();
void gameSfxMusicBack();       // a start that was chosen is off: the theme's music comes back (it stayed away with the clip)
bool gameSfxLaunchMuted();
void gameSfxResumeFromLaunch();
bool gameSfxLaunchResumed();
u32 gameSfxLaunchPauseDuration();

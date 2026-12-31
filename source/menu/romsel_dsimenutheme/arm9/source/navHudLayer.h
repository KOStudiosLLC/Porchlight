#pragma once
// navHudLayer.h - the top screen's HUD layer: the one owner of its sprites.
//
// HUD-SYSTEM-SPEC.md 4.9 and step 2. This module owns, for the menu's whole life:
//   - VRAM bank I, mapped as the top screen's sprite memory at videoSetup() and
//     back to extended-palette memory at the launch quiesce (hudLayerSuspend()),
//     so the next program finds it as it always did;
//   - OAM entries 0-7 (navSpriteBudget.h: a status piece 0-3, unused, the
//     volume pill 4, the notice lane 5-7), and the commit of every entry it holds
//     (the POWER reply writes its own 8-12 through hudLayerOamSet());
//   - the display-sprite flag: on while any of those entries shows, off otherwise;
//   - the HUD core (common/hudCore.h), ticked once per VBlank from the
//     interrupt, which places every piece from the core's lanes. A stalled main
//     loop never freezes or steps a pill.
// Its clients compose pictures in the main loop and hand them over for the next
// VBlank: the volume pill (ThemeTextures.cpp) and
// the "huh?" reply (navPowerReply.cpp). None of them maps bank I, writes OAM
// directly or touches the display-sprite flag.
//
// Events reach the core two ways: the VBlank step drains the input arbiter's
// console events (navConsoleEvents.h; for now the volume level: brightness waits
// for its own picture, keys for the notice lane), and the main loop posts
// through hudLayerPost() with the VBlank interrupt masked.
#include <stdint.h>
#include "common/hudCore.h"

#ifdef __cplusplus
extern "C" {
#endif
// videoSetup(): bank I becomes sprite memory, every OAM entry is hidden, and the
// core starts with the menu owning the screen and its status bar up.
void hudLayerInit(void);
// The launch quiesce (launchBegin(), common/launchSteps.h): every sprite off, bank I back
// to extended-palette memory, and the VBlank step stops. Idempotent.
void hudLayerSuspend(void);
// A launch that failed before taking the console over (launchFailed()):
// the layer comes back as hudLayerInit() left it; its clients republish.
void hudLayerResume(void);
// Bank I is sprite memory and the VBlank step runs.
int hudLayerLive(void);
// The VBlank interrupt's step (graphics.cpp vBlankHandler), in ITCM.
void hudLayerVBlank(void);
#ifdef __cplusplus
}

// ---- The main loop's side. Each call masks the VBlank interrupt only for its own moment.
// One event for the core, stamped with the frame now on screen: hudCore.h applies
// it on the next frame, so a published frame is never rewritten.
void hudLayerPost(HudEvent &e);
// A lane as the next VBlank will place it, unless an event reaches the core first:
// for a client that composes ahead of time (the volume pill's fill and ripple).
// false while the layer is suspended.
bool hudLayerNext(int lane, HudLaneFrame &out);
#ifndef HOME_GUEST
bool hudLayerPredicts();   // the main loop is in the middle of that
#endif
// A lane is showing or on its way (a pose above 0, or an item held).
bool hudLayerLaneBusy(int lane);
// The pose the last VBlank put on screen for a lane; 0 when nothing of it shows.
int hudLayerShownPose(int lane);
// Bumped by hudLayerResume(): a client includes it in its picture key, so its
// picture is sent again after bank I has been handed away and back.
unsigned hudLayerGeneration();
// The lid (customSleep, HUD spec 4.6). At black: every pill goes at once and
// forgets itself, and nothing enters while the lid is shut (hudCore.h's lid rules).
// Opening, before the page is lit: the lid is open and the page lit again, and
// `volumeLevel` (0-31, or -1 when unknown) is noted quietly as the level now, so a
// change made shut shows nothing and the next press shows as any press does.
// `bar` false: only the pills; the menu's own bar stands (Home put aside and called again, homeGuest/menuHome.cpp).
void hudLayerLidBlack(bool bar = true);
void hudLayerLidWake(int volumeLevel, bool bar = true);
// A client has published a new picture for its VBlank hook.
enum HudLayerPending : uint8_t { HudPendStatus = 0, HudPendVolume = 1, HudPendReply = 2, HudPendBar = 3, HudPendNotice = 4 };
void hudLayerPending(HudLayerPending which);

// ---- The VBlank step's clients only (called from inside hudLayerVBlank()).
// The POWER reply's entries (OAM 8-12): attribute words 0-2. The layer commits them.
void hudLayerOamSet(int index, uint16_t attr0, uint16_t attr1, uint16_t attr2);
// The clients' hooks, called when their picture is pending: each copies what its
// main loop published into bank I (and its palette). Plain functions, so the
// VBlank step (in ITCM) pulls none of their code in with it.
enum HudHook : int { HudHookPicture = 1, HudHookLand = 2, HudHookWait = 4 };
// ThemeTextures.cpp. HudHookPicture, a new picture is in
// place; HudHookLand, the menu's status bar has landed in this VBlank (the layer
// posts HUD_EV_BAR 1); HudHookWait, the bar waits for its restored screen.
int hudStatusVBlank();
bool hudVolumeVBlank();   // ThemeTextures.cpp: the volume pill has a new picture in place
#endif

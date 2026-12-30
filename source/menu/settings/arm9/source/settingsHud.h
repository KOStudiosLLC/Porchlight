#pragma once
// settingsHud.h - the Settings app's HUD adapter (HUD-SYSTEM-SPEC.md plan
// step 11, DECISIONS row 118: pills and HUD behave identically everywhere).
//
// The rules are not re-implemented here: the timing/priority core is the menu's
// own common/hudCore.h (ticked once per VBlank, like the menu's HUD layer), the
// pill's pixels are common/hudPillArt.h (the menu's own compose), and the OAM
// words are common/hudPillPlace.h (the menu's own placement). What this file
// adds is only what Settings needs and the menu's layer cannot share: the
// Settings top screen's sprite banks (VRAM bank B for the main engine, bank D
// for the sub engine - both free here) mapped when the app owns the screens
// and followed across an lcdSwap(), the pictures composed from the app's own
// material, and the events read from the app's own pipes:
// the volume level from sys().volumeStatus() and the backlight reports the
// ARM7's watch sends (settings/arm7/source/main.c) for every change. The
// end bump (owner decision D5) rides the same status word: the Settings ARM7
// registers the power chip's volume-button IRQ and counts a press that moved
// neither level into VOLEND (arm7status.h), exactly as the menu's ARM7 does
// (490edfe84); the VBlank takes the fresh count the way navInput.cpp does.
//
// The pill hides while the lid is shut and returns nothing stale after wake
// (spec 4.6): customSleep() itself is untouched (lane/settings-lid); the main
// loop calls settingsHudLidShut() before it and settingsHudLidWake() after, and
// the cut itself lands on the frame the fade reaches black (the VBlank step
// watches the app's own screenBrightness).
//
// The POWER-tap line (lane/settings-power) is separate and unchanged: this
// adapter runs the level lane only.
#include <stdint.h>
#include "common/hudCore.h"   // HudLaneFrame, for the host-test hooks below

// After graphicsInit(), once: maps the bank, hides the sprite, starts the core.
// Quietly seeds the volume level and the brightness level if either is known.
void settingsHudInit(void);
// The VBlank step, from graphics.cpp's vBlankHandler: the frame counter, the
// events on the frame they arrive (the volume level from sys().volumeStatus()
// and the ARM7's brightness reports, like the menu's console events), the
// pending picture into the banks, the core's tick, and the pill placed from
// the level lane (hudPillPlace.h). Idles to one test when nothing shows.
void settingsHudVBlank(void);
// Once per main-loop pass (the loop is one VBlank per pass): composes the
// next picture when the level lane's content changed, exactly like the menu's
// drawVolumeHud(). Posts nothing: the events belong to the VBlank step.
void settingsHudService(void);
// The lid, around customSleep() (spec 4.6). Shut: nothing new enters and the
// shown pill is cut at black. Wake: the lid is open and the page lit again, and
// the current levels are noted quietly, so a change made with the lid shut
// shows nothing and the next press shows as any press does.
void settingsHudLidShut(void);
void settingsHudLidWake(void);
// The ARM7's backlight report (FIFO_USER_04): the new level, 0-4. IRQ context:
// only stores.
void settingsHudBrightnessReport(int level);
// The pill runs: DSi hardware with a readable power chip (spec exception E4).
int settingsHudLive(void);

// Host-test hooks (tools/host-tests/settings_hud_test.py): the lane the next
// VBlank will place, and the picture the banks hold plus the exact inputs it
// was composed from, so the test can hold the Settings frame against the
// menu's own layer and the menu's own compose. Plain reads; no device use.
HudLaneFrame settingsHudLane(void);
bool settingsHudNextLane(HudLaneFrame &out);
void settingsHudLastPicture(uint16_t *out, int *fill, bool *mute, int *kind, int *ripple, int *dir, int *max);
uint16_t settingsHudInk(void);   // the ink the adapter draws with (the test's menu side uses it too)


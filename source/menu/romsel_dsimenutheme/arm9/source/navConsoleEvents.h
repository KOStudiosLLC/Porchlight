#pragma once
// navConsoleEvents.h - the console's own events, for the HUD.
//
// The HUD core (hudCore.h, lane/hud-core; HUD-SYSTEM-SPEC.md 4.6-4.8 and 5.2)
// is fed plain events: HUD_EV_VOLUME, HUD_EV_BRIGHTNESS, HUD_EV_POWER_TAP and
// HUD_EV_KEY among them. This is the menu's side of those four: navInput.cpp
// builds them at VBlank and navConsoleEventTake() (navInput.h) hands them to
// the HUD layer's VBlank step (navHudLayer.h), oldest first, in that same
// interrupt. The kinds carry hudCore.h's own numbers, so the
// HUD's adapter is a field-for-field copy into hudEvLevel()/hudEvPowerTap()/
// hudEvState(); the static_assert below checks that as soon as both lanes are
// in one tree. Header-only, no libnds.
//
// Where each comes from, and what decides it:
//  - Volume: the level the ARM7 polls every 8 frames (arm7 main.c:572-588,
//    FIFO_USER_03 status word), seen changing at VBlank. The input arbiter
//    decides which pill answers (law L10): with SELECT held the console's
//    chord is brightness, so no volume event is posted for it.
//  - Brightness: the ARM7's report that register 0x41 changed (FIFO_USER_04,
//    arm7 main.c:604-614), asked for only while SELECT is held or its tap is
//    waiting. The report carries no level, so `value` is NavConsoleUnknown
//    until the volume-button interrupt path (HUD step 4) reads 0x41 itself.
//    FIFO_USER_04 now carries the actual level (common/brightnessReport.h).
//  - POWER tap: nothing reaches the ARM9 today (calico resets the console on
//    the chip's "begin", pm.c:377). navConsolePostPowerTap() is the slot the
//    ARM7's future tap report (HUD step 7) calls, from an interrupt if need be;
//    the arbiter then posts it wherever the menu's POWER reply is live.
//  - Key: any fresh press of a button or the pen (never consumed), which is
//    what dismisses a notice's text after 30 frames.
// Events are posted only where the arbiter's rows say the menu answers them
// (not after a launch is committed, not with the lid shut); the HUD core keeps
// its own lid, launch and owner rules on top.
#include <stdint.h>

enum : uint8_t {
    NavConsoleVolume = 1,       // hudCore.h HUD_EV_VOLUME
    NavConsoleBrightness = 2,   // hudCore.h HUD_EV_BRIGHTNESS
    NavConsolePowerTap = 5,     // hudCore.h HUD_EV_POWER_TAP
    NavConsoleKey = 6,          // hudCore.h HUD_EV_KEY
};
constexpr uint16_t NavConsoleUnknown = 0xFFFF;   // a level nobody has read yet

struct NavConsoleEvent {
    uint8_t kind;
    int8_t sign;       // level: +1 up, -1 down, 0 read by polling (hudCore.h: "0 polled")
    uint16_t value;    // level: the live value (volume 0..31, brightness 0..4) or NavConsoleUnknown;
                       // key: the keys newly pressed (this SDK's KEY_* bits)
    uint16_t aux;      // level: the value's maximum (31, 4); 0 otherwise
    uint32_t frame;    // the VBlank it was seen on
};

#if defined(__has_include)
#if __has_include("common/hudCore.h")
#include "common/hudCore.h"
static_assert(int(NavConsoleVolume) == int(HUD_EV_VOLUME) && int(NavConsoleBrightness) == int(HUD_EV_BRIGHTNESS) &&
              int(NavConsolePowerTap) == int(HUD_EV_POWER_TAP) && int(NavConsoleKey) == int(HUD_EV_KEY),
              "navConsoleEvents.h's kinds are hudCore.h's event types");
#endif
#endif

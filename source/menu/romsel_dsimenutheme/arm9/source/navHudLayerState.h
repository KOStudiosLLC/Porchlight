#pragma once
// navHudLayerState.h - the HUD layer's own state, shared by its two halves only:
// navHudLayer.cpp (main RAM: start, stop, the main loop's posts) and
// navHudTick.itcm.cpp (ITCM: the VBlank step). In main RAM on a 32-byte
// boundary (DTCM is the main stack's): an idle frame reads `live`, `pend` and the
// core's first cache line (hudCore.h puts the idle tick's fields there), and returns.
#include <stdint.h>
#include "common/hudCore.h"
#include "navHudLayer.h"
#include "navHudPlace.h"

// OAM entries the layer holds a copy of: its own 0-7 and the reply's 8-12.
constexpr int HudLayerOamHeld = 32;
constexpr int HudLayerStatusOam = NAV_SPRITE_STATUS_OAM, HudLayerVolumeOam = NAV_SPRITE_VOLUME_OAM;
constexpr int HudLayerReplyOam = NAV_SPRITE_REPLY_OAM, HudLayerReplyOams = NAV_SPRITE_REPLY_OAMS;
static_assert(NAV_SPRITE_REPLY_OAM + NAV_SPRITE_REPLY_OAMS <= HudLayerOamHeld, "the layer commits every entry it holds");

struct HudLayerState {
    HudCore core;                        // first, 32-byte aligned (hudCore.h: the idle tick's line)
    volatile uint8_t live;               // bank I is sprite memory and the VBlank step runs
    volatile uint8_t pend[5];            // HudLayerPending: a client published a picture
    uint8_t volumeLane;                  // volume events show the sprite pill (not macro mode; the chip is readable)
    uint8_t statusPicture, volumePicture;   // a first picture is in bank I
    uint8_t anyShown;                    // some held entry is on screen: the display-sprite flag is on
    uint8_t pad_[3];
    int16_t shown[HUD_LANES];            // the pose each lane has on screen (0: nothing of it)
    uint32_t dirty;                      // held entries changed since the last commit
    uint16_t oam[HudLayerOamHeld][3];    // OAM 0-15 as the layer last wrote them (attributes 0-2)
    unsigned generation;                 // hudLayerGeneration()
};

extern HudLayerState hudLayer;

// hudTick() for the layer's core and for hudLayerNext()'s copy: one compiled
// copy of the tick, in ITCM.
const HudFrame *hudLayerTickCore(HudCore *core, uint32_t now);
// hudPost() from the VBlank step (the console's events, the bar landing).
// Main RAM: the post dispatcher is ~9 KB, too big for ITCM; events are rare.
// hudPost() for any core: the layer's, and the one of a page over a game (homeGuest/homeSettings.cpp).
void hudLayerPostCore(HudCore *core, const HudEvent *e, uint32_t now);
void hudLayerPostFromIrq(const HudEvent &e, uint32_t now);

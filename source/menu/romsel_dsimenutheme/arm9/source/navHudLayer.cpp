#include "graphics/launchStill.h"
#include "graphics/draw2d.h"
#include "graphics/topSprites.h"
#include "navFx.h"
// navHudLayer.cpp - the HUD layer's start, stop and main-loop side
// (navHudLayer.h). Its VBlank step is navHudTick.itcm.cpp.
#include <nds.h>
#include "navHudLayerState.h"
#include "common/navHooks.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "myDSiMode.h"

extern volatile u32 vblankCount;

// Main RAM on a 32-byte boundary, not DTCM: DTCM is the main thread's stack too,
// and that keeps its floor (irq_stack_guard). The idle VBlank step reads the
// core's first cache line and the layer's flags, and returns.
alignas(32) HudLayerState hudLayer;

namespace {
// Every OAM entry hidden, on screen and in the layer's copy. Attribute 0 alone
// decides that an entry shows nothing (bit 9 without the affine bit).
void hideAll() {
    volatile uint16_t *const oam = OAM_SUB;
#ifdef HOME_GUEST_HW
    for (int i = 0; i < TopFirstOam; ++i) oam[i * 4] = HudPlace::Hidden;   // the picture's twelve sprites stay
#else
    for (int i = 0; i < 128; ++i) oam[i * 4] = HudPlace::Hidden;
#endif
    for (int i = 0; i < HudLayerOamHeld; ++i) {
        hudLayer.oam[i][0] = HudPlace::Hidden;
        hudLayer.oam[i][1] = hudLayer.oam[i][2] = 0;
    }
    hudLayer.dirty = 0;
    hudLayer.anyShown = 0;
}
// IRQs masked. Bank I becomes the top screen's sprite memory (1D mapping in
// 128-byte units, for tiles and bitmaps alike); nothing shows until a client's
// first picture has reached it; the core starts with the menu's bar up.
void start() {
#ifdef START_PICTURE
    if (startPictureUp) return;     // it comes when the picture goes (startPicture.cpp)
#endif
    HudLayerState &L = hudLayer;
#ifdef HOME_GUEST_HW
    // Block D, 128 KiB: the marks' 16 KiB at the same addresses as in block I, the top picture after them.
    vramSetBankI(VRAM_I_LCD);
    vramSetBankD(VRAM_D_SUB_SPRITE);
#else
    REG_DISPCNT_SUB &= ~DISPLAY_SPR_ACTIVE;
    vramSetBankI(VRAM_I_SUB_SPRITE);
#endif
    REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~DISPLAY_SPRITE_ATTR_MASK) | (SpriteMapping_Bmp_1D_128 & 0xffffff0);
    hideAll();
    hudInit(&L.core, vblankCount, HUD_OWNER_MENU, HUD_REPLY_CHANNEL);
    for (int i = 0; i < HUD_LANES; ++i) L.shown[i] = 0;
    for (int i = 0; i < 5; ++i) L.pend[i] = 0;
    L.statusPicture = L.volumePicture = 0;
    // The volume pill is a sprite everywhere but macro mode, where the bar keeps
    // its own indicator (ThemeTextures drawVolumeHudBg); it needs the power chip.
    L.volumeLane = !ms().macroMode && dsiFeatures() && !sys().i2cBricked();
    ++L.generation;
    L.live = 1;
}
HudCore predicted;   // hudLayerNext()'s copy of the core (main RAM: the main loop's)
}  // namespace

extern "C" void hudLayerInit(void) {
    const int irq = enterCriticalSection();
    start();
    leaveCriticalSection(irq);
}

extern "C" void hudLayerSuspend(void) {
#ifndef HG_PAINTED
    // The bottom screen's picture is sprites too (graphics/draw2d.h), and
    // navFxSuspend() switches the whole sprite plane off: hide the effect,
    // footer and SELECT sprites themselves and keep the plane.
    const int plane = enterCriticalSection();
    navFxSuspend();
    d2LegacySpritesHide();
    REG_DISPCNT |= DISPLAY_SPR_ACTIVE;
    leaveCriticalSection(plane);
#else
    navFxSuspend();
#endif
    const int irq = enterCriticalSection();
    if (hudLayer.live) {
        hudLayer.live = 0;
#ifdef HOME_GUEST_HW
        hideAll();     // the sprite plane stays: it carries the top picture
#else
        REG_DISPCNT_SUB &= ~DISPLAY_SPR_ACTIVE;
        hideAll();
        // What videoSetup() gave bank I before the layer: the next program's start.
        if (!launchStillOn()) vramSetBankI(VRAM_I_SUB_SPRITE_EXT_PALETTE);   // else a picture lies there
#endif
    }
    leaveCriticalSection(irq);
}

extern "C" void hudLayerResume(void) {
    navFxResume();
    const int irq = enterCriticalSection();
    if (!hudLayer.live) start();
    leaveCriticalSection(irq);
}

extern "C" int hudLayerLive(void) { return hudLayer.live; }

void hudLayerPost(HudEvent &e) {
    const int irq = enterCriticalSection();
    if (hudLayer.live) hudPost(&hudLayer.core, &e, vblankCount);
    leaveCriticalSection(irq);
}

void hudLayerPostCore(HudCore *core, const HudEvent *e, uint32_t now) { hudPost(core, e, now); }
void hudLayerPostFromIrq(const HudEvent &e, uint32_t now) { hudLayerPostCore(&hudLayer.core, &e, now); }

void hudLayerLidBlack(bool bar) {
    if (bar) navHookBarLid(true);
    HudEvent e;
    hudLayerPost(*hudEvState(&e, HUD_EV_LID, 1));
    hudLayerPost(*hudEvState(&e, HUD_EV_DIM, HUD_DIM_BLACK));   // black: the core cuts every lane
}

void hudLayerLidWake(int volumeLevel, bool bar) {
    if (bar) navHookBarLid(false);
    HudEvent e;
    hudLayerPost(*hudEvState(&e, HUD_EV_LID, 0));
    hudLayerPost(*hudEvState(&e, HUD_EV_DIM, 0));                // lit: pills may enter again
    if (volumeLevel < 0 || volumeLevel > HUD_VOLUME_MAX || !hudLayer.volumeLane) return;
    hudEvLevel(&e, HUD_EV_VOLUME, volumeLevel, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET;
    hudLayerPost(e);
}

#ifndef HOME_GUEST
static volatile bool predicting = false;
bool hudLayerPredicts() { return predicting; }
#endif
bool hudLayerNext(int lane, HudLaneFrame &out) {
    if (lane < 0 || lane >= HUD_LANES) return false;
    const int irq = enterCriticalSection();
    const bool live = hudLayer.live;
    if (live) predicted = hudLayer.core;
#ifndef HOME_GUEST
    predicting = live;
#endif
    leaveCriticalSection(irq);
    if (!live) return false;
    // The VBlank ticks every frame, so the next tick is the one after the last.
    out = hudLayerTickCore(&predicted, predicted.lastTick + 1)->lane[lane];
#ifndef HOME_GUEST
    predicting = false;
#endif
    return true;
}

bool hudLayerLaneBusy(int lane) {
    if (lane < 0 || lane >= HUD_LANES) return false;
    const int irq = enterCriticalSection();
    const HudLaneFrame &f = hudLayer.core.out.lane[lane];
    const bool busy = hudLayer.live && (f.pose > 0 || f.key != 0);
    leaveCriticalSection(irq);
    return busy;
}

int hudLayerShownPose(int lane) { return lane >= 0 && lane < HUD_LANES ? hudLayer.shown[lane] : 0; }

unsigned hudLayerGeneration() { return hudLayer.generation; }

void hudLayerPending(HudLayerPending which) { hudLayer.pend[which] = 1; }

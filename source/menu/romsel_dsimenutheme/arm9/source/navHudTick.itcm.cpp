// navHudTick.itcm.cpp - the HUD layer's VBlank step (navHudLayer.h), in ITCM:
// the ".itcm." in the file name puts this whole object there (ds9.ld), the tick
// included; the layer's state is in main RAM on a 32-byte boundary
// (navHudLayerState.h). An idle frame costs a few loads and a quiet tick; a
// frame that moves a pill places it from the core in the same interrupt.
//
// Thumb, although devkitARM builds *.itcm.* files as ARM: it is two thirds the
// size in the 32 KB the whole menu shares, and it is the code the HUD's cost
// counter measures instruction by instruction (tools/hud/hud-arm9-cost.sh).
#pragma GCC target("thumb")
#include <nds.h>
#include "navHudLayerState.h"
#include "navConsoleEvents.h"
#include "navInput.h"
#include "common/navHooks.h"
#include "navHudNotice.h"
#include "common/powerTapReply.h"   // MENU_POWER_TAP_REPLY
#if MENU_POWER_TAP_REPLY
#include "navPowerReply.h"
#endif

extern volatile u32 vblankCount;
#ifdef HOME_GUEST_HW
extern volatile bool topSpritesHeldFlag;   // graphics/topSprites.cpp
#endif

// The layer's one compiled copy of the tick (hudLayerNext() ticks a copy with it).
const HudFrame *hudLayerTickCore(HudCore *core, uint32_t now) { return hudTick(core, now); }

namespace {
void put(HudLayerState &L, int i, const HudPlace::Oam &o) {
    uint16_t *w = L.oam[i];
    if (w[0] == o.a0 && w[1] == o.a1 && w[2] == o.a2) return;
    w[0] = o.a0; w[1] = o.a1; w[2] = o.a2;
    L.dirty |= (1u << i);
}
bool shows(const HudLayerState &L, int first, int count) {
    for (int i = first; i < first + count; ++i)
        if (!(L.oam[i][0] & HudPlace::Hidden)) return true;
    return false;
}
// The changed entries go into OAM, and the display-sprite flag follows whether
// anything shows. VBlank: nothing is being drawn from either.
void commit(HudLayerState &L) {
    volatile uint16_t *const oam = OAM_SUB;
#ifdef HOME_GUEST_HW
    // While the top picture is held (the photo stands in its place, or Home is put aside) no mark is
    // written; afterwards every entry is written again (they were hidden meanwhile).
    static bool waited;
    if (topSpritesHeldFlag) { waited = true; return; }
    if (waited) { waited = false; L.dirty = HudLayerOamHeld >= 32 ? ~0u : (1u << HudLayerOamHeld) - 1u; }
#endif
    const unsigned d = L.dirty;
    L.dirty = 0;
    for (int i = 0; i < HudLayerOamHeld; ++i)
        if (d & (1u << i)) { oam[i * 4] = L.oam[i][0]; oam[i * 4 + 1] = L.oam[i][1]; oam[i * 4 + 2] = L.oam[i][2]; }
    const bool any = shows(L, 0, HudLayerOamHeld);
    if (any != bool(L.anyShown)) {
        L.anyShown = any;
#ifndef HOME_GUEST_HW   // in a hardware visit the sprite plane carries the top picture and stays on
        if (any) REG_DISPCNT_SUB |= DISPLAY_SPR_ACTIVE;
        else REG_DISPCNT_SUB &= ~DISPLAY_SPR_ACTIVE;
#endif
    }
}
}  // namespace

void hudLayerOamSet(int index, uint16_t attr0, uint16_t attr1, uint16_t attr2) {
    if (index >= 0 && index < HudLayerOamHeld) put(hudLayer, index, HudPlace::Oam{attr0, attr1, attr2});
}

void hudLayerVBlank(void) {
    HudLayerState &L = hudLayer;
    if (!L.live) return;
    const uint32_t now = vblankCount;
    // 1. The console's events, oldest first (navConsoleEvents.h). The volume
    //    level moves the level lane; brightness waits for its own picture and the
    //    keys for the notice lane (HUD steps 4 and 5). A level nobody has read
    //    yet (NavConsoleUnknown) is not a level.
    for (NavConsoleEvent ce; navConsoleEventTake(ce);) {
        HudEvent e;
        if (ce.kind == NavConsoleKey) {
#ifndef HOME_GUEST
            if (hudNoticeAsking && ce.value == KEY_SELECT) continue;
#endif
            hudLayerPostFromIrq(*hudEvState(&e,HUD_EV_KEY,ce.value),ce.frame);
        } else if (L.volumeLane &&
                   ((ce.kind == NavConsoleVolume && ce.value <= HUD_VOLUME_MAX) ||
                    (ce.kind == NavConsoleBrightness && ce.value <= 4))) {
            hudLayerPostFromIrq(*hudEvLevel(&e,ce.kind,ce.value,ce.aux,ce.sign),ce.frame);
        }
    }
    // 2. Pictures the main loop published, into bank I; and the menu's status
    //    bar landing (hudCore.h rule 7: the status piece goes in this VBlank).
    if (L.pend[HudPendStatus]) {
        L.pend[HudPendStatus] = 0;
        const int r = hudStatusVBlank();
        if (r & HudHookPicture) L.statusPicture = 1;
        if (r & HudHookWait) L.pend[HudPendStatus] = 1;
        if (r & HudHookLand) { HudEvent e; hudLayerPostFromIrq(*hudEvState(&e, HUD_EV_BAR, 1), now); }
    }
    if (L.pend[HudPendVolume]) {
        L.pend[HudPendVolume] = 0;
        if (hudVolumeVBlank()) L.volumePicture = 1;
    }
    // 3. The core, and each piece placed from its lane. A quiet core has every
    //    lane at rest and hidden (hudCore.h: a lane showing is never quiet), so
    //    nothing on screen can change then, whatever reached bank I.
    const HudFrame *f = hudTick(&L.core, now);
    if (!f->quiet) {
        const HudLaneFrame &status = f->lane[HUD_LANE_STATUS], &level = f->lane[HUD_LANE_LEVEL];
        HudPlace::Oam pair[HudPlace::StatusSprites];
        HudPlace::status(status, L.statusPicture, pair);
        for (int s = 0; s < HudPlace::StatusSprites; ++s) put(L, HudLayerStatusOam + s, pair[s]);
        put(L, HudLayerVolumeOam, HudPlace::volume(level, L.volumePicture));
        L.shown[HUD_LANE_STATUS] = int16_t(L.statusPicture ? status.pose : 0);
        L.shown[HUD_LANE_LEVEL] = int16_t(L.volumePicture ? level.pose : 0);
    }
#if MENU_POWER_TAP_REPLY
    // 4. The POWER reply (OAM 8-12): its new frames, or taking a "?" down when
    //    the menu is leaving (its main loop no longer runs then).
    if (L.pend[HudPendReply] || shows(L, HudLayerReplyOam, HudLayerReplyOams)) {
        L.pend[HudPendReply] = 0;
        powerReplyVBlank();
    }
#endif
    if (L.pend[HudPendBar]) { L.pend[HudPendBar] = 0; navHookBarVBlank(); }
    if (!f->quiet || L.pend[HudPendNotice]) {
        L.pend[HudPendNotice] = 0;
        hudNoticeVBlank(f->lane[HUD_LANE_NOTICE]);
    }
    // 5. The commit.
    if (L.dirty) commit(L);
}

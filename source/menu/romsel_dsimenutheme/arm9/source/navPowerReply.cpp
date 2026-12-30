// navPowerReply.cpp - the menu's side of the POWER-tap reply ("huh?").
//
// What is shown and heard is decided in navPowerReply.h (pure, host-tested by
// tools/host-tests/power_reply_test.py). This file only: takes the taps the
// ARM7 counted (common/powerTapReply.h), asks the object on the stage to look
// (navObjectLook / gameCaseLook), keeps the first-press flag, plays the sounds,
// and hands the frames, palette and OAM words to the top screen's sprite layer,
// which the HUD layer owns (navHudLayer.h: it maps bank I, commits OAM and sets
// the display-sprite flag; this is one of its clients).
// MENU_POWER_TAP_REPLY builds only; with the flag off this file is empty.
#include "navPowerReply.h"
#if MENU_POWER_TAP_REPLY
// navObjectMotion.h (the case rasters' unqualified rgb()) before <nds.h>
// (videoGL.h's global `rgb` typedef), as navObjectScene.cpp orders them.
#ifdef HOME_GUEST
#include "homeGuest/menuHome.h"
#endif
#include "navObjectScene.h"
#include "navObjectMotion.h"
#include <nds.h>
#include <cstdio>
#include <cstring>
#include "gameCase.h"
#include "navHistory.h"
#include "navTrace.h"
#include "navCatalogue.h"   // navLogNote
#include "sound.h"
#include "graphics/ThemeTextures.h"
#include "common/twlmenusettings.h"
#include "common/tonccpy.h"
#include "common/legacyFifoCompat.h"
#include "gamePreview.h"
#include "navSpriteBudget.h"
#include "navHudLayer.h"
#include "common/nds_loader_arm9.h"   // launchWaitForKeysUp
#include "quickSwapPage.h"   // quickSwapMenuTap

extern volatile u32 vblankCount;
extern bool applaunch, applaunchprep;

// One hold for the reply and the look it asks for.
static_assert(PowerReply::HoldTicks == NavObject::Look::HoldTicks, "the reply and the look hold alike");
static_assert(PowerReply::FirstHoldTicks == NavObject::Look::FirstHoldTicks, "the reply and the look hold alike");

namespace {
using namespace PowerReply;
using namespace NavReplyArt;

// Where the reply lives on the top screen's sprite layer: its place in the
// one division of it, navSpriteBudget.h (bank I 12-13 KB, OAM 8-12, OBJ
// palette 14). Priority 0: in front of the stage; the HUD's lower OAM numbers
// stay in front of the reply.
constexpr int WindowByte = NAV_SPRITE_REPLY_BYTE, WindowUnit = WindowByte / NAV_SPRITE_UNIT;
constexpr int FirstOam = NAV_SPRITE_REPLY_OAM, PaletteSlot = NAV_SPRITE_REPLY_PALETTE, Priority = 0;
static_assert(WindowUnits * NAV_SPRITE_UNIT <= NAV_SPRITE_REPLY_BYTES, "the reply's window is its place in navSpriteBudget.h");
static_assert(OamCount <= NAV_SPRITE_REPLY_OAMS, "the reply's OAM entries are its place in navSpriteBudget.h");
static_assert(Cloud.tileCount * 32 <= (MarksUnit - MainUnit) * 128, "the thought fits before the marks");

PowerTapArm9 mailbox;
volatile u32 tapArrived = 0;              // the VBlank the latest count reached the ARM9
Reply reply;
bool installed = false, seenKnown = false, seen = false, paletteKnown = false;
bool leaving = false;                     // powerReplyLeaving(): the menu is on its way out
uint32_t replyOwner = 0;                  // ownerKey() when the reply began
u32 lastVblank = 0;
uint16_t colours[16];

// Composed in the main loop, published by the HUD layer's VBlank step: the
// volume pill's double buffer (ThemeTextures::drawVolumeHud / hudVolumeVBlank).
struct Picture {
    Oam oam[OamCount];
    uint32_t main[Cloud.tileCount * 8]; int mainWords;
    uint32_t marks[TicksPop.tileCount * 8]; int marksWords;
    uint16_t pal[16]; bool palette;
};
Picture pictures[2];
volatile int ready = -1;
int writing = 0;
View composed;                            // what the last picture showed (nothing, at first)
volatile bool published = false;          // the ISR's last picture had something visible
volatile bool paletteUploaded = false;    // set by the ISR once the colours are in palette RAM

void onPxi(void *, u32 msg) {
    powerTapArm9Receive(&mailbox, msg);
    if (powerTapMsgKind(msg) == PowerTapMsg_Taps) tapArrived = vblankCount;
}

bool firstEver() {
    if (!seenKnown) { seen = navHistoryReplySeen(); seenKnown = true; }
    return !seen;
}
// Where the "?" goes: beside the head of what stands on the stage, or where a
// resting folder's head would be.
Anchor anchorNow() {
    int x0, y0, x1, y1;
    if (gameCaseStageBounds(x0, y0, x1, y1)) return anchorFor(x1, y0);
    return anchorFor(DefaultX1, DefaultY0);
}
void preparePalette() {
    Theme th;
    th.stage = stageTone(tex().replyStageBackground());
    th.homeBackdrop = tex().bottomBackdropCorner();
    palette(th, colours);
    paletteKnown = true;
}
void play(Sound s, int rate) {
    const int which = s == Sound::Question ? BankQuestion : s == Sound::Hm ? BankHm : BankPlip;
#ifdef HOME_GUEST
    homeSoundReply(which, rate);
#else
    snd().playReply(which, rate);
#endif
}
void compose(const View &v) {
    Picture &p = pictures[writing];
    oamFor(v, WindowUnit, Priority, PaletteSlot, p.oam);
    p.mainWords = p.marksWords = 0;
    if (v.main) {
        if (v.main == &Cloud) cloudTiles(v.glint, p.main);
        else tonccpy(p.main, Tiles + v.main->firstTile * 8, v.main->tileCount * 32);
        p.mainWords = v.main->tileCount * 8;
    }
    if (v.marks) {
        tonccpy(p.marks, Tiles + v.marks->firstTile * 8, v.marks->tileCount * 32);
        p.marksWords = v.marks->tileCount * 8;
    }
    p.palette = paletteKnown && !paletteUploaded;   // until the ISR has put them in palette RAM
    if (p.palette) tonccpy(p.pal, colours, sizeof(colours));
    asm volatile("" ::: "memory");
    ready = writing;
    writing ^= 1;
    composed = v;
    hudLayerPending(HudPendReply);
}
}  // namespace

// Who owns the top screen: a change under a reply makes it leave (Reply::leave).
static uint32_t ownerKey() { return gameCaseOwnerKey() | (gamePreviewOwnsTopScreen() ? 16u : 0u); }

void powerReplyService() {
#ifdef HOME_GUEST
    if (!homeMenuStayed()) return;
#endif
    if (!installed) {
#ifndef HOME_GUEST
        // The ARM7 sends a count only when a tap changes it; one that arrives
        // before this runs is carried by the next.
        pxiSetHandler((PxiChannel)POWER_TAP_PXI_CHANNEL, onPxi, nullptr);
#endif
        installed = true;
        lastVblank = vblankCount;
    }
    const u32 now = vblankCount;
    const int elapsed = std::min<u32>(8, now - lastVblank);
    lastVblank = now;
    for (int i = 0; i < elapsed; ++i) reply.tick();

    uint32_t taps = powerTapArm9Take(&mailbox);
    // HUD spec 4.6: once the menu is leaving - a launch committed, or one of the
    // ways out (settings, the system menu, Slot-1, GBA, ...) fading - taps are
    // not answered, and what is on screen goes at once.
    const bool committed = leaving || applaunch || applaunchprep || gameCaseLaunchCommitted();
    if (committed) {
#ifndef HOME_GUEST
        if (taps && navTrace()) navLogNote("power: tap while the menu is leaving: not answered");
#endif
        if (reply.active || composed.main || composed.marks) powerReplyCancel();
        return;
    }
    const uint32_t age = now - tapArrived;
#ifndef HOME_GUEST
    if (taps && !tapsToAnswer(taps, age) && navTrace()) {
        char note[80];
        snprintf(note, sizeof(note), "power: tap x%lu dropped, %lu frames late", (unsigned long)taps, (unsigned long)age);
        navLogNote(note);
    }
#endif
#if QUICK_SWAP && !defined(HOME_GUEST)
    if (taps && age < 120 && quickSwapMenuTap(taps, tapArrived)) {      // two of them: the paused games
        if (reply.active || composed.main || composed.marks) powerReplyCancel();
        return;
    }
#endif
    taps = tapsToAnswer(taps, age);
#ifndef HOME_GUEST
    if (taps && navTrace()) {
        // M4 evidence: every tap the ARM7 counted, and the chip's own tap/hold
        // delays and config register as the ARM7 read them at start.
        const u32 regs = mailbox.haveRegisters ? mailbox.registers : 0;
        char note[128];
        snprintf(note, sizeof(note), "power: tap x%lu total=%lu chip 0x80=%02lx 0x81=%02lx 0x12=%02lx%s", (unsigned long)taps,
                 (unsigned long)mailbox.latest, (unsigned long)(regs & 0xFF), (unsigned long)(regs >> 8 & 0xFF),
                 (unsigned long)(regs >> 16 & 0xFF), mailbox.haveRegisters ? "" : " (not yet read)");
        navLogNote(note);
    }
#endif
    // The top screen changed owner under the reply (a preview, Details, the
    // reader, per-game settings, quick launch): the "?" leaves now.
    const uint32_t key = ownerKey();
    if (reply.active && key != replyOwner) reply.leave();
    // The reply is drawn only on the DSi theme's top screen, where its objects
    // and its sprite place are; elsewhere (macro mode, other themes) it is heard.
    const bool sprites = !ms().macroMode && ms().theme == TWLSettings::EThemeDSi;
    // Taps that piled up while the menu was busy are one tap: one look, one pop.
    if (taps) {
        const bool starting = !reply.active;
        if (sprites && starting && !paletteKnown) preparePalette();
        const bool first = firstEver();
        const int hold = reply.holdFor(first);
        const bool looked = navObjectLook(hold) || gameCaseLook(hold);
        const Anchor at = reply.active ? reply.at : anchorNow();
        if (reply.tap(first, looked, at)) { seen = true; navHistoryMarkReplySeen(); }
        if (starting) replyOwner = key;
#ifndef HOME_GUEST
        if (navTrace()) {
            char note[96];
            snprintf(note, sizeof(note), "power: reply t=%d looked=%d first=%d hold=%d at=%d,%d", reply.t, looked ? 1 : 0,
                     reply.first ? 1 : 0, hold, reply.at.qx, reply.at.qy);
            navLogNote(note);
        }
#endif
    }
    int rate = 1024;
    const Sound s = reply.takeSound(rate);
    if (s != Sound::None) play(s, rate);
    if (!sprites) return;
    const View v = reply.view();
    if (v != composed) compose(v);
}

// From the HUD layer's VBlank step (navHudLayer.h), while a picture waits or the
// reply shows; the layer is not running once the launch quiesce has taken bank I
// back, and then this is not called.
void powerReplyVBlank() {
    // The main loop stops running once a launch is committed (the white fade
    // and "Now saving" run without it), so nothing would take a "?" down:
    // do it here, once.
    if ((leaving || applaunch || applaunchprep) && published) {
        for (int i = 0; i < OamCount; ++i) hudLayerOamSet(FirstOam + i, Hidden, 0, 0);
        published = false; ready = -1;
        return;
    }
    const int f = ready;
    if (f < 0) return;
    ready = -1;
    const Picture &p = pictures[f];
    u8 *const window = (u8 *)SPRITE_GFX_SUB + WindowByte;
    if (p.palette) { tonccpy(SPRITE_PALETTE_SUB + PaletteSlot * 16, p.pal, sizeof(p.pal)); paletteUploaded = true; }
    if (p.mainWords) tonccpy(window + MainUnit * 128, p.main, p.mainWords * 4);
    if (p.marksWords) tonccpy(window + MarksUnit * 128, p.marks, p.marksWords * 4);
    bool any = false;
    for (int i = 0; i < OamCount; ++i) {
        hudLayerOamSet(FirstOam + i, p.oam[i].attr0, p.oam[i].attr1, p.oam[i].attr2);
        any = any || !(p.oam[i].attr0 & Hidden);
    }
    published = any;
}

#ifdef HOME_GUEST
void powerReplyTapped() { static u32 taps; onPxi(nullptr, powerTapMsg(PowerTapMsg_Taps, ++taps)); }
#endif

void powerReplyCancel() {
    reply.cancel();
    if (installed) powerTapArm9Take(&mailbox);        // taps from before now are not answered
    if (composed.main || composed.marks) compose(View{});
}

bool powerReplyActive() { return reply.active || published; }

void powerReplyLeaving() {
    leaving = true;
    powerReplyCancel();
}

// A screen the menu never comes back from (stop(), the SD card removed): a tap
// leaves the way a POWER tap always did - the power chip's warm reset (the
// ARM7's ReturntoDSiMenu()) - since there
// is no reply to give and no other way out but holding POWER.
#ifndef HOME_GUEST
void powerReplyDeadEnd() {
    if (!installed) { pxiSetHandler((PxiChannel)POWER_TAP_PXI_CHANNEL, onPxi, nullptr); installed = true; }
    if (powerTapArm9Take(&mailbox)) {
        launchWaitForKeysUp();   // nothing held reaches the system menu's start
        fifoSendValue32(FIFO_USER_02, 1);
    }
}
#endif
#endif

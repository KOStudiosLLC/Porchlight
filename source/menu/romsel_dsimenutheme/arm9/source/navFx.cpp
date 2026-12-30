#include "graphics/draw2d.h"
#include "navFx.h"
#include "navThings.h"
#include <nds.h>
#include "navSpriteBudget.h"
#include "navCarryMotion.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "sound.h"
#ifdef WIDE_TILES
#include "tilePages.h"
#endif

extern bool showdialogbox, dboxInFrame, dboxStopped, showSTARTborder, applaunch, applaunchprep, fadeSleep;
extern int movingApp;
extern void navBackTileShake(int slot, unsigned delay);
extern volatile u32 vblankCount;
namespace {
NavFx::Scene scene;
bool enabled = false, suspended = false, visible = false;
bool launchOwned = false, returnPending = false;
int listingOutcome = 0;
bool dialogOwner = false, answerRequested = false, hadAnswer = false;
u32 answerAt = 0, lastAnswer = 0;
int answerY = 148;
uint16_t colours[16];
bool paletteDue = false;
NavFx::Oam words[NavFx::MaxOam];
static_assert(NavFxArt::TileBytes <= NAV_SPRITE_MAIN_FX_BYTES, "FX tiles fit bank G");
static_assert(NavFx::MaxOam <= NAV_SPRITE_MAIN_FX_OAMS, "FX OAM fits its reservation");
bool blocked() { return suspended || launchOwned || showdialogbox || dboxInFrame || applaunch || applaunchprep || fadeSleep; }
void hide() {
    for (int i = 0; i < NAV_SPRITE_MAIN_FX_OAMS; ++i) OAM[(NAV_SPRITE_MAIN_FX_OAM + i) * 4] = 0x0200;
    visible = false;
}
}
void navFxInit() {
    enabled = false; suspended = false; visible = false; paletteDue = false; scene.cancel();
    launchOwned = returnPending = dialogOwner = answerRequested = hadAnswer = false; listingOutcome = 0;
#ifdef HOME_GUEST_HW
    // What the library's two calls do, without its block transfers (channel 3): the sprite mapping
    // bits of the display word, sprites on, and all 128 places hidden.
    if (!d2PhotoStands())      // a photo standing here has its display word and its twelve places already
        REG_DISPCNT = (REG_DISPCNT & ~DISPLAY_SPRITE_ATTR_MASK) | DISPLAY_SPR_ACTIVE | (SpriteMapping_1D_128 & 0xffffff0);
    for (int i = 0; i < 128; ++i) if (!d2PhotoStands() || i < 80 || i > 91) { OAM[i * 4] = ATTR0_DISABLED; OAM[i * 4 + 1] = 0; OAM[i * 4 + 2] = 0; }
#else
#ifdef START_PICTURE
    if (startPictureUp) {      // the library writes to the real sprite table, and the scene's sprites are in it: the menu's own copy instead
        REG_DISPCNT = (REG_DISPCNT & ~DISPLAY_SPRITE_ATTR_MASK) | DISPLAY_SPR_ACTIVE | (SpriteMapping_1D_128 & 0xffffff0);
        for (int i = 0; i < 128; ++i) { OAM[i * 4] = ATTR0_DISABLED; OAM[i * 4 + 1] = 0; OAM[i * 4 + 2] = 0; }
    } else
#endif
    {
        oamInit(&oamMain, SpriteMapping_1D_128, false);
        oamUpdate(&oamMain); // all 128 start hidden; subsequent commits touch only FX
    }
#endif
    tonccpy((u8 *)SPRITE_GFX + NAV_SPRITE_MAIN_FX_BYTE, NavFxArt::Tiles, NavFxArt::TileBytes);
}
void navFxTheme(const uint16_t *background) {
    uint16_t next[16];
    NavFx::palette(background, next); // main thread, once per theme
    const int irq = enterCriticalSection();
    tonccpy(colours, next, sizeof(colours));
    scene.cancel(); returnPending = answerRequested = false; listingOutcome = 0; paletteDue = true;
    enabled = ms().theme == TWLSettings::EThemeDSi && !ms().macroMode;
    leaveCriticalSection(irq);
}
void navFxFire(NavFx::Beat beat, int x, int y, int facing, unsigned delay) {
    if (!enabled || blocked()) return;
    const int irq = enterCriticalSection();
    // Graphics clears dboxInFrame later in VBlank than navFxVBlank runs.
    // A new main-thread beat in that gap already belongs to Browse; retire
    // the old dialog here so next VBlank cannot cancel the new result.
    if (dialogOwner) { scene.cancel(); returnPending = false; dialogOwner = false; }
    // The accepted carry already authors its own no at its contact edge.
    if (beat == NavFx::Beat::Refuse || beat == NavFx::Beat::BackRefuse) answerRequested = false;
    scene.fire(beat, x, y, facing, delay);
    leaveCriticalSection(irq);
}
void navFxVBlank() {
    if (suspended) return;
    // FEATURE: NAV_FX_VIEW_LIFETIME. Every owner change clears old scripts.
    const bool dialog = showdialogbox || dboxInFrame;
    if (dialog != dialogOwner) {
        scene.cancel();
        if (dialog) listingOutcome = 0;
        dialogOwner = dialog;
    }
    if (showdialogbox) returnPending = true;
    if (!enabled || launchOwned || applaunch || applaunchprep || fadeSleep) returnPending = false;
    const bool unavailable = !enabled || applaunch || applaunchprep || fadeSleep || (launchOwned && !dialog);
    if (unavailable || (dialog && (!showdialogbox || !dboxInFrame || !dboxStopped))) {
        ++scene.clock;
        scene.cancel();
        if (unavailable || showdialogbox) listingOutcome = 0;
        // A fresh answer may wait for its own panel entrance. Nothing from a
        // closed panel, the lid or a launch is replayed when ownership returns.
        if (unavailable || !showdialogbox) answerRequested = false;
        if (visible) hide();
        return;
    }
    if (paletteDue) {
        tonccpy(SPRITE_PALETTE + 16 * NAV_SPRITE_MAIN_FX_PALETTE, colours, sizeof(colours));
        paletteDue = false;
    }
    if (answerRequested) {
        answerRequested = false;
        if (vblankCount - answerAt <= 30) {
            scene.cancel();
#ifdef WIDE_TILES
            const bool inBar = dialog || TilePages::isOpen();   // a page of wide tiles has no tile in the middle either
#else
            const bool inBar = dialog;
#endif
            scene.fire(inBar ? NavFx::Beat::DialogRefuse : NavFx::Beat::Refuse,
                       inBar ? 239 : 128, inBar ? 181 : answerY, 1, inBar ? 0 : 1);
            returnPending = false;
        }
    } else if (returnPending && !dialog) {
        scene.cancel();
        scene.fire(NavFx::Beat::QuietMove, 128, 230, -1);
        returnPending = false;
    }
    scene.tick();
    const int count = scene.oam(words, NAV_SPRITE_MAIN_FX_BYTE / 128, NAV_SPRITE_MAIN_FX_PALETTE);
    if (!count && !visible) return;
    for (int i = 0; i < NavFx::MaxOam; ++i) {
        volatile u16 *a = OAM + (NAV_SPRITE_MAIN_FX_OAM + i) * 4;
        a[0] = words[i].attr0; a[1] = words[i].attr1; a[2] = words[i].attr2;
    }
    visible = count != 0;
}

void navFxService() {
    navThingsService();   // the things' sounds share this one service point
    static bool played = false;
    static u32 lastPlayed = 0;
    if (!enabled) return;
    const int irq = enterCriticalSection();
    const NavFx::Sound sound = scene.takeSound();
    const bool fresh = scene.clock - scene.soundAt <= 2;
    leaveCriticalSection(irq);
    // Never send Maxmod's mutex-taking PXI packet from an interrupt. Late
    // service drops a cue; it cannot bunch two sounds together after card I/O.
    const bool panelAnswer = showdialogbox && dboxInFrame && dboxStopped && sound == NavFx::No
                          && !suspended && !applaunch && !applaunchprep && !fadeSleep;
    if (sound == NavFx::None || !fresh || (blocked() && !panelAnswer)
        || (played && vblankCount - lastPlayed < NavFx::SoundGap)) return;
    snd().playFx(sound);
    lastPlayed = vblankCount; played = true;
}
void navFxCancel() {
    const int irq = enterCriticalSection();
    scene.cancel(); returnPending = answerRequested = false; listingOutcome = 0;
    leaveCriticalSection(irq); // the next VBlank hides it
}
void navFxSuspend() {
    const int irq = enterCriticalSection();
    scene.cancel(); returnPending = answerRequested = false; listingOutcome = 0; hide(); suspended = true;
    REG_DISPCNT &= ~DISPLAY_SPR_ACTIVE;
    leaveCriticalSection(irq);
}

unsigned navFxCarryLanding(int height, NavFx::Beat contact, bool saved) {
    // GL reaches the screen one VBlank after the pose was drawn; fire()'s
    // next-VBlank origin supplies that one frame. Follow the model, not a
    // hard-coded 12-frame lower, so the motion lane can change its curve.
    unsigned frame = 0;
    while (frame < NavCarryMotion::MaxTicks && !NavCarryMotion::landing(frame, height).landed) ++frame;
    navFxFire(contact, 128, 148, 1, frame);
    if (saved) navFxFire(NavFx::Beat::Saved, 128, 148, 1, frame);
    if (contact == NavFx::Beat::SilentLand) navFxFire(NavFx::Beat::Refuse, 128, 148, 1, frame + 2);
    return frame;
}

void navFxResume() {
    const int irq = enterCriticalSection();
    suspended = launchOwned = false; returnPending = answerRequested = false; listingOutcome = 0; scene.hadSound = false; // service still gates by actual VBlanks
    REG_DISPCNT |= DISPLAY_SPR_ACTIVE;
    leaveCriticalSection(irq);
}

void navFxLiftReady() {
    if (!enabled || blocked()) return;
    const u32 began = vblankCount;
    while (vblankCount - began < 2) {
        swiWaitForVBlank();
        navFxService();
    }
}

void navFxRowTurn(bool vertical, int direction) {
    navFxCancel(); // an interrupted row cannot leave a mark on its replacement
    navFxFire(vertical ? NavFx::Beat::QuietMove : NavFx::Beat::Page,
              128, 230, -direction, 1); // carry anchor +82px; GL scanout is one frame later
}

void navFxLaunchBegin() {
    const int irq = enterCriticalSection();
    launchOwned = true; scene.cancel(); returnPending = answerRequested = false; listingOutcome = 0;
    leaveCriticalSection(irq);
}
void navFxLaunchEnd(bool returned) {
    if (!returned) return; // the committed handoff remains silent until suspend
    const int irq = enterCriticalSection();
    launchOwned = false; scene.cancel();
    leaveCriticalSection(irq);
    navFxFire(NavFx::Beat::QuietMove, 128, 230, -1);
}

// FEATURE: NAV_FX_FILE_OUTCOMES. Never called for a plan or a queued write.
void navFxPublished(bool removed) {
    navFxCancel();
    // Hide/show can publish its row before the outgoing confirmation sheet
    // clears. Keep the result for that row, without drawing under the sheet.
    if (!showdialogbox && dboxInFrame) { navFxQueuePublished(removed); return; }
    navFxFire(removed ? NavFx::Beat::Depart : NavFx::Beat::Saved);
}
void navFxQueuePublished(bool removed) {
    const int irq = enterCriticalSection();
    listingOutcome = removed ? 2 : 1;
    leaveCriticalSection(irq);
}
void navFxListingReady() {
    if (blocked()) return; // publication can finish while its old sheet leaves
    const int irq = enterCriticalSection();
    const int outcome = listingOutcome;
    listingOutcome = 0;
    leaveCriticalSection(irq);
    if (outcome) navFxPublished(outcome == 2);
}

// FEATURE: NAV_FX_SHARED_NO. Theme wrong is the word; P supplies its body.
void navFxNo(bool forceFresh) {
    if (!enabled || suspended || applaunch || applaunchprep || fadeSleep) return;
    const int irq = enterCriticalSection();
    const bool fresh = NavFx::answerFresh(hadAnswer, vblankCount, lastAnswer, forceFresh);
    if (fresh) {
        answerRequested = true; answerAt = vblankCount;
        answerY = movingApp >= 0 ? 66 : 148;
    }
    lastAnswer = vblankCount; hadAnswer = true; // a held refusal stays quiet until a pause
    leaveCriticalSection(irq);
    if (fresh && !launchOwned && !showdialogbox && !dboxInFrame && movingApp < 0 && showSTARTborder)
        navBackTileShake(ms().cursorPosition[ms().secondaryDevice], 0);
}

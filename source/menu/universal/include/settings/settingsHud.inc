// settingsHud.inc - the Settings app's HUD adapter (settingsHud.h).
//
// One lane runs here: the level lane (volume and brightness), on the menu's own
// pieces - common/hudCore.h decides when and where, common/hudPillArt.h draws
// the pixels, common/hudPillPlace.h writes the OAM words. The host test
// tools/host-tests/settings_hud_test.py pastes this file whole behind a
// recorder (the same way hud_layer_host.py pastes the menu's layer) and holds
// every frame against the menu's own layer given the same events: timeline,
// pixels and OAM word for word.
//
// The Settings top screen is the main engine's MODE_5 bitmap (bank A); VRAM
// bank B is free, so the pill is a main-engine sprite there - the same
// 32x64 16-bit bitmap sprite the menu shows, at the same place in the bank
// (the menu's byte offset), which is what makes the OAM words word-identical.
// An lcdSwap() moves the top screen to the sub engine: the step follows it,
// remapping the same bank and re-placing; the picture bytes are the same VRAM
// and stay put.
//
// SETTINGS_HUD_PAGE: the same pill on Settings as a page over a held game
// (homeGuest/homeSettings.cpp). The page has no bitmap layer and no spare bank,
// so it says where the sprite, its picture and the paper are:
//   pillOam(), pillTile(), pillPicture(), pillPaper(), pillScreenBlack()
// and it owns the state, which lives only as long as the page.
namespace {

// The same place in the bank as the menu's pill (navSpriteBudget.h
// NAV_SPRITE_VOLUME_BYTE), so the tile word of the OAM entry matches too.
constexpr int PillBaseByte = 8 * 1024;
constexpr int PillOamEntry = 0;   // Settings has no other sprites

// The dark ink hudInk() falls back to: ink for the glyph, rim and track, kept
// at the project's 60/255 floor against the sampled material.
constexpr uint16_t kDarkInk = 3 | (4 << 5) | (5 << 10);

struct SettingsHud {
    HudCore core;                    // the menu's own timing/priority core
    uint32_t frame;                  // one count per VBlank (settingsHudVBlank)
    uint8_t live;                    // DSi with a readable power chip
    uint8_t swapped;                 // the engine the pill is on: 0 main, 1 lcdSwapped
    uint8_t picture;                 // a first picture has reached the bank
    uint8_t anyShown;                // the display-sprite flag's state
    uint16_t oam[3];                 // the entry as last written (attributes 0-2)
    int lastVolume;                  // the level last posted (-1: never seen)
    int lastBrightness;              // the level last reported (-1: never seen)
    uint16_t material;               // the top screen's colour under the pill
    uint16_t ink;                    // hudInk(material)
    uint16_t fill;                   // the level's: the ink, and on Home's page the theme's (pillColours)
    int16_t shownPose;               // the pose last put on screen
    volatile int8_t ready;           // the back buffer the VBlank must take, -1 none
    uint8_t nextFrame;               // the back buffer the next compose writes (menu: writeFrame)
    volatile uint8_t pendPicture;    // a compose may have published (ready set)
    volatile int pendingBrightness;  // the ARM7's report, IRQ-stored: level+1, 0 none
    // The end-press count last seen from the ARM7's status word (VOLEND,
    // arm7status.h): -1 until the first reading seeds it quietly, like the
    // menu's navInput lastVolumeEnds.
    int lastVolumeEnds;
    uint16_t frames[2][hudPill::W * hudPill::H];   // compose's back buffers
    // The inputs of the picture that last reached the banks - so a host test
    // can hold the bank against the menu's own compose with the exact inputs.
    int lastFill, lastRipple, lastDir, lastKind, lastMax;
    bool lastMute;
    HudCore predicted;               // nextLane()'s copy: main RAM, the main loop's own
};

#ifdef SETTINGS_HUD_PAGE
SettingsHud *pageHud;
#define hud (*pageHud)
#define hudTick hudLayerTickCore     // the menu's own compiled core: a second one is 4 KB
#define hudPost hudLayerPostCore
#else
SettingsHud hud;

// The engine showing the top screen right now follows lcdSwapped (the app's
// own swap, macro mode). Bank B is mapped as the main engine's sprite memory
// and bank D as the sub engine's, both from settingsHudInit(): every picture
// is published into both, so a swap needs no re-copy - only the OAM, the flag
// and the DISPCNT mapping move.
volatile uint16_t *pillOam(bool swapped) { return swapped ? OAM_SUB : OAM; }   // libnds: OAM is the main engine's
volatile uint16_t *pillGfxMain(void) { return SPRITE_GFX; }
volatile uint16_t *pillGfxSub(void) { return SPRITE_GFX_SUB; }
uint16_t pillTile(bool, uint16_t a2) { return a2; }
void pillPicture(const uint16_t *f) {
    tonccpy((void *)(pillGfxMain() + PillBaseByte / 2), f, sizeof hud.frames[0]);
    tonccpy((void *)(pillGfxSub() + PillBaseByte / 2), f, sizeof hud.frames[0]);
}
uint16_t pillPaper(int x, int y) {   // the backdrop is 8 bits a dot, two to a read, colours in the palette
    const int at = y * 256 + x;
    const uint16_t two = (hud.swapped ? (const volatile uint16_t *)BG_GFX_SUB : (const volatile uint16_t *)BG_GFX)[at >> 1];
    return (hud.swapped ? BG_PALETTE_SUB : BG_PALETTE)[at & 1 ? two >> 8 : two & 255];
}
bool pillScreenBlack(void) { return screenBrightness == 0; }
#endif

// The material the pill sits on: the mean colour of the top screen's backdrop
// under the pill's rectangle (the menu samples its status bar for the same
// reason; the backdrop is static, so this runs at start and at a swap only).
uint16_t sampleMaterial(void) {
    int r = 0, g = 0, b = 0, n = 0;
    for (int y = HUD_LEVEL_Y; y < HUD_LEVEL_Y + HUD_LEVEL_H; ++y)
        for (int x = HUD_LEVEL_X; x < HUD_LEVEL_X + HUD_LEVEL_W; ++x, ++n) {
            const uint16_t c = pillPaper(x, y) & 0x7FFF;
            r += c & 31; g += (c >> 5) & 31; b += (c >> 10) & 31;
        }
    if (n <= 0) return 0;
    return (uint16_t)((r / n) | ((g / n) << 5) | ((b / n) << 10));
}

void refreshMaterial(void) {
    hud.material = sampleMaterial();
    hud.fill = hud.ink = hudInk(kDarkInk, hud.material);
#ifdef SETTINGS_HUD_PAGE
    pillColours(hud.material, hud.ink, hud.fill);   // as everywhere in Home
#endif
}

// The accent: the menu's own fallback when no profile colour exists
// (ThemeTextures::drawVolumeHud: `accent = ink`) - Settings has no profile
// palette, so the fill is the ink, exactly as the menu's fallback draws it.

void hidePill(void) {
    volatile uint16_t *const oam = pillOam(hud.swapped);
    const uint16_t hidden = HudPillPlace::Hidden;
    if (hud.oam[0] != hidden || hud.oam[1] != 0 || hud.oam[2] != 0) {
        oam[PillOamEntry * 4] = hud.oam[0] = hidden;
        oam[PillOamEntry * 4 + 1] = hud.oam[1] = 0;
        oam[PillOamEntry * 4 + 2] = hud.oam[2] = 0;
    }
    hud.shownPose = 0;
}

void putPill(const HudPillPlace::Oam &o) {
    volatile uint16_t *const oam = pillOam(hud.swapped);
    if (hud.oam[0] == o.a0 && hud.oam[1] == o.a1 && hud.oam[2] == o.a2) return;
    oam[PillOamEntry * 4] = hud.oam[0] = o.a0;
    oam[PillOamEntry * 4 + 1] = hud.oam[1] = o.a1;
    oam[PillOamEntry * 4 + 2] = pillTile(hud.swapped, hud.oam[2] = o.a2);
}

void setSpriteFlag(int engine, bool on) {   // the engine whose flag to move
#ifdef SETTINGS_HUD_PAGE
    (void)engine; (void)on;              // the page's pictures are sprites: the plane is always on
#else
    volatile uint32_t &cnt = engine ? REG_DISPCNT_SUB : REG_DISPCNT;
    if (on) cnt |= DISPLAY_SPR_ACTIVE; else cnt &= ~DISPLAY_SPR_ACTIVE;
#endif
}

// The level lane's frame as the next VBlank will place it (the menu's
// hudLayerNext(): the compose must have the next picture ready, so a press
// finds its picture already there). The copy is one compiled hudTick run.
bool nextLane(HudLaneFrame &out) {
    const int irq = enterCriticalSection();
    hud.predicted = hud.core;
    leaveCriticalSection(irq);
    out = hudTick(&hud.predicted, hud.core.lastTick + 1)->lane[HUD_LANE_LEVEL];
    return true;
}

// A press at an end bumps its pill toward the press: +1 at the top, -1 at the
// bottom (hudCore.h: a signed event whose level did not change). The menu's
// navInput.cpp endSign, line for line.
static int8_t endSign(int level, int top) { return int8_t(level == top ? 1 : level == 0 ? -1 : 0); }
// Events land at the VBlank, exactly as the menu's layer takes them (step 1 of
// hudLayerVBlank): the level is read at the VBlank, an IRQ report is already
// stored, and the core stamps them with the frame they arrive on - so the
// pill's first moved pixel is on the event frame (spec 4.4), the menu's timing.
void postEvents(void) {
    HudEvent e;
    // Volume: the level SystemDetails keeps from the ARM7's status word (the
    // same source the C21 lane reads). A change is a press; the first reading
    // seeds quietly.
    const int vol = sys().volumeStatus();
    bool volumeMoved = false;
    if (vol >= 0 && vol <= HUD_VOLUME_MAX && vol != hud.lastVolume) {
        const int press = hud.lastVolume < 0 ? 0 : (vol > hud.lastVolume ? 1 : -1);
        if (hud.lastVolume < 0) hudEvLevel(&e, HUD_EV_VOLUME, vol, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET;
        else hudEvLevel(&e, HUD_EV_VOLUME, vol, HUD_VOLUME_MAX, press);
        hudPost(&hud.core, &e, hud.frame);
        hud.lastVolume = vol;
        volumeMoved = true;
    }
    // Brightness: every report the ARM7's watch sends (SELECT + volume, the
    // console's shortcut, reaches the chip and the watch reports it). The
    // first report seeds quietly; later ones show the pill.
    const int pending = hud.pendingBrightness;
    bool brightnessMoved = false;
    if (pending > 0) {
        hud.pendingBrightness = 0;
        const int level = pending - 1;
        if (level <= HUD_BRIGHTNESS_MAX) {
            if (hud.lastBrightness < 0) {
                hudEvLevel(&e, HUD_EV_BRIGHTNESS, level, HUD_BRIGHTNESS_MAX, 0)->flags = HUD_EVF_QUIET;
            } else {
                const int press = level > hud.lastBrightness ? 1 : level < hud.lastBrightness ? -1 : 0;
                hudEvLevel(&e, HUD_EV_BRIGHTNESS, level, HUD_BRIGHTNESS_MAX, press);
            }
            hudPost(&hud.core, &e, hud.frame);
            hud.lastBrightness = level;
            brightnessMoved = true;
        }
    }
    // The end bump (owner decision D5; the Settings ARM7's copy of the menu's
    // wire, 490edfe84): the volume-button IRQ counted a press that moved
    // neither 0x40 nor 0x41 into the status word's VOLEND bits (settings/arm7/
    // source/main.c volumeEndService). Taken the way the menu's navInput.cpp
    // takes it: a fresh count is a press (the first reading seeds quietly),
    // SELECT still picks the pill (law L10), and navInput's endSign gives the
    // bump's direction - a signed event whose level did not change is hudCore's
    // 2 px bump toward the press. A level that moved this very frame is the
    // menu's single signed arbiter event: hudCore reads a sign only when the
    // level did NOT change, so posting nothing extra matches the menu frame
    // for frame.
    const int ends = sys().volumeEndPresses();
    const bool endPressed = hud.lastVolumeEnds >= 0 && ends != hud.lastVolumeEnds;
    hud.lastVolumeEnds = ends;
    if (endPressed && (REG_KEYINPUT & KEY_SELECT) == 0) {   // SELECT held: the sun pill
        if (hud.lastBrightness >= 0 && !brightnessMoved) {
            hudEvLevel(&e, HUD_EV_BRIGHTNESS, hud.lastBrightness, HUD_BRIGHTNESS_MAX,
                       endSign(hud.lastBrightness, HUD_BRIGHTNESS_MAX));
            hudPost(&hud.core, &e, hud.frame);
        }
    } else if (endPressed && hud.lastVolume >= 0 && !volumeMoved) {
        hudEvLevel(&e, HUD_EV_VOLUME, hud.lastVolume, HUD_VOLUME_MAX,
                   endSign(hud.lastVolume, HUD_VOLUME_MAX));
        hudPost(&hud.core, &e, hud.frame);
    }
}

}  // namespace

// The hook's door to the anonymous namespace's predictor.
bool settingsHudNextLane(HudLaneFrame &out) { return nextLane(out); }

void settingsHudInit(void) {
    hud.live = (uint8_t)(dsiFeatures() && !sys().i2cBricked());
    if (!hud.live) return;
    hud.frame = 0;
    hud.swapped = (uint8_t)lcdSwapped;
    hud.picture = 0;
    hud.anyShown = 0;
    hud.ready = -1;
    hud.nextFrame = 0;
    hud.pendPicture = 0;
    hud.pendingBrightness = 0;
    hud.lastVolumeEnds = -1;
    hud.lastVolume = -1;
    hud.lastBrightness = -1;
    hud.lastFill = -1; hud.lastRipple = -1; hud.lastDir = 0; hud.lastKind = -1; hud.lastMax = HUD_VOLUME_MAX;
    hud.lastMute = false;
    hud.shownPose = 0;
#ifndef SETTINGS_HUD_PAGE
    vramSetBankB(VRAM_B_MAIN_SPRITE);   // the pill's memory on the main engine
    vramSetBankD(VRAM_D_SUB_SPRITE);    // ...and on the sub engine (lcdSwap)
    REG_DISPCNT = (REG_DISPCNT & ~DISPLAY_SPRITE_ATTR_MASK) | (SpriteMapping_Bmp_1D_128 & 0xffffff0);
    REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~DISPLAY_SPRITE_ATTR_MASK) | (SpriteMapping_Bmp_1D_128 & 0xffffff0);
#endif
    hidePill();
    setSpriteFlag(0, false);
    setSpriteFlag(1, false);
    refreshMaterial();
    hudInit(&hud.core, hud.frame, HUD_OWNER_MENU, HUD_REPLY_NOTICE);
    // Seed quietly what is already true, so the first press glides from the
    // live level instead of arriving on it (the menu's own boot seed).
    HudEvent e;
    const int vol = sys().volumeStatus();
    if (vol >= 0 && vol <= HUD_VOLUME_MAX) {
        hudEvLevel(&e, HUD_EV_VOLUME, vol, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET;
        hudPost(&hud.core, &e, hud.frame);
        hud.lastVolume = vol;
    }
}

void settingsHudVBlank(void) {
    if (!hud.live) return;
    ++hud.frame;
    // Follow an lcdSwap(): the top screen moves to the other engine, whose
    // sprite bank already holds the same picture (publish writes both). Only
    // the OAM entry, the flag and the mapping move; the bytes stay.
    if ((uint8_t)lcdSwapped != hud.swapped) {
        setSpriteFlag(hud.swapped, false);
        hidePill();
        hud.swapped = (uint8_t)lcdSwapped;
        hud.anyShown = 0;
        refreshMaterial();
    }
    // 1. The events, on the frame they arrive (the menu's hudLayerVBlank step 1).
    postEvents();
    // The lid: the cut lands on the frame the fade reaches black (spec 4.6),
    // not on the key press. customSleep()'s fade owns screenBrightness.
    if (hud.core.lidShut && hud.core.dim < HUD_DIM_BLACK && pillScreenBlack()) {
        HudEvent e;
        hudPost(&hud.core, hudEvState(&e, HUD_EV_DIM, HUD_DIM_BLACK), hud.frame);
    }
    // 2. A composed picture, into both banks, before the tick that may show it.
    if (hud.ready >= 0) {
        const int f = hud.ready;
        pillPicture(hud.frames[f]);
        hud.ready = -1;
        hud.picture = 1;
    }
    const HudFrame *f = hudTick(&hud.core, hud.frame);
    if (f->quiet) return;
    const HudPillPlace::Oam o = HudPillPlace::pill(f->lane[HUD_LANE_LEVEL], hud.picture, PillBaseByte);
    putPill(o);
    hud.shownPose = (o.a0 & HudPillPlace::Hidden) ? 0 : f->lane[HUD_LANE_LEVEL].pose;
    const bool any = !(o.a0 & HudPillPlace::Hidden);
    if (any != (hud.anyShown != 0)) {
        hud.anyShown = (uint8_t)any;
        setSpriteFlag(hud.swapped, any);
    }
}

void settingsHudService(void) {
    if (!hud.live) return;
    // The events went in at the VBlank (postEvents); the loop only composes,
    // like the menu's drawVolumeHud: the picture the next VBlank shows - the
    // lane as it will stand then, or at rest the live level - same inputs,
    // same compose (hudPillArt.h), the app's own material for its colours.
    HudLaneFrame lane = {};
    const bool busy = hud.core.out.lane[HUD_LANE_LEVEL].pose > 0 ||
                      hud.core.out.lane[HUD_LANE_LEVEL].key != 0;   // the menu's hudLayerLaneBusy
    const bool live = busy && nextLane(lane) && lane.key != 0;
    const int kind = live ? int(lane.key) : HUD_LEVEL_VOLUME;
    const bool brightness = live && lane.key == HUD_LEVEL_BRIGHTNESS;
    // The menu's own numbers (ThemeTextures::drawVolumeHud): a brightness lane
    // is drawn on the VOLUME scale, fill * 31 / 4, and the track divides by 31.
    // Same inputs, same compose, same pixels as the menu's pill - nothing else.
    const int fillQ8 = live ? (brightness ? int(lane.fill) * HUD_VOLUME_MAX / HUD_BRIGHTNESS_MAX : int(lane.fill))
                            : hud.lastVolume >= 0 ? hud.lastVolume * 256 : 0;
    const bool mute = live ? int(lane.value) == 0 && lane.key == HUD_LEVEL_VOLUME
                           : hud.lastVolume == 0;
    const int ripple = live && lane.stepAge <= 10 ? lane.stepAge + 2 : 0;
    const int rippleDir = lane.stepDir < 0 ? -1 : 1;
    if (fillQ8 == hud.lastFill && ripple == hud.lastRipple && (!ripple || rippleDir == hud.lastDir) &&
        mute == hud.lastMute && kind == hud.lastKind) return;
    hud.lastFill = fillQ8; hud.lastRipple = ripple; hud.lastDir = rippleDir; hud.lastMute = mute;
    hud.lastKind = kind; hud.lastMax = HUD_VOLUME_MAX;
    const int write = hud.nextFrame;
    hudPill::compose(hud.frames[write], fillQ8, mute, kind, ripple, rippleDir,
                     hud.material, hud.ink | 0x8000, hud.fill | 0x8000, true, HUD_VOLUME_MAX);
    asm volatile("" ::: "memory");
    hud.ready = (int8_t)write;
    hud.nextFrame = (uint8_t)(write ^ 1);   // never the one still in flight
}

void settingsHudLidShut(void) {
    if (!hud.live) return;
    HudEvent e;
    const int irq = enterCriticalSection();
    hudPost(&hud.core, hudEvState(&e, HUD_EV_LID, 1), hud.core.lastTick);
    leaveCriticalSection(irq);
}

void settingsHudLidWake(void) {
    if (!hud.live) return;
    HudEvent e;
    const int irq = enterCriticalSection();
    hudPost(&hud.core, hudEvState(&e, HUD_EV_LID, 0), hud.core.lastTick);
    hudPost(&hud.core, hudEvState(&e, HUD_EV_DIM, 0), hud.core.lastTick);
    // Changes made with the lid shut are the hardware's own business: note the
    // levels now quietly, so nothing pops and the next press is any press.
    const int vol = sys().volumeStatus();
    if (vol >= 0 && vol <= HUD_VOLUME_MAX) {
        hudEvLevel(&e, HUD_EV_VOLUME, vol, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET;
        hudPost(&hud.core, &e, hud.core.lastTick);
        hud.lastVolume = vol;
    }
    // A report that arrived while the lid was shut is the level now, not an
    // event: take it quietly too, so it cannot pop as the page lights.
    const int pending = hud.pendingBrightness;
    if (pending > 0 && pending - 1 <= HUD_BRIGHTNESS_MAX) {
        hud.pendingBrightness = 0;
        hud.lastBrightness = pending - 1;
    }
    if (hud.lastBrightness >= 0) {
        hudEvLevel(&e, HUD_EV_BRIGHTNESS, hud.lastBrightness, HUD_BRIGHTNESS_MAX, 0)->flags = HUD_EVF_QUIET;
        hudPost(&hud.core, &e, hud.core.lastTick);
    }
    leaveCriticalSection(irq);
}

void settingsHudBrightnessReport(int level) {
    if (level < 0 || level > HUD_BRIGHTNESS_MAX) return;
    hud.pendingBrightness = level + 1;   // IRQ context: one store, the loop takes it
}

int settingsHudLive(void) { return hud.live; }
uint16_t settingsHudInk(void) { return hud.ink | 0x8000; }   // the host test draws with it too

// ---- host-test hooks (tools/host-tests/settings_hud_test.py) -----------------
// The lane the next VBlank will place, and the picture the banks hold with the
// exact inputs it was composed from: the test holds both against the menu's
// own layer and the menu's own compose. Harmless reads on the device.
HudLaneFrame settingsHudLane(void) { HudLaneFrame f = {}; settingsHudNextLane(f); return f; }
void settingsHudLastPicture(uint16_t *out, int *fill, bool *mute, int *kind, int *ripple, int *dir, int *max) {
    *fill = hud.lastFill; *mute = hud.lastMute; *kind = hud.lastKind;
    *ripple = hud.lastRipple; *dir = hud.lastDir; *max = hud.lastMax;
    if (!out) return;
    hudPill::compose(out, hud.lastFill, hud.lastMute, hud.lastKind, hud.lastRipple, hud.lastDir,
                     hud.material, hud.ink | 0x8000, hud.fill | 0x8000, true, hud.lastMax);
}
#ifdef SETTINGS_HUD_PAGE
#undef hud
#undef hudTick
#undef hudPost
#endif

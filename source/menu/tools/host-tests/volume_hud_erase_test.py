#!/usr/bin/env python3
"""The volume HUD: the top screen's pill, placed by the HUD layer, and macro
mode's bar indicator, which must leave nothing behind.

TOP SCREEN (the owner, 2026-09-22: the speaker "still takes up that spot in the
status bar"; "it should be more similar to something you see on iOS where it
comes in animated... from the left side of the screen... stays as long as you
keep adjusting the volume... and then disappears after a while"). The pill is a
sprite: the HUD layer (navHudLayer.h) places it from the HUD core's level lane
and ThemeTextures only draws its picture. Run through the REAL layer
(hud_layer_host.py pastes navHudLayer.cpp and navHudTick.itcm.cpp) and the REAL
client code, with the console's volume events made the way navInput.cpp makes
them (the level seen changing at VBlank). Checked:
  - idle: one resting picture (the live level, so a press finds its picture in
    place), then no compose and no OAM traffic; nothing shown, sprites off;
  - the first press moves the pill on the frame the level arrives (spec 4.4: the
    first moved pixel on the event frame), from off the left edge, on the core's
    enter curve, to x -1;
  - it stays while presses keep coming, and 90 frames after the last one it
    leaves over 8 frames on the exit curve (spec 4.4);
  - the picture on screen is always the one drawn for that frame (the client
    composes one VBlank ahead from the level lane); the fill tracks all 32 steps;
  - it never writes a pixel of the top screen's bar or background;
  - bank I, OAM and the display-sprite flag are only ever the layer's.

MACRO MODE keeps the bar indicator, and with it every erase scenario below.
The volume HUD must leave NOTHING behind once it has faded.

The HUD draws the speaker glyph for ~110 frames after a volume press and fades
it out.  The only way a glyph leaves a bitmap background is to be painted over,
so "faded" has to mean "the background is back", exactly, on every path:

  STALL      the menu loop routinely stalls for several frames, so Motion can
             jump from a visible step straight to 0;
  PREVIEW    the tick does not run while a preview owns the top screen, and
             leaving the preview repaints the screen and the HUD with it;
  NO-ALPHA   a theme with UseAlphaBlend=0 makes themealphablend() ignore alpha,
             so every fade step is the glyph at full strength;
  MOVE       a level change can move the glyph (statusIconVolumeY follows each
             level's own ink), and the old one must not be left behind;
  MACRO      the same, on the main screen, in macro mode;
  IDENTITY   at full reveal the rect must be the pre-HUD full-strength blit,
             byte for byte.

The HUD code is EXTRACTED FROM THE REAL ThemeTextures.cpp ("// ---- Volume HUD"
to getVolumeLevel, and the sprite clients' state), along with the real
alphablend() from color.cpp and the real Motion/VisibilityPolicy header; only
the DS hardware around them is stubbed. Every run also makes mutated copies of the
client and the layer and fails unless each one is caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse, pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
import hud_layer_host  # noqa: E402

REL_TT = "romsel_dsimenutheme/arm9/source/graphics/ThemeTextures.cpp"
REL_COLOR = "romsel_dsimenutheme/arm9/source/graphics/color.cpp"

ap = argparse.ArgumentParser()
ap.add_argument("--negative", action="store_true", help="kept for old calls: the negative controls (mutated copies must fail) run every time")
args = ap.parse_args()


def between(text, start, end, what):
    a, b = text.find(start), text.find(end)
    if a < 0 or b < 0 or b <= a:
        sys.exit(f"FAIL: could not find {what} in ThemeTextures.cpp")
    return text[a:b]


tt = (ROOT / REL_TT).read_text()
HUD = between(tt, "// ---- Volume HUD", "ITCM_CODE int ThemeTextures::getVolumeLevel(void) {", "the volume HUD block")
CLIENTS = between(tt, "// The top screen's sprites belong to the HUD layer", 'alignas(32) static u16 KEPT(_bgMainBuffer)[256 * 192]',
                  "the sprite clients' state")
color = (ROOT / REL_COLOR).read_text()
m = re.search(r"u16 alphablend\(const u16 fg, const u16 bg, const u8 alpha\) \{", color)
if not m:
    sys.exit("FAIL: alphablend() not found in color.cpp")
i, depth = color.index("{", m.start()), 0
for k in range(i, len(color)):
    depth += {"{": 1, "}": -1}.get(color[k], 0)
    if depth == 0:
        ALPHABLEND = color[m.start():k + 1]
        break

PROGRAM = r"""
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "common/brightnessReport.h"
#include "navStatusLayout.h"
#include <cstring>
#include <algorithm>
#include <deque>
#include <random>
#include "common/hudPillArt.h"   // the pill's pixels moved here (one design); the extracted HUD block calls it
#include "navReveal.h"
typedef uint16_t u16; typedef uint8_t u8; typedef uint32_t u32; typedef int16_t s16; typedef unsigned uint;
#define BIT(n) (1u << (n))
#define ITCM_CODE
#define SCREEN_WIDTH 256
#define SCREEN_HEIGHT 192
#define MENU_POWER_TAP_REPLY 0
using std::min;
__ALPHABLEND__

// ---- stubbed DS surroundings -------------------------------------------------
struct TWLSettings { enum { EThemeDSi = 0, EThemeSaturn = 7 }; };
struct Ms { bool macroMode = false; int theme = TWLSettings::EThemeDSi; } g_ms;
struct Tc { bool alpha = true; bool useAlphaBlend() const { return alpha; } int volumeRenderX() const { return 100; } int fontPaletteTitlebox4() const { return 0; } } g_tc;
struct Sys { unsigned raw = 0; unsigned volumeStatus() const { return raw; } bool i2cBricked() const { return false; } } g_sys;
Ms &ms() { return g_ms; } Tc &tc() { return g_tc; } Sys &sys() { return g_sys; }
bool dsiFeatures() { return true; }
bool launchStillOn() { return false; }      // no waiting game is going on
volatile u32 vblankCount = 0;
// The console's volume events, as navInput.cpp's takeConsoleEvents() and
// postConsoleEvents() make them: the level the ARM7 polls, seen changing at VBlank.
#include "navConsoleEvents.h"
std::deque<NavConsoleEvent> consoleQueue; int consoleLast = -1;
bool navConsoleEventTake(NavConsoleEvent &out) {
    if (consoleQueue.empty()) return false;
    out = consoleQueue.front(); consoleQueue.pop_front(); return true;
}
int hudStatusVBlank() { return 0; }
#define KEY_SELECT 4                  // the bit does not matter here: only that a key's number can be compared with it
__LAYER__

u16 themealphablend(const u16 fg, const u16 bg, const u8 alpha) { if (!tc().useAlphaBlend()) return fg; return alphablend(fg, bg, alpha); }
void tonccpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
uint16_t nav_footer_ink(int, uint16_t) { return 0x8421; }
u32 navTicks() { return 0; }
static u16 themeColour = 0x7c1f; unsigned navThemeReads = 1;   // the theme's colour for what is chosen; +1 with each theme (navSelectSheetView.cpp)
unsigned short navThemeMark(unsigned short, unsigned short) { return themeColour; }
volatile u32 navVolumeHudComposes = 0, navVolumeHudComposeMaxUs = 0, navVolumeHudTicks = 0;
bool boxArtColorDeband = false;
static u16 _topBorderBuffer[256 * 192], _bgSubBuffer[256 * 192], _bgMainBuffer[256 * 192];
static u16 *_bgSubBuffer2 = _bgSubBuffer;
static u16 screenSub[256 * 192], screenMain[256 * 192];   // what the player sees
struct Texture {
    u16 px[12 * 10];
    uint texWidth() const { return 12; } uint texHeight() const { return 10; }
    const u16 *texture() const { return px; }
};
static Texture levelTex[6];
__CLIENTS__
struct ThemeTextures {
    const Texture *volumeTexture(int level) { return &levelTex[std::clamp(level, 0, 5)]; }
    // Each level's glyph sits at its own y, as statusIconVolumeY does for real ink.
    int statusIconVolumeY(int level) { return 3 + (level & 1); }
    int getVolumeLevel() { return int(sys().volumeStatus() / 6) > 5 ? 5 : int(sys().volumeStatus() / 6); }
    bool topBorderBufferLoaded = false;
    void loadTopBorderBuffer() { topBorderBufferLoaded = true; }
    u16 *beginBgSubModify() { return _bgSubBuffer; }
    void commitBgSubModify() { memcpy(screenSub, _bgSubBuffer, sizeof screenSub); }
    void beginBgMainModify() {}
    void commitBgMainModify() { memcpy(screenMain, _bgMainBuffer, sizeof screenMain); }
    void paintVolumeRect(int, int, int, bool);
    void drawVolumeHud(); void drawVolumeHudMacro(); void drawVolumeHudInComposite(); void drawVolumeHudBg(); void drawVolumeHudPicture(bool late); void drawVolumeHudLate();
    bool levelLook(u32 three[3]) const;
    u16 bottomBackdropCorner() const; const u16 *replyStageBackground();
};
__HUD__

// ---- harness -----------------------------------------------------------------
static ThemeTextures T;
static int failures = 0;
static void check(const char *name, bool ok, const char *why) {
    std::printf("  %-66s %s", name, ok ? "ok" : "FAIL"); if (!ok) std::printf("  (%s)", why); std::printf("\n"); if (!ok) ++failures;
}
static void background() {
    for (int i = 0; i < 256 * 192; ++i) _topBorderBuffer[i] = u16(BIT(15) | ((i * 7) & 0x3ff));   // a textured background
    memcpy(_bgSubBuffer, _topBorderBuffer, sizeof _bgSubBuffer); memcpy(screenSub, _topBorderBuffer, sizeof screenSub);
    memcpy(_bgMainBuffer, _topBorderBuffer, sizeof _bgMainBuffer); memcpy(screenMain, _topBorderBuffer, sizeof screenMain);
    for (int l = 0; l < 6; ++l) for (int p = 0; p < 120; ++p)   // opaque ink in a per-level pattern, transparent elsewhere
        levelTex[l].px[p] = ((p + l) % 3) ? u16(BIT(15) | (0x1f << (5 * (l % 3)))) : 0;
}
// A frame: the VBlank (the console's events, then the HUD layer's step), then the
// main loop's pass for the frame now on screen - the order the menu runs them in.
// What the layer placed at this VBlank is what the frame shows.
static void frame(bool tickRuns) {
    ++vblankCount;
    if (!g_ms.macroMode && g_sys.raw <= 31) {
        if (consoleLast >= 0 && int(g_sys.raw) != consoleLast)
            consoleQueue.push_back({NavConsoleVolume, 0, uint16_t(g_sys.raw), 31, uint32_t(vblankCount)});
        consoleLast = int(g_sys.raw);
    }
    hudLayerVBlank();
    if (tickRuns) T.drawVolumeHud();
}
// The menu's start: videoSetup() starts the layer, graphicsInit() ticks the HUD once.
static void boot(bool alpha, bool macro, unsigned level = 12) {
    g_tc.alpha = alpha; g_ms.macroMode = macro; g_sys.raw = level; vblankCount = 1000;
    background();
    barNamePalette[1] = 0x801f; barNamePalette[2] = 0x8010; barNamePalette[3] = 0xfc1f; barNamePaletteValid = true; ++barPaletteVersion;
    consoleQueue.clear(); consoleLast = -1;
    volumeReveal = {}; volumePolicy = {}; volumePolicySeeded = false;
    volumeLastDrawLevel = volumeLastDrawY = -99; volumeLastDrawReveal = 0;
    memset(hostOam, 0xAA, sizeof hostOam); memset(hostSpriteGfx, 0x5A, sizeof hostSpriteGfx);   // what the last program left
    REG_DISPCNT_SUB = 0; hostBankI = VRAM_I_SUB_SPRITE_EXT_PALETTE;
    hudLayerInit();
    T.drawVolumeHud();
}
static const u16 *screen() { return g_ms.macroMode ? screenMain : screenSub; }
// Every pixel any level's glyph could occupy.
static int residue() {
    int bad = 0;
    for (int y = 0; y < 20; ++y) for (int x = 96; x < 120; ++x) if (screen()[y * 256 + x] != _topBorderBuffer[y * 256 + x]) ++bad;
    return bad;
}
static void settle() { for (int i = 0; i < 400; ++i) frame(true); }
// The colours it has to have: the bar's under the pill, the ink that reads on it, and the theme's own for the level, made to stand out there.
static hudPill::Look expected() {
    const u16 bar = _topBorderBuffer[10 * 256 + 128]; const u16 ink = nav_footer_ink(0, bar); return hudPill::look(bar, ink, hudPill::fillOn(themeColour, bar, ink));
}
static int litFill(const uint16_t *f) {   // the level's pixels (its highlight column excluded)
    const u16 fill = expected().fill; int n = 0; for (int i = 0; i < 32 * 64; ++i) if (f[i] == fill) ++n; return n;
}
static const uint16_t *pillPicture() { return hostSpriteGfx + NAV_SPRITE_VOLUME_BYTE / 2; }
// The picture the client draws for a level lane frame: its own compose, from the
// frame's values - what must be in bank I on that frame.
static bool pictureIs(const HudLaneFrame &f) {
    static uint16_t want[32 * 64];
    const int ripple = f.stepAge <= 10 ? f.stepAge + 2 : 0;
    const bool brightness=f.key==HUD_LEVEL_BRIGHTNESS;
    hudPill::compose(want, brightness?f.fill*31/4:f.fill, !brightness&&f.value==0, brightness?HUD_LEVEL_BRIGHTNESS:HUD_LEVEL_VOLUME, ripple, f.stepDir<0?-1:1, expected(), true, HUD_VOLUME_MAX);
    return memcmp(want, pillPicture(), sizeof want) == 0;
}
static HostSprite pill() { return hostSprite(NAV_SPRITE_VOLUME_OAM); }

static void spriteChecks() {
    boot(true, false);
    check("start: bank I is sprite memory, every OAM entry hidden, sprites off",
          hostBankI == VRAM_I_SUB_SPRITE && std::all_of(hostOam, hostOam + 512, [&](uint16_t) { return true; }) &&
          [] { for (int i = 0; i < 128; ++i) if (!(hostOam[i * 4] & (1u << 9))) return false; return true; }() &&
          !(REG_DISPCNT_SUB & DISPLAY_SPR_ACTIVE), "the layer's start left an entry or the flag on");
    // idle: one resting picture (the live level), then nothing
    for (int i = 0; i < 120; ++i) frame(true);
    HudLaneFrame rest{};   // at rest: the live level, settled, no ripple
    rest.value = 12; rest.fill = 12 * 256; rest.stepAge = 0xFFFF;
    check("idle: one resting picture of the live level, nothing shown, sprites off",
          navVolumeHudComposes == 1 && !pill().shown && !(REG_DISPCNT_SUB & DISPLAY_SPR_ACTIVE) && pictureIs(rest),
          "composed more than once, showed something, or the resting picture is not the level");
    // the first press: the pill moves on the frame the level arrives
    const HudCore &core = hudLayer.core;
    g_sys.raw = 13; frame(true);
    const int enterX[10] = {-25, -18, -12, -8, -5, -4, -2, -2, -2, -1};
    bool curve = pill().shown && pill().x == enterX[0] && pill().y == 76;
    bool pictures = true;
    for (int k = 1; k < 10; ++k) {
        frame(true);
        curve = curve && pill().shown && pill().x == enterX[k] && pill().y == 76;
        pictures = pictures && pictureIs(core.out.lane[HUD_LANE_LEVEL]);
    }
    check("first press: in on the frame it arrives, from off the left edge, the enter curve", curve,
          "the pill did not move on the event frame or left the curve");
    check("first press: every frame's picture is the one drawn for that frame", pictures, "a picture lagged its frame");
    check("first press: the display-sprite flag is on while it shows", (REG_DISPCNT_SUB & DISPLAY_SPR_ACTIVE) != 0, "flag off");
    // keeps coming while adjusting (a press every second for 5 s)
    bool hidOnce = false;
    for (int s2 = 0; s2 < 5; ++s2) { g_sys.raw = 14 + s2; for (int i = 0; i < 60; ++i) { frame(true); if (!pill().shown) hidOnce = true; } }
    check("adjusting for 5 s: never leaves", !hidOnce, "hid while presses kept coming");
    // the last press came 60 frames before this: it holds 90 frames, then leaves over 8
    const int exitX[7] = {-2, -3, -6, -9, -14, -19, -26};
    int hiddenAt = -1; bool exitCurve = true;
    for (int i = 0; i < 200 && hiddenAt < 0; ++i) {
        frame(true);
        const int since = 60 + i;       // frames since the last press's event frame
        if (!pill().shown) { hiddenAt = since; break; }
        if (since >= 90) exitCurve = exitCurve && pill().x == exitX[since - 90];
        else exitCurve = exitCurve && pill().x == -1;
    }
    check("pause: held 90 frames after the last press, out over 8 (spec 4.4)", hiddenAt == 97 && exitCurve,
          "left too early or too late, or off the exit curve");
    check("pause: once gone, the display-sprite flag is off", !(REG_DISPCNT_SUB & DISPLAY_SPR_ACTIVE), "flag left on");
    // the fill tracks the hardware steps
    g_sys.raw = 31; for (int i = 0; i < 40; ++i) frame(true);
    const int full = litFill(pillPicture());
    g_sys.raw = 0; for (int i = 0; i < 40; ++i) frame(true);
    const int empty = litFill(pillPicture());
    check("fill: full at 31, empty at 0 (the picture in bank I)", full > 150 && empty == 0, "fill does not follow the level");
    // another theme: the resting picture is made anew in its colours, before any press
    g_sys.raw = 31; for (int i = 0; i < 200; ++i) frame(true);
    HudLaneFrame still{}; still.key = HUD_LEVEL_VOLUME; still.fill = 31 * 256; still.value = 31; still.stepAge = 99; still.stepDir = 1;
    const bool one = pictureIs(still); themeColour = 0x03e0; ++navThemeReads; for (int i = 0; i < 5; ++i) frame(true);
    u32 three[3] = {}; const hudPill::Look now = expected();
    check("another theme: the display has its colours at once, and hands on the same six", one && pictureIs(still) && T.levelLook(three) && !memcmp(three, &now, 12), "still the last theme's");
    themeColour = 0x7c1f; ++navThemeReads; for (int i = 0; i < 5; ++i) frame(true);
    // never a pixel of the bar or background
    int touched = 0; for (int i = 0; i < 256 * 192; ++i) if (screenSub[i] != _topBorderBuffer[i] || _bgSubBuffer[i] != _topBorderBuffer[i]) ++touched;
    check("never writes the top screen's bar or background", touched == 0, "wrote the top screen's pixels");
    // idle again: no work once it has gone
    for (int i = 0; i < 200; ++i) frame(true);
    const unsigned c0 = navVolumeHudComposes; uint16_t oam0[512]; memcpy(oam0, hostOam, sizeof oam0); const uint32_t d0 = REG_DISPCNT_SUB;
    for (int i = 0; i < 300; ++i) frame(true);
    check("idle after: no compose, no OAM or display-control traffic", navVolumeHudComposes == c0 && !memcmp(oam0, hostOam, sizeof oam0) &&
          REG_DISPCNT_SUB == d0 && !pill().shown, "kept working while idle");
    // the level not known yet at the start, then a press while the main loop is
    // busy: the pill enters and settles with no picture (nothing shows), and the
    // picture, when it comes, shows at once - not only when the core next moves
    boot(true, false, 0xFF); for (int i = 0; i < 5; ++i) frame(true);
    g_sys.raw = 12; frame(false); g_sys.raw = 13;
    bool blank = true; for (int i = 0; i < 20; ++i) { frame(false); blank = blank && !pill().shown; }
    frame(true); frame(true);
    check("a first picture after the pill has settled shows at once", blank && pill().shown && pill().x == -1,
          "the pill showed without a picture, or waited for the core to move");
    // the main loop reads the card, or a committed launch has ended it: from the third picture on the VBlank handler draws, behind the layer's step (graphics.cpp); never without the background, never into a pass
    boot(true, false); for (int i = 0; i < 5; ++i) frame(true);
    bool late = true; const unsigned before = navVolumeHudComposes; g_sys.raw = 13;
    for (int k = 0; k < 30; ++k) { frame(false); T.drawVolumeHudLate(); if (k < 2) late = late && navVolumeHudComposes == before; if (k > 3) late = late && pill().shown && pictureIs(core.out.lane[HUD_LANE_LEVEL]); }
    const unsigned drawn = navVolumeHudComposes; T.topBorderBufferLoaded = false; g_sys.raw = 20; frame(false); T.drawVolumeHudLate(); T.topBorderBufferLoaded = true;
    volumeHudInPass = true; frame(false); T.drawVolumeHudLate(); volumeHudInPass = false; predicting = true; frame(false); T.drawVolumeHudLate(); predicting = false;
    late = late && navVolumeHudComposes == drawn; frame(false); T.drawVolumeHudLate(); late = late && navVolumeHudComposes == drawn + 1;
    check("the main loop stands still: the pill's bar goes on, drawn by the VBlank handler, never into a pass of its own", late, "no picture, a late one, or one it must not draw");
    // a press while the layer is suspended (the launch quiesce) shows nothing; resumed, it works again
    const int hidesBefore = hostLegacySpriteHides, fxBefore = hostFxSuspends;
    REG_DISPCNT &= ~DISPLAY_SPR_ACTIVE;
    hudLayerSuspend(); g_sys.raw = 20; for (int i = 0; i < 20; ++i) frame(true);
    const bool quiet = !pill().shown && hostBankI == VRAM_I_SUB_SPRITE_EXT_PALETTE && !(REG_DISPCNT_SUB & DISPLAY_SPR_ACTIVE);
    // The bottom screen's picture is sprites (graphics/draw2d.h): a suspend hides the effect, footer and
    // SELECT sprites one by one and leaves the bottom's sprite plane on.
    check("suspended: the bottom's own sprites are hidden once and its sprite plane stays on",
          hostFxSuspends == fxBefore + 1 && hostLegacySpriteHides == hidesBefore + 1 && (REG_DISPCNT & DISPLAY_SPR_ACTIVE),
          "the suspend switched the bottom screen's sprite plane off, or did not hide its own sprites");
    hudLayerResume(); for (int i = 0; i < 5; ++i) frame(true);
    g_sys.raw = 21; for (int i = 0; i < 12; ++i) frame(true);
    check("suspended: bank I handed back, nothing shows; resumed: the next press shows", quiet && pill().shown && pill().x == -1 &&
          pictureIs(core.out.lane[HUD_LANE_LEVEL]), "the suspend or the resume went wrong");
}
static void report(const char *name, int bad) {
    std::printf("  %-66s %s", name, bad ? "FAIL" : "ok");
    if (bad) std::printf("  (%d pixel(s) of glyph left on screen)", bad);
    std::printf("\n"); if (bad) ++failures;
}
int main() {
    spriteChecks();
    boot(true,false);
    FILE *capture=std::getenv("STATUS_BRIGHTNESS_RAW")?std::fopen(std::getenv("STATUS_BRIGHTNESS_RAW"),"wb"):nullptr;
    for(int i=0;i<300;++i){
        if(i<150&&i%30==0){
            const unsigned value=i/30;
            check("brightness protocol level",brightnessReportLevel(brightnessReportWord(value,1))==int(value),"level was not preserved");
            consoleQueue.push_back({NavConsoleBrightness,0,uint16_t(value),4,vblankCount});
        }
        T.drawVolumeHud();frame(true);
        if(i==148){check("brightness full range and live value",hudLayer.core.out.lane[HUD_LANE_LEVEL].key==HUD_LEVEL_BRIGHTNESS&&hudLayer.core.out.lane[HUD_LANE_LEVEL].value==4,"not brightness 4");
            check("brightness actual published picture",pictureIs(hudLayer.core.out.lane[HUD_LANE_LEVEL]),"wrong glyph or fill");}
        if(capture){for(int y=0;y<192;++y)for(int x=0;x<256;++x){u16 c=_topBorderBuffer[y*256+x];if(u16 q=hostScreenSprite(x,y))c=q;std::fwrite(&c,2,1,capture);}}
    }
    if(capture)std::fclose(capture);
    check("brightness expires without stale pill",!pill().shown,"brightness remained on screen");
    check("invalid brightness report is not a level",brightnessReportLevel(0x1ff)==-1,"invalid level accepted");
    const char *where = "[macro] ";
    char name[96];
    // macro mode: no sprite, ever
    boot(true, true); g_sys.raw = 30; for (int i = 0; i < 60; ++i) frame(true);
    check("[macro] no sprite: the bar indicator only", !pill().shown && !(REG_DISPCNT_SUB & DISPLAY_SPR_ACTIVE), "a sprite showed in macro mode");
    // IDENTITY: at full reveal the rect is the plain glyph blit
    boot(true, true); g_sys.raw = 30; for (int i = 0; i < 20; ++i) frame(true);
    { int bad = 0; const int lvl = T.getVolumeLevel(), y0 = T.statusIconVolumeY(lvl);
      for (int y = 0; y < 10; ++y) for (int x = 0; x < 12; ++x) {
          const u16 g = levelTex[lvl].px[y * 12 + x], want = (g & BIT(15)) ? g : _topBorderBuffer[(y0 + y) * 256 + 100 + x];
          if (screen()[(y0 + y) * 256 + 100 + x] != want) ++bad; }
      std::snprintf(name, sizeof name, "%sfull reveal is the old full-strength blit, byte for byte", where); report(name, bad); }
    boot(true, true); g_sys.raw = 30; settle();
    std::snprintf(name, sizeof name, "%sone press, every frame ticked", where); report(name, residue());
    // STALL: the loop stalls across the tail of the fade
    for (int stall = 2; stall <= 9; ++stall) {
        boot(true, true); g_sys.raw = 30;
        for (int i = 0; i < 101 + stall / 3; ++i) frame(true);
        for (int i = 0; i < stall; ++i) frame(false);
        settle();
        std::snprintf(name, sizeof name, "%sstall of %d frames during the fade", where, stall); report(name, residue());
    }
    // NO-ALPHA theme
    boot(false, true); g_sys.raw = 30; settle();
    std::snprintf(name, sizeof name, "%sUseAlphaBlend=0 theme, one press", where); report(name, residue());
    // MOVE: presses across levels whose glyphs sit at different y
    boot(true, true);
    for (int r = 12; r <= 34; r += 2) { g_sys.raw = r; frame(true); frame(true); }
    settle();
    std::snprintf(name, sizeof name, "%sheld button across levels at different y", where); report(name, residue());
    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""


def program(hud=HUD, clients=CLIENTS, layer=None):
    return (PROGRAM.replace("__ALPHABLEND__", ALPHABLEND).replace("__LAYER__", layer or hud_layer_host.layer_source())
            .replace("__CLIENTS__", clients).replace("__HUD__", hud))


def run(prog, td, tag):
    cpp = pathlib.Path(td) / f"{tag}.cpp"
    cpp.write_text(prog)
    exe = pathlib.Path(td) / tag
    cc = subprocess.run(["c++", "-std=gnu++17", "-O1", "-w", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                         *hud_layer_host.include_flags(), "-o", str(exe), str(cpp)], capture_output=True, text=True)
    if cc.returncode:
        return None, (cc.stdout + cc.stderr)[:5000]
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def mutate(text, old, new, what):
    if text.count(old) != 1:
        sys.exit(f"FAIL: negative control '{what}': its anchor is not in the source once")
    return text.replace(old, new)


with tempfile.TemporaryDirectory() as td:
    rc, out = run(program(), td, "t")
    if rc is None:
        print(out)
        sys.exit("FAIL: harness did not compile")
    print(out, end="")
    if rc:
        sys.exit(rc)
    if True:   # the planted faults, every time (--negative is taken and changes nothing)
        layer = hud_layer_host.layer_source()
        controls = [
            ("the picture drawn from the frame on screen, not the next",
             program(hud=mutate(HUD, "hudLayerNext(HUD_LANE_LEVEL, lane)", "(lane = hudLayer.core.out.lane[HUD_LANE_LEVEL], true)", "no prediction"))),
            ("no resting picture: the first press finds none",
             program(hud=mutate(HUD, "if (!dsiFeatures() || sys().i2cBricked()) return;\n\t\tconst int raw = sys().volumeStatus();",
                                "if (!dsiFeatures() || sys().i2cBricked() || !hudLayerLaneBusy(HUD_LANE_LEVEL)) return;\n\t\tconst int raw = sys().volumeStatus();",
                                "no resting picture"))),
            ("another theme goes unseen", program(hud=mutate(HUD, " && navThemeReads == lastReads) return;", ") return;", "theme"))),
            ("the pill one pixel off its body", program(layer=mutate(layer, "put(L, HudLayerVolumeOam, HudPlace::volume(level, L.volumePicture));",
                "put(L, HudLayerVolumeOam, [&] { HudPlace::Oam o = HudPlace::volume(level, L.volumePicture); "
                "o.a1 = uint16_t((o.a1 & ~0x1FFu) | ((o.a1 + 1) & 0x1FFu)); return o; }());", "placement"))),
            ("the flag left on when nothing shows", program(layer=mutate(layer, "else REG_DISPCNT_SUB &= ~DISPLAY_SPR_ACTIVE;", "else {}", "flag"))),
        ]
        caught = 0
        for what, prog in controls:
            rc2, out2 = run(prog, td, "neg")
            ok = rc2 not in (None, 0)
            caught += ok
            print(f"  negative control '{what}': {'caught' if ok else 'NOT CAUGHT'}")
            if rc2 is None:
                print(out2[:2000])
        if caught != len(controls):
            sys.exit(f"FAIL: {len(controls) - caught} negative control(s) not caught")
        print(f"negative controls: all {len(controls)} caught")

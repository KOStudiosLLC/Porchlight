#!/usr/bin/env python3
"""The Settings app's level pill, frame by frame against the CANDIDATE menu's.

DECISIONS row 118: pills behave identically everywhere. This test proves it for
Settings (HUD-SYSTEM-SPEC.md plan step 11) by running BOTH programs host-side
and comparing, frame by frame, from the SAME events:

  - the REAL menu HUD layer (hud_layer_host.py pastes navHudLayer.cpp and
    navHudTick.itcm.cpp whole behind a recorder of the top screen's hardware),
    with volume AND brightness events made the way navInput.cpp makes them -
    the candidate's layer takes brightness itself (its pill shows the sun);
  - the REAL Settings adapter (settingsHud.cpp pasted whole behind a recorder
    of the main engine's hardware: OAM, both sprite banks, DISPCNT, the MODE_5
    backdrop);
  - the menu's own compose for the pixels: one pill, one art (hudPillArt.h),
    the candidate's sun glyph included.

Checked:
  T0   source guard: hudPillArt.h carries the candidate's sun rows verbatim
       (ThemeTextures.cpp at cand 6f191d2cb) and the menu's composeVolumeHud
       delegates to hudPill::compose - one pill, not two designs;
  T1   volume: Settings' OAM words (a0/a1/a2) equal the menu's every frame -
       enter, hold, exit;
  T1b  volume bump at BOTH ends, from the REAL wire: the VOLEND count in the
       status word steps (the Settings ARM7's volumeEndService), a press at 31
       bumps 2 px up and back, a press at 0 bumps 2 px down and back, Settings'
       OAM equal every frame - the pill, the level and the sign are the
       adapter's own, derived from the count and SELECT, not injected;
  N1   negative control: no count, no bump - SELECT alone at level 31 moves
       nothing on either side;
  T2   brightness: Settings' OAM equal the menu's every frame up 2->4 and down
       4->0; the bump at 4 and at 0 likewise; the picture is composed with the
       brightness kind on the volume scale (the menu's fill*31/4, divisor 31);
  T3   pixels: the picture in Settings' sprite bank is the menu's own compose
       pixel by pixel - volume mid-enter and at rest, brightness mid-enter;
       the brightness art is the candidate's: 0 leaves the trough, 4 fills the
       track to its top row, the sun's rays are ink where the candidate draws
       them and the old lane-only glyph's pixels are NOT;
  T4   lid: shut hides the pill on the frame the fade reaches black, events
       while shut show nothing, nothing stale returns after wake, and the next
       press shows like any press;
  T5   negative controls: an adapter that posts events one frame late and one
       that composes brightness WITHOUT the menu's fill*31/4 scaling MUST be
       caught.

And the whole of it once more for Settings as a page over a held game
(homeGuest/homeSettings.cpp): the same adapter with the page's own hooks, which
also gives back every byte it borrowed and follows the screen swap.

  settings_hud_test.py [--no-controls]
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse, pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import hud_layer_host  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("--no-controls", action="store_true")
args = ap.parse_args()

REL_SH = "settings/arm9/source/settingsHud.cpp"
REL_INC = "universal/include/settings/settingsHud.inc"
REL_PAGE = "romsel_dsimenutheme/arm9/source/homeGuest/homeSettings.cpp"
SETTINGS_INCLUDES = {"<nds.h>", '"settingsHud.h"', '"common/systemdetails.h"',
                     '"common/tonccpy.h"', '"myDSiMode.h"'}

def settings_source():
    kept = []
    for line in (ROOT / REL_SH).read_text().splitlines():
        m = re.match(r"\s*#include\s+(\S+)", line)
        if m and m.group(1) in SETTINGS_INCLUDES:
            continue
        if m and m.group(1) == '"settings/settingsHud.inc"':
            line = (ROOT / REL_INC).read_text()
        kept.append(line)
    return "\n".join(kept)

# Settings as a page: its hooks and its state's owner, cut from the page itself.
PAGE_HW = r'''
// ---- settings_hud_test.py: the page's hardware, both sprite engines ---------
uint16_t hostOamLow[128 * 4], hostGfxLow[8192];
#undef OAM
#undef OAM_SUB
#undef SPRITE_GFX
#undef SPRITE_GFX_SUB
#define OAM hostOamLow
#define OAM_SUB hostOamMain
#define SPRITE_GFX hostGfxLow
#define SPRITE_GFX_SUB hostGfxMain
struct HomeGuestStatus { uint32_t valid; uint8_t brightness; };
enum { HGA_STATUS_PM = 1 };
static HomeGuestStatus hostStatus{};
static bool hgStatusRead(HomeGuestStatus *s) { *s = hostStatus; return true; }
static bool black() { return screenBrightness == 0; }
static void swiWaitForVBlank() {}
struct Over { void (*blank)(); void (*lid)(bool); };
static const Over *volatile over;
struct HostPaper { uint8_t art[256 * 192]; uint16_t palette[256]; };
struct HostVisit { HostPaper paper[2]; };
static HostVisit hostVisit, *visit = &hostVisit;
'''
def page_source():
    page = (ROOT / REL_PAGE).read_text()
    a = page.index("static volatile u16 *pillOam(")
    body = page[a:page.index('#include "settings/settingsControls.inc"', a)]
    inc = '#include "settings/settingsHud.inc"'
    if body.count(inc) != 1:
        raise SystemExit("FAIL: the page does not take the shared adapter")
    return ('#include "common/hudCore.h"\n#include "common/hudPillArt.h"\n#include "common/hudPillPlace.h"\n'
            + PAGE_HW + body.replace(inc, (ROOT / REL_INC).read_text()) + "static Level *level;\n")

# ---- T0: the ONE pill, with the candidate's pixels ---------------------------
# The candidate's sun (ThemeTextures.cpp at 6f191d2cb, the status bar lane's
# 91c5b8291): the brightness pill's approved pixels.
SUN_ROWS = ["......#......", "...#.....#...", ".....###.....", "..#.#####.#..",
            "....#####....", ".....###.....", "...#.....#...", "......#......"]

def source_guard():
    art = (ROOT / "universal/include/common/hudPillArt.h").read_text()
    ok = all(row in art for row in SUN_ROWS)
    if not ok:
        print("FAIL: hudPillArt.h does not carry the candidate's sun rows verbatim")
        return False
    if "kBrightIcon" in art:
        print("FAIL: the lane's separate 13x8 brightness glyph is still in hudPillArt.h")
        return False
    tt = (ROOT / "romsel_dsimenutheme/arm9/source/graphics/ThemeTextures.cpp").read_text()
    if "hudPill::compose(" not in tt:
        print("FAIL: the menu's composeVolumeHud no longer delegates to hudPill::compose")
        return False
    if re.search(r"void composeVolumeHud[^;]*\{\s*\n\s*memset", tt):
        print("FAIL: a second composeVolumeHud body is back in the menu")
        return False
    print("  T0 one pill: candidate sun pixels in the shared art, menu delegates  ok")
    return True

PRE = r'''
// ---- settings_hud_test.py: shared surroundings, before the menu layer -------
#define KEY_SELECT 0x4000
#define HUD_LAYER_HOST_HAS_CRITICAL
#define HUD_LAYER_HOST_HAS_MAIN_DISPCNT
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <deque>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
inline int enterCriticalSection() { return 1; }
inline void leaveCriticalSection(int) {}
struct Ms { bool macroMode = false; } g_ms;
struct Sys { unsigned raw = 12; unsigned volumeStatus() const { return raw; }
             unsigned ends = 0; int volumeEndPresses() const { return int(ends); }
             bool i2cBricked() const { return false; } } g_sys;
Ms &ms() { return g_ms; } Sys &sys() { return g_sys; }
bool dsiFeatures() { return true; }
volatile u32 vblankCount = 0;
uint16_t nav_footer_ink(int, uint16_t) { return 0x8421; }   // the volume test's stub
bool launchStillOn() { return false; }      // no waiting game is going on
// What the menu has made its own display of (ThemeTextures::levelLook): on Home's page the pill is of the same (settingsHud.inc pillColours); none here, so both have the paper's.
struct Tex { bool levelLook(u32 *) const { return false; } }; inline Tex &tex() { static Tex t; return t; }
'''

# Settings' side of the hardware: the main engine (banks B and D, MODE_5 top).
SET_HW = r'''
// ---- settings_hud_test.py: the Settings app's hardware, recorded -------------
uint32_t REG_DISPCNT = 0;
uint16_t hostOamMain[128 * 4];
uint16_t hostGfxMain[8192], hostGfxSubBank[8192];
uint16_t hostBgGfx[256 * 192 / 2], hostBgGfxSub[256 * 192 / 2], hostPal[256], hostPalSub[256];   // the backdrop: 8 bits a dot, as graphics.cpp sets it
int hostBankB = 0, hostBankD = 0;
#define OAM hostOamMain
#define SPRITE_GFX hostGfxMain
#define BG_GFX hostBgGfx
#define BG_GFX_SUB hostBgGfxSub
#define BG_PALETTE hostPal
#define BG_PALETTE_SUB hostPalSub
enum { VRAM_B_MAIN_SPRITE = 4, VRAM_D_SUB_SPRITE = 5 };
inline void vramSetBankB(int b) { hostBankB = b; }
inline void vramSetBankD(int b) { hostBankD = b; }
bool lcdSwapped = false;
int screenBrightness = 31;
// The keys, as on the device: REG_KEYINPUT reads low for a held key. Only
// SELECT matters here (the end-press pill pick, law L10); the value is the
// libnds bit.
volatile uint32_t REG_KEYINPUT = 0x1FFFF;   // every key released
void tonccpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
'''

MENU_CLIENT = r'''
// The menu side's pill client: the CANDIDATE drawVolumeHud()'s inputs (the
// brightness lane included), the same compose call (defined below, after the
// settings source brings in hudPillArt.h).
void composeVolumeHud(uint16_t *f, int fillQ8, bool mute, int ripple, int dir, uint16_t bg, uint16_t ink, uint16_t accent, bool brightness);
alignas(32) static uint16_t menuFrames[2][32 * 64]; static volatile int menuReady = -1; static int menuWrite = 0;
uint16_t settingsHudInk(void);   // the real adapter's ink (defined with the settings source)
static const uint16_t kBg = 0x7b7b;
// drawVolumeHud's recompose-dedup state, as globals so boot() can reset them
// (a stale state would leave the next run's first picture uncomposed).
static int mlf = -1, mlr = -1, mld = 0; static bool mlm = false, mlb = false;
int hudStatusVBlank() { return 0; }
bool hudVolumeVBlank() { const int f = menuReady; if (f < 0) return false;
    memcpy(SPRITE_GFX_SUB + NAV_SPRITE_VOLUME_BYTE / 2, menuFrames[f], sizeof menuFrames[0]);
    menuReady = -1; return true; }
void menuCompose() {   // ThemeTextures::drawVolumeHud()'s live branch, whole
    HudLaneFrame lane = {};
    const bool live = hudLayerLaneBusy(HUD_LANE_LEVEL) && hudLayerNext(HUD_LANE_LEVEL, lane) &&
                      (lane.key == HUD_LEVEL_VOLUME || lane.key == HUD_LEVEL_BRIGHTNESS);
    const bool brightness = live && lane.key == HUD_LEVEL_BRIGHTNESS;
    const int fillQ8 = live ? (brightness ? int(lane.fill) * 31 / 4 : int(lane.fill)) : int(g_sys.raw) * 256;
    const bool mute = !brightness && (live ? int(lane.value) : int(g_sys.raw)) == 0;
    const int ripple = live && lane.stepAge <= 10 ? lane.stepAge + 2 : 0;
    const int dir = lane.stepDir < 0 ? -1 : 1;
    if (fillQ8 == mlf && ripple == mlr && (!ripple || dir == mld) && mute == mlm && brightness == mlb) return;
    mlf = fillQ8; mlr = ripple; mld = dir; mlm = mute; mlb = brightness;
    composeVolumeHud(menuFrames[menuWrite], fillQ8, mute, ripple, dir, kBg, settingsHudInk(), settingsHudInk(), brightness);
    menuReady = menuWrite; menuWrite ^= 1; hudLayerPending(HudPendVolume);
}
'''

TESTMAIN = r'''
// ---- the test program --------------------------------------------------------
// The menu's own composeVolumeHud (ThemeTextures.cpp's delegation): the shared
// art, the theme's alpha rule. Settings always blends; the test theme blends too.
void composeVolumeHud(uint16_t *f, int fillQ8, bool mute, int ripple, int dir, uint16_t bg, uint16_t ink, uint16_t accent, bool brightness) {
    hudPill::compose(f, fillQ8, mute, brightness ? HUD_LEVEL_BRIGHTNESS : HUD_LEVEL_VOLUME,
                     ripple, dir, bg, ink, accent, true, HUD_VOLUME_MAX);
}
static int failures = 0;
static void check(const char *name, bool ok, const char *why) {
    std::printf("  %-64s %s", name, ok ? "ok" : "FAIL"); if (!ok) std::printf("  (%s)", why); std::printf("\n"); if (!ok) ++failures;
}
std::deque<NavConsoleEvent> consoleQueue; static int consoleLast = -1;
bool navConsoleEventTake(NavConsoleEvent &out) {
    if (consoleQueue.empty()) return false; out = consoleQueue.front(); consoleQueue.pop_front(); return true;
}
// One shared frame: the level source, both VBlanks (the menu's takes the queue
// and ticks; Settings' posts and ticks), the menu's compose, Settings' compose.
// qBright: a brightness report this frame (the menu's console event carries a
// sign at an end of the scale only, navInput's endSign; hud_level_event reads
// it when the level did not change, or when it got to that end).
static int qBright = -1;
// pendPress: the menu's end-press (navInput's endSign row). The menu side
// takes it as the signed console event navInput posts; Settings takes the
// REAL wire instead: endPress() bumps the VOLEND count in the status word
// (g_sys.ends, the ARM7's volumeEndService) and holds/releases SELECT, and
// the adapter derives the pill, the level and the sign itself - which is
// exactly what the parity comparison then proves.
static int pendPressKind = 0, pendPressLevel = 0, pendPressMax = 0, pendPressSign = 0;
static void frame() {
    ++vblankCount;
    if (int(g_sys.raw) != consoleLast) {
        consoleQueue.push_back({NavConsoleVolume, 0, uint16_t(g_sys.raw), 31, uint32_t(vblankCount)});
        consoleLast = int(g_sys.raw);
    }
    if (qBright >= 0) {
        consoleQueue.push_back({NavConsoleBrightness, int8_t(qBright == 4 ? 1 : qBright == 0 ? -1 : 0), uint16_t(qBright), 4, uint32_t(vblankCount)});
        settingsHudBrightnessReport(qBright);
        qBright = -1;
    }
    if (pendPressKind) {
        consoleQueue.push_back({uint8_t(pendPressKind), int8_t(pendPressSign), uint16_t(pendPressLevel),
                                uint16_t(pendPressMax), uint32_t(vblankCount)});
        pendPressKind = 0;
    }
    hudLayerVBlank();
    settingsHudVBlank();
    menuCompose();
    settingsHudService();
}
static void reportBrightness(int level) { qBright = level; }
static void seedBrightness(int level) {   // quiet on both sides: the seed shows nothing
    HudEvent se;
    hudEvLevel(&se, HUD_EV_BRIGHTNESS, level, 4, 0)->flags = HUD_EVF_QUIET;
    hudLayerPost(se);
    settingsHudBrightnessReport(level);
}
// The end-press, driven as the hardware drives it: the power chip's volume-
// button IRQ fires, the ARM7 finds neither 0x40 nor 0x41 moved, the count in
// the status word's VOLEND bits steps (mod 16) and the ARM9's SystemDetails
// shows it. SELECT is held for the brightness pill, released for volume - the
// way the console's own shortcut is pressed. The menu side still takes the
// signed console event navInput would post (its arbiter is not in this host
// program); Settings must derive the same pill, level and sign from the wire.
static void endPress(int kind, int level, int max, int sign) {
    pendPressKind = kind; pendPressLevel = level; pendPressMax = max; pendPressSign = sign;
    g_sys.ends = (g_sys.ends + 1u) & 0xFu;
    if (kind == HUD_EV_BRIGHTNESS) REG_KEYINPUT &= ~uint32_t(KEY_SELECT);   // held: reads low
    else REG_KEYINPUT |= uint32_t(KEY_SELECT);                              // released
}
struct W { uint16_t a0, a1, a2; };
static W menuW() { return {hostOam[4 * 4], hostOam[4 * 4 + 1], hostOam[4 * 4 + 2]}; }
static W setW()  { return {hostOamMain[0], hostOamMain[1], hostOamMain[2]}; }
static void boot() {
    g_sys.raw = 12; g_sys.ends = 0; REG_KEYINPUT = 0x1FFFF;   // every key released
    lcdSwapped = false; screenBrightness = 31;
    for (int i = 0; i < 256 * 192 / 2; ++i) hostBgGfx[i] = 0x2221;
    hostPal[0x21] = hostPal[0x22] = 0x7b7b;   // the numbers themselves would be a dark red
    memset(hostOam, 0xAA, sizeof hostOam); memset(hostOamMain, 0xAA, sizeof hostOamMain);
    memset(hostGfxMain, 0x5A, sizeof hostGfxMain); memset(hostGfxSubBank, 0x5A, sizeof hostGfxSubBank);
    REG_DISPCNT = REG_DISPCNT_SUB = 0; consoleQueue.clear(); consoleLast = -1;
    qBright = -1; pendPressKind = 0;
    menuReady = -1; menuWrite = 0; mlf = -1; mlr = -1; mld = 0; mlm = false; mlb = false;
    hudLayerInit(); settingsHudInit();
    {   // what drawVolumeHud() does on its first tick: the quiet seed of the live level
        HudEvent se;
        hudEvLevel(&se, HUD_EV_VOLUME, int(g_sys.raw), HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET;
        hudLayerPost(se);
    }
    menuCompose();   // the first resting picture, like graphicsInit's first tick
    for (int i = 0; i < 4; ++i) frame();
}
// Settings' OAM equals the menu's every frame of fn's run; returns false with
// the first differing frame printed.
static bool parity(const char *tag, int frames) {
    int shown = 0;
    for (int f = 0; f < frames; ++f) {
        frame();
        const W m = menuW(), s = setW();
        if (m.a0 != s.a0 || m.a1 != s.a1 || m.a2 != s.a2) {
            if (shown++ < 5) std::fprintf(stderr, "  %s f=%d menu {%04x,%04x,%04x} settings {%04x,%04x,%04x}\n",
                                          tag, f, m.a0, m.a1, m.a2, s.a0, s.a1, s.a2);
            return false;
        }
    }
    return true;
}
// The bump: y deviations from the resting y across the run: both pills' OAM
// equal every frame, the deviation reaches exactly `want` px (2 toward the
// press), never the other way, and the lane's rest y returns.
static bool bumpRun(const char *tag, int wantPx) {
    const int restY = menuW().a0 & 0xFF;
    int minDev = 0, maxDev = 0; bool everMoved = false;
    for (int f = 0; f < 20; ++f) {
        frame();
        const W m = menuW(), s = setW();
        if (m.a0 != s.a0 || m.a1 != s.a1 || m.a2 != s.a2) {
            std::fprintf(stderr, "  %s f=%d menu {%04x,%04x,%04x} settings {%04x,%04x,%04x}\n",
                         tag, f, m.a0, m.a1, m.a2, s.a0, s.a1, s.a2);
            return false;
        }
        const int dev = int(m.a0 & 0xFF) - restY;
        if (dev != 0) everMoved = true;
        if (dev < minDev) minDev = dev;
        if (dev > maxDev) maxDev = dev;
    }
    if (wantPx < 0) return everMoved && minDev == wantPx && maxDev == 0 && int(menuW().a0 & 0xFF) == restY;
    return everMoved && maxDev == wantPx && minDev == 0 && int(menuW().a0 & 0xFF) == restY;
}
int main() {
    // ---- T1: volume, frame by frame against the menu's own layer ----
    boot();
    for (int k = 0; k < 6; ++k) { g_sys.raw = unsigned(10 + k); frame(); }
    {   // hold, exit, and a re-entry mid-run (a press after a leave reverses it)
        bool t1 = true; int shown = 0;
        for (int f = 0; f < 260; ++f) {
            if (f == 30) g_sys.raw = 16;
            if (f == 150) g_sys.raw = 21;
            frame();
            const W m = menuW(), s = setW();
            if (m.a0 != s.a0 || m.a1 != s.a1 || m.a2 != s.a2) {
                t1 = false;
                if (shown++ < 5) std::fprintf(stderr, "  T1 f=%d menu {%04x,%04x,%04x} settings {%04x,%04x,%04x}\n", f, m.a0, m.a1, m.a2, s.a0, s.a1, s.a2);
            }
        }
        check("T1 volume: Settings' OAM equals the menu's every frame", t1, "OAM words differ");
    }
    // ---- T1b: the volume bump at BOTH ends (490edfe84: 2 px, toward the press) ----
    {   // at the top: pill shown at 31, a press up bumps 2 px up (y shrinks) and back
        boot(); g_sys.raw = 31; for (int i = 0; i < 20; ++i) frame();   // pill entering, at FULL rest
        endPress(HUD_EV_VOLUME, 31, 31, +1);
        check("T1b volume bump at the top: 2 px up, Settings equal every frame", bumpRun("T1b", -2), "bump wrong or OAM differs");
    }
    {   // at the bottom: pill shown at 0 (the mute glyph), a press down bumps 2 px down and back
        boot(); g_sys.raw = 0; for (int i = 0; i < 20; ++i) frame();
        endPress(HUD_EV_VOLUME, 0, 31, -1);
        check("T1c volume bump at the bottom: 2 px down, Settings equal every frame", bumpRun("T1c", +2), "bump wrong or OAM differs");
    }
    {   // NEGATIVE CONTROL: the VOLEND count is the only trigger. Same pill,
        // same level, SELECT moving on its own - no count, no bump (20 frames
        // of rest, y never leaves its place, both sides equal).
        boot(); g_sys.raw = 31; for (int i = 0; i < 20; ++i) frame();
        REG_KEYINPUT &= ~uint32_t(KEY_SELECT);   // SELECT held alone changes no level and counts nothing
        bool still = true;
        const int restY = menuW().a0 & 0xFF;
        for (int f = 0; f < 20; ++f) {
            frame();
            const W m = menuW(), s = setW();
            if (m.a0 != s.a0 || m.a1 != s.a1 || m.a2 != s.a2) still = false;
            if (int(m.a0 & 0xFF) != restY) still = false;
        }
        check("N1 no count, no bump: SELECT alone at level 31 moves nothing", still, "a bump fired with no fresh VOLEND count");
    }
    // ---- T2: brightness, against the candidate menu's own layer ----
    {   // up 2 -> 4: the sun pill enters, glides, holds and leaves, frame by frame
        boot(); seedBrightness(2); frame();
        reportBrightness(4);
        bool ok = true, entered = false;
        for (int f = 0; f < 260 && ok; ++f) {
            frame();
            if (f < 40 && !(menuW().a0 & (1u << 9))) entered = true;
            const W m = menuW(), s = setW();
            if (m.a0 != s.a0 || m.a1 != s.a1 || m.a2 != s.a2) ok = false;
        }
        check("T2 brightness up 2->4: Settings' OAM equals the menu's, pill shown", ok && entered,
              ok ? "the menu's pill never showed" : "OAM differs");
    }
    {   // down 4 -> 0 (a fresh run, seeded at 4)
        boot(); seedBrightness(4); frame();
        reportBrightness(0);
        check("T2b brightness down 4->0: Settings' OAM equals the menu's every frame", parity("T2b", 260), "OAM words differ");
    }
    {   // the sun bump at the top: pill shown at 4, a press up bumps 2 px up
        boot(); seedBrightness(2); frame(); reportBrightness(4);
        for (int i = 0; i < 20; ++i) frame();   // the sun pill shown, at FULL rest
        endPress(HUD_EV_BRIGHTNESS, 4, 4, +1);
        check("T2c brightness bump at the top: 2 px up, Settings equal every frame", bumpRun("T2c", -2), "bump wrong or OAM differs");
    }
    {   // the sun bump at the bottom: pill shown at 0, a press down bumps 2 px down
        boot(); seedBrightness(4); frame(); reportBrightness(0);
        for (int i = 0; i < 20; ++i) frame();
        endPress(HUD_EV_BRIGHTNESS, 0, 4, -1);
        check("T2d brightness bump at the bottom: 2 px down, Settings equal every frame", bumpRun("T2d", +2), "bump wrong or OAM differs");
    }
    {   // the composed picture: brightness kind, drawn on the volume scale
        boot(); seedBrightness(2); frame(); reportBrightness(4); frame(); frame();
        int fill, kind, ripple, dir, max; bool mute;
        settingsHudLastPicture(nullptr, &fill, &mute, &kind, &ripple, &dir, &max);
        check("T2e the picture composed for brightness: sun kind, the menu's scale",
              kind == HUD_LEVEL_BRIGHTNESS && max == HUD_VOLUME_MAX && fill > 4 * 256,
              "kind/max/fill wrong (a brightness fill is drawn on the 31-step scale, above any raw 0-4 value)");
    }
    // ---- T3: the bank's picture IS the menu's compose, recorded inputs ----
    {   // the two programs' sprite banks, from the same events: pixel by pixel
        boot(); g_sys.raw = 17; for (int i = 0; i < 8; ++i) frame();
        check("T3 volume mid-enter: the two sprite banks are identical pixel by pixel",
              memcmp(hostGfxMain + 8 * 1024 / 2, hostSpriteGfx + NAV_SPRITE_VOLUME_BYTE / 2, 32 * 64 * 2) == 0,
              "pixels differ from the menu's");
        for (int i = 0; i < 60; ++i) frame();   // and after the hold's exit, at rest
        check("T3b volume rest: the menu's bank and Settings' bank are identical",
              memcmp(hostGfxMain + 8 * 1024 / 2, hostSpriteGfx + NAV_SPRITE_VOLUME_BYTE / 2, 32 * 64 * 2) == 0,
              "rest pictures differ");
    }
    {   // brightness pixels: the same event, both banks, mid-enter
        boot(); seedBrightness(2); frame(); reportBrightness(4); for (int i = 0; i < 8; ++i) frame();
        check("T3c brightness mid-enter: the two sprite banks are identical pixel by pixel",
              memcmp(hostGfxMain + 8 * 1024 / 2, hostSpriteGfx + NAV_SPRITE_VOLUME_BYTE / 2, 32 * 64 * 2) == 0,
              "the brightness picture differs from the menu's (scale? art?)");
    }
    {   // the sun art at the candidate's scale: 0 leaves the trough, 4 fills
        // the track to its top row, the rays are ink where the candidate puts
        // them - and where THIS lane's old 13x8 glyph had its pixels there is
        // nothing (the candidate's rows have no left/right edge pixels on r3).
        static uint16_t b0[32 * 64], b4[32 * 64];
        const uint16_t ink = 0x7fff | 0x8000;   // as both callers pass it: opaque, a colour the blends cannot fake
        const int max = HUD_VOLUME_MAX;
        hudPill::compose(b0, 0, false, HUD_LEVEL_BRIGHTNESS, 0, 1, 0x7b7b, ink, ink, true, max);
        hudPill::compose(b4, 4 * 256 * 31 / 4, false, HUD_LEVEL_BRIGHTNESS, 0, 1, 0x7b7b, ink, ink, true, max);
        const int bottom = 42 * 32 + 15;   // the track's bottom row, centre (proved by probe: fill spans rows 8-42)
        const int top = 8 * 32 + 16;       // the track's top row: lit only when the fill is full
        const int IX = 9, IY = 49;         // the glyph's origin: (5+(22-13)/2, 1+62-6-8)
        check("T3d brightness art: 0 leaves the trough, 4 fills the track to the top",
              b4[bottom] == static_cast<uint16_t>(0x7fff | 0x8000) && b0[bottom] != b4[bottom] &&
              b4[top] == static_cast<uint16_t>(0x7fff | 0x8000) && b0[top] != b4[top],
              "fill wrong");
        check("T3e the glyph is the candidate's sun: rays ink, old glyph's pixels clear",
              b0[(IY + 1) * 32 + IX + 3] == static_cast<uint16_t>(0x7fff | 0x8000) &&
              b0[(IY + 1) * 32 + IX + 9] == static_cast<uint16_t>(0x7fff | 0x8000) &&
              b0[(IY + 3) * 32 + IX + 0] != static_cast<uint16_t>(0x7fff | 0x8000) &&
              b0[(IY + 3) * 32 + IX + 12] != static_cast<uint16_t>(0x7fff | 0x8000),
              "not the candidate's sun");
    }
    // ---- T4: the lid ----
    boot(); g_sys.raw = 15; frame(); frame();   // pill entering
    settingsHudLidShut();
    bool hiddenAtBlack = true;
    for (int i = 30; i >= 0; --i) {
        screenBrightness = i; frame();
        if (i == 0 && !(setW().a0 & (1u << 9))) hiddenAtBlack = false;
    }
    check("T4 the pill is hidden on the frame the fade reaches black", hiddenAtBlack, "still placed at black");
    g_sys.raw = 18; frame(); frame();
    check("T4b events while shut show nothing", (setW().a0 & (1u << 9)) != 0, "a pill entered while the lid was shut");
    screenBrightness = 31; settingsHudLidWake();
    bool stale = false;
    for (int i = 0; i < 30; ++i) { frame(); if (!(setW().a0 & (1u << 9))) stale = true; }
    check("T4c nothing stale returns after wake", !stale, "a pill showed with no press");
    g_sys.raw = 19;
    bool entered = false;
    for (int i = 0; i < 12; ++i) { frame(); if (!(setW().a0 & (1u << 9))) entered = true; }
    check("T4d the next press shows like any press", entered, "no pill after a wake press");
    std::printf("%s\n", failures ? "FAILURES" : "PASS: settings pill parity (18 checks, candidate menu layer vs the real adapter, frame by frame, the end bump from the VOLEND wire)");
    return failures ? 1 : 0;
}
'''

def program(settings=None):
    return (PRE + "\n" + hud_layer_host.layer_source() + "\n" + SET_HW + "\n" + MENU_CLIENT
            + "\n// ---- the real settingsHud.cpp\n" + (settings or settings_source())
            + "\n" + TESTMAIN)

def page_program():
    t = TESTMAIN
    def swap(a, b):
        nonlocal t
        if t.count(a) != 1: raise SystemExit("FAIL: page test: " + a)
        t = t.replace(a, b)
    swap("hudLayerInit(); settingsHudInit();", """hudLayerInit(); delete level; hostStatus = {};
    hostVisit.paper[1].palette[0] = 0x7b7b; level = new Level;""")
    swap("    settingsHudVBlank();\n", "    over->blank();\n")
    swap("static void reportBrightness(int level) { qBright = level; }",
         "static void reportBrightness(int level) { qBright = level; hostStatus = {1, uint8_t(level)}; }")
    swap("    settingsHudLidShut();\n", "    over->lid(true);\n")
    swap("settingsHudLidWake();", "over->lid(false);")
    # The status sample is the page's only source: the report comes from Level::blank.
    swap("        settingsHudBrightnessReport(qBright);\n", "")
    swap("PASS: settings pill parity (18 checks", "PASS: the page over a held game: pill parity (20 checks")
    swap("""    std::printf("%s\\n", failures ?""", """    {   // one working screen: the pill goes with the picture, in the lower engine's units
        boot(); g_sys.raw = 20; for (int i = 0; i < 20; ++i) frame();
        const W up = setW(); lcdSwapped = true; frame();
        const uint16_t *low = hostOamLow;
        check("T5 the swap: hidden above, the same place below, 256-byte tiles",
              (setW().a0 & (1u << 9)) && low[0] == up.a0 && low[1] == up.a1 && low[2] == ((up.a2 & 0xfc00) | (up.a2 & 0x3ff) / 2) &&
              (low[2] & 0x3ff) * 256 == NAV_SPRITE_VOLUME_BYTE &&
              !memcmp(hostGfxLow + NAV_SPRITE_VOLUME_BYTE / 2, hostGfxMain + NAV_SPRITE_VOLUME_BYTE / 2, NAV_SPRITE_VOLUME_BYTES), "wrong place");
    }
    {   // Home's pieces, exactly as they were
        delete level; level = nullptr;
        for (int i = 0; i < 8192; ++i) { hostGfxMain[i] = uint16_t(i * 7); hostGfxLow[i] = uint16_t(i * 5 + 1); }
        lcdSwapped = false; level = new Level; for (int i = 0; i < 6; ++i) { g_sys.raw = 3 + i; frame(); }
        bool same = hostGfxMain[NAV_SPRITE_VOLUME_BYTE / 2 + 700] == uint16_t((NAV_SPRITE_VOLUME_BYTE / 2 + 700) * 7);
        delete level; level = nullptr;
        bool back = !over;
        for (int i = 0; i < 8192; ++i) back &= hostGfxMain[i] == uint16_t(i * 7) && hostGfxLow[i] == uint16_t(i * 5 + 1);
        check("T6 the page's end gives back every byte of both engines", back && !same, same ? "the pill was never drawn" : "bytes differ");
    }
    std::printf("%s\\n", failures ?""")
    return (PRE + "\n" + hud_layer_host.layer_source() + "\n" + SET_HW + "\n" + MENU_CLIENT
            + "\n// ---- the page\n" + page_source() + "\n" + t)

def build(prog, outdir, tag):
    exe = outdir / ("settings_hud_" + tag)
    src = outdir / ("settings_hud_%s.cpp" % tag)
    src.write_text(prog)
    flags = ["-std=gnu++17", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I", str(ROOT / "universal/include"), "-I", str(ROOT / "settings/arm9/source"),
             "-I", str(ROOT / "romsel_dsimenutheme/arm9/source"), "-I", str(ROOT / "romsel_dsimenutheme/arm9/include")]
    r = subprocess.run(["c++", *flags, "-o", str(exe), str(src)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit("FAIL: harness did not compile:\n" + (r.stdout + r.stderr)[:6000])
    return exe

def run(exe, quiet=False):
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    if not quiet:
        print(r.stdout, end="")
        if r.stderr: print(r.stderr, end="", file=sys.stderr)
    return r.returncode

def mutate(text, old, new, what):
    if old not in text:
        raise SystemExit("FAIL: control target not found: " + what)
    return text.replace(old, new, 1)

def main():
    if not source_guard():
        sys.exit(1)
    with tempfile.TemporaryDirectory() as td:
        outdir = pathlib.Path(td)
        rc = run(build(program(), outdir, "main"))
        rc |= run(build(page_program(), outdir, "page"))
        if not args.no_controls:
            base = settings_source()
            late = mutate(base, "    const HudFrame *f = hudTick(&hud.core, hud.frame);",
                          "    const HudFrame *f = hudTick(&hud.core, hud.frame - 1);", "late tick")
            if run(build(program(late), outdir, "ctl_late"), quiet=True) == 0:
                print("FAIL control: an adapter ticking one frame late was NOT caught"); rc = 1
            else:
                print("  control: a pill drawn from a different timing is caught          ok")
            wrong = mutate(base, "int(lane.fill) * HUD_VOLUME_MAX / HUD_BRIGHTNESS_MAX",
                           "int(lane.fill)", "volume-scale brightness")
            if run(build(program(wrong), outdir, "ctl_scale"), quiet=True) == 0:
                print("FAIL control: brightness without the menu's fill*31/4 scaling was NOT caught"); rc = 1
            else:
                print("  control: brightness off the menu's fill*31/4 scale is caught     ok")
    sys.exit(rc)

main()

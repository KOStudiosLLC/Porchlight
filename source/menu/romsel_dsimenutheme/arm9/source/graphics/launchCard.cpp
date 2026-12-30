#include "launchStill.h"
#include "launchCard.h"
#ifdef LAUNCH_CARD
#include "launchCardMotion.h"
#include "launchCardFace.h"
#include "launchFlood.h"
#include "launchTile.h"
#include "ThemeTextures.h"
#include "clipFade.h"
#include "draw2d.h"
#include "topBox.h"
#include "../homePaper.h"
#include "../navHudLayerState.h"
#include "../navInput.h"
#include "../navSpriteBudget.h"
#include "../navThings.h"
#include "../navTrace.h"
#include "../sound.h"
#include "common/legacyFifoCompat.h"
#include "common/tonccpy.h"
#include "ndma.h"
#include <algorithm>
#include <calico/arm/common.h>
#include <calico/system/thread.h>
extern "C" volatile u16 fade_counter;                    // streamingaudio.c: the music's own level, FADE_STEPS = whole
#ifndef FADE_STEPS
#define FADE_STEPS 7
#endif

using namespace LaunchCardMotion;
using namespace LaunchTile;
extern volatile u32 vblankCount;
extern "C" bool menuFadesDark();                       // graphics.cpp
extern bool fadeType;
extern int screenBrightness;
extern u16 *colorTable;

namespace {
constexpr u32 Block = 6;                               // of 16 KB
constexpr int Side = 128;
enum : u8 { Off, Taken, Wanted, Coming, Leaving, Seated, Whole1, White, Done };   // Whole1: the colour is whole; the plain one takes over at the end of this refresh
volatile u8 phase = Off;
volatile bool pressed = false, ready = false, back = false, committed = false, landed = false, stageThere = false, flipped = false;
volatile int waited = 0;
u32 pressVb;
int t, q, c;                                           // the refreshes of its parts
int stageRows;                                         // of the theme's picture that are back
int lightWas;
bool small;                                            // the clip is on the card
bool flies;                                            // no clip: the tile is the card
bool hands, homing, frontUp;                           // it comes out of the hand; it goes back there; its label side is on the layer
volatile bool stageMade, clipMade;                     // the menu's copy of the stage is the one to be seen; the clip as it is on the card is there
int swap;                                              // how far the stage is with its other picture
const u16 *bare; const u8 (*held)[2];                  // the open case without the card; the groups of 8 dots of each of its rows that the held card and its shadow have
const u16 *otherSide;
Turn way[Flight];
const Turn &turnAt(int at) { return (hands ? way : Fly)[at - FlyFrom]; }
volatile bool gone = false, stays = false;             // from the row; let in until it jumps
bool darkStage, deep;                                        // the theme's picture is dark where the card stands
u16 *face, *clip;                                      // 128 x 128, bit 15 where the card is; HoleDots x HoleRows
int roof = StripEnd, foot = FootMostly, clipWide, clipMid;   // the rows of this label's picture; the clip on the card: how wide, how far its middle is from the card's, 1/16 dot
inline int lightNow(int at) { return light(at, LabelEnd - roof + LightRows); }
const u16 *palette;                                    // the clip's
void sideUp();
bool dirty;                                            // the gleam was on the card when it was called back
u32 (*lines)[2][Lines][3];                             // the colour's windows: [which][engine]
u32 (*lights)[2][Lines];                               // the light out of the slot, before them
u8 fall[Lines];                                        // how it falls off, line by line from the hinge
u8 linesNow;
bool coloured;                                         // the game has colours to end in
u16 ends[2], ground, stageLayer, clipLayer;
u16 was[2][4];                                         // DISPCNT low, BLDCNT, BLDALPHA, first colour
constexpr u32 displayWord(int e) { return 0x04000000 + 0x1000 * e; }
#define ENGINE16(e, at) (*reinterpret_cast<vu16 *>(displayWord(e) + (at)))
#define ENGINE32(e, at) (*reinterpret_cast<vu32 *>(displayWord(e) + (at)))
enum { WinH = 0x40, WinV = 0x44, WinIn = 0x48, WinOut = 0x4A, Mix = 0x50, MixHow = 0x52, Light = 0x54 };
constexpr u32 Windows = DISPLAY_WIN0_ON | DISPLAY_WIN1_ON;

// ---- the bell: a sound may not start from an interrupt (navPlayStopSoundIfDue, graphics.cpp), and the menu may be deep in a file
// when the card clicks. A thread above the menu's wakes with every refresh while a start is on.
enum : u8 { NoBell, SlotBell, ClickBell, HushBell, LastBell };   // LastBell: none, and no more
constexpr int Hush = 16;                               // refreshes from the click until the sound goes; the menu leaves at about 30
volatile u8 bell = NoBell;
Thread ringer;
alignas(8) u8 ringerStack[2048];
volatile bool ringing = false;
// The music goes while the card dives, a step a refresh; the click and the theme's own launch sound keep their level and ring on
// into the loader (sound.cpp, launchStays). Where they cannot, or no scene follows, all of it goes quickly from Hush on: the next program switches the sound off.
void caseStep(); void castStep();
int ring(void *) {
    for (bool dives = false;;) {
        threadWaitForVBlank();
        const u8 now = bell; bell = NoBell;
        dives |= now == SlotBell;
        if (dives && now != LastBell && fade_counter) fade_counter = fade_counter - 1;
        if (now == SlotBell) snd().playThing(NavThings::SlotIn);
        else if (now == ClickBell) { snd().playThing(NavThings::SlotLatch); snd().playLaunch(); }
        else if (now == HushBell && !(coloured && snd().launchStaying())) fifoSendValue32(FIFO_USER_01, 2);
        if (now >= HushBell) break;
        caseStep(); castStep();
    }
    ringing = false;
    return 0;
}

int late() { const int line = REG_VCOUNT; return line < Lines ? line + 1 : 0; }   // the hardware counts from the line after the one it is written in
// Written while a picture is drawn (a refused start is called off from the menu's own code, at any line), the stage's place
// is right for the rest of that picture only: the next one gets it anew.
bool midway;
void layerAt(const Pose &p) {
    const int pa = 256 * 1024 / p.zoom;
    REG_BG2PA_SUB = pa; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0; REG_BG2PD_SUB = pa;
    REG_BG2X_SUB = (Side / 2) * 256 - 128 * pa + pa / 2;
    REG_BG2Y_SUB = (Side / 2) * 256 - (p.y * pa >> 4) + pa / 2 + late() * pa;
}
// The clip in the label's place while that is larger than the layer can hold it sharp.
void clipAt(const Pose &p, int step) {
    // It covers what is seen of the opening in the card, a dot more above and below (under the clip's last line lies other memory): at first the
    // screen, in the end the label's picture. 1/16 dot.
    const int top = step ? std::max(0, p.y + ((roof - Side / 2) * p.zoom >> 6) - 16) : 0, end = step ? std::min(Lines * 16, p.y + ((foot - Side / 2) * p.zoom >> 6) + 16) : Lines * 16;
    const int wide = std::min(256 * 16, std::max(100 * p.zoom >> 6, (end - top) * 4 / 3 + 8)), y16 = (top + end) / 2, pa = (1 << 20) / wide;
    REG_BG3PA_SUB = pa; REG_BG3PB_SUB = 0; REG_BG3PC_SUB = 0; REG_BG3PD_SUB = pa;
    REG_BG3X_SUB = 128 * 256 - 128 * pa + pa / 2;
    REG_BG3Y_SUB = 96 * 256 - (y16 * pa >> 4) + pa / 2 + late() * pa; midway = false;
    // It is seen through the card. The window only keeps it from what lies outside of that. A window has no right edge at 256.
    const int half = 54 * p.zoom >> 10, mid = (p.y + 8) >> 4, up = 60 * p.zoom >> 10;
    SUB_WIN0_X0 = std::max(0, 128 - half); SUB_WIN0_X1 = std::min(255, 128 + half);
    SUB_WIN0_Y0 = std::max(0, mid - up); SUB_WIN0_Y1 = std::min(Lines, mid + up);
    SUB_WIN_IN = 0x3F; SUB_WIN_OUT = half >= 128 ? 0x3F : 0x3F & ~BIT(3);
    if (step) REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE; else REG_DISPCNT_SUB &= ~DISPLAY_BG2_ACTIVE;       // the first picture is the clip alone
}
// The theme's picture, whole, given by `dots` at its foot.
void stageAt(int dots) {
    const int pd = 256 * Lines / (Lines + dots), line = late();
    midway = line;
    REG_BG3PA_SUB = 256; REG_BG3PB_SUB = 0; REG_BG3PC_SUB = 0; REG_BG3PD_SUB = pd;
    REG_BG3X_SUB = 0; REG_BG3Y_SUB = line * pd;
}
void stageLight(int of16) {
    REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BACKDROP;
    REG_BLDALPHA_SUB = of16 | (16 - of16) << 8;
}
void plainStage() {
    REG_BLDCNT_SUB = was[1][1]; REG_BLDALPHA_SUB = was[1][2];
    stageAt(0);
    BG_PALETTE_SUB[0] = was[1][3];
}
void layerOff() { REG_DISPCNT_SUB &= ~(DISPLAY_BG2_ACTIVE | Windows); }

using LaunchCardFace::lit;
vu32 *layerRow(int y) { return reinterpret_cast<vu32 *>(reinterpret_cast<u8 *>(BG_GFX_SUB) + Block * 0x4000 + y * Side * 2); }
// Rows of the card as they are with the light `down` rows below the top of the label's place.
__attribute__((target("arm"), optimize("O2"))) void cardRows(int y0, int y1, int down, bool hole) {
    u16 line[Side] __attribute__((aligned(32)));
    for (int y = std::max(y0, 0); y < std::min(y1, Side); ++y) {
        armCopyMem32(line, face + y * Side, sizeof(line));
        const int r = y - roof, left = labelLeft(y), right = labelRight(y);
        if (r >= down && r >= 0 && y < foot) {
            const u16 *const from = clip + r * HoleDots - HoleX0;
            for (int x = left; x < right; ++x) if (r > 1 || roof != StripEnd || y >= stripEnd(x)) line[x] = hole ? 0 : from[x];
        }
        if (down && down != Gone && r >= 0 && y < foot) {        // the print below the picture was there all along: no light runs over it
            const int g = 16 - std::abs(r - down) * 3;
            if (g > 0) for (int x = left; x < right; ++x) line[x] = lit(line[x], g);
        }
        armCopyMem32(const_cast<u32 *>(layerRow(y)), line, sizeof(line));
    }
}
void sideUp() {                                        // of a card that turns, the side that is seen
    if (frontUp) cardRows(0, Side, Gone, false);
    else armCopyMem32(const_cast<u32 *>(layerRow(0)), otherSide, Side * Side * 2);
}
// The full stop: one soft slanted light over the print, from corner to corner. Only the dots it is on and those it left.
__attribute__((target("arm"), optimize("O2"))) void gleam(int step) {
    constexpr int Steps = sizeof(GleamAt) / sizeof(GleamAt[0]);
    if (step < 0 || step > Steps) return;
    const int at = step < Steps ? GleamAt[step] : 400, before = step ? GleamAt[step - 1] : at;
    for (int y = 7; y < 112; ++y) {
        const int lean = (y - 7) >> 1, half = (y - 7) & 1;                        // half: the slant goes by half dots
        const int from = std::max(labelLeft(y), 12 - lean + std::min(before, at) - 27), to = std::min(labelRight(y), 12 - lean + (step < Steps ? at : before) + 24);
        if (from >= to) continue;
        const u16 *const plain = face + y * Side; vu16 *const row = reinterpret_cast<vu16 *>(layerRow(y));
        for (int x = from; x < to; ++x) {
            const int d = (x - 12 + lean - at) * 2 + half + 54, g = d >= 0 && d < int(sizeof(Gleam)) ? Gleam[d] : 0;
            row[x] = g ? lit(plain[x], g) : plain[x];
        }
    }
}
// ---- the colour (launchFlood.h: the same in Home)
using LaunchFlood::root; using LaunchFlood::circle; using LaunchFlood::hingeLines; using LaunchFlood::fallOff;
static_assert(LaunchFlood::Rows == Lines && LaunchFlood::Gap == Between);
// The first line by hand, the others by a channel that nobody else has, at each line's end.
void linesStart(int e, int at, const u32 *table, int words) {
    vu32 *const n = reinterpret_cast<vu32 *>(0x4004104 + 0x1C * e);
    n[6] = 0;
    for (int i = 0; i < words; ++i) ENGINE32(e, at + 4 * i) = table[i];
    n[0] = u32(table + words); n[1] = displayWord(e) + at; n[2] = (Lines - 1) * words; n[3] = words; n[4] = 0;
    n[6] = BIT(31) | 7 << 24 | BIT(12);               // on; at a line's end; the target begins anew each time
}
void linesStop() { for (int e = 0; e < 2; ++e) *reinterpret_cast<vu32 *>(0x4004104 + 0x1C * e + 0x18) = 0; }
void flood(int k) {
    for (int e = 0; e < 2; ++e) {
        if (k == 1) {
            ENGINE16(e, Mix) = BLEND_FADE_WHITE | 0x3F; ENGINE16(e, Light) = deep ? 6 : 10;
            (e ? BG_PALETTE_SUB : BG_PALETTE)[0] = ends[e ? 0 : 1];
        }
        linesStart(e, WinH, lines[linesNow][e][0], 3);
        ENGINE32(e, 0) |= Windows;
    }
}
// ---- the colour by itself, for a game that waits: no card goes in (gameLaunch.cpp, launchStill.cpp). On either screen, and back again.
struct Cover { s8 step, way; u8 now; bool layer; u16 was[3]; } cover[2];                // step: 0 it is not on, Flood whole; way: 0 it stands
u32 (*covers)[2][Lines][3];
// A clip's dots of its first colour show whatever the engine's first one is: a sky or a coat took the circle's colour at once. Over a clip (above, layer) one dot of
// the colour is the second layer therefore, drawn out over the whole screen, until the circle is whole; it lies in the 16 KB that neither page of a clip has.
bool byLayer(const Cover &v) { return v.layer && v.step < Flood; }
void coverSet(int e) {
    const Cover &v = cover[e];
    ENGINE16(e, Mix) = BLEND_FADE_WHITE | 0x3F; ENGINE16(e, Light) = deep ? 6 : 10;
    (e ? BG_PALETTE_SUB : BG_PALETTE)[0] = byLayer(v) ? v.was[2] : ends[e ? 0 : 1];
    if (!v.layer) return;
    if (!byLayer(v)) { REG_DISPCNT_SUB &= ~DISPLAY_BG2_ACTIVE; return; }
    BG_GFX_SUB[7 * 0x2000] = ends[0] | BIT(15);
    REG_BG2CNT_SUB = BG_BMP_BASE(7) | BG_BMP16_128x128 | BG_PRIORITY(2);
    REG_BG2PA_SUB = 0; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0; REG_BG2PD_SUB = 0; REG_BG2X_SUB = 0; REG_BG2Y_SUB = 0;
    REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE;
}
void coverOff(int e) {
    *reinterpret_cast<vu32 *>(0x4004104 + 0x1C * e + 0x18) = 0;
    ENGINE32(e, 0) &= ~Windows;
    ENGINE16(e, Mix) = cover[e].was[0]; ENGINE16(e, MixHow) = cover[e].was[1]; ENGINE16(e, Light) = 0;
    (e ? BG_PALETTE_SUB : BG_PALETTE)[0] = cover[e].was[2];
    if (cover[e].layer) REG_DISPCNT_SUB &= ~DISPLAY_BG2_ACTIVE;
    cover[e].step = cover[e].way = 0; cover[e].layer = false;
}
void coverTop() {
    for (int e = 0; e < 2; ++e) if (cover[e].step) { coverSet(e); linesStart(e, WinH, covers[cover[e].now][e][0], 3); ENGINE32(e, 0) |= Windows; }
}
void coverNext(int e, int step) {
    Cover &v = cover[e];
    circle(covers[v.now ^ 1], Radius[std::min(step - 1, int(sizeof(Radius) / 2) - 1)], e, v.layer && step < Flood);
    v.now ^= 1; v.step = step;
}
void coverLast() {
    if (navCancelInputCalls()) for (Cover &v : cover) if (v.step) v.way = -1;          // at the press: the menu may be deep in the card (twenty refreshes)
    for (int e = 0; e < 2; ++e) if (Cover &v = cover[e]; v.way) {
        const int step = v.step + (v.way > 0 ? 1 : -2);
        if (step <= 0) { coverOff(e); continue; }
        coverNext(e, step);
        if (step >= Flood) v.way = 0;
    }
}
// ---- the light in the slot when it clicks
void hinge() {
    for (int e = 0; e < 2; ++e) { ENGINE16(e, Mix) = BLEND_FADE_WHITE | 0x3F; linesStart(e, Light, lights[linesNow][e], 1); }
}
constexpr int ShadowColours = 12;                       // the wall has the palette before it
// The second engine's sprites are off while the menu has none to show there (navHudTick.itcm.cpp).
void spritesOn() { REG_DISPCNT_SUB |= DISPLAY_SPR_ACTIVE; }
void spritesOff() { if (!hudLayer.anyShown) REG_DISPCNT_SUB &= ~DISPLAY_SPR_ACTIVE; }
// ---- its shadow, drawn soft into the theme's picture itself, with every picture in which the card moves (the bell's thread; the interrupt
// says where). Only what the card does not cover for certain, and what the last one left: about 4,000 dots.
struct Cast { s16 x, y, w, h, left, right, top, foot; int of16; };   // its middle and half its size; the card; how dark
Cast castWanted{}, castIs{};
u16 castDot;                                           // one dot of it: gone when the clock or the battery has had the picture written again
void shadowOff() { castWanted = {}; }
void shadowAt(const Pose &p, int of16, bool turns = false) {
    if (of16 <= 0) { shadowOff(); return; }
    const int away = 90 + p.lift * 166 / 16, y = p.y >> 4;                            // of 256: at the wall, and as far off as it goes
    const auto size = [&](int dots) { return s16(dots * p.zoom >> 10); };
    castWanted = {s16(128 - (8 * p.zoom * away >> 18)), s16(y + (9 * p.zoom * away >> 18)), s16((121 * p.zoom >> 11) + 7 | 1), s16((64 * p.zoom >> 10) + 7 | 1),
                  s16(128 - size(turns ? 40 : 56)), s16(128 + size(turns ? 40 : 56)), s16(y - size(turns ? 52 : 60)), s16(y + size(turns ? 44 : 52)), std::min(5, of16)};
}
struct Run { int a, b; };
int castRuns(const Cast &c, int y, Run (&r)[2]) {
    if (!c.of16 || y < c.y - c.h - 1 || y >= c.y + c.h) return 0;
    const int l = std::max(0, c.x - c.w - 1), e = std::min(256, c.x + c.w);
    if (y < c.top || y >= c.foot) { r[0] = {l, e}; return l < e; }
    int n = 0;
    if (l < c.left) r[n++] = {l, std::min<int>(e, c.left)};
    if (e > c.right) r[n++] = {std::max<int>(l, c.right), e};
    return n;
}
constexpr int CastEdge = 13;                           // dots from its whole strength to none, round at the corners
constexpr auto CastFar = [] { struct { u8 of8[CastEdge + 2][CastEdge + 2]; } f{}; for (int y = 0; y < CastEdge + 2; ++y) for (int x = 0; x < CastEdge + 2; ++x) f.of8[y][x] = std::min(104, x && y ? root((x * x + y * y) * 64) : 8 * (x + y)); return f; }();
__attribute__((target("arm"), optimize("O2"), noinline)) void castTo(const Cast &now) {
    static constexpr u8 Step[4] = {32, 160, 224, 96};                                 // between two of the 32 steps: mixed
    const u16 *const from = tex().bgSubStands();
    vu16 *const to = reinterpret_cast<vu16 *>(BG_GFX_SUB);
    const auto top = [](const Cast &c) { return c.of16 ? c.y - c.h - 1 : int(Lines); };
    const auto end = [](const Cast &c) { return c.of16 ? c.y + c.h : 0; };
    const int inL = now.x - now.w + 12, inR = now.x + now.w - 14, inT = now.y - now.h + 12, inB = now.y + now.h - 14;
    for (int y = std::max(0, std::min(top(castIs), top(now))), foot = std::min(int(Lines), std::max(end(castIs), end(now))); y < foot; ++y) {
        Run was[2], is[2]; const int before = castRuns(castIs, y, was), n = castRuns(now, y, is), row = y * 256;
        for (int i = 0; i < before; ++i) {                                            // what it leaves
            int a = was[i].a; const int b = was[i].b;
            for (int k = 0; k < n; ++k) { for (const int stop = std::min(b, is[k].a); a < stop; ++a) to[row + a] = from[row + a]; a = std::max(a, is[k].b); }
            for (; a < b; ++a) to[row + a] = from[row + a];
        }
        if (!n) continue;
        const u8 *const far = CastFar.of8[std::min(CastEdge + 1, std::max({0, y - inB, inT - y}))], *const step = Step + (y & 1) * 2;
        for (int i = 0; i < n; ++i) for (int x = is[i].a; x < is[i].b; ++x) {
            const u32 c = from[row + x], s = 256 - (104 - far[std::min(CastEdge + 1, std::max({0, x - inR, inL - x}))]) * now.of16 * 16 / 104, k = step[x & 1];   // 5 of 16 at the full
            to[row + x] = ((c & 31) * s + k) >> 8 | (((c >> 5 & 31) * s + k) >> 8) << 5 | (((c >> 10 & 31) * s + k) >> 8) << 10 | BIT(15);
        }
    }
    castIs = now;
}
void castStep() {
    const int irq = enterCriticalSection(); const Cast now = castWanted; leaveCriticalSection(irq);
    const int at = now.of16 ? std::clamp<int>(now.y, 0, Lines - 1) * 256 + std::max(0, now.x - now.w + 8) : 0;
    vu16 *const seen = reinterpret_cast<vu16 *>(BG_GFX_SUB) + at;
    if (!memcmp(&now, &castIs, sizeof now) && (!now.of16 || *seen == castDot)) return;
    castTo(now); castDot = *seen;
}
// ---- the tile on its way (launchTile.h), and its side on the upper screen: a sprite of the second engine. Its label side is the free layer, as the card always is.
constexpr int WallAt = 15 * 1024, WallOam = NAV_SPRITE_BAR_OAM + NAV_SPRITE_BAR_OAMS, WallTurn = 30;
// Its light: the hand and the row show it in one tone, and so it stays until the label side is up; then it is the body's own, by the way it is turned to the light.
void wallTone(bool lit) {
    static constexpr u16 Lit[4] = {RGB15(8, 9, 9), RGB15(12, 13, 13), RGB15(4, 4, 5), RGB15(6, 7, 7)};
    for (int i = 0; i < 4; ++i) SPRITE_PALETTE_SUB[(ShadowColours - 1) * 16 + 1 + i] = shown((lit ? Lit[i] : WallColour) + (darkStage ? RGB15(5, 5, 5) : 0));
}
void highWall() {                                      // its dots and colour on the upper screen
    vu16 *const to = reinterpret_cast<vu16 *>(reinterpret_cast<u8 *>(SPRITE_GFX_SUB) + WallAt);
    // From the card's face to its back: the rounded edge, the front shell, the seam, the back shell, its edge. The card hides about a dot of it.
    static constexpr u8 Ends[5] = {6, 16, 19, 29, 32}, Tone[5] = {2, 1, 3, 4, 3};
    for (int y = 0; y < 64; ++y) for (int x = 0; x < 32; x += 4) {
        u32 four = 0;
        for (int k = 0; k < 4; ++k) {
            int part = 0;
            while (x + k >= Ends[part]) ++part;
            four |= (y == 0 || y == 63 || (x + k > 29 && (y == 1 || y == 62)) ? 0 : Tone[part]) << (4 * k);
        }
        to[((y >> 3) * 4 + (x >> 3)) * 16 + (y & 7) * 2 + (x >> 2 & 1)] = four;
    }
    wallTone(false);
}
void highAt(int at) {
    const Turn &f = turnAt(at);
    spritesOn(); wallTone(f.turn > 0);
    wallAt(OAM_SUB, WallOam, WallTurn, f, f.y + 8 >> 4, WallAt / 128 | ATTR2_PRIORITY(3) | ATTR2_PALETTE(ShadowColours - 1));
    if (at < FlyHigh && !hands) return;
    const int pd = 256 * 1024 / f.zoom, pa = pd * 1024 / std::max(12, std::abs(int(f.turn))), pb = pa * f.lean >> 10, pc = -(pd * f.lean >> 10);
    const int x = std::abs(int(f.turn)) < 32 ? 512 * 16 : 128 * 16 + f.x - f.wall;      // under three dots wide its label is only broken dots: the side alone
    REG_BG2PA_SUB = pa; REG_BG2PB_SUB = pb; REG_BG2PC_SUB = pc; REG_BG2PD_SUB = pd;
    REG_BG2X_SUB = (Side / 2) * 256 + (pa + pb) / 2 - (x * pa >> 4) - (f.y * pb >> 4) + late() * pb;
    REG_BG2Y_SUB = (Side / 2) * 256 + (pc + pd) / 2 - (x * pc >> 4) - (f.y * pd >> 4) + late() * pd;
}
// Stronger the farther the card is from the slot; it comes in once the theme's picture stands.
// Coming towards the eye it loses it again. It never comes in at once.
int shade;
int shadowOf(const Pose &p, int age) { return shade = std::min({5, std::max(0, age), (223 * 16 - p.y) * 5 / (50 * 16), std::max(0, (1270 - p.zoom) * 5 / 190), shade + 1}); }
// What the click and the opening colour have set on both engines, as it was before the start.
void lightBack() {
    linesStop();
    for (int e = 0; e < 2; ++e) {
        ENGINE32(e, 0) &= ~Windows;
        ENGINE16(e, Mix) = was[e][1]; ENGINE16(e, MixHow) = was[e][2]; ENGINE16(e, Light) = 0;
    }
    stageAt(0);
}
void finish() {
    lightBack(); shadowOff(); spritesOff(); if (flies) lowOff();
    REG_DISPCNT_SUB &= ~DISPLAY_BG2_ACTIVE;
    fadeType = false; screenBrightness = 31;            // for whoever waits for the screens to be out
    homePaperNow(ends);
    phase = Done;
}
}

bool launchCardCan() { return isDSiMode() && ndmaEnabled() && phase == Off && !ringing; }
void launchCardPress(bool leaves) { pressVb = vblankCount; stays = leaves; pressed = true; }
int launchCardTile() {
    if (!pressed) return 0;
    const u32 age = vblankCount - pressVb;
    if (stays && age >= 2) return gone || back ? 0 : TileGives[2];
    if (age >= sizeof(TileGives)) { pressed = false; return 0; }
    return TileGives[age];
}
int launchColourRoom() { return 2 * sizeof(*covers) + 32; }
bool launchColourOpen(unsigned screens, const u16 two[2], void *room) {
    if (!isDSiMode() || !ndmaEnabled() || phase != Off) return false;
    if (!launchColourOn()) {
        covers = reinterpret_cast<decltype(covers)>((u32(room) + 31) & ~31);
        ends[0] = two[0]; ends[1] = two[1]; deep = menuFadesDark();
    }
    for (int e = 0; e < 2; ++e) if ((screens & (e ? LaunchUpper : LaunchLower)) && !cover[e].step) {
        const int irq = enterCriticalSection();
        cover[e].was[0] = ENGINE16(e, Mix); cover[e].was[1] = ENGINE16(e, MixHow); cover[e].was[2] = (e ? BG_PALETTE_SUB : BG_PALETTE)[0];
        cover[e].layer = e && !(REG_BG3CNT_SUB & BIT(2)) && !(REG_DISPCNT_SUB & DISPLAY_BG2_ACTIVE);        // a clip is up, and not on its way in or out
        coverNext(e, 1); cover[e].way = 1;
        leaveCriticalSection(irq);
    }
    return true;
}
void launchColourClose() { const int irq = enterCriticalSection(); for (Cover &v : cover) if (v.step) v.way = -1; leaveCriticalSection(irq); }
bool launchColourOn() { return *(volatile s8 *)&cover[0].step || *(volatile s8 *)&cover[1].step; }
bool launchColourWhole(unsigned screens) {
    const volatile s8 *const up = &cover[1].step, *const low = &cover[0].step;
    return !((screens & LaunchUpper) && *up < Flood) && !((screens & LaunchLower) && *low < Flood);
}
bool launchColourHasFirst(u16 theirs) {
    Cover &v = cover[1];
    if (!v.step) return false;
    v.was[2] = theirs;
    return !byLayer(v);
}
void launchColourOver() { const int irq = enterCriticalSection(); for (int e = 0; e < 2; ++e) if (cover[e].step) coverOff(e); leaveCriticalSection(irq); }
void launchCardOver() {
    launchStillOver();
    launchColourOver();
    snd().launchStays(false);
    fade_counter = FADE_STEPS;
    const int irq = enterCriticalSection();
    if (phase >= Coming) { lightBack(); BG_PALETTE[0] = was[0][3]; BG_PALETTE_SUB[0] = was[1][3]; }   // refused while the card is under way
    if (phase != Off) { linesStop(); layerOff(); shadowOff(); OAM_SUB[WallOam * 4] = ATTR0_DISABLED; spritesOff(); if (flies) lowOff(); flies = gone = pressed = stays = false; bell = LastBell; phase = Off; committed = false; }
    leaveCriticalSection(irq);
    castStep();
}
bool launchCardHoldsStage() { return phase >= Taken && !stageThere; }
bool launchCardOn() { return phase != Off || launchColourOn() || launchStillOn(); }
bool launchCardCommitted() { return committed; }
bool launchCardMoves() { return committed && phase != Off && phase < White; }
int launchCardWaited() { return waited; }
void launchCardReady(const u16 *two) {
    coloured = two != nullptr;
    if (two) { ends[0] = two[0]; ends[1] = two[1]; }
    deep = menuFadesDark();
    asm volatile("" ::: "memory");
    ready = true;
}
bool launchCardPaper() { return committed && phase != Off && coloured; }

__attribute__((target("arm"), optimize("O2"))) void launchCardClip(const u16 *front, const u8 *page, const u16 *colours) {
    palette = colours;
    // Its first colour is a hole in a layer, and behind it lies the theme's colour now: those dots take the nearest other one.
    int twin = 1, best = 1 << 30;
    for (int i = 1; i < 256; ++i) {
        const int r = (colours[i] & 31) - (colours[0] & 31), g = (colours[i] >> 5 & 31) - (colours[0] >> 5 & 31), b = (colours[i] >> 10 & 31) - (colours[0] >> 10 & 31);
        if (const int d = r * r * 3 + g * g * 6 + b * b; d < best) { best = d; twin = i; }
    }
    const bool other = front != BG_GFX_SUB;               // the layer's 32 KB lie in page B: it goes on from page A
    const u32 *from = reinterpret_cast<const u32 *>(page); vu32 *to = reinterpret_cast<vu32 *>(BG_GFX_SUB);
    for (int i = 0; i < 256 * Lines / 4; ++i) {
        u32 w = from[i];
        const bool holes = (w - 0x01010101u) & ~w & 0x80808080u;
        if (holes) for (int s = 0; s < 32; s += 8) if (!(w >> s & 255)) w |= u32(twin) << s;
        if (holes || other) to[i] = w;
    }
    t = q = c = stageRows = lightWas = waited = 0;
    clipMade = stageMade = false;
    small = dirty = ready = back = committed = landed = stageThere = flipped = flies = hands = homing = gone = stays = false;
    clipLayer = BG_BMP8_256x256 | BG_BMP_BASE(0) | BG_PRIORITY(3); stageLayer = BG_BMP16_256x256 | BG_BMP_BASE(0) | BG_PRIORITY(3);
    asm volatile("" ::: "memory");
    phase = Taken;
}

void launchCardPiece(int which, int x, int y, int flip, const glImage *image) {
    if (pressed && !gone && image) piece[which] = {s16(x), s16(y), flip, *image};
}
namespace {
// ---- the open case leaves from behind the card, and comes back (the bell's thread, once a refresh, down the screen ahead of its beam).
// Only dots that differ are written: the theme and its bar stand still. First the card's own place and its shadow go out of the picture,
// while the card still covers them; then the case goes over into the theme. Called back, the same from its end.
constexpr int CaseSteps = 7, CaseRow = 20, CaseEnd = 172;      // the strip below has the line with the buttons
inline u32 *seenRow(int y) { return reinterpret_cast<u32 *>(BG_GFX_SUB) + y * 128; }
__attribute__((target("arm"), optimize("O2"), noinline)) void mix(u32 *to, const u32 *a, const u32 *b, u32 of32, int words) {
    constexpr u32 Odd = 0x03E07C1F, Even = 0x03E0F81F;         // three of the six colours of two dots each, with room above them
    const u32 keep = 32 - of32;
    for (; words > 0; --words, ++to) {
        const u32 p = *a++, n = *b++;
        if (p == n) continue;
        const u32 l = ((p & Odd) * keep + (n & Odd) * of32 + 0x02004010) >> 5 & Odd, h = ((p >> 5 & Even) * keep + (n >> 5 & Even) * of32 + 0x02008010) & Even << 5;
        *to = l | h | 0x80008000;
    }
}
__attribute__((target("arm"), optimize("O2"), noinline)) void caseRows(int y0, int y1, const u16 *from, const u16 *to, int of32, bool first) {   // of32 0: only `first`
    u8 (*const span)[2] = reinterpret_cast<u8 (*)[2]>(lines);  // the colour's windows are not made yet
    for (int y = y0; y < y1; ++y) {
        const u32 *const a = from ? reinterpret_cast<const u32 *>(from) + (y - y0) * 128 : seenRow(y), *const b = reinterpret_cast<const u32 *>(to) + (y - y0) * 128;
        if (first) {
            int l = 0, r = 128;
            while (l < r && a[l] == b[l]) ++l;
            while (r > l && a[r - 1] == b[r - 1]) --r;
            span[y][0] = l; span[y][1] = r;
            if (!of32) continue;
        }
        const int l = span[y][0];
        mix(seenRow(y) + l, a + l, b + l, of32, span[y][1] - l);
    }
}
void heldRows(const u16 *to, int of32) {
    for (int y = 0; y < CaseEnd - CaseRow; ++y) if (const int l = held[y][0] * 4, n = held[y][1] * 4 - l; n > 0)
        mix(seenRow(CaseRow + y) + l, seenRow(CaseRow + y) + l, reinterpret_cast<const u32 *>(to) + y * 128 + l, of32, n);
}
void caseStep() {
    if (phase != Coming || !hands || stageThere || !stageMade) return;
    const u16 *const made = tex().bgSubStands(), *const madeCase = made + CaseRow * 256;
    const int k = ++swap - (bare && !homing);                  // of CaseSteps
    if (!k) { heldRows(bare, 16); return; }
    if (k == 1 && bare && !homing) heldRows(bare, 32);         // (it may stand out over the case, where nothing else changes)
    if (k < CaseSteps || (k == CaseSteps && bare && homing)) {
        const int rest = 32 / (CaseSteps + 1 - k);             // as it is seen, so much of what is left
        if (bare && !homing) caseRows(CaseRow, CaseEnd, bare, madeCase, 32 * k / CaseSteps, k == 1);
        else caseRows(CaseRow, CaseEnd, nullptr, bare ? bare : madeCase, rest, k == 1 && !homing);
        caseRows(CaseEnd, Lines, nullptr, made + CaseEnd * 256, rest, k == 1 && !homing);
        return;
    }
    if (homing && t > FlyFrom) { --swap; return; }             // the card in the picture comes when the other lies on it
    if (k == CaseSteps + 1 && bare && homing) { heldRows(madeCase, 16); return; }
    armCopyMem32(BG_GFX_SUB, made, Lines * 512);
    stageThere = true;
}
}
void launchCardCase(const u16 *without, const u8 (*of)[2]) { bare = without; held = of; }
bool launchCardGone() { return gone; }
void launchCardHand(const LaunchCardHand &from, const u16 *other) {
    otherSide = other;
    const int yaw = ((from.yaw + 16384) & 32767) - 16384;                             // the short way round
    for (int i = 0; i < Flight; ++i) {
        if (i >= HandIn) { way[i] = Fly[i]; continue; }
        const int up = sinLerp(i * 4096 / HandIn * 4), at = yaw * (4096 - handEase(i)) / 4096;
        const int s = sinLerp(at & 32767), c = cosLerp(at & 32767);
        way[i] = fromHand(i, from.x, from.y, from.zoom, up);
        const int wall = 112 * way[i].zoom / 1024 * std::abs(s) >> 12;
        way[i].turn = c >> 2; way[i].wall = (s > 0) == (c >= 0) ? wall : -wall;
    }
    t = q = c = stageRows = waited = swap = shade = 0; lightWas = Gone;
    ready = back = committed = landed = gone = dirty = stageThere = flies = homing = stageMade = false;
    small = flipped = hands = true;
    stageLayer = BG_BMP16_256x256 | BG_BMP_BASE(0) | BG_PRIORITY(3);
    asm volatile("" ::: "memory");
    phase = Taken;
}
bool launchCardHoming() { return homing; }
void launchCardStageMade() {
    if (homing) {                                              // which dots differ is found here: with that to do too, the first picture of the way back came after the beam in its lower rows
        const u16 *const made = tex().bgSubStands();
        caseRows(CaseRow, CaseEnd, nullptr, bare ? bare : made + CaseRow * 256, 0, true); caseRows(CaseEnd, Lines, nullptr, made + CaseEnd * 256, 0, true);
    }
    asm volatile("" ::: "memory"); stageMade = true;
}
void launchCardFlight() {
    t = q = c = stageRows = waited = shade = 0; lightWas = Gone;
    ready = back = committed = landed = gone = dirty = false;
    small = stageThere = flipped = flies = true; hands = homing = false;
    asm volatile("" ::: "memory");
    phase = Taken;
}
bool launchCardHome() {
    if (!landed) return false;
    const int irq = enterCriticalSection();
    if (hands) { REG_DISPCNT_SUB &= ~DISPLAY_BG2_ACTIVE; OAM_SUB[WallOam * 4] = ATTR0_DISABLED; } else lowOff();   // the stage shows it as the hand has it
    shadowOff(); spritesOff(); phase = Off; landed = back = hands = homing = flies = pressed = stays = false; bell = LastBell;
    leaveCriticalSection(irq);
    castStep();
    return true;
}

__attribute__((target("arm"), optimize("O2"))) bool launchCardGo(u16 *store, const u16 *label) {
    if (phase != Taken) return false;
    face = store; clip = store + Side * Side;
    lines = reinterpret_cast<decltype(lines)>((u32(hands ? store + 2 * Side * Side : clip + HoleDots * HoleRows) + 31) & ~31);   // in the hand: behind its other side
    lights = reinterpret_cast<decltype(lights)>(lines + 2);
    static_assert(2 * Side * Side * 2 >= HoleDots * HoleRows * 2 + 32 + 2 * int(sizeof(*lines) + sizeof(*lights)));
    fallOff(fall);
    linesNow = 0;
    // The ground for the moment in which the theme's picture is not back yet: the colour that picture shows most outside the card
    // (a colour counts up to 3 1/2 times what a grey does), never one much lighter than the whole (no flash). A mean of black, white and red would be mud. And is it dark where the card stands?
    struct Heap { u16 n, r, g, b; };
    Heap *const heaps = reinterpret_cast<Heap *>(lines);       // theirs is not needed before the colour opens
    static_assert(512 * sizeof(Heap) <= sizeof(*lines));
    toncset(heaps, 0, 512 * sizeof(Heap));
    const auto lightOf = [](u32 r, u32 g, u32 b) { return r * 2 + g * 5 + b; };
    const u16 *const stage = tex().bgSubStands();
    u32 light = 0, all = 0, n = 0;
    for (int y = 28; y < Lines; y += 4) for (int x = 2; x < 256; x += 4) {
        const u16 p = stage[y * 256 + x]; const u32 r = p & 31, g = p >> 5 & 31, b = p >> 10 & 31, of8 = lightOf(r, g, b);
        if (x >= 56 && x < 200 && y < 160) light += of8;
        all += of8; ++n;
        if (x >= 60 && x < 196 && y < 160) continue;
        Heap &h = heaps[(r >> 2) << 6 | (g >> 2) << 3 | b >> 2]; ++h.n; h.r += r; h.g += g; h.b += b;
    }
    darkStage = light < LaunchCardFace::DarkStage;
    const Heap *most = nullptr; u32 best = 0;
    for (const Heap *h = heaps; h < heaps + 512; ++h) {
        const u32 score = h->n * 12 + std::max({h->r, h->g, h->b}) - std::min({h->r, h->g, h->b});
        if (score > best && lightOf(h->r, h->g, h->b) * n <= (all + 32 * n) * h->n) { best = score; most = h; }
    }
    ground = most ? RGB15((most->r + most->n / 2) / most->n, (most->g + most->n / 2) / most->n, (most->b + most->n / 2) / most->n) | BIT(15) : BIT(15);
    for (int y = 0; y < Side; ++y) LaunchCardFace::row(label, face + y * Side, y, darkStage);
    const LaunchCardFace::Opening clipAtLabel = LaunchCardFace::opening(face);
    roof = clipAtLabel.roof; foot = clipAtLabel.foot; clipWide = clipAtLabel.wide; clipMid = clipAtLabel.mid;
    // Through the colour table: before it moves only the side that is seen first.
    const auto table = [](u16 *side) { if (colorTable) for (int i = 0; i < Side * Side; ++i) if (side[i] & BIT(15)) side[i] = shown(side[i]); };
    const bool behind = hands && way[0].turn < 0, soon = behind && way[3].turn >= 0;      // soon: just past its edge, the other side is seen within three pictures
    table(behind ? face + Side * Side : face); if (soon) table(face);
    if (hands) {
        topBoxDrop();
        highWall();
        frontUp = way[0].turn >= 0; sideUp();
    } else if (!flies) {
    while (!flipped) threadWaitForVBlank();
    cardRows(0, Side, 0, true);
    } else {
        while (vblankCount - pressVb < u32(FlyFrom)) threadWaitForVBlank();     // it gives first
        static_assert(HoleDots * HoleRows * 2 >= TileRoom);
        if (tileMake(reinterpret_cast<u8 *>(clip), darkStage)) highWall(); else lowOff();     // the clip's place is free now
    }
    castWanted = castIs = {};
    phase = Wanted;                                        // it moves; the rest is needed later than that
    if (behind && !soon) table(face);
    if (small) clipMade = true;
    else {
    // The clip as it is on the card, four dots to one.
    const u8 *const page = reinterpret_cast<const u8 *>(BG_GFX_SUB);
    for (int y = 0; y < foot - roof; ++y) {
        const int sy = std::clamp((((roof + y - Side / 2) * 16 + 8 - clipMid) * 256 / clipWide) + 96, 0, Lines - 2);
        u16 line[2][128]; armCopyMem32(line[0], page + sy * 256, 256); armCopyMem32(line[1], page + (sy + 1) * 256, 256);
        const u8 *const a = reinterpret_cast<const u8 *>(line[0]), *const b = reinterpret_cast<const u8 *>(line[1]);
        for (int x = 0; x < HoleDots; ++x) {
            const int sx = std::clamp((((x + HoleX0 - Side / 2) * 16 + 8) * 256 / clipWide) + 128, 0, 254);
            u32 sum = 0;
            for (const u8 i : {a[sx], a[sx + 1], b[sx], b[sx + 1]}) { const u32 p = palette[i]; sum += (p & 0x7C1F) | (p & 0x03E0) << 16; }
            sum = sum >> 2;
            if (!x || x == HoleDots - 1) sum = ((sum & 0x03E07C1F) * 13 + 0x00C01806 * 3) >> 4;      // the label's side lies between two dots, as in the print
            clip[y * HoleDots + x] = 0x8000 | (sum & 0x7C1F) | (sum >> 16 & 0x03E0);
        }
    }
    clipMade = true;
    }
    bell = NoBell; ringing = true;
    threadPrepare(&ringer, ring, nullptr, ringerStack + sizeof(ringerStack), MAIN_THREAD_PRIO - 4);
    threadAttachLocalStorage(&ringer, nullptr);
    threadStart(&ringer);
    return true;
}
bool launchCardBack() {
    const int irq = enterCriticalSection();
    const bool can = !committed;
    if (can) back = true;
    leaveCriticalSection(irq);
    return can;
}
int launchCardBackLeft() {
    if (landed) return 0;
    return phase == Off || !back || (small && !stageThere) ? 255 : (std::min(t, int(Arrived)) + 1) / 2;
}
// The menu's own part of the way back: the clip's page, once the card covers the screen.
bool launchCardLanded(const u8 *page) {
    if (!landed) return false;
    ThemeTextures::lockBgSub(true);                               // the stage is the clip's again
    if (small) tonccpy(BG_GFX_SUB, page, 256 * Lines);            // the card covers it
    swiWaitForVBlank();
    const int irq = enterCriticalSection();
    if (small) { clipFadeTextKept(); tonccpy(BG_PALETTE_SUB, palette, 512); }
    BG_PALETTE_SUB[0] = palette[0];
    REG_BG3CNT_SUB = clipLayer; stageAt(0); layerOff(); shadowOff(); spritesOff();
    phase = Off; landed = back = false; bell = LastBell;
    leaveCriticalSection(irq);
    return true;
}

void launchCardVBlank() {
    coverTop();
    if (midway) stageAt(0);
    switch (phase) {
        case Taken:
            if (!flipped) { REG_BG3CNT_SUB = clipLayer; flipped = true; }
            return;
        case Wanted:
            if (REG_VCOUNT < Lines) return;
            for (int e = 0; e < 2; ++e) { was[e][1] = ENGINE16(e, Mix); was[e][2] = ENGINE16(e, MixHow); }
            was[0][3] = BG_PALETTE[0];
            if (flies || hands) {
                was[1][3] = BG_PALETTE_SUB[0];
                t = FlyFrom; phase = Coming;
                if (!hands) { lowAt(t); gone = true; return; }
                REG_BG2CNT_SUB = BG_BMP_BASE(Block) | BG_BMP16_128x128 | BG_PRIORITY(2);
                highAt(t);
                REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE;
                return;
            }
            REG_BG2CNT_SUB = BG_BMP_BASE(Block) | BG_BMP16_128x128 | BG_PRIORITY(2);
            layerAt(arrive(0)); clipAt(arrive(0), 0);
            BG_PALETTE_SUB[0] = ground;
            REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~Windows) | DISPLAY_WIN0_ON;
            t = 0; phase = Coming;
            return;
        case Coming: {
            if (hands && back && stageThere && !homing) { shadowOff(); homing = true; stageThere = stageMade = false; swap = stageRows = 0; }
            if (hands && homing) {
                if (t > FlyFrom) t = std::max(FlyFrom, std::min(t, FlyFrom + Flight) - 2);
                else if (stageThere) landed = true;
            } else if (!hands && back && (small ? stageThere : true)) {
                const int first = flies ? FlyFrom : 0;
                if (t > first || !flies) t = std::max(first, std::min(t, int(Arrived)) - 2);
                else if (gone) gone = false;                          // the row has it with the next picture
                else if (!landed) landed = true;
                if (!flies && !t && !landed) { landed = true; if (!small) { layerOff(); stageAt(0); } }
            } else if (t < Go) ++t;
            else if (ready && !back && stageThere && !navCancelInputCalls()) { phase = Leaving; q = 0; committed = true; }   // a B that is already in counts, also while the menu is still busy and has not read it
            else ++waited;
            if (phase == Coming && (flies || hands)) {
                if (hands) {} else if (t <= FlyLow) lowAt(t); else lowOff();
                if (!hands && t < FlyHigh) { shadowOff(); if (back) REG_DISPCNT_SUB &= ~DISPLAY_BG2_ACTIVE; highAt(t); return; }
                REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE;
                if (t < FlyFrom + Flight) {
                    highAt(t);
                    const Turn &f = turnAt(t); const Pose p{f.zoom, f.y, 16};
                    if (hands ? stageThere && !homing : t > 12) shadowAt(p, shadowOf(p, t - (hands ? HandIn : 12)), true); else shadowOff();
                    return;
                }
            }
            if (phase == Coming) {
                const Pose p = arrive(t);
                layerAt(p);
                if (!small) clipAt(p, t);
                else if (stageThere) {
                    if (t || !back) shadowAt(p, shadowOf(p, back ? t - 4 : t - StageIn - StageSteps)); else shadowOff();
                }
                return;
            }
        }
        [[fallthrough]];
        case Leaving:
            if (++q == Back + 1) bell = SlotBell;
            if (q <= Back + Dive) { const Pose p = leave(q); layerAt(p); shadowAt(p, shadowOf(p, 5)); return; }
            shadowOff(); phase = Seated; c = -Press - 1;
            [[fallthrough]];
        case Seated:
            ++c;
            layerAt(seat(c)); stageAt(give(c));
            if (!c) bell = ClickBell; else if (c == Hush) bell = HushBell;
            if (c >= 0 && c <= Open) hinge();
            if (coloured && c > Open) {
                const int k = c - Open;
                if (k > Flood) phase = Whole1; else flood(k);
            } else if (!coloured && c > Open) {
                linesStop(); layerOff();
                for (int e = 0; e < 2; ++e) { ENGINE16(e, Mix) = was[e][1]; ENGINE16(e, MixHow) = was[e][2]; ENGINE16(e, Light) = 0; }
                fadeType = false; phase = White; bell = HushBell;
            }
            return;
        default: return;
    }
}
void launchCardVBlankLast() {
    coverLast();
    if (phase == Whole1) { finish(); return; }             // after the menu's own fade has written its brightness
    if (phase == Coming) {
        if (!small && t >= Small && !back && clipMade) {                       // the clip goes onto the card, and its layer is free
            small = true;
            cardRows(roof, foot, lightNow(t), false);
            REG_DISPCNT_SUB &= ~(DISPLAY_BG3_ACTIVE | Windows);
            clipFadeTextBack(); was[1][3] = BG_PALETTE_SUB[0]; BG_PALETTE_SUB[0] = ground;
            stageRows = swap = 0;
            return;
        }
        if (hands && t < FlyFrom + Flight && (turnAt(t).turn >= 0) != frontUp) { frontUp = !frontUp; sideUp(); }
        if (small && !hands && !stageThere) {                        // (out of the hand: caseStep)
            if (stageRows < Lines) {
                if (!stageMade) return;
                armCopyMem32(BG_GFX_SUB + stageRows * 256, tex().bgSubShadow() + stageRows * 256, 96 * 512); stageRows += 96;
                if (stageRows < Lines) return;
                REG_BG3CNT_SUB = stageLayer; stageAt(0); stageLight(0);
                REG_DISPCNT_SUB |= DISPLAY_BG3_ACTIVE;
                return;
            }
            const int k = std::min(16, ++swap * 16 / StageSteps);
            if (k < 16) stageLight(k); else { plainStage(); stageThere = true; }
        }
        if (flies && t == FlyHigh - 1 && !back) {                    // the leaving box had the layer until now
            topBoxDrop();
            REG_BG2CNT_SUB = BG_BMP_BASE(Block) | BG_BMP16_128x128 | BG_PRIORITY(2);
            cardRows(0, Side, Gone, false);
            return;
        }
        if (flies && t < FlyHigh) return;
        const int now = flies || hands ? Gone : small ? lightNow(t) : 0;
        if (back && small && !dirty) { dirty = true; if (!hands || frontUp) cardRows(0, Side, now, false); }   // no gleam goes back
        else if (small && now != lightWas) cardRows(roof + std::min(now, lightWas) - LightRows, roof + std::max(now, lightWas) + LightRows, now, false);
        lightWas = now;
        if (!back) gleam(t - Whole - 6);
    } else if (phase == Seated && c < Open) {
        if (c < -1) return;
        linesNow ^= 1; hingeLines(lights[linesNow], fall, c + 1);
    } else if (phase == Seated && coloured && c < Open + Flood) {
        linesNow ^= 1;
        circle(lines[linesNow], Radius[std::min(c - Open, int(sizeof(Radius) / 2) - 1)]);
    }
}
#endif

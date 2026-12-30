#include "clipFade.h"
#include "clipOnto.h"
#ifndef HOME_GUEST
#include "ThemeTextures.h"
#include "topBox.h"
#include "launchCard.h"
#include "../previewMotion.h"
#include "common/tonccpy.h"
#include <algorithm>
#include <calico/arm/common.h>

extern volatile u32 vblankCount;

namespace {
constexpr u32 Block = 6;                       // of 16 KB, as topBox.cpp's: the two never stand at once
constexpr u32 PageB = 4;                       // where the clip's page B begins, of 16 KB (gamePreview.cpp's PREVIEW_PAGE_B)
constexpr int Rows = 128;
constexpr u16 Mix = BLEND_ALPHA | BLEND_SRC_BG2 | BLEND_DST_BG3 | BLEND_DST_BACKDROP;
enum : u8 { Off, WantIn, In, Stands, WantOut, Hold, Out };
volatile u8 phase = Off;
volatile bool landed = false, held = false;
const u8 *frame, *page;                        // page: null, the stage is under the layer already
u32 startVb;
unsigned from = 32;
volatile unsigned amount = 0;
const u16 *colours;
u8 *spare;
u32 twin = 1;
u16 stageLayer;                                // BG3 as the theme has it
u16 text[256];
volatile bool clipColours = false;
volatile bool opens = false, promised = false;         // promised: to the box (clipFadeFront)
u32 narrowVb;
constexpr int Inset = (256 - ClipFadeFront) / 2, Opening = 8;      // its sides go out again when the box has become the clip
int sideAt(int age, int of) { age = std::clamp(age, 0, of); return Inset * age * age * (3 * of - 2 * age) / (of * of * of); }
int sideNow() { return opens ? Inset - sideAt(vblankCount - narrowVb, Opening) : 0; }
// THE CLIP THAT IS HELD GOES ONTO ITS BOX (Details): one motion of the whole picture, from the whole screen to where the front of the box lies, every refresh a step and
// nothing but registers. The box itself is drawn meanwhile, where it will stand and with its own cover. Once that picture is on the screen (boxTicket), the clip goes over into it.
using ClipOnto::Before; using ClipOnto::Melts;
volatile bool shrinks = false, boxStands = false; u32 shrinkVb, boxTicket;

void coloursIn() {
    if (!clipColours) tonccpy(text, BG_PALETTE_SUB, sizeof(text));
    tonccpy(BG_PALETTE_SUB, colours, sizeof(text));
    clipColours = true;
}
void coloursOut() { if (clipColours) { const int from = launchColourHasFirst(text[0]); tonccpy(BG_PALETTE_SUB + from, text + from, sizeof(text) - from * 2); clipColours = false; } }
// How its picture lies on the screen, and which part of the screen it has. Last, its row and how much of it shows. In the blank that is the picture's first. With the beam under
// way the hardware counts from the line after the one this is written in: written between two lines. The next picture would start with the same value: clipFadeStep().
void rowAndMix(int y, int pd, unsigned of32) {
    int line = REG_VCOUNT;
    if (line < 192) {
        while (REG_DISPSTAT & DISP_IN_HBLANK) {}
        while (!(REG_DISPSTAT & DISP_IN_HBLANK)) {}
        line = REG_VCOUNT;
    }
    REG_BG2Y_SUB = Rows * 256 - 1 - y - (line < 192 ? line + 1 : 0) * pd;
    REG_BLDALPHA_SUB = (of32 + 1) / 2 | (16 - (of32 + 1) / 2) << 8;
}
// On its way onto the box, so many refreshes after it set out: as much of the picture as fills the place it has by then, from the middle.
void showShrunk(int age, unsigned of32) {
    amount = of32;
    const auto [left, right, top, bottom, pa, pd, x, y] = ClipOnto::at(age);
    REG_BG2PA_SUB = pa; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0; REG_BG2PD_SUB = -pd; REG_BG2X_SUB = x;
    SUB_WIN1_X0 = SUB_WIN0_X0 = left; SUB_WIN1_X1 = SUB_WIN0_X1 = std::min(255, right);
    SUB_WIN0_Y0 = 0; SUB_WIN0_Y1 = top; SUB_WIN1_Y0 = top; SUB_WIN1_Y1 = bottom;
    SUB_WIN_IN = 0x3F << 8 | (0x3F & ~(1 << 2)); SUB_WIN_OUT = 0x3F & ~(1 << 2);
    REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~DISPLAY_WIN0_ON) | DISPLAY_WIN1_ON | (top ? DISPLAY_WIN0_ON : 0);
    REG_BLDCNT_SUB = Mix;
    rowAndMix(y, pd, of32);
}
void show(unsigned of32) {
    amount = of32;
    const int scale = 3840 + int(of32) * 8;     // PreviewMotion::compose()'s: 93.75 % to the whole screen
    const int pa = 256 * 4096 / scale, pd = 170 * 4096 / scale, x = 128 * 256 - 128 * pa, y = 64 * 256 - 96 * pd;
    REG_BG2PA_SUB = pa; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0; REG_BG2PD_SUB = -pd;
    REG_BG2X_SUB = x;
    const int left = std::max(sideNow(), x < 0 ? (-x + pa - 1) / pa : 0), top = y < 0 ? (-y + pd - 1) / pd : 0;
    // Outside this window lies what is not its picture. The whole screen has no outside (and no right edge to write).
    // The first lines have one of their own, before it: a window's lines are compared by their low byte, so one that begins at
    // line 1 to 6 opens at 257 to 262, and the picture's top edge was a dashed line of the stage's bytes.
    SUB_WIN1_X0 = SUB_WIN0_X0 = left; SUB_WIN1_X1 = SUB_WIN0_X1 = 256 - left;
    SUB_WIN0_Y0 = 0; SUB_WIN0_Y1 = top;
    SUB_WIN1_Y0 = top; SUB_WIN1_Y1 = 192 - top;
    SUB_WIN_IN = 0x3F << 8 | (0x3F & ~(1 << 2)); SUB_WIN_OUT = 0x3F & ~(1 << 2);
    if (left && !top) REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~DISPLAY_WIN0_ON) | DISPLAY_WIN1_ON;
    else if (left) REG_DISPCNT_SUB |= DISPLAY_WIN0_ON | DISPLAY_WIN1_ON; else REG_DISPCNT_SUB &= ~(DISPLAY_WIN0_ON | DISPLAY_WIN1_ON);
    REG_BLDCNT_SUB = Mix;
    rowAndMix(y, pd, of32);
}
void layerAt(u32 block) { REG_BG2CNT_SUB = BG_BMP_BASE(block) | BG_BMP8_256x256 | BG_PRIORITY(2); }
void layerOn(unsigned of32, u32 block = Block) {
    layerAt(block);
    show(of32);
    REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE;
}
// The console shows a layer two lines after it is switched on, and counts its rows only from there (melonDS' and mGBA's notes; no
// emulator of ours did). What goes under it must not change before. So where the beam is under way it is switched on long
// before it is wanted, with nothing of it in the mix.
void layerUnseen() {
    layerAt(Block);
    REG_BLDALPHA_SUB = 16 << 8;
    REG_BLDCNT_SUB = Mix;
    REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE;
}
void layerOff() {
    REG_DISPCNT_SUB &= ~(DISPLAY_BG2_ACTIVE | DISPLAY_WIN0_ON | DISPLAY_WIN1_ON);
    REG_BLDCNT_SUB = 0;
    amount = 0; shrinks = boxStands = opens = promised = false;
}
// One row of the layer: two of three of the picture's. The layer lies head down: its first rows are then in the 16 KB that
// neither page of the clip nor the stage has, and only its last ones where page B still has rows of its own.
constexpr int sourceOf(int r) { return (3 * r + 1) >> 1; }
u8 *layerRow(int r, u32 block) { return reinterpret_cast<u8 *>(BG_GFX_SUB) + block * 0x4000 + (Rows - 1 - r) * 256; }
__attribute__((target("arm"), optimize("O2"))) void put(int r, const u8 *from, u32 block = Block) {
    static u32 line[64] __attribute__((aligned(32)));
    armCopyMem32(line, from, 256);
    for (u32 &w : line) if ((w - 0x01010101u) & ~w & 0x80808080u)
        for (int s = 0; s < 32; s += 8) if (!(w >> s & 255)) w |= twin << s;
    armCopyMem32(layerRow(r, block), line, 256);
}
void stageRows(int y0, int y1) { armCopyMem32(BG_GFX_SUB + y0 * 256, tex().bgSubShadow() + y0 * 256, (y1 - y0) * 512); }
// The clip's page becomes the layer and the stage takes its place, with the beam on its way down behind. `spare`: 16 KB.
__attribute__((target("arm"), optimize("O2"))) void change(bool atOnce) {
    const bool pageB = page != reinterpret_cast<const u8 *>(BG_GFX_SUB);
    if (atOnce) {
        // Row by row, both: the first refresh shows them mixed. A row of the stage goes where page A had two of its own.
        layerOn(32 - PreviewMotion::amount(1, PreviewMotion::ExitFrames));
        REG_BG3CNT_SUB = stageLayer;
        int r = 0;
        for (int y = 0; y < (pageB ? 96 : 192); ++y) {
            for (; r < Rows && sourceOf(r) <= (pageB ? y : 2 * y + 1); ++r) put(r, page + sourceOf(r) * 256);
            stageRows(y, y + 1);
        }
        if (!pageB) return;
        const int first = r;
        for (; r < Rows; ++r) armCopyMem32(spare + (r - first) * 256, page + sourceOf(r) * 256, 256);
        for (r = first; r < Rows; ++r) put(r, spare + (r - first) * 256);
        stageRows(96, 192);
        return;
    }
    // The beam is under way: the layer whole and opaque first, then unseen the stage. (Its first half takes some twenty lines.)
    layerUnseen();
    int r = 0;
    for (; r < (pageB ? 64 : Rows); ++r) put(r, page + sourceOf(r) * 256);
    const int first = r;
    for (; r < Rows; ++r) armCopyMem32(spare + (r - first) * 256, page + sourceOf(r) * 256, 256);
    // Page B still shows the rows the layer's lower half goes to; line 96 is the first to need them. Begun shortly before it or later
    // the beam would be on them before they are the layer's: what this picture still needs of that half stands meanwhile in page B's
    // own first rows, which have been shown. Not begun earlier: up to line 95 those rows would themselves be seen.
    const int line = REG_VCOUNT;
    const bool aside = pageB && line >= 90 && line < 192;
    if (aside) for (r = std::max(first, line * 170 >> 8); r < Rows; ++r) put(r, spare + (r - first) * 256, PageB);
    layerOn(32, aside ? PageB : Block);
    for (r = first; r < Rows; ++r) put(r, spare + (r - first) * 256);
    if (aside) layerAt(Block);
    REG_BG3CNT_SUB = stageLayer;
    stageRows(0, 192);
}
}
void clipFadeColours(const u16 *clip) {
    colours = clip;
    int best = 1 << 30;
    for (int i = 1; i < 256; ++i) {
        const int r = (clip[i] & 31) - (clip[0] & 31), g = (clip[i] >> 5 & 31) - (clip[0] >> 5 & 31), b = (clip[i] >> 10 & 31) - (clip[0] >> 10 & 31);
        if (const int d = r * r * 3 + g * g * 6 + b * b; d < best) { best = d; twin = i; }
    }
}
bool clipFadeIn(const u8 *picture) {
    if (phase == Off) stageLayer = REG_BG3CNT_SUB;
    const int irq = enterCriticalSection();
    const bool free = phase == Off;
    if (free) { frame = picture; landed = false; phase = WantIn; }
    leaveCriticalSection(irq);
    return free;
}
bool clipFadeLanded() { if (!landed) return false; landed = false; return true; }   // (never cleared unseen: the blank may set it in between)
bool clipFadeOut(const u8 *at, u8 *spare16k, bool hold) {
    const int irq = enterCriticalSection();
    bool goes = true;
    if (phase == Off && landed && !at) at = reinterpret_cast<const u8 *>(BG_GFX_SUB);   // it came down after the caller looked
    if (phase == WantIn) phase = Off;
    else if (phase == In) { from = amount; startVb = vblankCount; page = nullptr; held = false; phase = Out; }
    else if (phase == Off && at) { page = at; spare = spare16k; held = hold; from = 32; phase = WantOut; }
    else goes = phase >= WantOut;
    landed = false;
    leaveCriticalSection(irq);
    return goes;
}
void clipFadeOutGoesOn() {
    const int irq = enterCriticalSection();
    if (clipFadeWaits()) { leaveCriticalSection(irq); return; }   // it has become something
    held = false;
    if (phase == Hold) { startVb = vblankCount; phase = Out; }
    leaveCriticalSection(irq);
}
void clipFadeDrop() {
    const int irq = enterCriticalSection();
    if (phase > WantIn) { layerOff(); coloursOut(); }
    phase = Off; landed = shrinks = boxStands = opens = promised = false;
    leaveCriticalSection(irq);
}
int clipFadeShrunk() { return shrinks ? int(vblankCount - shrinkVb) : 0; }
void clipFadeOnBox(unsigned ticket) { const int irq = enterCriticalSection(); if (phase == Hold) { boxTicket = ticket; boxStands = true; promised = false; if (!shrinks) { shrinks = true; shrinkVb = vblankCount; } } leaveCriticalSection(irq); }
void clipFadeNoBox(bool) { const int irq = enterCriticalSection(); if (phase == Hold && promised) { promised = false; startVb = vblankCount; phase = Out; } leaveCriticalSection(irq); }
bool clipFadeWaits() { return promised && phase == Hold; }
__attribute__((target("arm"), optimize("O2"))) bool clipFadeFront(u16 *front) {
    for (int i = 0; phase == WantOut && i < 3; ++i) swiWaitForVBlank();
    if (phase != Hold) return false;
    { const int irq = enterCriticalSection(); if (!shrinks) { shrinkVb = vblankCount; shrinks = true; } leaveCriticalSection(irq); }      // it sets out at once: what is made of it below lies in its rows, not on the screen
    ClipOnto::front([](int r) { return reinterpret_cast<const vu16 *>(layerRow(r, Block)); }, colours, ClipFadeFront, front);
    const int irq = enterCriticalSection(); promised = phase == Hold; leaveCriticalSection(irq);
    return promised;
}
bool clipFadeComes() { return phase == WantIn; }
bool clipFadeBusy() { return phase != Off; }
bool clipFadeLeaving() { return phase >= WantOut; }
bool clipFadeDue() { return phase == WantOut; }
unsigned clipFadeAmount() { return phase == WantOut ? 32 : amount; }
const u16 *clipFadeText() { return clipColours ? text : nullptr; }
void clipFadeTextKept() { if (!clipColours) tonccpy(text, BG_PALETTE_SUB, sizeof(text)); clipColours = true; }
void clipFadeTextBack() { coloursOut(); }

// First thing in the blank. Where the layer lies and how much of it shows are a few registers, and a picture that has begun may not
// move: at the handler's end, late in a full blank, the clip slipped down for one picture.
void clipFadeStep() {
    const u32 age = vblankCount - startVb;
    switch (phase) {
        case In: show(!opens && age < PreviewMotion::IntroFrames ? PreviewMotion::amount(age, PreviewMotion::IntroFrames) : 32); return;
        case Hold:
            if (shrinks) { const int since = vblankCount - shrinkVb; if (boxStands && since >= Before && int(ThemeTextures::bgSubCommitSeqDone() - boxTicket) >= 0) { startVb = vblankCount; phase = Out; } showShrunk(since, 32); }
            else show(32);
            return;
        case Out:
            if (age >= u32(shrinks ? Melts : PreviewMotion::ExitFrames)) { layerOff(); coloursOut(); phase = Off; }
            else if (shrinks) showShrunk(vblankCount - shrinkVb, ClipOnto::melted(age));
            else show(from * (32 - PreviewMotion::amount(age, PreviewMotion::ExitFrames)) / 32);
            return;
        default: return;
    }
}

// At the handler's end, as topBoxVBlankLast(): what the bottom screen needs in this blank goes first.
void clipFadeVBlank() {
    if (phase == Off) return;
    const int line = REG_VCOUNT;
    const bool blank = line >= 192 && line < 236;
    switch (phase) {
        case WantIn:
            if (!blank || (topBoxBusy() && !topBoxIsClip())) return;
            opens = topBoxBusy(); if (opens) { topBoxDrop(); narrowVb = vblankCount; }      // the box stands where the clip begins, with its very picture
            coloursIn();
            for (int r = 0; r < Rows; ++r) put(r, frame + sourceOf(r) * 256);
            layerOn(opens ? 32 : 0);
            startVb = vblankCount; phase = In;
            return;
        case In: {
            if (vblankCount - startVb < PreviewMotion::IntroFrames || !blank) return;
            // It covers the stage: the frame itself, every row of it, takes its place.
            dmaCopyWords(3, frame, BG_GFX_SUB, 256 * 192);
            REG_BG3CNT_SUB = (stageLayer & 3) | BG_BMP8_256x256 | BG_BMP_BASE(0);
            layerOff();
            phase = Off; landed = true;
            gamePreviewClipLanded();
            return;
        }
        case WantOut:
            for (int l; (l = REG_VCOUNT) >= 256 && l < 263;) {}   // too late for a row ahead of the beam, too early for one behind it
            // Page B takes 135 lines: begun later than this it would hold up the next blank until its picture begins.
            if (const int now = REG_VCOUNT; now < 192 && now > (page == reinterpret_cast<const u8 *>(BG_GFX_SUB) ? 120 : 110)) return;
            else {
                const bool atOnce = now >= 192 && !held;
                change(atOnce);
                startVb = vblankCount - (atOnce ? 1 : 0); phase = held ? Hold : Out;
            }
            return;
        case Hold:
            if (vblankCount - startVb >= 90) { startVb = vblankCount; phase = Out; }   // nobody said so (a page that asks a slow card for its lines takes up to 40)
            return;
        default: return;
    }
}
#elif defined(HOME_GUEST_HW)
#include "ThemeTextures.h"
#include "topSprites.h"
#include "../previewMotion.h"
#include <calico/arm/common.h>
#include "../homeGuest/homeClipLayer.h"
#include "../homeRoom.h"
extern volatile u32 vblankCount;

namespace {
enum : u8 { Off, WantIn, In, Grow, WantOut, Hold, Turn, Out, Onto, Stands, Melts, Sinks, Laid };
constexpr int Rows = 128;                      // of the picture, as the menu's layer has them: two of three
constexpr int sourceOf(int r) { return (3 * r + 1) >> 1; }
volatile u8 phase = Off;
volatile bool landed = false, held = false;
bool mayLayer = false;                         // asked by the first thread as the clip came
volatile bool layer = false, layerUp = false;  // this one goes as in the menu, and it stands
volatile unsigned amount = 0;
unsigned from = 32;                            // how much of it there was when it turned back
u32 startVb, mixedVb;
unsigned made, next;                           // the bands of the next picture that are there, and how much of the clip is in it
const u8 *frame;                               // the picture that comes, whole; it stays the caller's
u8 *rows;                                      // the one that goes, its 128 rows, in the clip's own working buffer (gamePreview.cpp, layerSpare); null: `frame` turned back
u16 under;                                     // what lies under the picture at rest
const u16 *colours;
u16 own[256] __attribute__((aligned(4)));      // they of the clip that is up: the next one's are read before this one is gone
u32 table[256];
// THE CLIP THAT IS HELD GOES ONTO ITS BOX (clipOnto.h): from Hold to Onto, or on the layer once the stage is laid. And two pictures of the stage, one over
// into the other in its place, for the picture of a paused game and that game's box: the first stands on the screen while the second is drawn in
// ThemeTextures' copy (Stands), then it goes over into that (Melts).
volatile bool shrinks = false, promised = false, boxStands = false, goesOver = false; u32 shrinkVb, boxTicket;
bool anew = false; u32 stageSeq; ClipOnto::At was;     // anew: every row of it is to be made
u16 *before = nullptr;                                 // the first of the two, its rows from StageTop on, in the room of the clips (homeRoom.h)
u8 differs[192];                                       // which sixty-fours of a row do, a bit each
constexpr int StageTop = 20;
bool due(u32 since) { return !goesOver && ((boxStands && since >= u32(ClipOnto::Before)) || (!boxStands && since >= u32(ClipOnto::Patience))); }
// THE BOX THAT STANDS BECOMES THE CLIP THAT COMES: Grow, and Sinks where a key sends it back on the way. Its sides go out at the end, as in the menu (above).
PreviewMotion::Grows box; volatile bool grows = false; bool middle; int sunk; u32 boxSeq;      // middle: the clip has all its rows there
constexpr int Opening = 8, Whole = PreviewMotion::Grows::Steps + Opening;
void ontoEnds() { shrinks = promised = boxStands = goesOver = false; }

__attribute__((target("arm"), optimize("O2"))) void rowsTake() {
    auto *row = reinterpret_cast<u32 *>(rows);
    for (int first = 0, r = 0; first < 192; first += 8) {
        u32 *to[8] = {};
        for (; r < Rows && sourceOf(r) < first + 8; ++r, row += 64) to[sourceOf(r) - first] = row;
        topClipRows(topClipShown(), first, to);
    }
}
// (the one place it is made: 2 KB)
void place(const ClipOnto::At &at, unsigned mine, int y0, int y1, int x0, int x1) {
    const u8 *const it = rows ? rows : frame; const bool two = rows;
    PreviewMotion::placed(ThemeTextures::bgSubStands(), [it, two](int r) { return it + (two ? r : sourceOf(r)) * 256; }, own, at, mine, table, y0, y1, x0, x1,
                          [](int x, int y, const u32 *dots) { armCopyMem32(const_cast<u32 *>(topRow(x, y)), dots, 128); });
}
void mix(unsigned of32, int y0, int y1) { place(PreviewMotion::layerLies(of32), (of32 + 1) / 2 * 2, y0, y1, 0, 256); }
}
void clipFadeColours(const u16 *clip) { colours = clip; }
void clipFadeStands(const u16 *clip) { armCopyMem32(own, clip, sizeof(own)); topClipPalette(own); }
bool clipFadeIn(const u8 *picture) {
    if (phase != Off) return false;
    mayLayer = homeClipLayerMay();
    under = BG_PALETTE_SUB[0];
    armCopyMem32(own, colours, sizeof(own));
    const int irq = enterCriticalSection();
    frame = picture; rows = nullptr; layer = landed = grows = false; mixedVb = vblankCount; phase = WantIn;
    leaveCriticalSection(irq);
    return true;
}
bool clipFadeLanded() { if (!landed) return false; landed = false; return true; }   // (never cleared unseen: the blank may set it in between)
bool clipFadeOut(const u8 *at, u8 *spare, bool hold) {
    const int irq = enterCriticalSection();
    bool goes = true;
    if (phase == WantIn) phase = Off;
    else if (phase == In) { from = amount; startVb = vblankCount; made = 0; held = false; phase = Out; }
    else if (phase == Grow) { sunk = std::min(int(vblankCount - startVb), Whole); startVb = vblankCount; held = false; phase = Sinks; }
    else if (phase == Off && (at || landed)) { rows = spare; held = hold; layer = mayLayer; layerUp = false; from = amount = 32; startVb = vblankCount; phase = WantOut; }
    else goes = phase >= WantOut;
    landed = false;
    leaveCriticalSection(irq);
    return goes;
}
void clipFadeOutGoesOn() {
    const int irq = enterCriticalSection();
    if (promised) { leaveCriticalSection(irq); return; }        // it has become something
    held = false;
    if (phase == Hold) phase = layer ? Out : WantOut;
    leaveCriticalSection(irq);
}
void clipFadeDrop() {
    const int irq = enterCriticalSection();
    if (layer) homeClipLayerOff();
    phase = Off; layer = landed = false; made = 0; ontoEnds();
    leaveCriticalSection(irq);
}
PreviewMotion::Grows *clipFadeGrows() { return phase == WantIn && !grows ? &box : nullptr; }
int clipFadeGrowsFor() { return phase == Grow ? Whole - int(vblankCount - startVb) : phase == WantIn && grows ? Whole + 1 : 0; }
void clipFadeGrowsOn() { boxSeq = ThemeTextures::bgSubCommitSeqPending(); grows = true; }
int clipFadeShrunk() { return shrinks ? int(vblankCount - shrinkVb) : 0; }
bool clipFadeWaits() { return promised && phase != Off; }
void clipFadeOnBox(unsigned ticket) {
    const int irq = enterCriticalSection();
    if (promised && phase != Off) { boxTicket = ticket; boxStands = true; promised = false; }
    leaveCriticalSection(irq);
}
void clipFadeNoBox(bool stage) {
    const int irq = enterCriticalSection();
    if (promised && phase != Off && (stage || phase != Stands)) { promised = false; boxStands = true; boxTicket = ThemeTextures::bgSubCommitSeqDone(); }      // over into what the stage is then
    leaveCriticalSection(irq);
}
bool clipFadeFront(u16 *front) {
    for (int i = 0; phase == WantOut && i < 3; ++i) swiWaitForVBlank();
    if (phase != Hold || !rows) return false;
    rowsTake();                                          // its page stands on the screen, and nothing writes there
    const int irq = enterCriticalSection();
    const bool goes = phase == Hold; if (goes) { boxStands = goesOver = false; shrinkVb = vblankCount; shrinks = promised = true; }
    leaveCriticalSection(irq);
    if (goes) ClipOnto::front([](int r) { return reinterpret_cast<const u16 *>(rows + r * 256); }, own, ClipFadeFront, front);
    return goes;
}
bool clipFadeStage(bool back) {
    if (back && phase == Stands) { shrinkVb = vblankCount; return promised = true; }       // the first of them is on the screen still: it stays there
    clipFadeRoomBack();
    if (phase != Off || ThemeTextures::bgSubLocked() || (!back && tex().bgSubCommitQueued()) || ThemeTextures::stageHalfDrawn() || !(before = static_cast<u16 *>(HomeRoom::take(HomeRoom::Stage)))) return false;
    armCopyMem32(before, ThemeTextures::bgSubStands() + StageTop * 256, (192 - StageTop) * 512);
    const int irq = enterCriticalSection();
    layer = boxStands = goesOver = false; shrinks = promised = true; shrinkVb = vblankCount; phase = Stands;
    leaveCriticalSection(irq);
    return true;
}
void clipFadeRoomBack() { if (before && phase == Off) { before = nullptr; HomeRoom::give(HomeRoom::Stage); } }
bool clipFadeBusy() { return phase != Off; }
bool clipFadeLeaving() { return phase >= WantOut; }
bool clipFadeDue() { return phase != Off && phase != Laid; }
unsigned clipFadeAmount() { return phase == WantOut ? 32 : amount; }
const u16 *clipFadeText() { return homeClipLayerText(); }
// With the layer. The clip's page is made into it behind everything else, it covers the sprites whole from the next picture on, the stage
// goes into them unseen, and then every blank begins with a step of the menu's own curve. `first`: the blank has just begun.
static void layerGo(bool first) {
    // Nothing of the next picture is out yet: from there on it can stand in it whole.
    const auto up = [first] {
        const int line = REG_VCOUNT;
        if (!layerUp && (first || (line >= 192 && line < 256))) { homeClipLayerShow(32); layerUp = true; }
        return bool(layerUp);
    };
    if (phase == WantOut) {
        if (first) return;
        if (!homeClipLayerBuild(topClipShown(), own)) { layer = false; return; }      // the other way, from the next blank on
        startVb = vblankCount;
        phase = held ? Hold : Out;
    }
    if (phase == Hold) {
        up();
        if (shrinks || vblankCount - startVb >= 30) phase = Out;        // onto its box: the stage lies under it for that. Or nobody said so
        return;
    }
    if (phase == Out) {
        if (!up() || first || tex().bgSubDeferred()) return;       // (the stage is being put together: the clip stands)
        topClipOff(own[0]);
        topPut(ThemeTextures::bgSubStands(), 0, 192);
        startVb = shrinkVb = vblankCount - 1; phase = Laid;
        return;
    }
    if (phase != Laid || !first) return;
    if (shrinks) {                                            // as the menu's clipFadeStep() has it
        const u32 since = vblankCount - shrinkVb;
        if (due(since) && (!boxStands || int(ThemeTextures::bgSubCommitSeqDone() - boxTicket) >= 0)) { startVb = vblankCount; goesOver = true; }
        const u32 gone = goesOver ? vblankCount - startVb : 0;
        if (gone < u32(ClipOnto::Melts)) { amount = ClipOnto::melted(gone); homeClipLayerOnto(ClipOnto::at(since), amount); return; }
    }
    const u32 age = vblankCount - startVb;
    if (!shrinks && age < PreviewMotion::ExitFrames) { amount = 32 - PreviewMotion::amount(age, PreviewMotion::ExitFrames); homeClipLayerShow(amount); return; }
    homeClipLayerOff();
    BG_PALETTE_SUB[0] = under;
    amount = 0; phase = Off; layer = false; ontoEnds();
}
// Without a layer the same picture, dot for dot, is mixed into the sprites themselves (PreviewMotion::layer). A whole one takes nearly half of
// a refresh, and the row below is drawn in the same handler. So on its way out, every other refresh, it is made in bands: at the handler's end
// those of the next picture that the beam has shown already (or that nothing shows), in the next blank the rest, ahead of the beam.
// On its way in nothing else moves: every refresh, all of it in the blank.
constexpr unsigned Every = 2;
constexpr int Bands = 12, BandRows = 192 / Bands;
static unsigned leaves(u32 age) { return from * (32 - PreviewMotion::amount(age, PreviewMotion::ExitFrames)) / 32; }
// May band b be written while the beam is at this line? While the clip still stands (Turn) its page lies over the picture's blocks: rows 0-127 of
// page 0 over the picture's rows 0-63, its rows 128-191 over rows 64-127; rows 0-127 of page 1 over rows 128-191 (topSprites.h).
static bool bandFree(int b, int line) {
    if (phase == Out) return line < 192 && line >= (b + 1) * BandRows;
    const bool below = b * BandRows >= 128;
    if (topClipShown()) return !below || (line >= 128 && line < 192);
    return below || (b * BandRows < 64 && line >= 128 && line < 192);
}
// The bands that lie over what the clip's page still shows. With one of them made the clip can't stand for another picture.
static unsigned overPage() { return topClipShown() ? 0xF00 : 0x00F; }
static void bandsRest() {
    for (int b = 0; b < Bands; ++b) if (!(made >> b & 1)) {
        int end = b + 1;
        while (end < Bands && !(made >> end & 1)) ++end;
        mix(next, b * BandRows, end * BandRows);
        b = end;
    }
    made = 0; amount = next; mixedVb = vblankCount;
}
static bool stageWaits() { return ThemeTextures::stageHalfDrawn() && vblankCount - mixedVb < 8; }    // the first thread is drawing: the last picture stands. Not for ever
// Every refresh a picture, all of it ahead of the beam. Where the clip is not seen through that is two look-ups a word, and what has to be made gets
// smaller with it: the place it had the refresh before, and all of the stage whenever something was drawn there.
static void onto() {
    const u32 since = vblankCount - shrinkVb;
    const bool half = ThemeTextures::stageHalfDrawn();
    if (phase == Hold) { topClipOff(under); phase = Onto; anew = true; stageSeq = ThemeTextures::bgSubCommitSeqPending(); }
    if (due(since) && !half) { startVb = vblankCount; goesOver = true; }
    const u32 gone = goesOver ? vblankCount - startVb : 0;
    if (gone >= u32(ClipOnto::Melts)) { topPut(ThemeTextures::bgSubStands(), 0, 192); amount = 0; phase = Off; ontoEnds(); return; }
    if (const u32 seq = ThemeTextures::bgSubCommitSeqPending(); seq != stageSeq && !half) { anew = true; stageSeq = seq; }
    const auto at = ClipOnto::at(since);
    amount = ClipOnto::melted(gone); mixedVb = vblankCount;
    place(at, (amount + 1) / 2 * 2, anew ? 0 : was.top, anew ? 192 : was.bottom, anew ? 0 : was.left & ~63, anew ? 256 : (was.right + 63) & ~63);
    was = at; anew = false;
}
// Only the sixty-fours that are not the same in both: a picture, a box and their shadows are half of the stage.
static void melts() {
    const u16 *const to = ThemeTextures::bgSubStands() + StageTop * 256;
    if (phase == Stands) {
        const u32 since = vblankCount - shrinkVb;
        if ((!boxStands && since < u32(ClipOnto::Patience)) || (ThemeTextures::stageHalfDrawn() && since < 2 * u32(ClipOnto::Patience))) return;
        for (int y = 0; y < 192 - StageTop; ++y) {
            unsigned bits = 0;
            for (int part = 0; part < 4; ++part) {
                const u32 *a = reinterpret_cast<const u32 *>(before + y * 256 + part * 64), *b = reinterpret_cast<const u32 *>(to + y * 256 + part * 64);
                for (int i = 0; i < 32; ++i) if (a[i] != b[i]) { bits |= 1 << part; break; }
            }
            differs[y] = bits;
        }
        startVb = vblankCount; phase = Melts;
        return;
    }
    const u32 gone = vblankCount - startVb;
    if (gone >= u32(ClipOnto::Melts)) { topPut(ThemeTextures::bgSubStands(), 0, 192); amount = 0; phase = Off; ontoEnds(); return; }
    if (ThemeTextures::stageHalfDrawn()) return;
    static u32 piece[32] __attribute__((aligned(32)));
    u32 M = 0xFC1F83E0u; asm("mvn %0, %0" : "+r"(M));      // (as in previewMotion.h)
    const unsigned of = ClipOnto::melted(gone);
    for (int y = 0; y < 192 - StageTop; ++y) for (int part = 0; part < 4; ++part) if (differs[y] >> part & 1) {
        const int at = y * 256 + part * 64;
        PreviewMotion::meltWords(piece, reinterpret_cast<const u32 *>(before + at), reinterpret_cast<const u32 *>(to + at), 32, of, M);
        armCopyMem32(const_cast<u32 *>(topRow(part * 64, y + StageTop)), piece, 128);
    }
}
// Its front, larger by the refresh, out of the stage's copy, which nobody draws in meanwhile; then the clip's picture as high as the screen, wider and wider.
static void boxAt(int age) {
    const auto put = [](int x, int y, const u32 *dots) { armCopyMem32(const_cast<u32 *>(topRow(x, y)), dots, 128); };
    if (age <= PreviewMotion::Grows::Steps) { middle = false; PreviewMotion::grown(ThemeTextures::bgSubStands(), [](int r) { return frame + sourceOf(r) * 256; }, own, box, age, ClipFadeFront, phase == Sinks, put); return; }
    const int open = age - PreviewMotion::Grows::Steps, side = (256 - ClipFadeFront) / 2, in = side - side * open * open * (3 * Opening - 2 * open) / (Opening * Opening * Opening);
    auto at = PreviewMotion::layerLies(32); at.left = in; at.right = 256 - in;
    if (!middle) { place(at, 32, 0, 192, 0, 256); middle = true; } else for (int y = 0; y < 192; y += 16) { place(at, 32, y, y + 16, 0, 64); place(at, 32, y, y + 16, 192, 256); }
}
static void clipUp() {                                       // it covers the stage: the frame itself, every row of it, takes its place
    topClipPalette(own);
    topClipWrite(1, frame, 0, 8);
    topClipShow(1);
    amount = 32; phase = Off; landed = true;
    gamePreviewClipLanded();
}
static void go() {
    const int line = REG_VCOUNT;
    const bool ahead = line >= 192 && line < 250;
    if (phase == Grow) {
        if (!ahead || ThemeTextures::stageHalfDrawn()) return;
        const int age = vblankCount - startVb;
        if (age > Whole) { clipUp(); return; }
        amount = 32 * age / Whole; mixedVb = vblankCount;
        if (age) boxAt(age);
        return;
    }
    if (phase == Sinks) {                                    // twice as fast, and only while that box is in the copy
        if (!ahead) return;
        const int age = sunk - 2 * int(vblankCount - startVb);
        if (age > 0 && ThemeTextures::bgSubCommitSeqPending() == boxSeq && !ThemeTextures::stageHalfDrawn()) { boxAt(age); amount = 32 * age / Whole; return; }
        if (ThemeTextures::stageHalfDrawn() && vblankCount - startVb < 30) return;
        topPut(ThemeTextures::bgSubStands(), 0, 192); amount = 0; phase = Off;
        return;
    }
    if (phase == Onto || (phase == Hold && shrinks)) { if (ahead) onto(); return; }
    if (phase == Stands || phase == Melts) { if (ahead) melts(); return; }
    if (phase == Hold) {
        if (vblankCount - startVb >= 30) { held = false; phase = WantOut; }    // nobody said so
        return;
    }
    const bool wait = stageWaits();
    if (phase == WantIn) {
        if (wait) return;
        topClipWrite(1, frame, 8, TopOams);                  // a third of its page where nothing lies
        startVb = vblankCount; amount = 0; phase = grows ? Grow : In;
        return;
    }
    if (phase == In) {
        const u32 age = vblankCount - startVb;
        if (age < PreviewMotion::IntroFrames) {
            if (wait) return;
            amount = PreviewMotion::amount(age, PreviewMotion::IntroFrames); mixedVb = vblankCount;
            mix(amount, 0, 192);
            return;
        }
        if (!ahead) return;
        clipUp();
        return;
    }
    if (phase == WantOut) {
        if (held) { phase = Hold; return; }
        rowsTake();
        made = 0; startVb = mixedVb = vblankCount; phase = Turn;       // it stands for this picture, as in the menu
        return;
    }
    if (phase == Turn) {
        if (line < 192 || ((wait || !ahead) && !(made & overPage()))) return;
        if (!made) next = leaves(vblankCount - startVb);
        topClipOff(under);
        phase = Out;
        bandsRest();
        return;
    }
    if (phase != Out || (wait && !made)) return;             // (a picture that is begun is made whole: with the wait it stood in two strengths)
    const u32 age = vblankCount - startVb;
    if (age < PreviewMotion::ExitFrames) {
        if (vblankCount - mixedVb < Every) return;
        if (!made) next = leaves(age);
        bandsRest();
        return;
    }
    topPut(ThemeTextures::bgSubStands(), 0, 192);
    amount = made = 0; phase = Off;
}
void clipFadeVBlank() {
    if (layer || (phase != Turn && phase != Out) || stageWaits()) return;
    const u32 at = vblankCount + 1;                          // the blank it is for
    if (at - startVb >= PreviewMotion::ExitFrames || (phase == Out && at - mixedVb < Every)) return;
    if (!made) next = leaves(at - startVb);
    for (int go = 0; go < 2; ++go) for (int b = 0; b < Bands; ++b) {
        const int line = REG_VCOUNT;
        if (line >= 176 && line < 192) return;               // the next blank is near
        if (made >> b & 1 || !bandFree(b, line)) continue;
        mix(next, b * BandRows, (b + 1) * BandRows);
        made |= 1u << b;
    }
}
// First thing in the blank.
void clipFadeStep() { if (layer) layerGo(true); }
void clipFadeTop() { if (layer) layerGo(false); else go(); }
#endif

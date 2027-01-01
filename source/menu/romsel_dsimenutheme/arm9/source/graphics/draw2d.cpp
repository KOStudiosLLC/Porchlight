// The bottom screen drawn with sprites and plain layers (see draw2d.h).
#ifndef HG_PAINTED
#include "../homePaper.h"
#include "themeCircle.h"
#include "draw2d.h"
#include "tilePageMenu.h"
#include "../navSpriteBudget.h"
#include "common/tonccpy.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

volatile D2Stats d2Stats = {};
#ifdef D2_LIMITS
#include <calico.h>
// Test builds only: where each frame's drawing time went, by this drawing's own frame count. Four words a
// frame, times in system ticks (1.91 us): texture changes applied; the scene built (d2Begin to d2End);
// pieces drawn (low byte) and sweeps (high byte); the time inside piece drawing alone.
extern "C" { volatile u16 d2Prof[4096][4] = {}; }
namespace { u32 profTex, profScene, profCells, profVb, profRender, profSweeps; u64 profSceneStart; inline u16 prof16(u32 v) { return v > 0xFFFF ? 0xFFFF : v; } }
#define D2_PROF(x) x
#else
#define D2_PROF(x)
#endif

#include "scrollMeasure.h"
#include "../quickSwapPage.h"
#if defined(HOME_GUEST_HW) || QUICK_SWAP_MENU
#define D2_SLIDES 1           // the whole picture can stand lower down, and another page in its place
#endif
#ifdef HOME_GUEST_HW
#include "homeGuestRuntime.h"
#include "topSprites.h"
#include "../homeGuest/menuHome.h"
#endif
#include "pageCompose.h"
#include "memoryFirst.h"
static u16 layerRight = 0;    // and to the first one's sideways, while the wide tiles have it
static u16 scrollNow[2];      // what Home last wrote to the two layers' vertical scroll words (they cannot be read back)
#ifdef D2_SLIDES
static int slideDy;           // how far down the whole picture stands (d2Slide)
#else
constexpr int slideDy = 0;
#endif
static inline void scrollWrite() {
    REG_BG1VOFS = (scrollNow[0] - slideDy) & 511;
    REG_BG2VOFS = (scrollNow[1] - slideDy) & 511;
}
#if QUICK_SWAP_MENU
static void backSlides();     // the folder's back is a layer of its own in the menu: it goes along (backShow)
#endif
namespace {
// ------------------------------------------------------------------ memory map
// Sprite memory: block A at 0x06400000 (tile sprites, 1D mapping in 128-byte
// units: the effects, footer and SELECT art in the first 16 KiB exactly as
// before, cut pieces after it) and block B at 0x06420000 (the base picture as
// twelve 64x64 bitmap blocks, 1D bitmap mapping in 256-byte units).
constexpr uintptr_t ObjBase = 0x06400000;
constexpr int CellFirstUnit = NAV_SPRITE_MAIN_LEGACY_BYTES / 128;   // first 128-byte unit of cut pieces
constexpr uintptr_t BaseBlocks = 0x06420000;
constexpr int BaseTile = 512, BaseTileStep = 32;                    // 256-byte units: 0x20000/256, 8 KiB a block
// Layer memory. Block D at 0x06020000: the two text pages, 768 tiles of 64
// bytes each, and after each page its clear tile (number 768).
// Block E at 0x06000000: the text map, the panel map (32x64 entries each) and
// the panel's tiles (a clear one, then up to 768 of 32 bytes).
constexpr uintptr_t BgBase = 0x06000000;
constexpr int TextCharBase[2] = {8, 12}, TextMapBase = 0, TextClearTile = 768;
#ifdef START_PICTURE
#define TEXT_PAGE(page) (startPictureUp ? 0 : (page) & 1)     // the second page is the picture's
#else
#define TEXT_PAGE(page) ((page) & 1)
#endif
constexpr int PanelCharBase = 1, PanelMapBase = 2, PanelMaxTiles = 768;
#if !defined(HOME_GUEST) && !defined(D2_LIMITS)
#define D2_STILL 1
#endif
// The screen as a still picture (d2StillTake): it lies in block D, and the words, both pages the same one, where the panel's tiles were.
enum : u8 { StillOff, StillWanted, StillTaken, StillShown, StillGone };
#ifdef D2_STILL
volatile u8 still = StillOff;
inline bool stillWords() { return still >= StillTaken; }
bool panelWaits = false;
#else
constexpr bool stillWords() { return false; }
#endif
inline int textBase(int page) { return stillWords() ? PanelCharBase : TextCharBase[TEXT_PAGE(page)]; }
inline int textNote(int page) { return stillWords() ? 0 : TEXT_PAGE(page); }   // whose note of its rows (textInk): there is one page then
constexpr int PanelPaletteRow = 14;      // layer palette entries 224..239; text uses 0..86 and 254, 255

// The 3D chip read its textures once a frame, at line 215: a change made in
// lines 192..214 was in the next picture, any other in the one after. The same
// here: such a change is applied at once, any other at the next d2VBlank.
inline bool beforeRender() { const int line = REG_VCOUNT; return line >= 192 && line < 215; }

// ------------------------------------------------------------------ textures
constexpr int MaxTex = 96;
constexpr u16 FillOwner = 0xFFFF;
enum : u8 { KeptNot, KeptHeap, KeptStore };
constexpr int FillSub = 15;
struct Tex {
    bool used;
    u8 kept;            // where a copy of its pixels lives: KeptNot (the caller's), KeptHeap, KeptStore
    u8 unit, units;     // KeptStore: its 512-byte units
    u8 sub;             // which 16-colour run of an extended palette its pieces use
    u16 w, h;           // dots
    const u8 *data;     // 4 bits a dot, row-major, w/2 bytes a row
    u32 bytes;
};
Tex tex[MaxTex];
u8 nextSub = 0;
u32 texBytes = 0;
u32 pixDirty[(MaxTex + 31) / 32], palTexDirty[(MaxTex + 31) / 32];
bool texDirtyAny = false;

// The menu's heap is nearly full (a few hundred KiB free, and a cheat list takes most of that), so the
// tables that are only ever written 16 or 32 bits at a time live in bank G, mapped as plain memory
// (16 KiB, 0x3600 used). Video memory takes no single-byte writes: nothing with a byte field goes here.
constexpr uintptr_t TableBase = 0x06894000;
struct PalEnt { u16 owner, colour; u32 scene; };
// (0x0000..0x03FF: free)
u16 *const cellHash = reinterpret_cast<u16 *>(TableBase + 0x0400);       // 1024 entries
PalEnt (*const palEnt)[16] = reinterpret_cast<PalEnt (*)[16]>(TableBase + 0x0C00);   // 16 x 16
u16 *const panelMap = reinterpret_cast<u16 *>(TableBase + 0x1400);       // 24 x 32: the panel layer's map as built
u16 *const panelSeen = reinterpret_cast<u16 *>(TableBase + 0x1A00);      // 2048: used while the panel's tiles are made
u16 (*const texPal)[16] = reinterpret_cast<u16 (*)[16]>(TableBase + 0x2A00);          // a texture's 16 colours
constexpr uintptr_t TableEnd = TableBase + 0x2A00 + MaxTex * 32;

// ------------------------------------------------------------------ cut pieces ("cells")
constexpr int MaxCells = 256, HashSize = 1024;
constexpr u16 NoCell = 0xFFFF;
struct Cell {
    u16 owner;          // texture number, FillOwner, or 0 when free
    s16 u, v;
    u8 w, h;            // 1..64
    u8 pw, ph;          // the sprite's size
    u16 unit, units;
    u32 scene;          // the last scene that drew it
};
Cell cells[MaxCells];
u32 unitMap[1024 / 32];          // one bit a 128-byte unit of block A; set = taken
int cellCount = 0, unitsUsed = 0;

// ------------------------------------------------------------------ extended sprite palettes
// 16 palettes of 256 = 16 runs of 16 each. Two generations of 8 palettes: a
// scene takes new runs only in its own generation, so the scene on screen
// keeps its colours until the next one is shown.
u16 palDirty[16];                // a bit a run: to be written at the next blank
bool palDirtyAny = false;

// ------------------------------------------------------------------ the scene being built, and the one waiting
constexpr int BaseObjs = NAV_SPRITE_MAIN_BASE_OAMS;
constexpr int UnderFirst = NAV_SPRITE_MAIN_UNDER_OAM, UnderMax = NAV_SPRITE_MAIN_UNDER_OAMS;
constexpr int OverFirst = NAV_SPRITE_MAIN_OVER_OAM, OverMax = NAV_SPRITE_MAIN_OVER_OAMS;
struct Obj { u16 a0, a1, a2; };
Obj buildUnder[UnderMax], buildOver[OverMax];
int nUnder = 0, nOver = 0;
bool building = false, overPanel = false;
u16 tint = 0x7FFF;
u32 scene = 0;                   // number of the scene being built / last built
struct PanelState { bool visible; s16 y; u16 tint; s8 cutRow; };   // cutRow: the 16-line row of the panel drawn as sprites, or -1
PanelState buildPanel = {false, -192, 0x7FFF, -1};
#if !defined(HOME_GUEST)
#define D2_BACK 1
#define D2_BACK_LAYER 1
// The folder's back: layer 0, and layer 3 for the one that leaves. Block E has 6 KiB between the words' map (d2UnderTake) and the panel's
// tiles: a map for each of the two sets of colours, then 64 tiles.
constexpr int BackMapBase = 5, BackFirst = 0x3800 / 32, BackTiles = 64, BackPaletteRow = 8, BackRows = 10;   // layer palette entries 128..159
struct BackState { s16 x, y; u16 tint; s8 which; };                 // which: -1: not there
constexpr BackState NoBack = {0, 0, 0x7FFF, -1};
BackState buildBack[2] = {NoBack, NoBack}, waitBack[2] = {NoBack, NoBack};
u16 backColours[2][16];
bool backMade = false, wordsBehind = false;                         // wordsBehind: a sheet's words have layer 3 (d2UnderShow)
#elif defined(HOME_GUEST_HW)
#define D2_BACK 1
// The folder's back beside a game: the menu's layers 0 and 3 and the windows' edges hold what is the game's (homeGuestAbi.h, 6c). Here it is sprites,
// the hindmost of all pieces. Only what is seen of it: 64 lines from BackLead lines over its first on; below them the folder's front covers it.
constexpr int BackLead = 14, BackLines = 64;
struct BackState { s16 x, y; u16 tint; s8 which; };                 // which: -1: not there
constexpr BackState NoBack = {0, 0, 0x7FFF, -1};
BackState buildBack[2] = {NoBack, NoBack};
u8 *backDots = nullptr;                                             // 256 x 64 of 4 bits, from the first folder on
int backTex[2] = {};                                                // the same dots under the colours of each of the two
#endif

Obj waitUnder[UnderMax], waitOver[OverMax];
int waitNUnder = 0, waitNOver = 0, shownNUnder = 0, shownNOver = 0;
PanelState waitPanel = {false, -192, 0x7FFF, -1};
volatile bool waiting = false;
u32 waitScene = 0, shownScene = 0;

// ------------------------------------------------------------------ whose dots a texture holds
// texOwner: of the dots in the cut pieces now; texOwnerNext: of the dots that the next applied change brings.
u32 texOwner[MaxTex], texOwnerNext[MaxTex];
u32 expectNow = 0;
constexpr int MaxGuards = 24;    // sprites of one scene drawn for a named tile (six icons, their cut halves, a few more)
struct Guard { u8 oam, tex; u16 a0; u32 expect; };   // oam: place in its build list (bit 7: over the panel), then the sprite number
Guard guardBuild[MaxGuards], guardWait[MaxGuards], guardShown[MaxGuards];
int nGuardBuild = 0, nGuardWait = 0, nGuardShown = 0;

// ------------------------------------------------------------------ the dialog panel
int panelTex = 0;                // texture prepared as the panel (0: none)
u16 panelTint = 0x7FFF;
bool panelOnLayer = false, panelPalDirty = false;
int panelCutShown = -1;          // the 16-line row whose map entries are cleared now

// ------------------------------------------------------------------ base picture and text
int baseDim = 0;
bool dimDue = false;             // the dimming changed too late in a frame: its sprites get it in the next blank (d2VBlank)
u16 backdrop = 0;
int textShown = D2TextPageA;

inline int irqOff() { return enterCriticalSection(); }
inline void irqBack(int s) { leaveCriticalSection(s); }

// ================================================================== colours
// The 3D chip's rule for a textured dot under a vertex colour, then to the
// 5 bits a palette holds: never brighter than the 3D dot, at most one step
// (of 63) darker.
inline u32 six(u32 five) { return five ? five * 2 + 1 : 0; }
inline u32 modulate5(u32 texel5, u32 tint5) {
    const u32 t = six(texel5), v = six(tint5);
    return (((t + 1) * (v + 1) - 1) >> 6) >> 1;
}
u16 tinted(u16 colour, u16 by) {
    if ((by & 0x7FFF) == 0x7FFF) return colour & 0x7FFF;
    return modulate5(colour & 31, by & 31) | modulate5((colour >> 5) & 31, (by >> 5) & 31) << 5
         | modulate5((colour >> 10) & 31, (by >> 10) & 31) << 10;
}

// Writes every run marked. Only in the blank: the palettes leave the sprites for the moment of the write.
#ifdef WIDE_TILES
const u16 *ownColours = nullptr;
#endif
void palFlush() {
    if (!palDirtyAny) return;
    palDirtyAny = false;
    if (REG_VCOUNT < 192) ++d2Stats.paletteOutsideBlank;
    const u8 before = VRAM_F_CR;
    VRAM_F_CR = VRAM_ENABLE | VRAM_F_LCD;
#ifdef WIDE_TILES
    if (ownColours) { for (int c = 0; c < 256; ++c) (reinterpret_cast<u16 *>(VRAM_F) + D2OwnPalette * 256)[c] = ownColours[c]; ownColours = nullptr; }
#endif
    for (int s = 0; s < 16; ++s) {
        u16 mask = palDirty[s];
        if (!mask) continue;
        palDirty[s] = 0;
        for (int sub = 0; mask; ++sub, mask >>= 1) {
            if (!(mask & 1)) continue;
            const PalEnt &e = palEnt[s][sub];
            u16 *dst = reinterpret_cast<u16 *>(VRAM_F) + s * 256 + sub * 16;
            if (e.owner == FillOwner) { dst[1] = e.colour & 0x7FFF; }
            else if (e.owner && e.owner < MaxTex) {
                for (int c = 1; c < 16; ++c) dst[c] = tinted(texPal[e.owner][c], e.colour);
            }
            ++d2Stats.paletteWrites;
        }
    }
    VRAM_F_CR = before;
}
// The extended palette (0..15) that holds this owner's colours under this tint for the scene being built.
int palFor(u16 owner, int sub, u16 colour) {
    const int first = (scene & 1) * 8;
    int spare = -1;
    u32 oldest = 0xFFFFFFFFu;
    for (int s = first; s < first + 8; ++s) {
        PalEnt &e = palEnt[s][sub];
        if (e.owner == owner && e.colour == colour) { e.scene = scene; return s; }
        const u32 age = e.owner ? e.scene : 0;
        if (age != scene && age < oldest) { oldest = age; spare = s; }
    }
    if (spare < 0) return -1;
    PalEnt &e = palEnt[spare][sub];
    e.owner = owner; e.colour = colour; e.scene = scene;
    palDirty[spare] |= 1u << sub;
    palDirtyAny = true;
    return spare;
}
// A texture's colours changed: every palette that holds them is written again.
void palRefresh(u16 owner) {
    const int sub = tex[owner].sub;
    for (int s = 0; s < 16; ++s)
        if (palEnt[s][sub].owner == owner) { palDirty[s] |= 1u << sub; palDirtyAny = true; }
}

// ================================================================== cut pieces
inline u32 hashKey(u16 owner, int u, int v, int w, int h) {
    u32 x = owner * 0x9E3779B1u;
    x ^= (u32(u & 0x3FF) << 22 | u32(v & 0x3FF) << 12 | u32(w - 1) << 6 | u32(h - 1)) * 0x85EBCA6Bu;
    return (x ^ x >> 15 ^ x >> 23) & (HashSize - 1);
}
int unitsAlloc(int n) {
    int run = 0;
    for (int i = CellFirstUnit; i < 1024; ++i) {
        if (!(i & 31) && unitMap[i >> 5] == 0xFFFFFFFFu) { run = 0; i += 31; continue; }
        if (unitMap[i >> 5] & (1u << (i & 31))) { run = 0; continue; }
        if (++run == n) {
            const int first = i - n + 1;
            for (int k = first; k <= i; ++k) unitMap[k >> 5] |= 1u << (k & 31);
            unitsUsed += n;
            if (unitsUsed > d2Stats.cellUnitsPeak) d2Stats.cellUnitsPeak = unitsUsed;
            return first;
        }
    }
    return -1;
}
void unitsFree(int first, int n) {
    for (int k = first; k < first + n; ++k) unitMap[k >> 5] &= ~(1u << (k & 31));
    unitsUsed -= n;
}
void hashRebuild() {
    for (int i = 0; i < HashSize; ++i) cellHash[i] = NoCell;
    for (int i = 0; i < MaxCells; ++i) {
        const Cell &c = cells[i];
        if (!c.owner) continue;
        u32 h = hashKey(c.owner, c.u, c.v, c.w, c.h);
        while (cellHash[h] != NoCell) h = (h + 1) & (HashSize - 1);
        cellHash[h] = i;
    }
}
void cellFree(Cell &c) { unitsFree(c.unit, c.units); c.owner = 0; --cellCount; }
// Drops every piece that neither the scene on screen, the one waiting nor the one being built uses.
// all: and the pieces cut ahead (d2Ahead). They are a help only: the blank takes their room back before a sprite is missing.
void cellSweep(bool all = false) {
    const u32 keep = shownScene;     // the waiting scene, if any, is newer
    for (int i = 0; i < MaxCells; ++i)
        if (cells[i].owner && (cells[i].scene < keep || (all && cells[i].scene > scene))) cellFree(cells[i]);
    hashRebuild();
    D2_PROF(++profSweeps;)
    ++d2Stats.cellSweeps;
}

// The smallest sprite shape that holds w x h dots.
struct Shape { u8 w, h, shape, size; };
const Shape shapes[12] = {
    {8, 8, 0, 0}, {16, 8, 1, 0}, {8, 16, 2, 0}, {16, 16, 0, 1}, {32, 8, 1, 1}, {8, 32, 2, 1},
    {32, 16, 1, 2}, {16, 32, 2, 2}, {32, 32, 0, 2}, {64, 32, 1, 3}, {32, 64, 2, 3}, {64, 64, 0, 3}};
const Shape &shapeFor(int w, int h) {
    for (const Shape &s : shapes) if (s.w >= w && s.h >= h) return s;
    return shapes[11];
}
const Shape &shapeOf(int pw, int ph) {
    for (const Shape &s : shapes) if (s.w == pw && s.h == ph) return s;
    return shapes[11];
}

// Making a piece's picture is the costly step of a frame in which a row of tiles changes (a dozen new pieces
// in one blank), so it reads the source a word at a time, keeps everything in registers and runs as ARM code:
// one read and two writes of video memory for eight dots.
#define D2_ARM __attribute__((target("arm")))
// Four dots of 4 bits (the first lowest) to four bytes; a dot that is not clear takes the palette run `sub`.
D2_ARM inline u32 dots4(u32 x, u32 sub) {
    x = (x | x << 8) & 0x00FF00FFu;
    x = (x | x << 4) & 0x0F0F0F0Fu;
    return x | ((x + 0x0F0F0F0Fu) & 0x10101010u) * sub;
}
D2_ARM __attribute__((noinline)) void cellRender(const Cell &c) {
    D2_PROF(++profCells; const u64 profT0 = tickGetCount();)
    u32 *const base = reinterpret_cast<u32 *>(ObjBase + c.unit * 128);
    const int tilesW = c.pw >> 3;
    const bool fill = c.owner == FillOwner;
    const Tex *const t = fill ? nullptr : &tex[c.owner];
    const u32 sub = fill ? FillSub : t->sub;
    // The dots of the piece that the source has: columns x0..x1-1 of rows y0..y1-1. All others are clear.
    int x0 = 0, x1 = c.w, y0 = 0, y1 = c.h;
    if (!fill) {
        if (!t->data) x1 = 0;
        if (c.u < 0) x0 = -c.u;
        if (c.u + x1 > t->w) x1 = t->w - c.u;
        if (c.v < 0) y0 = -c.v;
        if (c.v + y1 > t->h) y1 = t->h - c.v;
    }
    if (x1 <= x0) y1 = y0;
    const int tileEnd = (x1 + 7) >> 3;                   // tiles 0..tileEnd-1 hold dots of the source
    for (int y = 0; y < c.ph; ++y) {
        u32 *dst = base + ((y >> 3) * tilesW) * 16 + (y & 7) * 2;
        int tx = 0;
        if (y >= y0 && y < y1) {
            if (fill) {
                for (; tx < tileEnd; ++tx, dst += 16) {
                    u32 bits = 0x11111111u;
                    const int keep = x1 - tx * 8;
                    if (keep < 8) bits &= (1u << (keep * 4)) - 1;
                    dst[0] = dots4(bits & 0xFFFF, sub); dst[1] = dots4(bits >> 16, sub);
                }
            } else if (c.u >= 0) {
                // The row as a stream of whole words: `shift` bits of the first word come before the piece.
                const uintptr_t first = reinterpret_cast<uintptr_t>(t->data) + (c.v + y) * (t->w >> 1) + (c.u >> 1);
                const u32 *wp = reinterpret_cast<const u32 *>(first & ~uintptr_t(3));
                const int shift = (first & 3) * 8 + (c.u & 1) * 4, have = 32 - shift;
                u32 cur = shift ? *wp++ >> shift : 0;
                for (; tx < tileEnd; ++tx, dst += 16) {
                    const int keep = x1 - tx * 8;        // dots of this tile the source has (8 or more: all)
                    u32 bits;
                    if (!shift) bits = *wp++;
                    else if (keep * 4 > have) { const u32 next = *wp++; bits = cur | next << have; cur = next >> shift; }
                    else bits = cur;                     // the last tile, and its dots are all in hand
                    if (keep < 8) bits &= (1u << (keep * 4)) - 1;
                    dst[0] = dots4(bits & 0xFFFF, sub); dst[1] = dots4(bits >> 16, sub);
                }
            } else {
                // A piece that starts left of its texture (not seen in any recorded walk): dot by dot.
                const u8 *src = t->data + (c.v + y) * (t->w >> 1);
                for (; tx < tileEnd; ++tx, dst += 16) {
                    u32 bits = 0;
                    for (int d = 0; d < 8; ++d) {
                        const int x = tx * 8 + d, su = c.u + x;
                        if (x >= x0 && x < x1) bits |= u32((src[su >> 1] >> ((su & 1) * 4)) & 15) << (d * 4);
                    }
                    dst[0] = dots4(bits & 0xFFFF, sub); dst[1] = dots4(bits >> 16, sub);
                }
            }
        }
        for (; tx < tilesW; ++tx, dst += 16) { dst[0] = 0; dst[1] = 0; }
    }
    ++d2Stats.cellsBuilt;
    D2_PROF(profRender += u32(tickGetCount() - profT0);)
}

// The piece that shows the w x h dots at (u, v) of an owner; built when new. nullptr: no memory.
Cell *cellFor(u16 owner, int u, int v, int w, int h) {
    u32 slot = hashKey(owner, u, v, w, h);
    for (;;) {
        const u16 i = cellHash[slot];
        if (i == NoCell) break;
        Cell &c = cells[i];
        if (c.owner == owner && c.u == u && c.v == v && c.w == w && c.h == h) { c.scene = scene; return &c; }
        slot = (slot + 1) & (HashSize - 1);
    }
    const Shape &s = shapeFor(w, h);
    const int units = (s.w * s.h + 127) / 128;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const int unit = cellCount < MaxCells ? unitsAlloc(units) : -1;
        if (unit >= 0) {
            int i = 0;
            while (cells[i].owner) ++i;
            Cell &c = cells[i];
            c.owner = owner; c.u = u; c.v = v; c.w = w; c.h = h;
            c.pw = s.w; c.ph = s.h; c.unit = unit; c.units = units; c.scene = scene;
            ++cellCount;
            slot = hashKey(owner, u, v, w, h);
            while (cellHash[slot] != NoCell) slot = (slot + 1) & (HashSize - 1);
            cellHash[slot] = i;
            cellRender(c);
            return &c;
        }
        if (attempt < 2) cellSweep(attempt);
    }
    return nullptr;
}
// A piece cut before a scene asks for it. It carries the number of a scene to come: no sweep takes it until then, and the first scene that
// draws it writes its own. Never a sweep here and never the last room: that belongs to the blank. True: it is there.
constexpr u32 AheadScenes = 40;
constexpr int AheadSpare = 160, AheadSpareCells = 48;
// Pieces nobody shows any more lie there until a blank needs their room, so at rest there is none for a piece ahead: it asks, the next
// refresh interrupt clears them when all else is done (d2Last), and the piece is cut when it is asked for again.
bool roomAsked = false;
void cellRoom() { if (roomAsked) { roomAsked = false; cellSweep(); } }
bool cellAhead(u16 owner, int u, int v, int w, int h) {
    u32 slot = hashKey(owner, u, v, w, h);
    for (; cellHash[slot] != NoCell; slot = (slot + 1) & (HashSize - 1)) {
        Cell &c = cells[cellHash[slot]];
        if (c.owner == owner && c.u == u && c.v == v && c.w == w && c.h == h) {
            if (c.scene > scene || c.scene < shownScene) c.scene = scene + AheadScenes;   // still ahead, or lying there from an earlier time: asked for again it stays
            return true;
        }
    }
    const Shape &s = shapeFor(w, h);
    const int units = (s.w * s.h + 127) / 128;
    if (cellCount + AheadSpareCells >= MaxCells || CellFirstUnit + unitsUsed + units + AheadSpare > 1024) { roomAsked = true; ++d2Stats.aheadNoRoom; return false; }
    const int unit = unitsAlloc(units);
    if (unit < 0) { roomAsked = true; ++d2Stats.aheadNoRoom; return false; }
    int i = 0;
    while (cells[i].owner) ++i;
    Cell &c = cells[i];
    c.owner = owner; c.u = u; c.v = v; c.w = w; c.h = h;
    c.pw = s.w; c.ph = s.h; c.unit = unit; c.units = units; c.scene = scene + AheadScenes;
    ++cellCount;
    cellHash[slot] = i;
    cellRender(c);
    ++d2Stats.cellsAhead;
    return true;
}
// A texture's dots changed (draw its pieces again where they are) or it is gone (drop them).
u32 dropScene = 0;   // up to this scene a picture may still show pieces whose texture is gone: d2Ahead() leaves their room alone so long
void cellsOf(u16 owner, bool drop) {
    bool any = false;
    for (int i = 0; i < MaxCells; ++i) {
        if (cells[i].owner != owner) continue;
        if (drop) { if (cells[i].scene >= shownScene && cells[i].scene <= scene) dropScene = scene; cellFree(cells[i]); any = true; }
        else cellRender(cells[i]);
    }
    if (any) hashRebuild();
}

// ================================================================== the scene
void emit(u16 owner, int ox, int oy, const Cell &c, int flip, int palette) {
    Obj *o;
    // No room left to watch a sprite drawn for a named tile: it is not drawn.
    if (expectNow && nGuardBuild >= MaxGuards) { ++d2Stats.dropped; return; }
    if (overPanel) { if (nOver >= OverMax) { ++d2Stats.dropped; return; } o = &buildOver[nOver++]; }
    else { if (nUnder >= UnderMax) { ++d2Stats.dropped; return; } o = &buildUnder[nUnder++]; }
    const Shape &s = shapeOf(c.pw, c.ph);
    o->a0 = s.shape << 14 | (oy & 255) | ATTR0_COLOR_256;
    o->a1 = s.size << 14 | (ox & 511) | ((flip & GL_FLIP_H) ? ATTR1_FLIP_X : 0) | ((flip & GL_FLIP_V) ? ATTR1_FLIP_Y : 0);
    o->a2 = c.unit | (overPanel ? 1 : 2) << 10 | palette << 12;
    if (expectNow) guardBuild[nGuardBuild++] = {u8(overPanel ? 0x80 | (nOver - 1) : nUnder - 1), u8(owner), o->a0, expectNow};
}
// Every watched sprite on screen: shown if its texture holds the dots of the tile it was drawn for.
void guardEnforce() {
    for (int i = 0; i < nGuardShown; ++i) {
        const Guard &g = guardShown[i];
#ifdef D2_OWNER_CONTROL
        OAM[g.oam * 4] = g.a0;
#else
        const u32 has = texOwner[g.tex];
        OAM[g.oam * 4] = has == g.expect || has == D2OwnerStandIn ? g.a0 : u16(ATTR0_DISABLED);
#endif
    }
}
#ifdef WIDE_TILES
D2Row *rowAsked = nullptr, *rowTakes = nullptr;   // the next scene is written down there; the scene being built is
#endif
// One rectangle of an owner's dots, split into sprites.
void piece(u16 owner, int sub, u16 colour, int x, int y, int flip, int u0, int v0, int W, int H) {
#ifdef WIDE_TILES
    if (rowTakes && W > 0 && H > 0 && x < 256 + D2Row::Beside && x + W > -D2Row::Beside && y < 192 && y + H > 0) {
        if (rowTakes->n < D2Row::Most) rowTakes->is[rowTakes->n++] = {expectNow, s16(x), s16(y), s16(u0), s16(v0), s16(W), s16(H), owner, colour, u8(sub), u8(flip), overPanel};
        else rowTakes->whole = false;
    }
#endif
    if (W <= 0 || H <= 0 || x >= 256 || y >= 192 || x + W <= 0 || y + H <= 0) return;
    int palette = -2;
    for (int cy = 0; cy < H; cy += 64) {
        const int ch = H - cy < 64 ? H - cy : 64;
        const int sy = (flip & GL_FLIP_V) ? y + H - cy - ch : y + cy;
        if (sy >= 192 || sy + ch <= 0) continue;
        for (int cx = 0; cx < W; cx += 64) {
            const int cw = W - cx < 64 ? W - cx : 64;
            const int sx = (flip & GL_FLIP_H) ? x + W - cx - cw : x + cx;
            if (sx >= 256 || sx + cw <= 0) continue;
            if (palette == -2) palette = palFor(owner, sub, colour);
            if (palette < 0) { ++d2Stats.dropped; return; }
            Cell *c = cellFor(owner, u0 + cx, v0 + cy, cw, ch);
            if (!c) { ++d2Stats.dropped; continue; }
            // A mirrored sprite mirrors its unused margin too: the dots end at its far edge.
            emit(owner, (flip & GL_FLIP_H) ? sx - (c->pw - cw) : sx, (flip & GL_FLIP_V) ? sy - (c->ph - ch) : sy, *c, flip, palette);
        }
    }
}

// ================================================================== the dialog panel's layer
void panelPalette(u16 by) {
    for (int c = 1; c < 16; ++c) BG_PALETTE[PanelPaletteRow * 16 + c] = tinted(texPal[panelTex][c], by);
    panelTint = by;
    panelPalDirty = false;
}
// Below the panel's 192 rows, so on the screen only while it is drawn up or on its way: its lower edge.
constexpr int PanelFootRows = 24;
u8 panelFoot[PanelFootRows * 128];
#ifdef WIDE_TILES
bool layerLent = false;                  // the layer is the wide tiles', who write it in the blank
#endif
// Turns the 256x192 top of a texture into the panel layer's tiles and map.
bool panelBuild(int id) {
    const Tex &t = tex[id];
#ifdef WIDE_TILES
    if (layerLent) return false;
#endif
    if (!t.used || !t.data || t.w != 256 || t.h < 192) return false;
#ifdef D2_STILL
    if (still) { panelWaits = true; return false; }          // the words are in its place
#endif
    u32 *tiles = reinterpret_cast<u32 *>(BgBase + PanelCharBase * 0x4000);
    u16 *map = reinterpret_cast<u16 *>(BgBase + PanelMapBase * 0x800);
    u16 *const seen = panelSeen;   // hash of a tile's words -> tile number
    for (int i = 0; i < 2048; ++i) seen[i] = 0;
    for (int i = 0; i < 8; ++i) tiles[i] = 0;               // tile 0: clear
    int count = 1;
    for (int ty = 0; ty < 24 + PanelFootRows / 8; ++ty) {
        const u8 *const rows = ty < 24 ? t.data + ty * 8 * 128 : panelFoot + (ty - 24) * 8 * 128;
        for (int tx = 0; tx < 32; ++tx) {
            u32 words[8], sum = 0, all = 0;
            for (int l = 0; l < 8; ++l) {
                const u8 *s = rows + l * 128 + tx * 4;
                words[l] = s[0] | s[1] << 8 | s[2] << 16 | u32(s[3]) << 24;
                sum = (sum ^ words[l]) * 0x9E3779B1u + l;
                all |= words[l];
            }
            int tile = 0;
            // The rows a woven sheet goes on in are the ones above turned over (ThemeTextures.cpp): the same tiles, which leaves room for its foot.
            const u16 twin = ty >= 21 && ty < 24 ? panelMap[(41 - ty) * 32 + tx] : 0;
            if (all && twin & 1023 && !(twin & BIT(11))) {
                const u32 *have = tiles + (twin & 1023) * 8;
                bool same = true;
                for (int l = 0; l < 8 && same; ++l) same = have[7 - l] == words[l];
                if (same) { tile = (twin & 1023) | BIT(11); all = 0; }
            }
            if (all) {
                u32 h = (sum ^ sum >> 16) & 2047;
                while (seen[h]) {
                    const u32 *have = tiles + seen[h] * 8;
                    bool same = true;
                    for (int l = 0; l < 8 && same; ++l) same = have[l] == words[l];
                    if (same) { tile = seen[h]; break; }
                    h = (h + 1) & 2047;
                }
                if (!tile) {
                    if (count < PanelMaxTiles) {   // the next one is the first of the words behind the sheet
                        tile = count++;
                        seen[h] = tile;
                        for (int l = 0; l < 8; ++l) tiles[tile * 8 + l] = words[l];
                    } else if (ty < 24) return false;   // no room for the foot alone: it stays clear
                }
            }
            map[ty * 32 + tx] = tile | PanelPaletteRow << 12;
            if (ty < 24) panelMap[ty * 32 + tx] = map[ty * 32 + tx];
        }
    }
    for (int i = (24 + PanelFootRows / 8) * 32; i < 64 * 32; ++i) map[i] = 0;
    panelCutShown = -1;
    d2Stats.panelTiles = count - 1;
    return true;
}

// One 16-line row of the panel leaves the layer (it is drawn as sprites this frame) or comes back.
void panelCut(int row) {
    if (row == panelCutShown) return;
    u16 *map = reinterpret_cast<u16 *>(BgBase + PanelMapBase * 0x800);
    if (panelCutShown >= 0) for (int i = panelCutShown * 64; i < panelCutShown * 64 + 64; ++i) map[i] = panelMap[i];
    if (row >= 0) for (int i = row * 64; i < row * 64 + 64; ++i) map[i] = 0;
    panelCutShown = row;
}

// ================================================================== texture changes reach the screen
void texApply() {
    D2_PROF(const u64 profT0 = tickGetCount();)
    texDirtyAny = false;
    // The colours first: the palettes leave the sprites for that moment, so it has to end in the blank. The dots take three to five lines a
    // picture, a new row of them more than is left: after them the first lines of the screen were without colours, black.
    for (int word = 0; word < (MaxTex + 31) / 32; ++word) {
        u32 pal = palTexDirty[word];
        palTexDirty[word] = 0;
        for (int id = word * 32; pal; ++id, pal >>= 1) {
            if (!(pal & 1) || !tex[id].used) continue;
            palRefresh(id);
            if (panelTex == id) panelPalDirty = true;
        }
    }
    palFlush();
    for (int word = 0; word < (MaxTex + 31) / 32; ++word) {
        u32 pix = pixDirty[word];
        pixDirty[word] = 0;
        for (int id = word * 32; pix; ++id, pix >>= 1) {
            if (!(pix & 1) || !tex[id].used) continue;
            cellsOf(id, false);
            texOwner[id] = texOwnerNext[id];
            if (panelTex == id) panelOnLayer = panelBuild(id);
        }
    }
    if (panelPalDirty && panelOnLayer) panelPalette(panelTint);
    D2_PROF(profTex += u32(tickGetCount() - profT0);)
}
void texChanged(int id, bool pixels, bool colours) {
    if (pixels) pixDirty[id >> 5] |= 1u << (id & 31);
    if (colours) palTexDirty[id >> 5] |= 1u << (id & 31);
    texDirtyAny = true;
    if (beforeRender()) { texApply(); guardEnforce(); }
}
int texNew() {
    for (int i = 1; i < MaxTex; ++i) if (!tex[i].used) {
        Tex &t = tex[i];
        t.used = true; t.kept = KeptNot; t.sub = nextSub; nextSub = (nextSub + 1) % 15;   // run 15 is the filled boxes'
        t.w = t.h = 0; t.data = nullptr; t.bytes = 0;
        for (int c = 0; c < 16; ++c) texPal[i][c] = 0;
        return i;
    }
    return 0;
}
// Copies of pixels live in video memory nobody shows, not on the heap: the 32 KiB of bank B behind the
// base picture's 12 blocks, and the 16 KiB behind each text page in bank D (less the page's clear tile).
// 512-byte units: 0..63 in B, 64..94 and 96..126 in D.
constexpr int StoreAreas = 3;
#ifdef D2_SLIDES
// In a hardware visit the first area is block H (nothing else maps it, read and written as plain memory): the
// 32 KiB behind the base picture are where the last third of a photo stands (d2Photo).
// After a Close no photo comes any more: d2StoreAsMenu().
// While the porch stands, block H holds its upper picture (start_picture.h): behind the base picture until d2StoreAside().
constexpr uintptr_t StoreAside = 0x06898000, StoreBehind = 0x06438000;
uintptr_t StoreAt[StoreAreas] = {StoreAside, 0x0602C200, 0x0603C200};
#else
constexpr uintptr_t StoreAt[StoreAreas] = {0x06438000, 0x0602C200, 0x0603C200};
#endif
constexpr u8 StoreFirst[StoreAreas] = {0, 64, 96}, StoreEnd[StoreAreas] = {64, 95, 127};
u32 storeMap[4];
inline u8 *storeAddr(int unit) {
    const int area = unit < 64 ? 0 : unit < 96 ? 1 : 2;
    return reinterpret_cast<u8 *>(StoreAt[area] + (unit - StoreFirst[area]) * 512);
}
inline bool storeTaken(int unit) { return storeMap[unit >> 5] >> (unit & 31) & 1; }
int storeTake(int units) {
    for (int area = 0; area < StoreAreas; ++area) {
        const int hi = StoreEnd[area];
        for (int u = StoreFirst[area]; u + units <= hi; ++u) {
            int n = 0;
            while (n < units && !storeTaken(u + n)) ++n;
            if (n == units) {
                for (int k = u; k < u + units; ++k) storeMap[k >> 5] |= 1u << (k & 31);
                d2Stats.storeUnits = d2Stats.storeUnits + units;
                return u;
            }
            u += n;
        }
    }
    return -1;
}
void texRelease(Tex &t) {
    if (t.kept == KeptHeap) { free(const_cast<u8 *>(t.data)); texBytes -= t.bytes; }
    if (t.kept == KeptStore) {
        for (int k = t.unit; k < t.unit + t.units; ++k) storeMap[k >> 5] &= ~(1u << (k & 31));
        d2Stats.storeUnits = d2Stats.storeUnits - t.units;
    }
    t.data = nullptr; t.bytes = 0; t.kept = KeptNot;
    d2Stats.textureBytesK = (texBytes + 1023) / 1024;
}
} // namespace

// ================================================================== textures
int d2GenTexture() {
    const int s = irqOff();
    const int id = texNew();
    irqBack(s);
    return id;
}
void d2TexImage(int id, int width, int height, const u8 *data) {
    if (id <= 0 || id >= MaxTex || !tex[id].used || !data) return;
    Tex &t = tex[id];
    const u32 bytes = u32(width) * height / 2;
    const int s = irqOff();
    if (t.kept == KeptNot || t.bytes != bytes || t.w != width) {
        // A new size: its old pieces are gone. Not for a texture a scene on screen still draws.
        cellsOf(id, true);
        texRelease(t);
        const int units = (bytes + 511) / 512, unit = units <= 64 ? storeTake(units) : -1;
        if (unit >= 0) {
            t.data = storeAddr(unit); t.kept = KeptStore; t.unit = unit; t.units = units; t.bytes = bytes;
        } else if (u8 *mem = static_cast<u8 *>(malloc(bytes))) {
            t.data = mem; t.kept = KeptHeap; t.bytes = bytes;
            texBytes += bytes;
            d2Stats.textureBytesK = (texBytes + 1023) / 1024;
        }
    }
    t.w = width; t.h = t.data ? height : 0;
    if (t.data) {
        tonccpy(const_cast<u8 *>(t.data), data, bytes);     // video memory takes no single-byte writes
        texChanged(id, true, false);
    }
    irqBack(s);
}
void d2TexSource(int id, int width, int height, const u8 *data) {
    if (id <= 0 || id >= MaxTex || !tex[id].used || !data) return;
    Tex &t = tex[id];
    const int s = irqOff();
    if (t.kept != KeptNot || t.data != data || t.w != width || t.h != height) {
        if (t.w != width || t.h != height) cellsOf(id, true);
        texRelease(t);
        t.data = data; t.w = width; t.h = height;
    }
    texChanged(id, true, false);
    irqBack(s);
}
void d2Ahead(const glImage *image) {
    if (!image) return;
    const int id = image->textureID, W = image->width, H = image->height;
    if (id <= 0 || id >= MaxTex || W <= 0 || H <= 0) return;
    // One piece at a time with the interrupts off; the blank may have changed everything in between, so each looks for itself.
    for (int cy = 0; cy < H; cy += 64) for (int cx = 0; cx < W; cx += 64) {
        const int s = irqOff();
        if (shownScene <= dropScene) { irqBack(s); return; }   // free memory is used at once, in the middle of a picture
        bool go = tex[id].used && tex[id].data && panelTex != id;
        const u32 bit = 1u << (id & 31);
        if (go && (pixDirty[id >> 5] & bit)) {
            // New dots that no blank has applied yet. Without a piece of the old ones there is nothing to draw again: they are applied here.
            for (int i = 0; i < MaxCells && go; ++i) go = cells[i].owner != id;
            if (go) { pixDirty[id >> 5] &= ~bit; texOwner[id] = texOwnerNext[id]; }
        }
        if (go) go = cellAhead(id, image->u_off + cx, image->v_off + cy, W - cx < 64 ? W - cx : 64, H - cy < 64 ? H - cy : 64);
        irqBack(s);
        if (!go) return;
    }
}
void d2Last() { cellRoom(); }
void d2TexOwner(int id, u32 owner) {
    if (id > 0 && id < MaxTex) texOwnerNext[id] = owner;
}
void d2Expect(u32 owner) { expectNow = owner; }
// Not even the colours would end in this blank: it waits for the next one, as every change does that comes after line 215.
constexpr int ApplyLast = 252;
void d2TexApplyNow() {
    if (!texDirtyAny || REG_VCOUNT < 192) return;
    if (REG_VCOUNT > ApplyLast) { ++d2Stats.appliedLater; return; }
    texApply();
    guardEnforce();
}
void d2TexPalette(int id, int count, const u16 *palette) {
    if (id <= 0 || id >= MaxTex || !tex[id].used || !palette) return;
    Tex &t = tex[id];
    const int s = irqOff();
    for (int c = 0; c < 16; ++c) texPal[id][c] = c < count ? palette[c] & 0x7FFF : 0;
    texChanged(id, false, true);
    irqBack(s);
}
bool d2PieceDots(const glImage *image, int flip, u8 *dots, u16 *colours) {
    const int id = image->textureID;
    if (id <= 0 || id >= MaxTex || !tex[id].used || !tex[id].data) return false;
    const Tex &t = tex[id];
    const int w = image->width, h = image->height;
    if (image->u_off < 0 || image->v_off < 0 || image->u_off + w > t.w || image->v_off + h > t.h) return false;
    for (int y = 0; y < h; ++y) {
        const u8 *const row = t.data + (image->v_off + (flip & GL_FLIP_V ? h - 1 - y : y)) * (t.w / 2);
        for (int x = 0; x < w; ++x) { const int u = image->u_off + (flip & GL_FLIP_H ? w - 1 - x : x); *dots++ = u & 1 ? row[u >> 1] >> 4 : row[u >> 1] & 15; }
    }
    for (int c = 0; c < 16; ++c) colours[c] = texPal[id][c];
    return true;
}
void d2DeleteTexture(int *id) {
    if (!id) return;
    if (*id <= 0 || *id >= MaxTex || !tex[*id].used) { *id = 0; return; }
    const int s = irqOff();
    Tex &t = tex[*id];
    cellsOf(*id, true);
    for (int p = 0; p < 16; ++p) if (palEnt[p][t.sub].owner == *id) palEnt[p][t.sub].owner = 0;
    texRelease(t);
    if (panelTex == *id) { panelTex = 0; panelOnLayer = false; }
    texOwner[*id] = texOwnerNext[*id] = 0;
    t.used = false;
    *id = 0;
    irqBack(s);
}
namespace {
int loadTileSet(bool kept, glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                int sizeX, int sizeY, int paletteLength, const u16 *palette, const u8 *texture);
}
int d2LoadTileSet(glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                  int sizeX, int sizeY, int, int paletteLength, const u16 *palette, const u8 *texture) {
    return loadTileSet(false, sprite, tileW, tileH, bmpW, bmpH, type, sizeX, sizeY, paletteLength, palette, texture);
}
int d2LoadTileSetKept(glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                      int sizeX, int sizeY, int, int paletteLength, const u16 *palette, const u8 *texture) {
    return loadTileSet(true, sprite, tileW, tileH, bmpW, bmpH, type, sizeX, sizeY, paletteLength, palette, texture);
}
namespace {
int loadTileSet(bool kept, glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                int sizeX, int sizeY, int paletteLength, const u16 *palette, const u8 *texture) {
    if (type != GL_RGB16) return 0;
    const int id = d2GenTexture();
    if (!id) return 0;
    if (kept) d2TexSource(id, 8 << sizeX, 8 << sizeY, texture);
    else d2TexImage(id, 8 << sizeX, 8 << sizeY, texture);
    d2TexPalette(id, paletteLength, palette);
    int i = 0;
    for (int y = 0; y < bmpH / tileH; ++y)
        for (int x = 0; x < bmpW / tileW; ++x, ++i) {
            sprite[i].width = tileW; sprite[i].height = tileH;
            sprite[i].u_off = x * tileW; sprite[i].v_off = y * tileH;
            sprite[i].textureID = id;
        }
    return id;
}
} // namespace
void d2PanelFoot(const u8 *rows, int count) { memset(panelFoot, 0, sizeof(panelFoot)); memcpy(panelFoot, rows, std::min(count, PanelFootRows) * 128); }
#if QUICK_SWAP
const u8 *d2PanelFootDots() { return panelFoot; }
#endif
void d2PanelPrepare(int id) {
    if (id <= 0 || id >= MaxTex || !tex[id].used) return;
    const int s = irqOff();
    panelTex = id;
    panelOnLayer = panelBuild(id);
    if (!panelOnLayer) d2Stats.panelTiles = 0;
    else panelPalette(0x7FFF);
    irqBack(s);
}

// ================================================================== the scene
void d2Begin() {
    D2_PROF(profSceneStart = tickGetCount();)
    ++scene;
    nUnder = nOver = 0;
    nGuardBuild = 0; expectNow = 0;
    overPanel = false;
    tint = 0x7FFF;
    buildPanel.visible = false;
#ifdef D2_BACK
    buildBack[0] = buildBack[1] = NoBack;
#endif
#ifdef WIDE_TILES
    rowTakes = rowAsked; rowAsked = nullptr;
    if (rowTakes) { rowTakes->n = 0; rowTakes->whole = true; rowTakes->back[0].which = rowTakes->back[1].which = -1; }
#endif
    building = true;
}
void d2Color(u16 rgb15) { tint = rgb15 & 0x7FFF; }
// The 3D chip cut a piece that stood out over the top of the screen with one
// texture step less than the exact place (its projection has 192 lines in a
// power-of-two unit, and the cut rounds down): every line of such a piece
// showed the row above the one asked for, and its last row was never seen.
// The left edge is exact and the far edges round the harmless way. A piece
// that ended exactly at the top edge was left with no height, and the chip
// draws such a piece as one line on the screen's first line: the texture row
// just below the piece (the next tile of its sheet).
// The same picture here: a cut piece one line lower, without its last row.
void d2Sprite(int x, int y, int flip, const glImage *image) {
    if (!building || !image) return;
    const int id = image->textureID;
    if (id <= 0 || id >= MaxTex || !tex[id].used || !tex[id].data) return;
    int height = image->height, v = image->v_off;
    if (y < 0 && !(flip & GL_FLIP_V)) {
        if (y + height > 0) { --height; ++y; }
        else if (y + height == 0) {
            // Ended exactly at the edge: one line, of the texture row just below the piece.
            v += height; if (v > tex[id].h - 1) v = tex[id].h - 1;
            y = 0; height = 1;
        }
    }
    piece(id, tex[id].sub, tint, x, y, flip, image->u_off, v, image->width, height);
}
void d2Box(int x1, int y1, int x2, int y2, u16 rgb15) {
    if (!building) return;
    // gl2d: the far corner is one further, and a reversed box still fills between its corners.
    ++x2; ++y2;
    if (x1 > x2) { const int t = x1; x1 = x2; x2 = t; }
    if (y1 > y2) { const int t = y1; y1 = y2; y2 = t; }
    if (y1 < 0 && y2 == 0) y2 = 1;     // ended exactly at the top edge: the chip's one line (see d2Sprite)
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > 256) x2 = 256;
    if (y2 > 192) y2 = 192;
    if (x1 == 0 && y1 == 0 && x2 == 256 && y2 == 192) {
        // The whole screen: nothing drawn so far can show through it.
        nUnder = nOver = 0;
#ifdef WIDE_TILES
        if (rowTakes) rowTakes->n = 0;
#endif
        nGuardBuild = 0;   // nor is any of it watched: a watch left over would move or hide the fill's own sprites
        buildPanel.visible = false;
#ifdef D2_BACK
        buildBack[0] = buildBack[1] = NoBack;
#endif
    }
    piece(FillOwner, FillSub, rgb15 & 0x7FFF, x1, y1, 0, 0, 0, x2 - x1, y2 - y1);
    tint = 0x7FFF;
}
void d2Panel(const glImage *firstTile, int y) {
    if (!building || !firstTile) return;
    if (y <= -192 || y >= 192) return;
    if (panelOnLayer && firstTile->textureID == panelTex && !overPanel) {
        buildPanel.visible = true;
        buildPanel.y = y;
        buildPanel.tint = tint;
        buildPanel.cutRow = -1;
        overPanel = true;
        // The panel was 192 pieces of 16x16. The row of them that stands out over the
        // top of the screen is one line low (see d2Sprite): that row is sprites here,
        // the lowest of the pieces over the panel, and the layer leaves it out.
        const int above = -y & 15;
        if (y < 0 && above) {
            const int row = -y >> 4;
            buildPanel.cutRow = row;
            piece(panelTex, tex[panelTex].sub, tint, 0, 0, GL_FLIP_NONE, 0, row * 16 + above - 1, 256, 16 - above);
        }
        // A row that ends exactly at the top edge leaves one line of the texture row below it:
        // the row the layer shows on that line anyway.
        return;
    }
    // No layer for it: the same picture as sprites.
    glImage whole = *firstTile;
    whole.width = 256; whole.height = 192;
    d2Sprite(0, y, GL_FLIP_NONE, &whole);
}
#if defined(D2_BACK) && !defined(D2_BACK_LAYER)
void d2Back(int place, int which, int x, int y) {
    if (!building || which < 0 || which > 1 || !backTex[which] || x <= -256 || x >= 256 || y <= -80 || y >= 80) return;
    buildBack[place & 1] = {s16(x), s16(y), tint, s8(which)};
}
bool d2BackMade(int (*dot)(int x, int y)) {
    if (backDots) return true;
    u8 *const dots = static_cast<u8 *>(malloc(BackLines * 128));
    if (!dots) return false;
    for (int y = 0; y < BackLines; ++y) for (int x = 0; x < 128; ++x)
        dots[y * 128 + x] = y < BackLead ? 0 : (dot(x * 2, y - BackLead) & 15) | (dot(x * 2 + 1, y - BackLead) & 15) << 4;
    backDots = dots;
    return true;
}
void d2BackColours(int which, const u16 *colours) {
    if (!backDots) return;
    int &id = backTex[which & 1];
    if (!id) { glImage whole; id = d2LoadTileSetKept(&whole, 256, 64, 256, 64, GL_RGB16, TEXTURE_SIZE_256, TEXTURE_SIZE_64, 0, 16, colours, backDots); }
    else d2TexPalette(id, 16, colours);
}
// With the scene's last piece. Cut to the row's part of the screen, above the bar, as the menu's windows cut it.
static void backPieces() {
    overPanel = false; expectNow = 0;
    for (const BackState &b : buildBack) {
        if (b.which < 0) continue;
        const int top = D2BackTop - BackLead + b.y, from = std::max(0, 80 - top), to = std::min(BackLines, 171 - top);
        if (to > from) piece(backTex[b.which], tex[backTex[b.which]].sub, b.tint, b.x, top + from, GL_FLIP_NONE, 0, from, 256, to - from);
    }
}
#elif defined(D2_BACK)
void d2Back(int place, int which, int x, int y) {
    if (!building || !backMade || which < 0 || which > 1 || x <= -256 || x >= 256 || y <= -80 || y >= 80) return;
    buildBack[place & 1] = {s16(x), s16(y), tint, s8(which)};
}
void d2BackColours(int which, const u16 *colours) { memcpy(backColours[which & 1], colours, sizeof backColours[0]); }
bool d2BackMade(int (*dot)(int x, int y)) {
    if (backMade) return true;
    u32 *const tiles = reinterpret_cast<u32 *>(BgBase) + BackFirst * 8;
    for (int i = 0; i < 8; ++i) tiles[i] = 0;                       // the first one is clear
    int count = 1;
    for (int t = 0; t < 32 * 32; ++t) {
        int is = 0;
        if (t < BackRows * 32) {
            u32 rows[8];
            for (int y = 0; y < 8; ++y) { rows[y] = 0; for (int x = 0; x < 8; ++x) rows[y] |= u32(dot((t & 31) * 8 + x, (t >> 5) * 8 + y) & 15) << (x * 4); }
            for (; is < count; ++is) { int y = 0; while (y < 8 && tiles[is * 8 + y] == rows[y]) ++y; if (y == 8) break; }
            if (is == count) { if (count == BackTiles) return false; for (int y = 0; y < 8; ++y) tiles[count * 8 + y] = rows[y]; ++count; }
        }
        for (int k = 0; k < 2; ++k) reinterpret_cast<u16 *>(BgBase + (BackMapBase + k) * 0x800)[t] = (BackFirst + is) | (BackPaletteRow + k) << 12;
    }
    return backMade = true;
}
// In the blank that shows the scene. While it moves it is cut to the row's part of the screen, above the bar; at rest it is within it.
#if QUICK_SWAP_MENU
static s16 backDown[2]; static u32 backOn;             // as backShow left them
constexpr int BackGone = 96;                           // from here on its foot would come in again at the top
static void backSlides() {
    REG_BG0VOFS = -(D2BackTop + backDown[0] + slideDy) & 511;
    if (!wordsBehind) REG_BG3VOFS = -(D2BackTop + backDown[1] + slideDy) & 511;
    const u32 layers = backOn & (DISPLAY_BG0_ACTIVE | DISPLAY_BG3_ACTIVE);
    if (slideDy >= BackGone) REG_DISPCNT &= ~layers; else REG_DISPCNT |= layers;
}
#endif
static void backShow() {
    constexpr u32 Layer[2] = {DISPLAY_BG0_ACTIVE, DISPLAY_BG3_ACTIVE}, Window[2] = {DISPLAY_WIN0_ON, DISPLAY_WIN1_ON};
    constexpr u16 Bit[2] = {1, 8};
    static u32 own = 0;                                    // only what it put there itself goes: a start, a launch and a Close use these layers and windows too
    u32 on = 0; u16 seen = 0; bool moves = false;
    for (int k = 0; k < 2; ++k) {
        const BackState &b = waitBack[k];
        if (b.which < 0 || (k && wordsBehind)) continue;
        for (int c = 1; c < 16; ++c) BG_PALETTE[(BackPaletteRow + b.which) * 16 + c] = tinted(backColours[b.which][c], b.tint);
        const u16 control = BG_PRIORITY(2) | BG_TILE_BASE(0) | BG_MAP_BASE(BackMapBase + b.which) | BG_COLOR_16 | BG_32x32;
        const int left = b.x > 0 ? b.x : 0, right = b.x < 0 ? 256 + b.x : 255;
        if (k) { REG_BG3CNT = control; REG_BG3HOFS = -b.x & 511; REG_BG3VOFS = -(D2BackTop + b.y + slideDy) & 511; WIN1_X0 = left; WIN1_X1 = right; WIN1_Y0 = 80; WIN1_Y1 = 171; }
        else { REG_BG0CNT = control; REG_BG0HOFS = -b.x & 511; REG_BG0VOFS = -(D2BackTop + b.y + slideDy) & 511; WIN0_X0 = left; WIN0_X1 = right; WIN0_Y0 = 80; WIN0_Y1 = 171; }
        on |= Layer[k]; seen |= Bit[k]; moves |= b.x || b.y;
    }
    if (moves) {
        WIN_IN = (0x3F & ~(seen & ~Bit[0])) | (0x3F & ~(seen & ~Bit[1])) << 8; WIN_OUT = 0x3F3F & ~seen;
        for (int k = 0; k < 2; ++k) if (seen & Bit[k]) on |= Window[k];
    }
#if QUICK_SWAP_MENU
    backDown[0] = waitBack[0].y; backDown[1] = waitBack[1].y; backOn = on;
    if (slideDy >= BackGone) on &= ~(Layer[0] | Layer[1]);
#endif
    const u32 off = own & ~on & ~(wordsBehind ? Layer[1] : 0);
    REG_DISPCNT = (REG_DISPCNT & ~off) | on; own = on;
}
#else
void d2Back(int, int, int, int) {}
bool d2BackMade(int (*)(int, int)) { return false; }
void d2BackColours(int, const u16 *) {}
#endif
void d2End() {
    if (!building) return;
    building = false;
#ifdef WIDE_TILES
    if (rowTakes) {
#ifdef D2_BACK
        for (int k = 0; k < 2; ++k) rowTakes->back[k] = {buildBack[k].x, buildBack[k].y, buildBack[k].tint, buildBack[k].which};
#endif
        if (buildPanel.visible) rowTakes->whole = false;      // a sheet is no row
        rowTakes->there = true; rowTakes = nullptr;
    }
#endif
    D2_PROF(profScene += u32(tickGetCount() - profSceneStart);)
    // The last piece drawn is on top: within one priority the lowest sprite number wins. The folder's back has the highest ones.
    const int rowUnder = nUnder;
#if defined(D2_BACK) && !defined(D2_BACK_LAYER)
    backPieces();
#endif
    const int s = irqOff();
    for (int i = 0; i < rowUnder; ++i) waitUnder[rowUnder - 1 - i] = buildUnder[i];
    for (int i = rowUnder; i < nUnder; ++i) waitUnder[i] = buildUnder[i];
    for (int i = 0; i < nOver; ++i) waitOver[nOver - 1 - i] = buildOver[i];
    waitNUnder = nUnder; waitNOver = nOver;
    for (int i = 0; i < nGuardBuild; ++i) {
        Guard g = guardBuild[i];
        g.oam = (g.oam & 0x80) ? OverFirst + (nOver - 1 - (g.oam & 0x7F)) : UnderFirst + (rowUnder - 1 - g.oam);
        guardWait[i] = g;
    }
    nGuardWait = nGuardBuild; expectNow = 0;
    waitPanel = buildPanel;
#ifdef D2_BACK_LAYER
    waitBack[0] = buildBack[0]; waitBack[1] = buildBack[1];
#endif
    waitScene = scene;
    waiting = true;
    irqBack(s);
    ++d2Stats.scenes;
    d2Stats.objects = nUnder + nOver;
    if (d2Stats.objects > d2Stats.objectsPeak) d2Stats.objectsPeak = d2Stats.objects;
    if (nUnder > d2Stats.underPeak) d2Stats.underPeak = nUnder;
    if (nOver > d2Stats.overPeak) d2Stats.overPeak = nOver;
    d2Stats.cells = cellCount; d2Stats.cellUnits = unitsUsed;
}

// ================================================================== the hardware
#ifdef D2_LIMITS
// Test builds only (make D2_LIMITS=1): what the frame just shown asked of the sprite hardware. Every sprite
// entry as it stood on screen, this drawing's and the other owners', is counted on each line it covers:
// its box width in dots, twice for a bitmap sprite (the base picture). A sprite off the side of the screen
// still counts. Two words a frame go to spare layer memory at LimitsLog, read back by the test rig:
// the widest line's dots; that line (low byte) and the sprites in use (high byte).
namespace {
constexpr uintptr_t LimitsLog = 0x0600A800;
constexpr u32 LimitsFrames = 4096;
void limitsLog() {
    static u32 frame = 0;
    static u16 cost[192];
    static const u8 W[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
    static const u8 H[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
    for (int l = 0; l < 192; ++l) cost[l] = 0;
    int objects = 0;
    for (int e = 0; e < 128; ++e) {
        const u16 a0 = OAM[e * 4], a1 = OAM[e * 4 + 1];
        const bool affine = a0 & 0x100;
        const int shape = a0 >> 14, size = a1 >> 14;
        if ((!affine && (a0 & 0x200)) || shape == 3) continue;
        int w = W[shape][size], h = H[shape][size];
        if (affine && (a0 & 0x200)) { w *= 2; h *= 2; }
        int y = a0 & 255;
        if (y + h > 256) y -= 256;
        if ((a0 >> 10 & 3) == 3) w *= 2;
        ++objects;
        for (int l = y < 0 ? 0 : y; l < y + h && l < 192; ++l) cost[l] += w;
    }
    int worst = 0, at = 0;
    for (int l = 0; l < 192; ++l) if (cost[l] > worst) { worst = cost[l]; at = l; }
    if (frame < LimitsFrames) {
        volatile u16 *log = reinterpret_cast<volatile u16 *>(LimitsLog) + frame * 2;
        log[0] = worst; log[1] = at | objects << 8;
        d2Prof[frame][0] = prof16(profTex); d2Prof[frame][1] = prof16(profScene);
        d2Prof[frame][2] = (profCells > 255 ? 255 : profCells) | (profSweeps > 255 ? 255 : profSweeps) << 8; d2Prof[frame][3] = prof16(profRender);
    }
    profTex = profScene = profCells = profRender = profSweeps = 0;
    ++frame;
}
}
#endif
static void baseShade();
#ifdef D2_SLIDES
static void baseSlid();
#endif
#ifdef D2_LIMITS
static bool d2VBlankWork();
bool d2VBlank() {
    limitsLog();
    const u64 t0 = tickGetCount();
    const bool r = d2VBlankWork();
    profVb = u32(tickGetCount() - t0);
    return r;
}
static bool d2VBlankWork() {
#else
bool d2VBlank() {
#endif
    // A handler that runs late must not change the picture half-way down the screen.
    const int line = REG_VCOUNT;
    // The frame that just went by: how often a watched sprite stood hidden, and (never, outside the control
    // build) how often one was on screen with another tile's dots.
    for (int i = 0; i < nGuardShown; ++i) {
        const Guard &g = guardShown[i];
        if (texOwner[g.tex] == g.expect || texOwner[g.tex] == D2OwnerStandIn) continue;
        if ((OAM[g.oam * 4] & 0x0300) == ATTR0_DISABLED) ++d2Stats.ownerHidden; else ++d2Stats.ownerWrong;
    }
    if (line < 192 || line > 260) { if (waiting || texDirtyAny || palDirtyAny) ++d2Stats.late; return false; }
#ifdef WIDE_TILES
    if (waiting && !(layerLent && tilePageHolds())) {
#else
    if (waiting) {
#endif
        volatile u16 *o = OAM + UnderFirst * 4;
        for (int i = 0; i < waitNUnder; ++i, o += 4) { o[0] = waitUnder[i].a0; o[1] = waitUnder[i].a1; o[2] = waitUnder[i].a2; }
        for (int i = waitNUnder; i < shownNUnder; ++i, o += 4) o[0] = ATTR0_DISABLED;
        o = OAM + OverFirst * 4;
        for (int i = 0; i < waitNOver; ++i, o += 4) { o[0] = waitOver[i].a0; o[1] = waitOver[i].a1; o[2] = waitOver[i].a2; }
        for (int i = waitNOver; i < shownNOver; ++i, o += 4) o[0] = ATTR0_DISABLED;
        shownNUnder = waitNUnder; shownNOver = waitNOver;
        for (int i = 0; i < nGuardWait; ++i) guardShown[i] = guardWait[i];
        nGuardShown = nGuardWait;
#ifdef WIDE_TILES
        if (layerLent) { if (tilePageBlank()) REG_DISPCNT |= DISPLAY_BG1_ACTIVE; else REG_DISPCNT &= ~DISPLAY_BG1_ACTIVE; }
        else
#endif
        if (waitPanel.visible) {
            if (waitPanel.tint != panelTint) panelPalette(waitPanel.tint);
            panelCut(waitPanel.cutRow);
            REG_BG1HOFS = 0;
            scrollNow[0] = (-waitPanel.y) & 511; scrollWrite();
            REG_DISPCNT |= DISPLAY_BG1_ACTIVE;
        } else {
            REG_DISPCNT &= ~DISPLAY_BG1_ACTIVE;
        }
#ifdef D2_BACK_LAYER
        backShow();
#endif
        shownScene = waitScene;
        waiting = false;
        ++d2Stats.shown;
    }
    if (dimDue) baseShade();
    if (REG_VCOUNT > ApplyLast) { if (texDirtyAny || palDirtyAny) ++d2Stats.appliedLater; }
    else if (texDirtyAny) texApply();
    else palFlush();
    guardEnforce();
#ifdef D2_SLIDES
    baseSlid();     // at once: the page is moved again only at the end of the refresh's work, and where that ran past the blank the row's tiles stood at their resting place for a refresh
#endif
    return true;
}

#ifdef D2_SLIDES
#if QUICK_SWAP
static bool leafOn;           // the choice's page is up: the sprites of lent thirds are its own
#endif
static bool rowLent[3];       // this third of the base picture's block holds a third of the photo (d2Photo), or the loader's picture (HGA_BOOT_STANDS, HGA_BOOT_PAGE: all three)
#else
constexpr bool rowLent[3] = {};
#endif
static void baseObjects() {
    // 64x64 bitmap sprites in the lowest numbers: the last a full line would drop.
    // Their blend value is 16 - level sixteenths of the picture over the black backdrop.
    const int alpha = 15 - baseDim;
    for (int b = 0; b < BaseObjs; ++b) {
        volatile u16 *o = OAM + (NAV_SPRITE_MAIN_BASE_OAM + b) * 4;
        const int x = (b & 3) * 64, y = (b >> 2) * 64;
#if defined(D2_SLIDES) && QUICK_SWAP
        if (leafOn && rowLent[b >> 2]) continue;
#endif
        o[0] = alpha > 0 && !rowLent[b >> 2] ? (y | ATTR0_BMP) : ATTR0_DISABLED;
        o[1] = x | ATTR1_SIZE_64;
        o[2] = (BaseTile + b * BaseTileStep) | ATTR2_PRIORITY(3) | (alpha > 0 ? alpha : 0) << 12;
    }
}
static void baseShade() {
    dimDue = false;
    baseObjects();
#ifdef D2_SLIDES
    baseSlid();
#endif
}
int d2BaseDim(int level) {
    const int was = baseDim;
    if (level < 0) level = 0;
    if (level > 16) level = 16;
    if (level == baseDim) return was;
    const int s = irqOff();
    baseDim = level;
    // The handler comes to this late, after sound and rows. Once the picture is on its way the upper part would keep the old
    // shade and the rest get the new one: a border across the ground for one refresh.
    const int line = REG_VCOUNT;
    if (line >= 192 && line <= 260) baseShade();
    else dimDue = true;
    irqBack(s);
    return was;
}
#ifdef D2_SLIDES
// ================================================================== the whole picture lower down
// The stroke of a visit (hgHwVisit.c): Home's page rises over the plain colour and leaves the same way. The
// interface forbids every word that cannot be put back (window edges among them), so the page is moved by
// what may be written: the two layers' scroll and the sprites' own rows. Below row 192 both layers' maps are
// clear, so what is above the page is the backdrop, entry 0, here the plain colour.
// Every owner of a sprite goes on writing its places as if nothing were moved. An entry is known as
// "moved by this call" by its first word and by bit 9 of its second (unused by the hardware in a sprite
// without a zoom table, and never set by an owner); any other value is an owner's new one.
constexpr int PhotoOam = 80;  // hgStartup.c, the second photo plan
u16 d2StrokePlain = 0x7BDA;   // the plain colour of a stroke, on both screens (d2StrokePlainIs)
constexpr u16 SlideMark = 0x0200, SlideHidden = ATTR0_DISABLED | 0x5A;
static u16 slidWas[128], slidTo[128], slideEntry0;
static bool slid[128], slideOn;
static bool photoOn;          // the photo's twelve sprites are up (d2Photo): not the page's, never moved with it
void d2StrokePlainIs(u16 colour) {
    const int s = irqOff();
    if (slideOn && BG_PALETTE[0] == d2StrokePlain) BG_PALETTE[0] = colour;   // or it would be taken for the menu's own
    d2StrokePlain = colour;
    irqBack(s);
}
static void slideSprites(int dy, volatile u16 *table = OAM) {
    static const u8 High[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
    for (int i = 0; i < 128; ++i) {
        if (photoOn && i >= PhotoOam && i < PhotoOam + 12) { slid[i] = false; continue; }
#if QUICK_SWAP
        if (leafOn && i < NAV_SPRITE_MAIN_BASE_OAM + BaseObjs && rowLent[(i - NAV_SPRITE_MAIN_BASE_OAM) >> 2]) { slid[i] = false; continue; }      // the choice's
#endif
        volatile u16 *o = table + i * 4;
        const u16 a0 = o[0], a1 = o[1];
        const bool mine = slid[i] && a0 == slidTo[i] && ((slidWas[i] & ATTR0_ROTSCALE) || (a1 & SlideMark));
        const u16 was = mine ? slidWas[i] : a0;
        if (!dy) {
            if (mine) { o[0] = was; if (!(was & ATTR0_ROTSCALE)) o[1] = a1 & ~SlideMark; }
            slid[i] = false;
            continue;
        }
        if ((was & 0x0300) == ATTR0_DISABLED || (was >> 14) == 3) { slid[i] = false; continue; }
        int high = High[was >> 14][a1 >> 14];
        if ((was & 0x0300) == 0x0300) high *= 2;
        int y = was & 255;
        if (y + high > 256) y -= 256;
        y += dy;
        const u16 to = y >= 192 || y + high > 256 ? SlideHidden : u16((was & ~255) | (y & 255));
        if (mine && to == a0) continue;
        slidWas[i] = was; slidTo[i] = to; slid[i] = true;
        if (!(was & ATTR0_ROTSCALE)) o[1] = a1 | SlideMark;
        o[0] = to;
    }
}
static void baseSlid() { if (slideOn && slideDy) slideSprites(slideDy); }   // the base picture was written at its resting place
// A visit that starts with the page out of sight: before the first layer is on.
void d2SlideBegin() { slideDy = 192; slideOn = true; slideEntry0 = BG_PALETTE[0]; BG_PALETTE[0] = d2StrokePlain; }
// The owners' own pass can end long after the blank (the first one draws the whole row): a page that is out of
// sight anyway has its layers off meanwhile, so nothing of it is seen at its resting place for a frame.
constexpr u32 SlideLayers = DISPLAY_SPR_ACTIVE | DISPLAY_BG1_ACTIVE | DISPLAY_BG2_ACTIVE;
static u32 slideHushed;
void d2SlideHush() {
    if (!slideOn || slideDy != 192) return;
    slideHushed = REG_DISPCNT & (photoOn ? SlideLayers & ~DISPLAY_SPR_ACTIVE : SlideLayers);
    REG_DISPCNT &= ~slideHushed;
}
bool d2Slide(int dy) {
    if (!dy && !slideOn) { slideDy = 0; return true; }
    const u32 hushed = slideHushed;
    slideHushed = 0;
    if (!((REG_DISPCNT | hushed) & SlideLayers)) { slideDy = dy; return true; }   // nothing is shown yet
    const int line = REG_VCOUNT;
#ifdef HOME_GUEST_HW
    if (!hgHwScrollInfo[0] || line < 192 || line > 256) {    // the game's scroll words are not read yet (Home writes
        if (slideDy) slideSprites(slideDy);                  // none), or too late in this frame: the page stays where
#else
    if (line < 192 || line > 256) {
        if (slideDy) slideSprites(slideDy);
#endif
        REG_DISPCNT |= hushed;                               // it was, with whatever its owners just wrote
        return slideDy == dy;
    }
    slideSprites(dy);
    REG_DISPCNT |= hushed;
    if (dy != slideDy) {
        slideDy = dy; scrollWrite();
#if QUICK_SWAP_MENU
        backSlides();
#endif
    }
    const u16 entry0 = BG_PALETTE[0];
    if (dy) {
        if (!slideOn || entry0 != d2StrokePlain) slideEntry0 = entry0;     // what the menu put there meanwhile goes back
        BG_PALETTE[0] = d2StrokePlain;
    } else if (entry0 == d2StrokePlain) BG_PALETTE[0] = slideEntry0;
    slideOn = dy != 0;
    return true;
}

// ================================================================== the photo on this screen
// A game whose main picture is on the bottom screen: its photo starts here and goes up across the hinge to
// the card on the top screen, while the page rises behind it. Both cannot be in memory whole (the photo and
// the page's picture are 96 KiB each, there are 128), but no moment needs both whole: the photo stands in
// the last three quarters of block B, one behind the page's own thirds, and a third changes hands when its
// picture is out of sight:  quarter 0 page 0 | quarter 1 page 1 or photo 0 | quarter 2 page 2 or photo 1 | quarter 3 photo 2
// (For every pose where the two move in step the photo's need ends before the page's begins, but for a page's
// last 3 lines at 34 hundredths of the way: there the photo keeps its third and those lines wait a frame.)
static u16 *baseRows;         // the page's own picture in main memory (ThemeTextures.cpp), 256 x 192
static bool rowDrawn[3];      // dots were put into this third's block that are not in baseRows (d2BasePixel)
static u8 copyDue;            // bit r: quarter r is to be filled for its new holder (d2PhotoCopy)
#if HG_SAYS_ABI_MINOR >= 6
#define PhotoRows hgKeepRows
#else
#define PhotoRows baseRows    // no photo before interface 2.6
#endif
void d2BaseHome(u16 *rows) { baseRows = rows; }
static void baseThird(int r, bool read, u16 *rows) {
    for (int row = 0; row < 64; ++row, rows += 256)
        for (int bx = 0; bx < 4; ++bx) {
            void *const at = reinterpret_cast<void *>(BaseBlocks + (r * 4 + bx) * 0x2000 + row * 128);
            if (read) armCopyMem32(rows + bx * 64, at, 128); else armCopyMem32(at, rows + bx * 64, 128);
        }
}
static void rowsKeep(int r) { if (rowDrawn[r] && !rowLent[r]) { baseThird(r, true, baseRows + r * 64 * 256); rowDrawn[r] = false; } }
#ifdef HOME_GUEST_HW
void d2PhotoBegin(bool here) {
    d2UnderShow(false);
    photoOn = here;
    rowLent[0] = hgScreenWords.stands || hgScreenWords.page;
    rowLent[1] = rowLent[2] = here || rowLent[0];
}
// In the vertical blank before d2Slide(dy). p: the photo's progress (motion_model.h), below 0: it is not on its way.
void d2Photo(int p, int dy) {
    if ((p < 0 && !photoOn && !rowLent[1] && !rowLent[2]) || hgScreenWords.stands) return;
    int left = 0, top = 0, w = 64, h = 64;
    bool need[3] = {};
    if (p >= 0) {
        topPhotoBox(p, left, top, w, h);
        top -= 192 - topPhotoDrop(p);
        for (int r = 0; r < 3; ++r) need[r] = top + (r + 1) * h > 0;
    }
    bool page = false;
    for (int r = 1; r < 3; ++r) {
        const bool lent = need[r - 1] || (rowLent[r] && 192 - dy <= 64 * r);
        if (lent == rowLent[r]) continue;
        if (lent) {
            d2UnderShow(false);   // or a sheet's words would be kept as part of the picture
            rowsKeep(r);
            for (int b = r * 4; b < r * 4 + 4; ++b) { OAM[b * 4] = ATTR0_DISABLED; slid[b] = false; }
        } else page = true;
        rowLent[r] = lent;
        copyDue |= 1 << r;
    }
    if (page) baseObjects();
    photoOn = need[2];
    volatile u16 *const oam = OAM;
    if (p > 0) { oam[31 * 16 + 3] = 16384 / w; oam[31 * 16 + 7] = 0; oam[31 * 16 + 11] = 0; oam[31 * 16 + 15] = 16384 / h; }
    for (int b = 0; b < 12; ++b) {
        volatile u16 *o = oam + (PhotoOam + b) * 4;
        const int r = b >> 2;
        if (!need[r]) { o[0] = ATTR0_DISABLED; continue; }
        if (!p) { o[0] = (r * 64) | ATTR0_BMP; o[1] = ((b & 3) * 64) | ATTR1_SIZE_64; }
        else {
            const int x = left + (b & 3) * w + w / 2 - 32, y = top + r * h + h / 2 - 32;
            o[0] = (y & 255) | ATTR0_ROTSCALE | ATTR0_BMP;
            o[1] = (x & 511) | ATTR1_SIZE_64 | ATTR1_ROTDATA(31);
        }
        o[2] = (BaseTile + (b + 4) * BaseTileStep) | ATTR2_PRIORITY(3) | (15 << 12);
    }
}
// After every sprite word of the frame is in: the thirds that changed hands. The photo's are at the top of the
// screen (the copy runs ahead of the beam, with the menu's own work standing still), the page's at its foot.
void d2PhotoCopy() {
    for (int r = 0; r < 3; ++r)
        if (copyDue >> r & 1) baseThird(r, false, rowLent[r] ? PhotoRows + (r - 1) * 64 * 256 : baseRows + r * 64 * 256);
    copyDue = 0;
}
#endif
bool d2PhotoStands() { return photoOn; }
#if defined(HOME_GUEST_HW) || (QUICK_SWAP_MENU && defined(START_PICTURE))
static void storeMove(uintptr_t to) {
    armCopyMem32(reinterpret_cast<void *>(to), reinterpret_cast<const void *>(StoreAt[0]), 64 * 512);   // only this thread writes there
    const int s = irqOff();
    StoreAt[0] = to;
    for (Tex &t : tex) if (t.used && t.kept == KeptStore) t.data = storeAddr(t.unit);
    irqBack(s);
}
#endif
#ifdef HOME_GUEST_HW
bool d2StoreAsMenu() {
    if (StoreAt[0] == StoreBehind) return true;     // the 32 KiB behind the base picture, the menu's own place for it
    if (!homeMenuStayed() || photoOn || copyDue || rowLent[0] || rowLent[1] || rowLent[2]) return false;
    storeMove(StoreBehind);
    return true;
}
#elif QUICK_SWAP_MENU && defined(START_PICTURE)
void d2StoreAside() { if (StoreAt[0] == StoreBehind) storeMove(StoreAside); }
#endif
#if QUICK_SWAP
// THE CHOICE'S PAGE (quickSwapPage.cpp): one picture of its own in the ground's place, while Home's page is below the screen's edge or on its way there.
// Block B has four quarters of a third each. Home's own picture is in main memory meanwhile (baseRows):
//   the page stands     third r in quarter 3 - r, on the photo's twelve sprites; quarter 0: the print that flies (128 x 128), on the ground's first four
//   into another game   the page on the ground's twelve sprites, before the photo's: those have that game's lower picture, third r in quarter r, each
//                       from the moment on when the page's own third in it has gone down out of sight
static const u16 *leafRows, *belowRows; static u8 leafHas, belowHas; static u16 leafDue;
static u16 *quarterAt(int q, int x, int y) { return reinterpret_cast<u16 *>(BaseBlocks + (q * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128 + (x & 63) * 2); }
static void quarterFill(int q, const u16 *rows) { baseThird(q, false, const_cast<u16 *>(rows)); }
static void leafSprite(volatile u16 *o, int x, int y, int quarter, int b, int level) {
    if (y >= 192 || y <= -64 || level <= 0) { o[0] = ATTR0_DISABLED; return; }
    o[0] = (y & 255) | ATTR0_BMP; o[1] = x | ATTR1_SIZE_64; o[2] = (BaseTile + (quarter * 4 + b) * BaseTileStep) | ATTR2_PRIORITY(3) | (level - 1) << 12;
}
bool d2LeafFree() { return leafRows && !belowRows && rowLent[0]; }      // quarter 0 is nobody's: the print's
void d2LeafOpen(const u16 *rows) {
    const int s = irqOff();
    d2UnderShow(false); leafRows = rows; belowRows = nullptr; leafHas = belowHas = leafDue = 0; photoOn = leafOn = true;
    irqBack(s);
}
void d2LeafBelow(const u16 *rows) { belowRows = rows; }
void d2LeafIs(const u16 *rows) { leafRows = rows; }
#ifdef HOME_GUEST_HW
bool d2LeafStands() { return leafOn && leafHas == 7; }
// Nothing of it is seen (d2LeafPose, level 0, a blank ago): another picture in the same place, which comes up with the level.
void d2LeafFill(const u16 *rows) { const int s = irqOff(); leafRows = rows; leafDue = 0; irqBack(s); for (int r = 0; r < 3; ++r) quarterFill(3 - r, rows + r * 64 * 256); }
// What lies in quarters 3, 2 and 1 is what this screen shows from the next picture on (its third r in quarter 3 - r), and nothing of Home's page. Interrupts off.
static void leafTake() {
    d2UnderShow(false);
    for (int r = 0; r < 3; ++r) { rowsKeep(r); rowLent[r] = true; }
    for (int b = 0; b < 12; ++b) { OAM[(NAV_SPRITE_MAIN_BASE_OAM + b) * 4] = ATTR0_DISABLED; slid[NAV_SPRITE_MAIN_BASE_OAM + b] = false; leafSprite(OAM + (PhotoOam + b) * 4, (b & 3) * 64, (b >> 2) * 64, 3 - (b >> 2), b & 3, 16); }
    leafRows = baseRows; belowRows = nullptr; belowHas = leafDue = copyDue = 0; leafHas = 7; photoOn = leafOn = true;
}
// The plain colour as a picture. Home's page is out of sight: the screen stays as it is.
void d2LeafPlain() {
    for (int r = 0; r < 3; ++r) rowsKeep(r);
    armFillMem32(quarterAt(1, 0, 0), (d2StrokePlain | d2StrokePlain << 16) | 0x80008000u, 0x18000);
    const int s = irqOff(); leafTake(); irqBack(s);
}
#endif
// In the blank, before d2Slide(homeDy). homeDy: how far down Home's page is; dy: the page itself; level: 16 whole, below that the plain colour is seen through it.
void d2LeafPose(int homeDy, int dy, int level) {
    if (!leafRows) return;
    volatile u16 *const front = OAM + NAV_SPRITE_MAIN_BASE_OAM * 4, *const back = OAM + PhotoOam * 4;
    for (int r = 0; r < 3; ++r) if (!(leafHas >> r & 1) && homeDy >= 64 * r) {
        const int q = 3 - r;
        if (q < 3) { rowsKeep(q); rowLent[q] = true; for (int b = q * 4; b < q * 4 + 4; ++b) { front[b * 4] = ATTR0_DISABLED; slid[b] = false; } }
        leafHas |= 1 << r; leafDue |= 1 << r;
    }
    // Home's page comes up again: its third q shows as soon as the page's own in quarter q does not
    bool again = false;
    for (int q = 0; q < 3; ++q) if (rowLent[q] && homeDy < 192 - 64 * q) { rowLent[q] = false; again = true; leafDue |= 64 << q; if (q) { leafHas &= ~(8 >> q); leafDue &= ~(8 >> q); } }
    if (again) baseObjects();
    if (homeDy == 192 && !rowLent[0]) { rowsKeep(0); rowLent[0] = true; for (int b = 0; b < 4; ++b) { front[b * 4] = ATTR0_DISABLED; slid[b] = false; } }
    if (!belowRows || (!dy && !belowHas)) {             // (named, but the page has not begun to move: as before)
        for (int b = 0; b < 12; ++b) if (leafHas >> (b >> 2) & 1) leafSprite(back + b * 4, (b & 3) * 64, (b >> 2) * 64 + dy, 3 - (b >> 2), b & 3, level); else back[b * 4] = ATTR0_DISABLED;
        return;
    }
    for (int r = 0; r < 3; ++r) {
        if (!(belowHas >> r & 1) && dy >= 64 * r) { belowHas |= 1 << r; leafDue |= 8 << r; }
        else if (r && (belowHas >> r & 1) && dy < 64 * r) { belowHas &= ~(1 << r); leafDue = (leafDue & ~(8 << r)) | 1 << (3 - r); }      // taken back: the page's own third again
    }
    if (!dy) { belowRows = nullptr; belowHas = 0; for (int b = 0; b < 12; ++b) front[b * 4] = ATTR0_DISABLED; d2LeafPose(homeDy, dy, level); return; }
    for (int b = 0; b < 12; ++b) {
        const int r = b >> 2;
        leafSprite(front + b * 4, (b & 3) * 64, r * 64 + dy, 3 - r, b & 3, 16);
        if (belowHas >> r & 1) leafSprite(back + b * 4, (b & 3) * 64, r * 64, r, b & 3, 16); else back[b * 4] = ATTR0_DISABLED;
    }
}
// TWO CARDS ON THEIR WAY between the screens: 128 x 64 dots each, card i in half i of quarter 0, shown w x h dots large (both a multiple of 4, at most 256 x 128) with the
// middle at x, y. order: 0 lies over 1. w 0: none. Four pieces of 64 x 32 dots, so that none of them comes in again at the lower edge while it goes out at the upper one.
void d2LeafFly(int i, int order, int x, int y, int w, int h) {
    if (!leafRows || belowRows || !rowLent[0]) return;
    volatile u16 *const oam = OAM; const int turn = 31 - order;
    if (w) { oam[turn * 16 + 3] = 32768 / w; oam[turn * 16 + 7] = 0; oam[turn * 16 + 11] = 0; oam[turn * 16 + 15] = 16384 / h; }
    for (int b = 0; b < 4; ++b) {
        volatile u16 *const o = oam + (NAV_SPRITE_MAIN_BASE_OAM + order * 4 + b) * 4; const int left = x + (b & 1 ? w / 4 : -w / 4) - 64, top = y + (b & 2 ? h / 4 : -h / 4) - 32;
        if (!w || top + 32 - h / 4 >= 192 || top + 32 + h / 4 <= 0 || left >= 256 || left <= -128) { o[0] = ATTR0_DISABLED; continue; }
        o[0] = (top & 255) | ATTR0_ROTSCALE_DOUBLE | ATTR0_BMP | ATTR0_WIDE; o[1] = (left & 511) | ATTR1_SIZE_64 | ATTR1_ROTDATA(turn);
        o[2] = (BaseTile + (i * 2 + (b & 1)) * BaseTileStep + (b & 2 ? BaseTileStep / 2 : 0)) | ATTR2_PRIORITY(3) | (15 << 12);
    }
}
u16 *d2LeafFlyAt(int i, int x, int y) { return reinterpret_cast<u16 *>(BaseBlocks + (i * 2 + (x >> 6)) * 0x2000 + y * 128 + (x & 63) * 2); }
// After every sprite word of the frame is in.
void d2LeafCopy() {
    if (!leafDue) return;
    const MemoryFirst first;
    for (int r = 0; r < 3; ++r) {
        if (leafDue >> r & 1) quarterFill(3 - r, leafRows + r * 64 * 256);
        if (leafDue >> r & 8) quarterFill(r, belowRows + r * 64 * 256);
        if (leafDue >> r & 64) quarterFill(r, baseRows + r * 64 * 256);
    }
    leafDue = 0;
}
// Where this dot of the page, or of the picture below it, lies on the screen (64 dots a row); none: not yet, it is copied when it comes.
u16 *d2LeafAt(int x, int y) { const int r = y >> 6; return leafHas >> r & 1 && !(leafDue >> r & 1) ? quarterAt(3 - r, x, y) : nullptr; }
u16 *d2BelowAt(int x, int y) { const int r = y >> 6; return belowHas >> r & 1 && !(leafDue >> r & 8) ? quarterAt(r, x, y) : nullptr; }
// It has gone: out of sight, or two pictures of a hop stand in its place. Home's own thirds come back with d2BaseAgain.
void d2LeafOver() { const int s = irqOff(); for (int b = 0; b < 12; ++b) OAM[(PhotoOam + b) * 4] = ATTR0_DISABLED; leafRows = nullptr; leafHas = 0; leafDue = 0; photoOn = leafOn = false; irqBack(s); }      // Home's page has covered it
void d2LeafEnd() {
    const int s = irqOff();
    if (leafRows) { for (int b = 0; b < 12; ++b) OAM[(PhotoOam + b) * 4] = OAM[(NAV_SPRITE_MAIN_BASE_OAM + b) * 4] = ATTR0_DISABLED; for (bool &lent : rowLent) lent = true; }
    leafRows = belowRows = nullptr; leafHas = belowHas = leafDue = 0; photoOn = leafOn = false;
    irqBack(s);
}
#endif
#ifdef HOME_GUEST_HW
// Around a put-aside (the first thread; interrupts off in d2AsideBack). The loader hides every sprite of the
// table a photo stands in, so the table is kept here.
static u16 tableKept[128 * 4];
void d2AsideKeep() {
    for (int r = 1; r < 3; ++r) rowsKeep(r);
    const int s = irqOff();
    for (int i = 0; i < 128 * 4; ++i) tableKept[i] = OAM[i];
    irqBack(s);
}
void d2AsideBack(int photo) {
#if QUICK_SWAP
    const bool below = hgScreenBelow();     // the game's own lower picture stands here, by the loader's hand (HGA_DISP_BELOW): it goes over into the page (d2CrossStep)
#else
    constexpr bool below = false;
#endif
#if QUICK_SWAP
    leafRows = belowRows = nullptr; leafHas = belowHas = leafDue = 0; leafOn = false;      // nothing of the last visit's
#endif
    if (photo == 2 || below) {              // the photo stands on this screen, by the loader's hand
        photoOn = rowLent[1] = rowLent[2] = true;
#if QUICK_SWAP
        if (below) { rowLent[0] = leafOn = true; leafRows = baseRows; belowRows = nullptr; belowHas = leafDue = 0; leafHas = 7; hgHwStrokeLowerSlid(true); }
#endif
        if (!slideOn) { slideOn = true; slideEntry0 = hgAsideLowColour; }
        BG_PALETTE[0] = d2StrokePlain;
        slideDy = 192;
        for (int b = below ? 0 : 4; b < 12; ++b) { tableKept[b * 4] = ATTR0_DISABLED; slid[b] = false; }
        slideSprites(192, tableKept);
        for (int i = 0; i < 128; ++i) {
            if (i >= PhotoOam && i < PhotoOam + 12) continue;
            OAM[i * 4 + 1] = tableKept[i * 4 + 1]; OAM[i * 4 + 2] = tableKept[i * 4 + 2]; OAM[i * 4] = tableKept[i * 4];
        }
    } else {
        for (int b = 0; photoOn && b < 12; ++b) OAM[(PhotoOam + b) * 4] = ATTR0_DISABLED;   // the last visit's
        photoOn = false;
        // A photo on the other screen, and the last visit had none: its page was closed in its place. It goes out
        // of sight here, as a stroke leaves it (emulator: this screen was black for two frames until it had).
        if (photo) BG_PALETTE[0] = d2StrokePlain;
        if (photo && !slideOn) {
            slideOn = true; slideEntry0 = hgAsideLowColour;
            slideDy = 192;
            slideSprites(192);
            hgHwStrokeLowerSlid(true);
        }
    }
    copyDue = 0;
}
#if QUICK_SWAP
// A hop: two pictures take the page's blocks. The base picture is in main memory then.
void d2HopKeep() { rowsKeep(0); d2AsideKeep(); }
#endif
// Its memory is mapped again and nothing of the page is seen: thirds that a photo of the last visit still holds, or
// the loader's picture held (the first third is no photo's).
void d2BaseAgain() {
    const int s = irqOff();
    bool any = false;
    for (int r = 0; r < 3; ++r) if (rowLent[r] && !(photoOn && (r
#if QUICK_SWAP
        || leafOn
#endif
        ))) { rowLent[r] = false; copyDue |= 1 << r; any = true; }
    if (any) { baseObjects(); if (slideOn) slideSprites(slideDy); }
    irqBack(s);
    if (any) d2PhotoCopy();
}
#if HG_SAYS_ABI_MINOR >= 9
// ================================================================== the page at once
// (interface 2.9, section 6f.) A picture of the page stands on this screen, out of block B, while Home is read and the page is built behind it. Then
// they change places in the first moment of a blank: the words, and the base picture's dots, the top third first (some 66 lines, ahead of the beam).
void d2PageOver() {
    hgScreenPageOver();
    d2BaseAgain();
}
#endif
// Bitmap sprites have no colour table: they give way to the backdrop, which has the colour. All else changes its colours.
struct Melting { u16 to[2], picture[256], marks[256], marksUp[256], pieces[16 * 256]; int base; };
static Melting *melting;
bool d2MeltReady(u16 upper, u16 lower) {
    if (!melting) melting = static_cast<Melting *>(malloc(sizeof(Melting)));
    if (!melting) return false;
    melting->to[0] = upper & 0x7FFF; melting->to[1] = lower & 0x7FFF; melting->base = -1;
    return true;
}
__attribute__((target("arm"), optimize("O2"))) static void meltTable(volatile u16 *shown, const u16 *own, int n, u32 to, u32 gone) {
    const u32 rb = (to & 0x7C1F) * gone, g = (to & 0x3E0) * gone, left = 16 - gone;
    for (int i = 0; i < n; ++i) {
        const u32 c = own[i];
        shown[i] = (((c & 0x7C1F) * left + rb) >> 4 & 0x7C1F) | (((c & 0x3E0) * left + g) >> 4 & 0x3E0);
    }
}
void d2Melt(int gone) {
    Melting *const m = melting;
    if (!m || gone < 1) return;
    volatile u16 *const pieces = reinterpret_cast<volatile u16 *>(VRAM_F);
    const u8 bank = VRAM_F_CR;
    if (gone < 16) VRAM_F_CR = VRAM_ENABLE | VRAM_F_LCD;
    if (m->base < 0) {
        m->base = 15 - baseDim;
        for (int i = 0; i < 256; ++i) { m->picture[i] = BG_PALETTE[i]; m->marks[i] = SPRITE_PALETTE[i]; m->marksUp[i] = SPRITE_PALETTE_SUB[i]; }
        for (int i = 0; i < 16 * 256; ++i) m->pieces[i] = pieces[i];
    }
    BG_PALETTE_SUB[0] = m->to[0];
    if (gone >= 16) {
        BG_PALETTE[0] = m->to[1];
        REG_DISPCNT &= ~0x1F00u;                // the four layers and the sprites
        REG_DISPCNT_SUB &= ~0x1F00u;
        return;
    }
    meltTable(BG_PALETTE, m->picture, 256, m->to[1], gone);
    meltTable(SPRITE_PALETTE, m->marks, 256, m->to[1], gone);
    meltTable(pieces, m->pieces, 16 * 256, m->to[1], gone);
    VRAM_F_CR = bank;
    const int alpha = m->base * (16 - gone) / 16;
    for (int b = 0; b < BaseObjs; ++b) {
        volatile u16 *const o = OAM + (NAV_SPRITE_MAIN_BASE_OAM + b) * 4;
        if (alpha > 0) o[2] = (o[2] & 0x0FFF) | alpha << 12;
        else o[0] = ATTR0_DISABLED;
    }
    topSpritesFade(16 - gone);
    meltTable(SPRITE_PALETTE_SUB, m->marksUp, 256, m->to[0], gone);
}
#endif
#endif
#ifdef HOME_GUEST_HW
void d2Backdrop() { if (slideOn) slideEntry0 = backdrop; else BG_PALETTE[0] = backdrop; }   // the plain colour stands: kept for later
#elif defined(HOME_GUEST)
void d2Backdrop() { BG_PALETTE[0] = backdrop; }
#elif QUICK_SWAP
void d2Backdrop() { const u16 is = themeCircleFirst(0, homePaperFirst(0, backdrop)); if (slideOn) slideEntry0 = is; else BG_PALETTE[0] = is; }
#else
void d2Backdrop() { BG_PALETTE[0] = themeCircleFirst(0, homePaperFirst(0, backdrop)); }
#endif
void d2BaseFadeTo(u16 rgb15) { backdrop = rgb15 & 0x7FFF; d2Backdrop(); }

void d2VideoBanks() {
#ifdef HOME_GUEST_HW
    const bool photo = topPhotoCase() == 2;      // it stands in block B and in twelve sprites already (hgStartup.c, the second plan)
    if (!photo) videoSetMode(MODE_0_2D);
    vramSetBankH(VRAM_H_LCD);
#else
    videoSetMode(MODE_0_2D);
#if QUICK_SWAP_MENU
#ifdef START_PICTURE
    if (startPictureUp) StoreAt[0] = StoreBehind;
    else
#endif
    vramSetBankH(VRAM_H_LCD);     // (nothing shows it: the store of copies, StoreAt)
#endif
#endif
    vramSetBankA(VRAM_A_MAIN_SPRITE_0x06400000);
    vramSetBankB(VRAM_B_MAIN_SPRITE_0x06420000);
#ifdef HOME_GUEST_HW
    vramSetBankC(VRAM_C_MAIN_BG_0x06020000);   // block D is the second engine's sprite memory in a hardware visit (topSprites.h)
#else
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
#endif
    vramSetBankE(VRAM_E_MAIN_BG);
    vramSetBankF(VRAM_F_LCD);
    toncset(VRAM_F, 0, 0x2000);
    vramSetBankF(VRAM_F_SPRITE_EXT_PALETTE);
    vramSetBankG(VRAM_G_LCD);
    static bool tablesCleared = false;
    if (!tablesCleared) {      // once: textures loaded later keep their colours over a second call
        tablesCleared = true;
        toncset16(reinterpret_cast<void *>(TableBase), 0, (TableEnd - TableBase) / 2);
    }
#ifdef D2_LIMITS
    toncset16(reinterpret_cast<void *>(LimitsLog), 0, LimitsFrames * 2);
#endif
    for (int i = 0; i < HashSize; ++i) cellHash[i] = NoCell;
    toncset(reinterpret_cast<void *>(ObjBase), 0, 0x20000);
#ifdef START_PICTURE
    if (!startPictureUp)            // the scene's sprites
#endif
    if (!rowLent[0]) toncset(reinterpret_cast<void *>(BaseBlocks), 0, rowLent[1] ? 0x8000 : 0x18000);
}
static void textUnknown(int page);
void d2VideoLayers() {
    textUnknown(0); textUnknown(1);
    // Text: 256 colours; a 32x64 map, so a scrolled page never comes round into view.
    u16 *map = reinterpret_cast<u16 *>(BgBase + TextMapBase * 0x800);
    for (int i = 0; i < 64 * 32; ++i) map[i] = i < 24 * 32 ? i : TextClearTile;
    toncset(reinterpret_cast<void *>(BgBase + TextCharBase[0] * 0x4000), 0, 0xC040);
#ifdef START_PICTURE
    if (!startPictureUp)            // the picture stands there
#endif
    toncset(reinterpret_cast<void *>(BgBase + TextCharBase[1] * 0x4000), 0, 0xC040);
    toncset(reinterpret_cast<void *>(BgBase + PanelMapBase * 0x800), 0, 0x1000);
#ifdef D2_BACK_LAYER
    backMade = false; waitBack[0] = waitBack[1] = NoBack;
#endif
    toncset(reinterpret_cast<void *>(BgBase + PanelCharBase * 0x4000), 0, 32);
    REG_BG2CNT = BG_PRIORITY(0) | BG_TILE_BASE(TextCharBase[textShown]) | BG_MAP_BASE(TextMapBase) | BG_COLOR_256 | BG_32x64;
    REG_BG2HOFS = 0; REG_BG1HOFS = 0; scrollNow[0] = scrollNow[1] = 0; scrollWrite();
    REG_BG1CNT = BG_PRIORITY(1) | BG_TILE_BASE(PanelCharBase) | BG_MAP_BASE(PanelMapBase) | BG_COLOR_16 | BG_32x64;
    // The base picture's sprites blend with the backdrop only (their own blend value); nothing else blends.
    REG_BLDCNT = BLEND_DST_BACKDROP;
    REG_BLDALPHA = 0;
#ifndef HOME_GUEST_HW
    REG_BLDY = 0;    // never used (no brightness effect is selected); a hardware visit writes no word it cannot read back
#endif
    d2Backdrop();
    baseObjects();
#ifdef D2_SLIDES
    if (slideDy) { const int s = irqOff(); slideSprites(slideDy); irqBack(s); }     // out of sight from its first line
#endif
    REG_DISPCNT = (REG_DISPCNT & ~(DISPLAY_BG0_ACTIVE | DISPLAY_BG1_ACTIVE | DISPLAY_BG3_ACTIVE | ENABLE_3D | DISPLAY_SPR_HBLANK
                                   | DISPLAY_SPR_2D_BMP_256 | DISPLAY_BG_EXT_PALETTE | DISPLAY_SPR_1D_SIZE_256))
                | DISPLAY_BG2_ACTIVE | DISPLAY_SPR_ACTIVE | DISPLAY_SPR_1D | DISPLAY_SPR_1D_SIZE_128
                | DISPLAY_SPR_1D_BMP | DISPLAY_SPR_1D_BMP_SIZE_256 | DISPLAY_SPR_EXT_PALETTE;
}
#ifdef D2_SLIDES
#define HG_PHOTO_OAM(i) (photoOn && (i) >= PhotoOam && (i) < PhotoOam + 12)
#else
#define HG_PHOTO_OAM(i) false
#endif
void d2LegacySpritesHide() {
    const int s = irqOff();
    for (int i = NAV_SPRITE_MAIN_LEGACY_OAM; i < NAV_SPRITE_MAIN_LEGACY_OAM + NAV_SPRITE_MAIN_LEGACY_OAMS; ++i) if (!HG_PHOTO_OAM(i)) OAM[i * 4] = ATTR0_DISABLED;
    irqBack(s);
}

// ================================================================== the base picture
// Block b (4 across, 3 down) holds its 64 rows of 64 dots one after another.
// A third that is lent to a photo (d2Photo) is in main memory only until it comes back.
#ifdef D2_SLIDES
#define BASE_LENT(by, there, here) if (rowLent[by]) { there; continue; } here
#else
#define BASE_LENT(by, there, here)
#endif
#if defined(HOME_GUEST_HW) && !defined(D2_LIMITS)
static void underGone();
#endif
#ifdef START_PICTURE
static u16 *waits;
void d2BaseWaits(u16 *rows) { waits = rows; }
#define BASE_WAITS(there) if (startPictureUp && startPictureBase) { there; return; }
void d2BaseStand() { d2BaseWrite(waits); }
#else
#define BASE_WAITS(there)
#endif
static volatile u32 baseStamp = 0;
u32 d2BaseStamp() { return baseStamp; }
void d2BaseWrite(const u16 *src) {
    baseStamp = baseStamp + 1;
    BASE_WAITS(if (src != waits) tonccpy(waits, src, 256 * 192 * 2))
#if defined(HOME_GUEST_HW) && !defined(D2_LIMITS)
    underGone();
#endif
    for (int by = 0; by < 3; ++by, src += 64 * 256) {
        BASE_LENT(by, if (src != baseRows + by * 64 * 256) tonccpy(baseRows + by * 64 * 256, src, 0x8000), rowDrawn[by] = src != baseRows + by * 64 * 256;)
        for (int row = 0; row < 64; ++row)
            for (int bx = 0; bx < 4; ++bx)
                tonccpy(reinterpret_cast<void *>(BaseBlocks + (by * 4 + bx) * 0x2000 + row * 128), src + row * 256 + bx * 64, 128);
    }
}
void d2BaseRead(u16 *dst) {
    BASE_WAITS(if (dst != waits) tonccpy(dst, waits, 256 * 192 * 2))
    for (int by = 0; by < 3; ++by, dst += 64 * 256) {
        BASE_LENT(by, if (dst != baseRows + by * 64 * 256) tonccpy(dst, baseRows + by * 64 * 256, 0x8000), if (dst == baseRows + by * 64 * 256) rowDrawn[by] = false;)
        for (int row = 0; row < 64; ++row)
            for (int bx = 0; bx < 4; ++bx)
                tonccpy(dst + row * 256 + bx * 64, reinterpret_cast<const void *>(BaseBlocks + (by * 4 + bx) * 0x2000 + row * 128), 128);
    }
}
u16 *d2BaseRowsAt() {
    baseStamp = baseStamp + 1;     // whoever asks is about to write
#ifdef D2_SLIDES
    for (int r = 0; r < 3; ++r) { if (rowLent[r]) return nullptr; rowDrawn[r] = true; }
#endif
    return reinterpret_cast<u16 *>(BaseBlocks);
}
#ifdef WIDE_TILES
int d2BaseDimNow() { return baseDim; }
bool d2BaseLines(const u16 *picture, const u32 (&which)[6]) {         // from above to below: faster than the beam, so in the blank it may go on beyond its end
    u16 *const blocks = d2BaseRowsAt(); if (!blocks) return false;
    for (int y = 0; y < 192; ++y) if (which[y >> 5] >> (y & 31) & 1) for (int b = 0; b < 4; ++b) armCopyMem32(blocks + ((y >> 6) * 4 + b) * 4096 + (y & 63) * 64, picture + y * 256 + b * 64, 128);
    return true;
}
#endif
#if defined(HOME_GUEST_HW) || !defined(HOME_GUEST)
static u16 baseDot(int x, int y) {
#ifdef START_PICTURE
    if (startPictureUp && startPictureBase) return waits[y * 256 + x];
#endif
#ifdef D2_SLIDES
    if (rowLent[y >> 6]) return baseRows[y * 256 + x];
#endif
    return *reinterpret_cast<const volatile u16 *>(BaseBlocks + ((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128 + (x & 63) * 2);
}
// The page's leading colour: of its own ground between the name's bubble and the bar, every dot by the two highest bits of
// red, green and blue; the dots of the kind there are most of, on average. The menu asks too, for a program that gets Home
// fresh from the card at every visit (homePageAhead): the same picture, so the same colour as Home itself says later.
u16 d2BaseLeading() {
    u16 many[64] = {}; int best = 0, sum[2][3] = {}, all[2] = {};
    const auto kind = [](u16 c) { return (c >> 3 & 3) | (c >> 8 & 3) << 2 | (c >> 13 & 3) << 4; };
    for (int y = 88; y < 176; y += 4) for (int x = 4; x < 256; x += 4) ++many[kind(baseDot(x, y))];
    for (int i = 1; i < 64; ++i) if (many[i] > many[best]) best = i;
    for (int y = 88; y < 176; y += 4) for (int x = 4; x < 256; x += 4) {
        const u16 c = baseDot(x, y);
        if (kind(c) != best) continue;
        // A strong colour counts for more than a pale one: white, pink and light blue together are a grey that is as good as white.
        const int part[3] = {c & 31, c >> 5 & 31, c >> 10 & 31};
        const int tint = std::max({part[0], part[1], part[2]}) - std::min({part[0], part[1], part[2]});
        ++all[0]; all[1] += tint * tint;
        for (int k = 0; k < 3; ++k) { sum[0][k] += part[k]; sum[1][k] += part[k] * tint * tint; }
    }
    const int by = all[1] > 0;   // (a page of greys has no tint: their average)
    int colour = 0;
    for (int k = 0; k < 3; ++k) colour |= (sum[by][k] + all[by] / 2) / all[by] << k * 5;
    // A strong one (a red, a yellow) fills both screens for as long as a game's picture shrinks over it and the page is read: a glare, not a ground. A dark shade of it then.
    const int part[3] = {colour & 31, colour >> 5 & 31, colour >> 10 & 31};
    if (std::max({part[0], part[1], part[2]}) - std::min({part[0], part[1], part[2]}) >= 20) { colour = 0; for (int k = 0; k < 3; ++k) colour |= part[k] * 7 / 32 << k * 5; }
    return colour;
}
#endif
void d2BasePixel(int x, int y, u16 colour) {
    if (x < 0 || x > 255 || y < 0 || y > 191) return;
    baseStamp = baseStamp + 1;
    BASE_WAITS(waits[y * 256 + x] = colour)
#ifdef D2_SLIDES
    if (rowLent[y >> 6]) { baseRows[y * 256 + x] = colour; return; }
    rowDrawn[y >> 6] = true;
#endif
    *reinterpret_cast<volatile u16 *>(BaseBlocks + ((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128 + (x & 63) * 2) = colour;
}

// ================================================================== the text layer
// Most of a page is empty, and all of it is 48 KB of video memory, 4 ms at every step of the row. So each page has a note of its rows:
// 0 = written empty here, and nobody wrote since. A row that is empty and stays so is left out. Whoever writes a page by hand asks for
// its tiles first (d2TextTiles) and names its rows, of which nothing is known any more, or says which hold ink. The note goes to 0 before the row is cleared, so ink that
// comes out of an interrupt meanwhile keeps its 1.
alignas(4) static volatile u8 textInk[2][192];
static void textUnknown(int page) { volatile u32 *note = reinterpret_cast<volatile u32 *>(textInk[page]); for (int i = 0; i < 192 / 4; ++i) note[i] = 0x01010101; }
__attribute__((target("arm"), optimize("O2"), noinline)) static void textRow(u32 *tiles, volatile u8 *note, int y, const u32 *from) {
    u32 ink = 0;
    for (int i = 0; i < 64 && !ink; i += 8) ink = from[i] | from[i + 1] | from[i + 2] | from[i + 3] | from[i + 4] | from[i + 5] | from[i + 6] | from[i + 7];
    if (!ink && !note[y]) return;
    note[y] = ink != 0;
    u32 *dst = tiles + (y >> 3) * 32 * 16 + (y & 7) * 2;
    for (int tx = 0; tx < 32; ++tx, dst += 16, from += 2) { dst[0] = from[0]; dst[1] = from[1]; }
    if (ink) note[y] = 1;   // the blank may have written the same page meanwhile and called this row empty
}
void d2TextRows(int page, const u8 *src, int rows, int first) {
    u32 *const tiles = reinterpret_cast<u32 *>(BgBase + textBase(page) * 0x4000);
    for (int y = 0; y < rows; ++y) textRow(tiles, textInk[textNote(page)], first + y, reinterpret_cast<const u32 *>(src + y * 256));
}
void d2TextBlit(int page, const u8 *src, int top, int bottom, int left, int right) {
    u32 *const tiles = reinterpret_cast<u32 *>(BgBase + textBase(page) * 0x4000);
    volatile u8 *const note = textInk[textNote(page)];
    alignas(4) u8 row[256];
    const bool whole = left <= 0 && right >= 256 && !(reinterpret_cast<uintptr_t>(src) & 3);
    for (int y = 0; y < 192; ++y, src += 256) {
        const bool out = y < top || y >= bottom;
        if (whole && !out) { textRow(tiles, note, y, reinterpret_cast<const u32 *>(src)); continue; }
        if (out) memset(row, 0, 256);
        else {
            memcpy(row, src, 256);
            if (left > 0) memset(row, 0, left);
            if (right < 256) memset(row + right, 0, 256 - right);
        }
        textRow(tiles, note, y, reinterpret_cast<const u32 *>(row));
    }
}
#if defined(HOME_GUEST_HW) && !defined(D2_LIMITS)
// Home has no layer to spare for them: the held game's scroll of layer 3 cannot be read back, so it is never written. The words
// are put into the picture under the panel instead, dot by dot, and the dots that were there come back after the sheet.
namespace {
struct UnderDot { u16 at, words, picture; };       // at: halfword in the picture's blocks
constexpr int UnderMost = 5000;                    // three full lines of the title's letters are about 2500
UnderDot *underDots = nullptr;
volatile int underCount = 0;
volatile bool underPainted = false;
}
// The address as it is, out of the compiler's sight: halved for a halfword index it looks like the game's own memory to the image check.
static inline volatile u16 *underPicture() { uintptr_t p = BaseBlocks; asm("" : "+r"(p)); return reinterpret_cast<volatile u16 *>(p); }
static void underGone() { underCount = 0; underPainted = false; }   // another picture: nothing to put back
bool d2UnderTake(const u8 *page) {
    if (underPainted) return false;
    underCount = 0;
    if (!underDots && !(underDots = static_cast<UnderDot *>(malloc(UnderMost * sizeof(UnderDot))))) return false;
    const u32 *from = reinterpret_cast<const u32 *>(BgBase + TextCharBase[textShown] * 0x4000);
    const volatile u16 *const picture = underPicture();
    int n = 0;
    for (int t = 0; t < 24 * 32; ++t) for (int half = 0; half < 16; ++half) {
        const int y = (t >> 5) * 8 + (half >> 1), left = (t & 31) * 8 + (half & 1) * 4;
        u32 ink = *from++;
        if (page) ink = *reinterpret_cast<const u32 *>(page + y * 256 + left);
        if (!ink) continue;
        if (rowLent[y >> 6]) return false;
        for (int x = left; ink; ink >>= 8, ++x) if (ink & 0xFF) {
            if (n == UnderMost) return false;
            const u16 at = ((y >> 6) * 4 + (x >> 6)) * 0x1000 + (y & 63) * 64 + (x & 63);
            underDots[n++] = {at, u16(BG_PALETTE[ink & 0xFF] | BIT(15)), picture[at]};
        }
    }
    underCount = n;
    return true;
}
void d2UnderShow(bool on) {
    if (on == underPainted) return;
    const int n = underCount;
    volatile u16 *const picture = underPicture();
    baseStamp = baseStamp + 1;
    for (int i = 0; i < n; ++i) picture[underDots[i].at] = on ? underDots[i].words : underDots[i].picture;
    underPainted = on;
}
void d2UnderErase(int line, int lines) {
    const int irq = enterCriticalSection();
    volatile u16 *const picture = underPicture();
    for (int i = 0; i < underCount; ++i) {
        UnderDot &d = underDots[i]; const int y = d.at >> 14 << 6 | (d.at >> 6 & 63);
        if (y < line || y >= line + lines) continue;
        if (underPainted) picture[d.at] = d.picture;
        d.words = d.picture;
    }
    leaveCriticalSection(irq);
}
#elif defined(HOME_GUEST) || defined(D2_LIMITS)
bool d2UnderTake(const u8 *) { return false; }
void d2UnderShow(bool) {}
void d2UnderErase(int, int) {}
#else
// Block E: its map after the panel's, its tiles after the panel's. Only tiles with ink are kept: a page has 768, the place 383.
constexpr int BehindMapBase = 4, BehindCharBase = 2, BehindFirst = 128, BehindEnd = 512;
static_assert(BehindCharBase * 0x4000 + BehindFirst * 64 == PanelCharBase * 0x4000 + PanelMaxTiles * 32);
bool d2UnderTake(const u8 *page) {
    const u32 *from = reinterpret_cast<const u32 *>(BgBase + TextCharBase[textShown] * 0x4000);
    u32 *const tiles = reinterpret_cast<u32 *>(BgBase + BehindCharBase * 0x4000);
    u16 *const map = reinterpret_cast<u16 *>(BgBase + BehindMapBase * 0x800);
    for (int i = 0; i < 16; ++i) tiles[BehindFirst * 16 + i] = 0;
    int next = BehindFirst + 1;
    for (int t = 0; t < 32 * 32; ++t, from += 16) {
        u32 ink = 0, dots[16];
        if (t < 24 * 32) for (int i = 0; i < 16; ++i)
            ink |= dots[i] = page ? *reinterpret_cast<const u32 *>(page + ((t >> 5) * 8 + (i >> 1)) * 256 + (t & 31) * 8 + (i & 1) * 4) : from[i];
        if (!ink) { map[t] = BehindFirst; continue; }
        if (next == BehindEnd) return false;
        for (int i = 0; i < 16; ++i) tiles[next * 16 + i] = dots[i];
        map[t] = next++;
    }
    return true;
}
void d2UnderShow(bool on) {
    if (on) {
        REG_BG3CNT = BG_PRIORITY(2) | BG_TILE_BASE(BehindCharBase) | BG_MAP_BASE(BehindMapBase) | BG_COLOR_256 | BG_32x32;
        REG_BG3HOFS = 0; REG_BG3VOFS = 0;
        REG_DISPCNT |= DISPLAY_BG3_ACTIVE;
        if (REG_DISPCNT & (DISPLAY_WIN0_ON | DISPLAY_WIN1_ON)) { WIN_IN |= 8 | 8 << 8; WIN_OUT |= 8; }
    } else REG_DISPCNT &= ~DISPLAY_BG3_ACTIVE;
    wordsBehind = on;
}
#endif
#if (defined(HOME_GUEST_HW) && (HG_SAYS_ABI_MINOR >= 9 || QUICK_SWAP)) || !defined(HOME_GUEST)
// ================================================================== the page for the next visit
// The picture for the next visit is made of what stands in memory, by the processor (pageCompose.h). The tables are taken in one go, in a blank; the
// tiles and the layers are read where they are, row after row. So the caller makes it twice: something that changed meanwhile gives another sum.
// The menu makes one for the first visit (fileBrowse.cpp, homePageAhead), while no layer is on: there the base picture's sprites are painted, too.
struct PageWork {
    PageCompose::Source source;
    PageCompose::Colours colours;
    PageCompose::Pieces pieces;
    alignas(4) u16 table[128 * 4], dots[D2PageRows * 256];
};
static PageWork *pageWork;
int d2PageBegin() {
    if (!pageWork && !(pageWork = static_cast<PageWork *>(malloc(sizeof(PageWork))))) return -1;
    PageWork &w = *pageWork;
#ifdef HOME_GUEST_HW
    if (!baseRows) return -1;
    for (int r = 0; r < 3; ++r) if (rowDrawn[r] && !rowLent[r]) { rowDrawn[r] = false; baseThird(r, true, baseRows + r * 64 * 256); }   // (a dot drawn meanwhile says so again)
#endif
    if (REG_VCOUNT < 192 || REG_VCOUNT > 240) swiWaitForVBlank();
    const int s = irqOff();
    const int line = REG_VCOUNT;
    bool still = line >= 192 && line <= 250 && !waiting && !texDirtyAny && !palDirtyAny && !baseDim && !dimDue;
#ifdef HOME_GUEST_HW
#ifdef D2_LIMITS
    constexpr bool underPainted = false;
#endif
    still = still && !underPainted && !rowDrawn[0] && !rowDrawn[1] && !rowDrawn[2] && (REG_DISPCNT & DISPLAY_BG2_ACTIVE) && !(REG_DISPCNT & DISPLAY_BG1_ACTIVE);
#endif
    if (still) {
        const u8 bank = VRAM_F_CR;
        VRAM_F_CR = VRAM_ENABLE | VRAM_F_LCD;
        armCopyMem32(w.colours.wide, reinterpret_cast<const void *>(VRAM_F), sizeof(w.colours.wide));
        VRAM_F_CR = bank;
        armCopyMem32(w.table, reinterpret_cast<const void *>(OAM), sizeof(w.table));
        armCopyMem32(w.colours.layer, reinterpret_cast<const void *>(BG_PALETTE), sizeof(w.colours.layer));
        armCopyMem32(w.colours.sprite, reinterpret_cast<const void *>(SPRITE_PALETTE), sizeof(w.colours.sprite));
#ifdef HOME_GUEST_HW
        if (slideOn && w.colours.layer[0] == d2StrokePlain) w.colours.layer[0] = slideEntry0;
        // Every sprite at its own place, however far down the page stands (slideSprites); the base picture is read from main memory.
        for (int i = 0; i < 128; ++i) {
            u16 *const o = w.table + i * 4;
            if (slid[i] && o[0] == slidTo[i] && ((slidWas[i] & ATTR0_ROTSCALE) || (o[1] & SlideMark))) { o[0] = slidWas[i]; o[1] &= ~SlideMark; }
            if ((i >= NAV_SPRITE_MAIN_BASE_OAM && i < NAV_SPRITE_MAIN_BASE_OAM + BaseObjs) || (photoOn && i >= PhotoOam && i < PhotoOam + 12)) o[0] = ATTR0_DISABLED;
        }
#endif
#ifndef HOME_GUEST
        w.colours.layer[0] = backdrop;   // (the next scene's colour is on)
#endif
        w.source.textDown = scrollNow[1];
    }
    irqBack(s);
    if (!still) return 0;
    w.source.sprites = reinterpret_cast<const uint8_t *>(ObjBase);
#ifdef HOME_GUEST_HW
    w.source.base = baseRows;
#else
    w.source.base = nullptr;
#endif
    w.source.text = reinterpret_cast<const uint32_t *>(BgBase + TextCharBase[textShown] * 0x4000);
    w.source.textMap = reinterpret_cast<const uint16_t *>(BgBase + TextMapBase * 0x800);
    w.source.panel = nullptr;
    w.source.panelMap = nullptr;
    w.source.panelDown = 0;
    return PageCompose::collect(w.table, w.pieces) ? 1 : -1;
}
const u16 *d2PageDots(int first, u32 &sum) {
    PageWork &w = *pageWork;
    for (int y = 0; y < D2PageRows; ++y) PageCompose::row(w.source, w.colours, w.pieces, first + y, w.dots + y * 256);
    sum = PageCompose::sum(reinterpret_cast<const uint32_t *>(w.dots), D2PageRows * 128, sum);
    return w.dots;
}
void d2PageLay(u16 *to, int first) { for (int y = 0; y < D2PageRows; ++y) PageCompose::row(pageWork->source, pageWork->colours, pageWork->pieces, first + y, to + y * 256); }
void d2PageEnd() { free(pageWork); pageWork = nullptr; }
#if QUICK_SWAP
// ================================================================== one picture goes over into another, in its place
// What stands on the photo's twelve sprites (the game's own lower picture, the plain colour, or this page) becomes `to`, or without one Home's page as it is ready below
// the edge (d2PageBegin), or, before that or after d2PageEnd, the plain colour. Every second row a refresh, out of video memory and back into it, so there is no second copy of anything: after the last step all of it is `to`.
// Shares of 32 of what is still missing, so that two neighbouring rows are never more than a tenth apart (every third row in three steps was a comb one could see). Rounded: cut off, six of them made the picture darker.
__attribute__((target("arm"), optimize("O2"), noinline)) void d2CrossDots(u16 *at, const u16 *to, int step) {      // 64 of them
    static constexpr u8 Goes[D2CrossSteps] = {3, 5, 7, 8, 10, 12, 13, 16, 19, 22, 32, 32};
    u32 A = 0xFC1F83E0u, B = 0xFC1F07E0u, C = 0xFDFFBFEFu, D = 0xFDFF7FEFu;               // turned over here, as the image check takes the masks for addresses
    asm("mvn %0, %0\n mvn %1, %1\n mvn %2, %2\n mvn %3, %3" : "+r"(A), "+r"(B), "+r"(C), "+r"(D));
    const u32 k = Goes[step]; u32 *const d = reinterpret_cast<u32 *>(at); const u32 *const f = reinterpret_cast<const u32 *>(to);
    if (k == 32) { armCopyMem32(d, f, 128); return; }
    alignas(4) u32 dots[32]; armCopyMem32(dots, d, 128);      // in one go there and back: a word at a time the screen's memory took longer than the sum
    for (int i = 0; i < 32; ++i) {
        const u32 o = dots[i], n = f[i], oa = o & A, ob = o >> 5 & B;      // o * (32 - k) + n * k
        dots[i] = (((oa << 5) + ((n & A) - oa) * k + C) >> 5 & A) | (((ob << 5) + ((n >> 5 & B) - ob) * k + D) >> 5 & B) << 5 | 0x80008000u;
    }
    armCopyMem32(d, dots, 128);
}
#ifdef HOME_GUEST_HW
extern "C" volatile u32 __hg_vblank_count;
#endif
// Two pictures that go over into each other, whole ones in main memory: only where they are not the same is there anything to mix (64 dots a bit). The last two steps lay down all of it. null: not known.
static u8 crossSame[192]; static bool crossParts;
void d2CrossBetween(const u16 *one, const u16 *other) {
    crossParts = false; if (!one || !other) return;
    const u32 *a = reinterpret_cast<const u32 *>(one), *b = reinterpret_cast<const u32 *>(other);
    for (int y = 0; y < 192; ++y) { u8 same = 0; for (int bx = 0; bx < 4; ++bx, a += 32, b += 32) { int i = 0; while (i < 32 && !((a[i] ^ b[i]) & 0x7FFF7FFF)) ++i; same |= (i == 32) << bx; } crossSame[y] = same; }
    crossParts = true;
}
void d2CrossStep(const u16 *to, int step) {
    alignas(4) u16 line[256];
#ifdef HOME_GUEST_HW
    if (!to) while (REG_VCOUNT >= 96 && REG_VCOUNT < 192) ;          // (Home's page is made row by row: that takes about a refresh, so it sets out with the beam)
    const u32 begun = __hg_vblank_count;                               // behind the beam all the way, for overtaken in the middle one refresh would show two steps;
    const bool ahead = to;                                             // From a picture that lies ready it goes at its own pace, twice the beam's: where it passes the beam, a tenth more or less of the way is nothing to see, but waiting took 110 lines, and the card above every second refresh
#endif
    if (!to && !pageWork) armFillMem32(line, (d2StrokePlain | d2StrokePlain << 16) | 0x80008000u, 512);
    for (int y = step & 1; y < 192; y += 2) {
        const int r = y >> 6; if (!(leafHas >> r & 1)) continue;             // (Home's page comes back already)
        const u16 *from = to + y * 256;
#ifdef HOME_GUEST_HW
        while (!ahead && __hg_vblank_count == begun && (REG_VCOUNT >= 192 || int(REG_VCOUNT) <= y)) ;
#endif
        if (!to) { if (pageWork) PageCompose::row(pageWork->source, pageWork->colours, pageWork->pieces, y, line); from = line; }
        const MemoryFirst first;
        const int same = crossParts && step < D2CrossSteps - 2 ? crossSame[y] : 0;
        for (int bx = 0; bx < 4; ++bx, from += 64) if (!(same >> bx & 1)) d2CrossDots(quarterAt(3 - r, bx * 64, y), from, step);
    }
    if (!to && pageWork && step == D2CrossSteps - 1) quarterFill(0, baseRows);      // its upper third: in the blank there is no time for all three
}
#ifdef HOME_GUEST_HW
// In the blank after the last step: Home's page itself in the place of its picture. false: too late in this one.
bool d2CrossHome() {
    if (REG_VCOUNT < 192 || REG_VCOUNT > 255) return false;
    const int s = irqOff(); d2LeafPose(0, 0, 16); leafDue &= ~64; d2Slide(0); irqBack(s);
    d2LeafCopy(); d2LeafOver();
    return true;
}
// The other way, Home's page stands: its picture in its place, and the page below the edge. d2PageBegin has been. to: room for the picture.
void d2CrossLeaves(u16 *to) {
    for (int y = 0; y < 192; ++y) PageCompose::row(pageWork->source, pageWork->colours, pageWork->pieces, y, to + y * 256);
    quarterFill(3, to);                                  // nobody's while the page stands
    do swiWaitForVBlank(); while (REG_VCOUNT < 192 || REG_VCOUNT > 240);
    const int s = irqOff(); leafTake(); d2Slide(192); irqBack(s);
    quarterFill(2, to + 64 * 256); quarterFill(1, to + 128 * 256);      // ahead of the beam
}
#endif
#endif
#endif
void *d2TextTiles(int page, int first, int end, const u8 *ink) { for (int y = first; y < end; ++y) textInk[textNote(page)][y] = !ink || ink[y]; return reinterpret_cast<void *>(BgBase + textBase(page) * 0x4000); }
void d2TextShow(int page) {
    textShown = TEXT_PAGE(page);
    REG_BG2CNT = BG_PRIORITY(0) | BG_TILE_BASE(textBase(textShown)) | BG_MAP_BASE(TextMapBase) | BG_COLOR_256 | BG_32x64;
}
int d2TextShown() { return textShown; }
void d2TextScroll(int lines) { scrollNow[1] = lines & 511; scrollWrite(); }
#ifdef HOME_GUEST_HW
// A later visit of a kept Home (interface 2.6): the block-mapping words cannot be read back and are 0
// again, the game's scroll words may be others. Everything else of the display is put back by the runtime.
void d2VideoAgain() {
    // The loader read the game's scroll words at the tap: Home's own go in first, so that a page that was put
    // aside out of sight (d2Slide) is still out of sight when its memory comes back under its layers.
    const HomeGuestBoot *boot = hgBoot();
    const bool given = boot && (boot->flags & HGA_BOOT_SCROLL);
    if (given) { d2MeasureScrollAgain(); REG_BG1HOFS = layerRight; REG_BG2HOFS = 0; scrollWrite(); }
    vramSetBankA(VRAM_A_MAIN_SPRITE_0x06400000);
    vramSetBankB(VRAM_B_MAIN_SPRITE_0x06420000);
    vramSetBankC(VRAM_C_MAIN_BG_0x06020000);
    vramSetBankD(VRAM_D_SUB_SPRITE);
    vramSetBankE(VRAM_E_MAIN_BG);
    vramSetBankF(VRAM_F_SPRITE_EXT_PALETTE);
    vramSetBankG(VRAM_G_LCD);
    vramSetBankH(VRAM_H_LCD);
    vramSetBankI(VRAM_I_LCD);
    if (!given) { d2MeasureScrollAgain(); REG_BG1HOFS = layerRight; REG_BG2HOFS = 0; scrollWrite(); }
    textUnknown(0); textUnknown(1);
}

#endif
void d2TextPlot(int page, int x, int y, u8 index) {
    if (x < 0 || x > 255 || y < 0 || y > 191) return;
    textInk[textNote(page)][y] = 1;
    volatile u16 *p = reinterpret_cast<volatile u16 *>(BgBase + textBase(page) * 0x4000 + ((y >> 3) * 32 + (x >> 3)) * 64 + (y & 7) * 8 + (x & 6));
    *p = (x & 1) ? (*p & 0x00FF) | index << 8 : (*p & 0xFF00) | index;
}

#ifdef WIDE_TILES
// ================================================================== the page of wide tiles
void d2LayerTake() {
    const int s = irqOff();
    REG_DISPCNT &= ~DISPLAY_BG1_ACTIVE;
    panelOnLayer = false; panelCutShown = -1;
    toncset(reinterpret_cast<void *>(BgBase + PanelMapBase * 0x800), 0, 0x1000);
    toncset(reinterpret_cast<void *>(BgBase + PanelCharBase * 0x4000), 0, 32);
    REG_BG1CNT = BG_PRIORITY(1) | BG_TILE_BASE(PanelCharBase) | BG_MAP_BASE(PanelMapBase) | BG_COLOR_16 | BG_64x32;
    REG_BG1HOFS = layerRight = 0;
    layerLent = true;
    irqBack(s);
}
void d2LayerScroll(int right, int lines) { REG_BG1HOFS = layerRight = right & 511; scrollNow[0] = lines & 511; scrollWrite(); }
void d2LayerBack() {
    const int s = irqOff();
    REG_DISPCNT &= ~DISPLAY_BG1_ACTIVE;
    layerLent = false; REG_BG1HOFS = layerRight = 0;
    toncset(reinterpret_cast<void *>(BgBase + PanelMapBase * 0x800), 0, 0x1000);
    REG_BG1CNT = BG_PRIORITY(1) | BG_TILE_BASE(PanelCharBase) | BG_MAP_BASE(PanelMapBase) | BG_COLOR_16 | BG_32x64;
    irqBack(s);
    if (panelTex) d2PanelPrepare(panelTex);
}
int d2RoomTake(int units, int *left) {
    const int s = irqOff();
    cellSweep();
    if (left) *left = 1024 - CellFirstUnit - unitsUsed;
    const int at = unitsAlloc(units);
    irqBack(s);
    return at;
}
void d2RoomBack(int first, int units) { if (first < 0) return; const int s = irqOff(); unitsFree(first, units); irqBack(s); }
void d2OwnTake() { const int s = irqOff(); for (PalEnt &e : palEnt[D2OwnPalette]) { e.owner = 0xFFFE; e.scene = 0xFFFFFFFFu; } irqBack(s); }
void d2OwnColours(const u16 *colours) {
    const int s = irqOff();
    for (PalEnt &e : palEnt[D2OwnPalette]) { e.owner = colours ? 0xFFFE : 0; e.scene = colours ? 0xFFFFFFFFu : 0; }   // never the oldest one (palFor)
    if (colours) { ownColours = colours; palDirtyAny = true; }
    irqBack(s);
}
void d2Over() { overPanel = true; }
void d2RowTake(D2Row *to) { const int s = irqOff(); if (to) to->there = false; rowAsked = to; if (!to) rowTakes = nullptr; irqBack(s); }
void d2RowPiece(const D2Row::Piece &p, int right, int down) {
    if (!building || (p.owner != FillOwner && (p.owner >= MaxTex || !tex[p.owner].used))) return;
    expectNow = p.expect; piece(p.owner, p.sub, p.colour, p.x + right, p.y + down, p.flip, p.u, p.v, p.w, p.h); expectNow = 0;
}
void d2RowBack(const D2Row &r, int right) {
#ifdef D2_BACK
    if (building) for (int k = 0; k < 2; ++k) if (const int x = r.back[k].x + right; r.back[k].which >= 0 && x > -256 && x < 256) buildBack[k] = {s16(x), r.back[k].y, r.back[k].tint, r.back[k].which};
#endif
}
void d2OwnSprite(int x, int y, int w, int h, int unit) {
    if (y >= 192 || y + h <= 0 || x >= 256 || x + w <= 0) return;
    if (nOver >= OverMax) { ++d2Stats.dropped; return; }
    const Shape &k = shapeOf(w, h);
    buildOver[nOver++] = {u16(k.shape << 14 | (y & 255) | ATTR0_COLOR_256), u16(k.size << 14 | (x & 511)), u16(unit | 1 << 10 | D2OwnPalette << 12)};
}
#ifndef HOME_GUEST
void d2OwnPart(int x, int y, int w, int h, int unit, int flip, bool fades) {
    if (y >= 192 || y + h <= 0 || x >= 256 || x + w <= 0) return;
    if (nOver >= OverMax) { ++d2Stats.dropped; return; }
    const Shape &k = shapeOf(w, h);
    buildOver[nOver++] = {u16(k.shape << 14 | (y & 255) | ATTR0_COLOR_256 | (fades ? 1 << 10 : 0)), u16(k.size << 14 | (x & 511) | flip << 12), u16(unit | D2OwnPalette << 12)};
}
#endif
void d2OwnPicture(int x, int y, int unit) {
    if (y >= 192 || y + 64 <= 0 || x >= 256 || x + 64 <= 0) return;
    if (nOver >= OverMax) { ++d2Stats.dropped; return; }
    buildOver[nOver++] = {u16((y & 255) | ATTR0_BMP), u16(ATTR1_SIZE_64 | (x & 511)), u16(unit >> 1 | 1 << 10 | 15 << 12)};
}
#endif

#ifdef D2_STILL
// ================================================================== the screen as a still picture
// The engine takes it itself, in one refresh, from what it shows. The block it lands in is the text layer's: the page of words
// stands meanwhile in block E, where the dialog panel's tiles are. Those are made again at the end, for the panel there is then.
static void stillWordsTo(uintptr_t to, uintptr_t from) { armCopyMem32(reinterpret_cast<void *>(to), reinterpret_cast<const void *>(from), 0xC000); }
constexpr uintptr_t StillWords = BgBase + PanelCharBase * 0x4000;
constexpr u32 DisplayFrom = 0xF0000;          // what the engine shows: its layers, or a block as it is, and which
void d2StillVBlank() {
    if (still == StillOff || still >= StillShown) return;
    const int line = REG_VCOUNT;
    if (line < 192 || line > 225) return;                      // too late for all of it: the next one
    if (still == StillWanted) {
        stillWordsTo(StillWords, BgBase + TextCharBase[textShown] * 0x4000);
        still = StillTaken;
        textUnknown(0);
        d2TextShow(textShown);
        vramSetBankD(VRAM_D_LCD);
        REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_COMPOSITED) | DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(DCAP_BANK_VRAM_D);
    } else if (!(REG_DISPCAPCNT & DCAP_ENABLE)) {
        REG_DISPCNT = (REG_DISPCNT & ~DisplayFrom) | MODE_FB3;
        still = StillShown;
    }
}
bool d2StillTake() {
    if (still || waitPanel.visible || (REG_DISPCNT & DISPLAY_BG1_ACTIVE) || wordsBehind) return false;   // (a folder's back lies beside the words' place)
    panelWaits = panelOnLayer;                                 // its tiles go in any case
    panelOnLayer = false;
    still = StillWanted;
    for (int i = 0; i < 30 && still != StillShown; ++i) swiWaitForVBlank();
    if (still == StillShown) return true;
    d2StillGo();
    d2StillEnd();
    return false;
}
void d2StillGo() {
    if (still == StillOff) return;
    REG_DISPCNT = (REG_DISPCNT & ~DisplayFrom) | MODE_0_2D;
    still = still == StillWanted ? StillOff : StillGone;
}
bool d2StillStands() { return still != StillOff && still != StillGone; }
void d2StillEnd() {
    if (still == StillGone) {
        // Both pages hold the same words, there and here: the layer may change its place at any line.
        vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
        for (int page = 0; page < 2; ++page) {
            const uintptr_t at = BgBase + TextCharBase[page] * 0x4000;
            stillWordsTo(at, StillWords);
            toncset(reinterpret_cast<void *>(at + TextClearTile * 64), 0, 64);
        }
        const int s = irqOff();
        still = StillOff;
        textUnknown(0); textUnknown(1);
        d2TextShow(textShown);
        irqBack(s);
    }
    if (still == StillOff && panelWaits) { panelWaits = false; d2PanelPrepare(panelTex); }
}
#endif
#endif // !HG_PAINTED

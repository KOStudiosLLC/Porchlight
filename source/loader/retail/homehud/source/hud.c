/* hud.c: the level pill over a running game (HOME_HUD; home_hud.h says how a press gets here).
 *
 * While the pill is up, ce9's stub calls hsvHud at each interrupt the game's ARM9 takes, before the game's own handler:
 * interrupts off, the game's memory map, a stack of our own (hud_start.s). Once a frame, in the picture's rows above the pill's
 * (an interrupt of our own), the pill goes over the game's picture as four sprites, in whatever of the sprite list, sprite
 * palettes and sprite memory the game does not show anything with in that frame; below the pill's rows, and at the latest at
 * the first interrupt of the next blank before the game's handler runs, all of it is put back. What the game itself has
 * written there meanwhile is left as it wrote it. If anything is in doubt the frame goes without the pill.
 *
 * The game's own time is the dearest thing here: what its ARM9 does later, the sound hears later. So both are done at a row
 * at which the game's program only waits (waits()): two rows late above the pill, by which most games have sent their sound
 * commands, and from TRY_FROM on every few rows. Only if there is no such row it is done at the last one all the same. The game's other interrupts do not come here at all (listen()).
 *
 * A game that counts on interrupts of its own in the picture gets the pill in the blank before it, at HUD_LINE.
 *
 * Where the game's window masks keep sprites out of a part of the screen (their edges cannot be read back), sprites are let
 * through on the pill's own rows only, by two more interrupts of our own in the picture. Only if none of the game's sprites
 * stands on those rows, nor on MASK_ROOM lines above and below for an interrupt that comes late: nothing hidden can show.
 *
 * When and where the pill moves: hudCore.h, the menu's and Home's. Its dots: hud_art.h, made from the menu's picture. */
#include <stdbool.h>
#include <stddef.h>
#include "home_supervisor.h"
#include "home_hud.h"
#include "sv_lines.h"
#ifdef __arm__
#pragma GCC push_options
#pragma GCC optimize ("Os")                   /* half the size; it runs once a frame, the pill's own loops are the ones that count */
#pragma GCC target ("thumb")
#endif
#include "hudCore.h"
#ifdef __arm__
#pragma GCC pop_options
#endif
#include "hud_art.h"

#ifndef HW
#define HW(a) (a)                             /* tools/home_hud_test.py puts its own memory here */
#endif
#define REG16(a) (*(volatile uint16_t *)HW(a))
#define REG32(a) (*(volatile uint32_t *)HW(a))
#define R_STAT   0x04000004u
#define R_VCOUNT 0x04000006u
#define R_CAPCNT 0x04000064u
#define R_TIMER  0x04000100u
#define R_IE     0x04000210u
#define R_IF     0x04000214u
#define R_POWCNT 0x04000304u
#define IRQ_HBLANK 2u
#define IRQ_VCOUNT 4u
#define IRQ_TIMER  8u

/* Lines count from the blank's start here: 0 is VCOUNT 192, 71 the picture's first row. */
#define LINES    263u
#define FROM_BLANK(v) ((v) >= 192u ? (v) - 192u : (v) + 71u)
#define GO_ROW   65u         /* the pill goes in one GO_STEP above this row if the game is found waiting there, else at it: so late */
#define GO_STEP  6u          /* that most games have done their work by then. Every try in vain costs the game some of its time. After */
#define GO_FROM  47u         /* a frame in which no interrupt came in time the tries begin here, and come back down step by step */
#define GO_LAST  139u        /* the last moment to begin, row 68 */
#define GO_ROOM  71u         /* and the last row to begin the copying at */
#define HUD_LINE 250u        /* VCOUNT for a game with interrupts of its own in those rows ... */
#define HUD_LAST 65u         /* ... if it can begin by here (257): it is in before the first row */
#define TAKES    16u         /* lines, more than it ever took */
#define TRY_FROM 142u        /* rows at which it may go out: from here in steps of TRY_STEP */
#define TRY_STEP 12u
#define TRY_LAST 180u
#define MASK_ROOM 8u         /* lines */
#define GIVE_UP  60u         /* frames in a row without an interrupt in time */
#define OWED_SCENE 30u       /* and frames after which a game with other sprite memory has gone on to another scene */
#define OWED_MOST 600u       /* frames after which nobody waits any more for the game to map a block back (tilesBack) */
#define GIVE_UP0 8u          /* the same before the pill has been up at all: the press is old by then */
#define WORKS    2u          /* frames in a row in which the game never waited: it loads or is at its limit, and the pill gives way */
#define AWAY_ROW 178u        /* the row at which it is looked at while the pill is away: a game with time to spare waits by then */
#define WAITS    8u          /* frames in a row in which it waited: the pill comes back; each time it has to give way 4 times as many */
#define LATE_OPEN 4u         /* times the masks were opened too late: that game gets no pill through its masks any more */
#define AREA_X0  0           /* what the pill can cover: its body slides from x -28 to 4, rows 77-138, 2 more with the bump */
#define AREA_X1  26
#define AREA_Y0  75
#define AREA_Y1  141
#define PIECES   4
#define COLOURS  15

/* The pill's colours until Home hands over the theme's (open: lanes/H/HANDOFF.md): the menu's rule for a skin without a colour of its own, the ink. */
#define HUD_BG     0x7379u   /* 25,27,28 */
#define HUD_INK    0x2108u   /*  8, 8, 8 */
#define HUD_ACCENT HUD_INK

enum { NO_OFF = 0, NO_LAYERS, NO_SPRITES, NO_RECORDED, NO_WINDOW, NO_ENTRY, NO_PALETTE, NO_MEMORY, NO_LATE, NO_MATCH, NO_MOVING, NO_COUNT };

typedef struct HudState {
    uint32_t magic;                          /* 'HUDG', for the tools */
    uint32_t seen;                           /* HsvHud.seq told to the core */
    uint32_t frame;                          /* frames since the pill came up */
    uint16_t at;                             /* lines from the blank's start at the last look: a smaller one is a new frame */
    uint16_t stat;                           /* the match line and its enable as the game had them */
    uint16_t match;                          /* and as they are ours; 0: the game's */
    uint8_t  timer;                          /* or 1 + the timer that runs for us */
    uint8_t  late;                           /* the game wrote sprites after we had looked: nothing more for this press */
    uint8_t  looked, sure, due, early;       /* list[] is this frame's; a frame has gone by in which the game left it alone;
                                                this frame's picture is still to come; it goes in at HUD_LINE */
    uint8_t  on, in, engine, palette;        /* in: the pill is in the picture now */
    uint8_t  entry[PIECES];
    uint32_t where[PIECES];                  /* bytes into the engine's sprite memory */
    uint32_t flat;                           /* 1: a tile row of a sprite follows the one before; 0: 1 KiB on */
    uint32_t banks[3];                       /* VRAMCNT when it went in */
    uint16_t sprite[PIECES][3], spriteWas[PIECES][3];
    uint16_t colour[COLOURS], colourWas[COLOURS];      /* colours 1-15 of the line */
    uint32_t tile[192], tileWas[192];
    int32_t  fill; uint8_t kind, mute, drawn, pad;     /* what tile[] shows */
    uint32_t list[256];                      /* the game's sprite list as look() found it */
    uint16_t target;                         /* VCOUNT our next interrupt is set to */
    uint8_t  masked, mask, dry, noMask;      /* this frame's masks need it; 1 to be opened, 2 open; only rehearsed; it came late once */
    uint8_t  openAt, shutBy;                 /* from this row on, and before this one, no sprite of the game's but ours */
    uint8_t  maskWas[4], maskOurs[4];        /* the four regions' control bytes */
    uint32_t ready, put;                     /* the frame tile[], colour[], x and y are for; the last one that has been decided on */
    int16_t  x, y;
    uint8_t  pose, rest, tryAt, tryFrom;     /* there is something to show; nothing to do before the blank; the next try, the first */
    uint8_t  goAt, born, robbed, had;        /* the next try to go in; the core knows of this pill; an interrupt of ours did not come; the game had the line interrupt on in IE */
    uint32_t waited, worked;                 /* for the tools: tries that found the game waiting, and not */
    /* for the tools */
    uint32_t shown, skipped[NO_COUNT], inLines, outLines, kept, ends, opened, lateOpen, lateShut, maskLines, gaveWay;
    HudCore core;
    uint8_t  works, calm, need, risen;       /* frames in a row without a wait, and with one; how many of those bring the pill back; rise(): how many pictures */
    uint8_t  away, idled;                    /* it has given way; the game has been seen waiting in this frame */
    uint16_t owed;                           /* since this frame the game's tiles wait to be put back; 0: none do */
    uint8_t  goFirst, goMost, risePicture, pad2;       /* the row of the next frame's first try; the latest there is time from; rise(): the last one's number */
    uint32_t map;                            /* where[] holds good for this mapping of sprite memory; 0: for none */
} HudState;
static HudState hud;
#ifdef HUD_CLOCK                                /* test builds: 33.5 MHz counts of each part, by timer 3 if the game leaves it alone */
enum { P_CALL, P_OUT, P_LIST, P_TICK, P_DRAW, P_LOOK, P_IN, P_COUNT };
struct HudClock { uint32_t magic, sum[P_COUNT], most[P_COUNT], times[P_COUNT], idle, busy; } hsvHudClock;
#define CLOCK(p, work) do { const uint32_t t_ = REG16(R_TIMER + 12u); work; const uint32_t n_ = (REG16(R_TIMER + 12u) - t_) & 0xFFFFu; \
    hsvHudClock.sum[p] += n_; hsvHudClock.times[p]++; if (n_ > hsvHudClock.most[p]) hsvHudClock.most[p] = n_; } while (0)
#else
#define CLOCK(p, work) work
#endif
static uint32_t usedTiles[256];              /* one bit a 32-byte tile of sprite memory: shown, or no memory there */
static uint32_t rowMask;                     /* the KiB after which the engine's sprite memory comes round, less 1 */
static uint32_t again;                       /* 16 KiB pages (bits) that show again 32 KiB further on: banks F and G */
uint32_t hsvHudStack[384] __attribute__((aligned(8)));     /* hud_start.s, hsvHudEntry */

extern void hsvDcInvalidateLine(const volatile void *p);
extern void hsvDcCleanLine(const volatile void *p);

static const uint8_t kWide[16] = {1, 2, 1, 1, 2, 4, 1, 1, 4, 4, 2, 1, 8, 8, 4, 1};      /* tiles, by shape | size << 2 */
static const uint8_t kHigh[16] = {1, 1, 2, 1, 2, 1, 4, 1, 4, 2, 4, 1, 8, 4, 8, 1};
static const uint8_t kPieceX[PIECES] = {0, 0, 16, 16}, kPieceY[PIECES] = {0, 32, 0, 32}, kPieceWide[PIECES] = {2, 2, 1, 1};
#define ENGINE(e)  (0x04000000u + 0x1000u * (e))
#define PALETTE(e) (0x05000200u + 0x400u * (e))
#define SPRITES(e) (0x07000000u + 0x400u * (e))
#define MEMORY(e)  (0x06400000u + 0x200000u * (e))

/* ---- the picture ---- */
/* Many words at once, for speed: the time in here is the game's when it was not waiting. n: a multiple of 8. */
static inline void copyWords(volatile uint32_t *to, const volatile uint32_t *from, unsigned n)
{
#ifdef __arm__
    do __asm__ volatile ("ldmia %1!, {r4-r7}\n\tstmia %0!, {r4-r7}\n\tldmia %1!, {r4-r7}\n\tstmia %0!, {r4-r7}" : "+r"(to), "+r"(from) : : "r4", "r5", "r6", "r7", "memory"); while (n -= 8u);
#else
    while (n--) *to++ = *from++;
#endif
}
static inline uint32_t differ(const volatile uint32_t *a, const uint32_t *b, unsigned n)
{
    uint32_t d = 0;
#ifdef __arm__
    do __asm__ volatile ("ldmia %1!, {r4-r7}\n\tldmia %2!, {r8-r10, r12}\n\teor r4, r4, r8\n\teor r5, r5, r9\n\teor r6, r6, r10\n\teor r7, r7, r12\n\t"
        "orr %0, %0, r4\n\torr %0, %0, r5\n\torr %0, %0, r6\n\torr %0, %0, r7" : "+r"(d), "+r"(a), "+r"(b) : : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "memory"); while (n -= 4u);
#else
    while (n--) d |= *a++ ^ *b++;
#endif
    return d;
}
static uint16_t mix(uint32_t fg, uint32_t bg, uint32_t alpha)     /* hudPillArt.h blend(), without the opaque bit */
{
    uint32_t out = 0;
    for (unsigned s = 0; s < 15u; s += 5u) {
        uint32_t v = ((fg >> s) & 31u) * alpha + ((bg >> s) & 31u) * (255u - alpha);
        v = (v + 1u + (v >> 8)) >> 8;
        out |= (v < 255u ? v : 255u) << s;
    }
    return (uint16_t)(out & 0x7FFFu);
}

#define COL(i) H->colour[(i) - 1]
static void draw(HudState *H, const HudLaneFrame *f)
{
    const bool light = f->key == HUD_LEVEL_BRIGHTNESS, mute = !light && f->value == 0;
    const int32_t fill = light ? f->fill * HUD_VOLUME_MAX >> 2 : f->fill;       /* on the volume's scale, as the menu draws it */
    const uint32_t trough = mix(HUD_INK, HUD_BG, 36), hi = mix(0x7FFF, HUD_ACCENT, 90);
    const int ripple = f->stepAge <= 10 ? f->stepAge + 2 : 0;                   /* a wave every 4 frames, outward or inward */
    const int lit = !ripple ? 0 : f->stepDir >= 0 ? 1 + ((ripple - 1) >> 2) : 3 - ((ripple - 1) >> 2);
    uint32_t part = (uint32_t)fill * HA_TRACK_H;                                /* / 31, in 256ths of a row */
    int rows = 0;
    while (part >= 31u * 256u) { part -= 31u * 256u; ++rows; }
    const uint32_t alpha = part * 135301u >> 22;                                /* / 31, exact below 31 x 256 */

    COL(HA_BODY) = HUD_BG; COL(HA_RIM) = mix(HUD_INK, HUD_BG, 70); COL(HA_TROUGH) = (uint16_t)trough; COL(HA_INK) = HUD_INK;
    COL(HA_FILL) = HUD_ACCENT; COL(HA_FILLHI) = (uint16_t)hi;
    COL(HA_PART) = mix(HUD_ACCENT, trough, alpha); COL(HA_PARTHI) = mix(hi, trough, alpha);
    for (int w = 1; w <= 3; ++w) COL(HA_WAVE1 - 1 + w) = w == lit ? mix(HUD_ACCENT, HUD_BG, 255u - (uint32_t)(ripple - 1) * 16u) : HUD_BG;

    if (H->drawn && H->fill == fill && H->kind == f->key && H->mute == mute) return;
    if (!H->drawn || H->kind != f->key || H->mute != mute) {
        const uint32_t *base = light ? haSun : mute ? haMute : haVolume;
        for (unsigned i = 0; i < 192u; ++i) H->tile[i] = base[i];
    }
    for (int y = 0; y < HA_TRACK_H; ++y) {
        const int up = HA_TRACK_H - 1 - y, at = HA_TRACK_Y + y;
        const uint32_t *row = up < rows ? haFull[y] : up == rows && alpha ? haPart[y] : haEmpty[y];
        const unsigned low = at >= 32 ? 1u : 0u, r = (unsigned)(at & 31) >> 3, l = (unsigned)at & 7u;
        uint32_t *t = H->tile + low * 64u + r * 16u + l;
        t[0] = row[0]; t[8] = row[1];
        H->tile[128u + low * 32u + r * 8u + l] = row[2];
    }
    H->fill = fill; H->kind = (uint8_t)f->key; H->mute = mute; H->drawn = 1;
}

/* ---- what the game leaves free in this frame ---- */
static void mark(uint32_t first, uint32_t count)                               /* tiles; past the end they come round */
{
    while (count) {
        const uint32_t b = first & 31u, n = count < 32u - b ? count : 32u - b;
        usedTiles[(first >> 5) & rowMask] |= (n == 32u ? ~0u : (1u << n) - 1u) << b;
        first += n; count -= n;
    }
}
static void fillWords(uint32_t *to, uint32_t v, unsigned n)                    /* n: a multiple of 8 */
{
    do { to[0] = v; to[1] = v; to[2] = v; to[3] = v; to[4] = v; to[5] = v; to[6] = v; to[7] = v; to += 8; } while (n -= 8u);
}
__attribute__((noinline, optimize("Os"), target("thumb"))) static bool openRows(uint32_t kib, uint32_t size)                              /* this much has memory behind it, in steps of 16; false: two banks at once */
{
    for (uint32_t r = kib; r < kib + size; r += 16u) if (!usedTiles[r]) return false;
    fillWords(usedTiles + kib, 0, size);
    return true;
}
/* Tiles with no memory count as used. False: none at all, or banks laid over each other. */
static bool memoryMap(unsigned e, const volatile uint8_t *cnt)
{
    fillWords(usedTiles, ~0u, 256u);
    again = 0;
    if (e) {
        const bool d = (cnt[3] & 0x87u) == 0x84u, i = (cnt[9] & 0x83u) == 0x82u;
        rowMask = d ? 127u : 15u;
        return d != i && openRows(0, rowMask + 1u);
    }
    static const uint8_t page[4] = {0, 1, 4, 5};                               /* 16 KiB each */
    bool good = true, any = false;
    rowMask = 255u;
    for (unsigned b = 0; b < 2u; ++b) if ((cnt[b] & 0x83u) == 0x82u) { good &= openRows((cnt[b] >> 3 & 1u) * 128u, 128); any = true; }
    if ((cnt[4] & 0x87u) == 0x82u) { good &= openRows(0, 64); any = true; }
    for (unsigned b = 5; b < 7u; ++b) if ((cnt[b] & 0x87u) == 0x82u) {
        const uint32_t p = page[cnt[b] >> 3 & 3u];
        good &= openRows(p * 16u, 16); good &= openRows((p + 2u) * 16u, 16); again |= 1u << p; any = true;
    }
    return good && any;
}
static void foldAgain(void)                                                    /* what is shown from the second place is used in the first */
{
    for (unsigned p = 0; p < 8u; ++p) if (again >> p & 1u) for (unsigned r = 0; r < 16u; ++r) { usedTiles[p * 16u + r] |= usedTiles[p * 16u + 32u + r]; usedTiles[p * 16u + 32u + r] = ~0u; }
}

static bool stillFree(const HudState *H)                                       /* the places of the last frame */
{
    for (unsigned p = 0; p < PIECES; ++p) {
        const uint32_t t = H->where[p] >> 5, wide = kPieceWide[p];
        if (H->flat) { if (usedTiles[t >> 5] >> (t & 31u) & ((1u << wide * 4u) - 1u)) return false; }
        else for (unsigned r = 0; r < 4u; ++r) if (usedTiles[(t >> 5) + r] >> (t & 31u) & ((1u << wide) - 1u)) return false;
    }
    return true;
}
static bool place(HudState *H, uint32_t d)                                     /* the four pieces' memory */
{
    unsigned p = 0;
    const uint32_t map = (d & 0x300010u) | 1u | (uint32_t)H->engine << 1;
    if (H->map == map && stillFree(H)) return true;
    H->map = map;
    H->flat = d >> 4 & 1u;
    if (H->flat) {
        const uint32_t shift = d >> 20 & 3u;                                   /* a tile number is 32 << shift bytes */
        uint32_t rows = 32u << shift;
        if (rows > 256u) rows = 256u;
        for (uint32_t r = rows; r-- && p < PIECES;) {
            uint32_t w = usedTiles[r];
            for (uint32_t b = 0; w != ~0u && b < 32u && p < PIECES; b += 8u) {
                if (w >> b & 0xFFu) continue;
                const uint32_t at = (r * 32u + b) * 32u;
                H->where[p++] = at;
                if (p == 3u && shift < 3u) { H->where[p++] = at + 128u; }
            }
        }
        if (p < PIECES) H->map = 0;
        return p == PIECES;
    }
    uint32_t used[32];
    for (unsigned r = 0; r < 32u; ++r) used[r] = usedTiles[r];
    for (; p < PIECES; ++p) {
        bool got = false;
        for (unsigned r = 29; r-- && !got;) {
            uint32_t f = ~(used[r] | used[r + 1] | used[r + 2] | used[r + 3]);
            if (kPieceWide[p] == 2u) f &= f >> 1;
            if (!f) continue;
            uint32_t c = 31;
            while (!(f >> c & 1u)) --c;
            for (unsigned k = 0; k < 4u; ++k) used[r + k] |= (kPieceWide[p] == 2u ? 3u : 1u) << c;
            H->where[p] = (r * 32u + c) * 32u; got = true;
        }
        if (!got) { H->map = 0; return false; }
    }
    return true;
}

/* Masks: may there be interrupts of ours in the picture, and does nothing rewrite the masks from line to line? */
static bool maskQuiet(const HudState *H, uint32_t io)
{
    const uint32_t s = REG16(R_STAT), ie = REG32(R_IE), v = REG16(R_VCOUNT);
    if (H->noMask || (v < 192u && v > GO_ROOM)) return false;
    if (((s & 0x10u) && (ie & IRQ_HBLANK)) || (!H->match && (s & 0x20u) && (ie & IRQ_VCOUNT) && (s >> 8 | (s & 0x80u) << 1) < 192u)) return false;
    for (unsigned n = 0; n < 4u; ++n) {
        const uint32_t to = REG32(0x040000B4u + 12u * n), cnt = REG32(0x040000B8u + 12u * n);
        if ((cnt >> 31) && (cnt >> 27 & 7u) == 2u && to - (io + 0x40u) < 0xCu) return false;
    }
    return true;
}

/* NO_COUNT: there is room, and H says where; else what is in the way. */
static unsigned look(HudState *H)
{
    const uint32_t pow = REG16(R_POWCNT), e = pow & 0x8000u ? 0u : 1u, io = ENGINE(e), d = REG32(io);
    const uint32_t bright = REG16(io + 0x6Cu), shows = d >> 16 & (e ? 1u : 3u);
    H->engine = (uint8_t)e; H->masked = 0;
    if (!(pow & 1u) || !(pow & (e ? 0x200u : 2u)) || !shows || (d & 0x80u)) return NO_OFF;
    if ((bright & 31u) >= 16u && ((bright >> 14) == 1u || (bright >> 14) == 2u)) return NO_OFF;
    if (shows != 1u) return NO_LAYERS;
    if (!(d & 0x1000u)) return NO_SPRITES;
    if (!e) {
        const uint32_t cap = REG32(R_CAPCNT);
        if ((cap & 0x80000000u) && (cap >> 29 & 3u) != 1u && !(cap & 0x01000000u)) return NO_RECORDED;
    }
    if (d & 0xE000u) {                                                         /* the windows' edges cannot be read back */
        const uint32_t in = REG16(io + 0x48u), out = REG16(io + 0x4Au);
        H->masked = !(out & 0x10u) || ((d & 0x2000u) && !(in & 0x10u)) || ((d & 0x4000u) && !(in & 0x1000u)) || ((d & 0x8000u) && !(out & 0x1000u));
        if (H->masked && !maskQuiet(H, io)) return NO_WINDOW;
    }
    if (!memoryMap(e, (const volatile uint8_t *)HW(0x04000240u))) return NO_MEMORY;

    const volatile uint32_t *oam = (const volatile uint32_t *)HW(SPRITES(e));
    uint32_t palettes = 0, free[4] = {0, 0, 0, 0}, first = 128u;
    int32_t above = 0, below = 192;                                            /* the rows between them are free of the game's sprites */
    copyWords(H->list, oam, 256u);
    uint8_t there[128]; unsigned many = 0;                                     /* first the ones that cannot show, quickly */
    {
        const uint32_t *l = H->list;
        for (unsigned g = 0; g < 4u; ++g) {
            uint32_t none = 0;
            for (uint32_t bit = 1; bit; bit <<= 1, l += 2) {
                const uint32_t a = l[0];
                if ((a & 0x2FFu) == 192u || (a & 0x300u) == 0x200u) { none |= bit; continue; }       /* put below the picture, or off */
                there[many++] = (uint8_t)((unsigned)(l - H->list) >> 1);
            }
            free[g] = none;
        }
    }
    uint32_t *const tiles = usedTiles; const uint32_t round = rowMask;
    for (unsigned j = 0; j < many; ++j) {
        const unsigned i = there[j];
        const uint32_t *l = H->list + 2u * i, a = l[0], a2 = l[1] & 0xFFFFu;
        const uint32_t k = (a >> 14 & 3u) | (a >> 28 & 12u), zoom = (a >> 9) & 1u;       /* only a turned one has bit 9 by now */
        const int32_t w = kWide[k] * 8, h = kHigh[k] * 8, x = (int32_t)(a << 7) >> 23, y = (int32_t)(a & 0xFFu);
        if (x + (w << zoom) <= 0 || (y >= 192 && y + (h << zoom) <= 256)) { free[i >> 5] |= 1u << (i & 31u); continue; }
        const uint32_t mode = a >> 10 & 3u, tile = a2 & 1023u, deep = a >> 13 & 1u;
        const uint32_t tw = kWide[k], th = kHigh[k];
        if (mode == 3u) {                                                      /* a bitmap */
            if (d & 0x40u) mark(tile << (2u + (d >> 22 & 1u)), tw * th * 4u);
            else {
                const uint32_t wide = d & 0x20u, base = wide ? ((tile & 31u) << 4) + ((tile & 0x3E0u) << 7) : ((tile & 15u) << 4) + ((tile & 0x3F0u) << 7);
                mark(base >> 5, th * (wide ? 128u : 64u));                     /* whole rows of it */
            }
        } else {
            if (deep) { if (!(d & 0x80000000u)) return NO_PALETTE; } else palettes |= 1u << (a2 >> 12);
            if (d & 0x10u) mark(tile << (d >> 20 & 3u), (tw * th) << deep);
            else {
                const uint32_t t = deep ? tile & ~1u : tile, at = t & 31u, n = tw << deep, m = (n == 32u ? ~0u : (1u << n) - 1u) << at;
                if (at + n > 32u) for (uint32_t r = 0; r < th; ++r) mark(t + r * 32u, n);
                else for (uint32_t r = t >> 5, z = r + th; r < z; ++r) tiles[r & round] |= m;
            }
        }
        if (H->masked && mode != 2u) {
            const int32_t top = y + (h << zoom) > 256 ? y - 256 : y, end = top + (h << zoom);
            if (end <= AREA_Y0) { if (end > above) above = end; }
            else if (top >= AREA_Y1) { if (top < below) below = top; }
            else return NO_WINDOW;
        }
        if (first == 128u && !(a2 & 0xC00u) && mode != 2u && x < AREA_X1 && x + (w << zoom) > AREA_X0) {
            const int32_t top = y + (h << zoom) > 256 ? y - 256 : y;           /* it hangs over the top edge */
            if (top < AREA_Y1 && top + (h << zoom) > AREA_Y0) first = i;       /* the first of the game's own in front there */
        }
    }
    if (H->masked) {
        if (above > AREA_Y0 - (int32_t)MASK_ROOM || below < AREA_Y1 + (int32_t)MASK_ROOM) return NO_WINDOW;
        H->openAt = (uint8_t)(above > (int32_t)GO_FROM ? above : (int32_t)GO_FROM); H->shutBy = (uint8_t)below;
    }
    foldAgain();
    unsigned n = 0;
    for (unsigned i = 0; i < first && n < PIECES; ++i) if (free[i >> 5] >> (i & 31u) & 1u) H->entry[n++] = (uint8_t)i;
    if (n < PIECES) return NO_ENTRY;
    if (palettes == 0xFFFFu) return NO_PALETTE;
    H->palette = 15;
    while (palettes >> H->palette & 1u) --H->palette;
    return place(H, d) ? NO_COUNT : NO_MEMORY;
}

/* ---- in and out ---- */
#define TILES(p) ((unsigned)kPieceWide[p] * 8u)                                /* words of one row of tiles */
static void putIn(HudState *H, uint32_t d)
{
    const uint32_t e = H->engine, step = H->flat ? 0u : 256u, shift = H->flat ? d >> 20 & 3u : 0u;
    const int32_t x = H->x, y = H->y;
    const uint32_t *t = H->tile; uint32_t *was = H->tileWas;
    for (unsigned p = 0; p < PIECES; ++p) for (unsigned r = 0; r < 4u; ++r) {
        volatile uint32_t *to = (volatile uint32_t *)HW(MEMORY(e) + H->where[p]) + r * (step ? step : TILES(p));
        copyWords(was, to, TILES(p)); copyWords(to, t, TILES(p)); was += TILES(p); t += TILES(p);
    }
    volatile uint16_t *pal = (volatile uint16_t *)HW(PALETTE(e)) + H->palette * 16u + 1u;
    for (unsigned i = 0; i < COLOURS; ++i) { H->colourWas[i] = pal[i]; pal[i] = H->colour[i]; }
    for (unsigned p = 0; p < PIECES; ++p) {
        volatile uint16_t *o = (volatile uint16_t *)HW(SPRITES(e)) + H->entry[p] * 4u;
        uint16_t *s = H->sprite[p];
        s[0] = (uint16_t)(((uint32_t)(y + kPieceY[p]) & 0xFFu) | 0x8000u);     /* upright, 16 colours */
        s[1] = (uint16_t)(((uint32_t)(x + kPieceX[p]) & 0x1FFu) | (kPieceWide[p] == 2u ? 0x8000u : 0x4000u));
        s[2] = (uint16_t)(H->where[p] >> (5u + shift) | (uint32_t)H->palette << 12);
        for (unsigned i = 0; i < 3u; ++i) { H->spriteWas[p][i] = o[i]; o[i] = s[i]; }
        uint32_t *l = H->list + H->entry[p] * 2u;                              /* what listMoved() is to find there */
        l[0] = s[0] | (uint32_t)s[1] << 16; l[1] = (l[1] & 0xFFFF0000u) | s[2];
    }
    for (unsigned i = 0; i < 3u; ++i) H->banks[i] = REG32(0x04000240u + 4u * i) & (i == 1u ? 0x00FFFFFFu : ~0u);
    H->in = 1; H->shown++;
}

__attribute__((noinline, optimize("Os"), target("thumb"))) static void entriesBack(HudState *H)
{
    for (unsigned p = 0; p < PIECES; ++p) {
        volatile uint16_t *o = (volatile uint16_t *)HW(SPRITES(H->engine)) + H->entry[p] * 4u;
        if (o[0] == H->sprite[p][0] && o[1] == H->sprite[p][1] && o[2] == H->sprite[p][2]) for (unsigned i = 0; i < 3u; ++i) o[i] = H->spriteWas[p][i];
    }
}

/* Is the engine's sprite memory made of the same banks as when the pill went in? */
__attribute__((noinline, optimize("Os"), target("thumb"))) static bool sameBanks(const HudState *H)
{
    const uint8_t *was = (const uint8_t *)H->banks;
    const volatile uint8_t *now = (const volatile uint8_t *)HW(0x04000240u);
    for (unsigned b = 0; b < 10u; ++b) {
        if (!((H->engine ? 0x208u : 0x073u) >> b & 1u)) continue;              /* D, I; A, B, E, F, G */
        const uint32_t its = H->engine && b == 3u ? 0x84u : 0x82u, a = was[b], n = now[b];
        if (a != n && ((a & 0x87u) == its || (n & 0x87u) == its)) return false;
    }
    return true;
}
/* A game may have mapped the block elsewhere meanwhile, to load something into it: then its tiles wait until it is back. (Mapped back by
 * us it would be missing for whoever has it now, the ARM7 or a DMA that still runs.) Till then nothing is drawn: tile[] tells which are ours. */
__attribute__((noinline, optimize("Os"))) static void tilesBack(HudState *H)
{
    if (!sameBanks(H)) return;
    H->owed = 0;
    const uint32_t e = H->engine, step = H->flat ? 0u : 256u;
    const uint32_t *t = H->tile, *was = H->tileWas;
    for (unsigned p = 0; p < PIECES; ++p) for (unsigned r = 0; r < 4u; ++r) {
        volatile uint32_t *to = (volatile uint32_t *)HW(MEMORY(e) + H->where[p]) + r * (step ? step : TILES(p));
        for (unsigned c = 0; c < kPieceWide[p]; ++c, t += 8, was += 8, to += 8) {
            if (differ(to, t, 8u)) { H->kept++; continue; }                    /* a tile the game has written into is the game's */
            copyWords(to, was, 8u);
        }
    }
}
static void takeOut(HudState *H)
{
    H->in = 0;
    entriesBack(H);
    volatile uint16_t *pal = (volatile uint16_t *)HW(PALETTE(H->engine)) + H->palette * 16u + 1u;
    for (unsigned i = 0; i < COLOURS; ++i) if (pal[i] == H->colour[i]) pal[i] = H->colourWas[i];
    H->owed = (uint16_t)H->frame;
    tilesBack(H);
}

/* ---- the game's window masks, on the pill's rows ---- */
#define MASKS(H) (ENGINE((H)->engine) + 0x48u)
static void maskOpen(HudState *H)                                              /* sprites through in all four regions; nothing else changes */
{
    for (unsigned i = 0; i < 4u; i += 2u) {
        const uint32_t w = REG16(MASKS(H) + i), o = w | 0x1010u;
        H->maskWas[i] = (uint8_t)w; H->maskWas[i + 1u] = (uint8_t)(w >> 8); H->maskOurs[i] = (uint8_t)o; H->maskOurs[i + 1u] = (uint8_t)(o >> 8);
        REG16(MASKS(H) + i) = (uint16_t)o;
    }
}
static void maskShut(HudState *H)                                              /* a region the game has set meanwhile is the game's */
{
    for (unsigned i = 0; i < 4u; i += 2u) {
        const uint32_t w = REG16(MASKS(H) + i);
        const uint32_t lo = (w & 0xFFu) == H->maskOurs[i] ? H->maskWas[i] : w & 0xFFu, hi = w >> 8 == H->maskOurs[i + 1u] ? H->maskWas[i + 1u] : w >> 8;
        REG16(MASKS(H) + i) = (uint16_t)(lo | hi << 8);
    }
}
/* at: now. The two moments. Too late to open costs that frame its pill, LATE_OPEN times; too late to close may have shown a
 * sprite of the game's that was hidden: never again in this game. */
static void maskStep(HudState *H, uint32_t at, bool over)                      /* over: the picture is */
{
    if (H->mask == 1u && (over || at >= FROM_BLANK(H->openAt))) {
        if (over || at >= FROM_BLANK(AREA_Y0)) {                               /* its first row is on its way: none of it then */
            if (++H->lateOpen >= LATE_OPEN) H->noMask = 1;
            H->mask = 0;
            if (H->in) { entriesBack(H); H->looked = 0; }
            return;
        }
        if (!H->dry) { maskOpen(H); H->opened++; }
        H->mask = 2;
    }
    if (H->mask == 2u && (over || at >= FROM_BLANK(AREA_Y1))) {
        if (!H->dry) maskShut(H);
        const uint32_t late = over ? LINES : at - FROM_BLANK(AREA_Y1);
        if (late > H->maskLines) H->maskLines = late;
        if (over || at >= H->shutBy + 71u) { H->lateShut++; H->noMask = 1; }
        H->mask = 0;
    }
}

/* ---- an interrupt of our own ---- */
#define STAT_MASK 0xFFA0u
#define TIMER_RUNS 0xC1u                                                       /* on, interrupt, a count is 64 cycles */
#define TCNT(n) (R_TIMER + 2u + 4u * (n))
static bool timerOurs(const HudState *H) { return H->timer && REG16(TCNT(H->timer - 1u)) == TIMER_RUNS; }
static void timerStop(HudState *H)
{
    if (timerOurs(H)) {
        const uint32_t bit = IRQ_TIMER << (H->timer - 1u);
        REG16(TCNT(H->timer - 1u)) = 0; REG32(R_IE) &= ~bit; REG32(R_IF) = bit;
    }
    H->timer = 0;
}
/* The match interrupt while the game does not use it. If it does: a timer that stands still with its interrupt off, once a
 * frame (all that stays of it is its start value, which a game sets before it starts one). False: neither is free. */
static uint32_t goLine(const HudState *H) { return H->early && H->goAt != AWAY_ROW ? HUD_LINE : H->goAt; }
__attribute__((noinline, optimize("Os"), target("thumb"))) static bool wake(HudState *H, uint32_t at)
{
    const uint32_t line = H->mask == 1u ? H->openAt : H->mask == 2u ? AREA_Y1 : H->looked && H->tryAt < 192u ? H->tryAt : goLine(H);
    const uint32_t s = REG16(R_STAT), ours = line << 8 | 0x20u;                /* line is under 256 */
    const bool mine = H->match && (s & STAT_MASK) == H->match;
    if (mine || !(s & 0x20u) || !(REG32(R_IE) & IRQ_VCOUNT)) {
        if (!mine) {                                                           /* the game's own; or it has only switched ours off: then the line is still to be put back */
            const bool off = H->match && ((s ^ H->match) & STAT_MASK) == 0x20u;
            H->stat = off ? (uint16_t)(H->stat & ~0x20u) : (uint16_t)(s & STAT_MASK);
            if (H->match) H->robbed = 1; else H->had = (REG32(R_IE) & IRQ_VCOUNT) != 0;
        }
        if (!mine || H->match != ours) REG16(R_STAT) = (uint16_t)((s & 0x18u) | ours);
        H->match = (uint16_t)ours;
        if (!mine || !(REG32(R_IE) & IRQ_VCOUNT)) { REG32(R_IF) = IRQ_VCOUNT; REG32(R_IE) |= IRQ_VCOUNT; }
        timerStop(H); H->target = (uint16_t)line;
        return true;
    }
    H->match = 0;
    if (timerOurs(H)) { if (H->target == line) return true; timerStop(H); }
    H->timer = 0; H->target = (uint16_t)line;
    for (unsigned n = 4; n--;) if (!(REG16(TCNT(n)) & 0x80u) && !(REG32(R_IE) & (IRQ_TIMER << n))) {
        const uint32_t to = FROM_BLANK(line), lines = to > at ? to - at : to + LINES - at;
        REG16(R_TIMER + 4u * n) = (uint16_t)(0u - (lines * 2130u >> 6) - 2u); REG16(TCNT(n)) = TIMER_RUNS;
        REG32(R_IF) = IRQ_TIMER << n; REG32(R_IE) |= IRQ_TIMER << n;
        H->timer = (uint8_t)(n + 1u);
        return true;
    }
    return false;
}

/* Has the game written its sprite list since look()? Our own four are in list[] too (putIn). */
static bool listMoved(const HudState *H) { return differ((const volatile uint32_t *)HW(SPRITES(H->engine)), H->list, 256u) != 0; }
/* May it go in after HUD_LAST? Not where the game counts on an interrupt at a certain line: ours holds it up. */
__attribute__((noinline, optimize("Os"), target("thumb"))) static bool lateRoom(const HudState *H, uint32_t at)
{
    const uint32_t s = REG16(R_STAT), ie = REG32(R_IE);
    if (at > GO_LAST || ((s & 0x10u) && (ie & IRQ_HBLANK))) return false;
    if (H->match || !(s & 0x20u) || !(ie & IRQ_VCOUNT)) return true;
    const uint32_t v = (s >> 8) | (s & 0x80u) << 1, to = FROM_BLANK(v);
    return to < at || to >= at + TAKES;
}

static uint32_t ours(const HudState *H) { return HSV_A7_HUD | (H->timer ? IRQ_TIMER << (H->timer - 1u) : IRQ_VCOUNT); }
__attribute__((noinline, optimize("Os"), target("thumb"))) static void hears(volatile HsvLink *L, uint32_t phase)
{
    hsvDcInvalidateLine(&L->a7);
    if (L->a7.phase == phase) return;
    L->a7.phase = phase;                                                       /* as in finish() */
    hsvDcCleanLine(&L->a7); hsvDcInvalidateLine(&L->a7);
    if (L->a7.seq != L->a9.seq) L->a7.phase = HSV_A7_REQUEST;
}
__attribute__((noinline, optimize("Os"), target("thumb"))) static void finish(HudState *H, volatile HsvLink *L, const volatile HsvHud *m)
{
    const uint32_t s = REG16(R_STAT);
    if (H->match && !((s ^ H->match) & STAT_MASK & ~0x20u)) {                  /* ours, or ours switched off by the game */
        if (!H->had) REG32(R_IE) &= ~IRQ_VCOUNT;
        REG16(R_STAT) = (uint16_t)((s & 0x18u) | H->stat);
        REG32(R_IF) = IRQ_VCOUNT;
    }
    H->match = 0;
    timerStop(H);
    H->on = 0; H->ends++;
    /* The stub stops calling. The line is ce7's: only the word goes out (its line is not in the cache), and a press or a
     * request that came in between puts it back. */
    if (L->a7.seq == L->a9.seq) {
        hsvDcInvalidateLine(&L->a7);
        L->a7.phase = HSV_A7_IDLE;
        hsvDcCleanLine(&L->a7);                                                /* nothing to clean: it waits until the word is out */
        hsvDcInvalidateLine(&L->a7); hsvDcInvalidateLine(m);
        if (L->a7.seq != L->a9.seq || m->seq != H->seen) L->a7.phase = HSV_A7_REQUEST;
    }
}

static uint32_t since(uint32_t at)                                             /* lines, over the frame's end too */
{
    const uint32_t v = REG16(R_VCOUNT), now = FROM_BLANK(v);
    return now >= at ? now - at : now + LINES - at;
}

/* Was the game's program waiting for an interrupt when this one came? sp: what lies on the interrupt stack. Above ce9's own
 * words is the return into its stub, then the stub's five words and the BIOS's six, of which the last is where it goes on. */
#ifndef HUD_HOST
static bool waits(const uint32_t *sp)
{
    uint32_t tcm;
    __asm__ volatile ("mrc p15, 0, %0, c9, c1, 0" : "=r"(tcm));
    const uint32_t stub = *(const uint32_t *)((tcm & 0xFFFFF000u) + 0x3FFCu);
    for (unsigned i = 0; i < 28u; ++i) if (sp[i] - stub < HSV_STUB_BYTES) {
        const uint32_t at = sp[i + 11u] - 8u, page = at >> 24;
        return !(at & 3u) && (page == 1u || page == 2u || at >= 0xFFFF0000u) && (*(const uint32_t *)at & 0xFFFF0FFFu) == 0xEE070F90u;   /* mcr p15, 0, r, c7, c0, 4 */
    }
    return false;
}
#endif

/* The pill as it is to be in this frame, drawn into tile[] and colour[]. False: it has come to its end and all is given back. */
/* hudCore.h's hudPost() for the only events there are here, volume and brightness: its table would bring every other pill's code along, 2 KB */
static void post(HudCore *h, const HudEvent *e, uint32_t now)
{
    if (hud_diff(now, h->lastTick) <= 0) now = h->lastTick + 1u;
    if (hud_diff(now, h->lastPost) < 0) now = h->lastPost;
    h->lastPost = now;
    hud_advance(h, now);
    hud_level_event(h, e, now);
}
static bool next(HudState *H, volatile HsvLink *L, const volatile HsvHud *m, uint32_t frame)
{
    hsvDcInvalidateLine(m);
    if (!H->born) {                                                            /* the levels before the press: it glides from there */
        HudEvent e;
        H->born = 1;
        hudInit(&H->core, 1000, HUD_OWNER_HOME, HUD_REPLY_NOTICE);
        hudEvLevel(&e, HUD_EV_VOLUME, m->volumeWas, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET; post(&H->core, &e, 1001);
        hudEvLevel(&e, HUD_EV_BRIGHTNESS, m->lightWas, HUD_BRIGHTNESS_MAX, 0)->flags = HUD_EVF_QUIET; post(&H->core, &e, 1001);
    }
    if (m->seq != H->seen) {
        HudEvent e;
        const bool light = m->kind == HSV_HUD_LIGHT;
        const uint32_t max = light ? HUD_BRIGHTNESS_MAX : HUD_VOLUME_MAX, now = light ? m->light : m->volume;
        H->seen = m->seq;
        post(&H->core, hudEvLevel(&e, light ? HUD_EV_BRIGHTNESS : HUD_EV_VOLUME, (int)now, (int)max, m->dir), frame);
    }
    const HudFrame *f; CLOCK(P_TICK, f = hudTick(&H->core, frame));
    const HudLaneFrame *lane = &f->lane[HUD_LANE_LEVEL];
    H->ready = frame; H->pose = lane->pose > 0;
    if (!H->pose) { if ((!lane->key || !f->active) && (!H->owed || (uint16_t)(frame - H->owed) > OWED_MOST)) { finish(H, L, m); return false; } return true; }
    H->x = (int16_t)(lane->x + lane->dx - 1); H->y = (int16_t)(lane->y + lane->dy - 1);      /* the body begins 1 dot in and 1 down */
    if (!H->away && !H->owed) CLOCK(P_DRAW, draw(H, lane));
    return true;
}

static uint8_t goUsual(const HudState *H) { return H->goMost > GO_FROM ? (uint8_t)(H->goMost - GO_STEP) : (uint8_t)GO_FROM; }
static uint8_t goNext(const HudState *H) { return H->away && H->need > 1u ? AWAY_ROW : H->goFirst; }      /* one look a frame while it is away */
/* The frame is over. A game that never waited in it pays for the pill out of its own time: it may come too late for a picture, or
 * its load ends later. Twice in a row, and the pill gives way until the game waits steadily again. Its time runs on meanwhile. */
static void judge(HudState *H)
{
    if (H->idled) { H->works = 0; if (H->calm < 255u) H->calm++; if (H->calm >= H->need) H->away = 0; }
    else {
        H->calm = 0;
        if (!H->away && ++H->works >= WORKS) { H->away = 1; H->gaveWay++; H->need = H->need < WAITS ? WAITS : H->need < 32u ? (uint8_t)(H->need * 4u) : 128u; }
    }
    H->idled = 0;
}

__attribute__((noinline, optimize("Os"), target("thumb"))) static void leave(HudState *H, uint32_t at)                                    /* the game's list looked at once more, and all of it put back */
{
    if (H->looked) {
        bool moved; CLOCK(P_LIST, moved = listMoved(H));
        if (moved) H->late = 1; else H->sure = 1;
        H->looked = 0;
    }
    if (H->in) {
        CLOCK(P_OUT, takeOut(H));
        const uint32_t took = since(at);
        if (took > H->outLines) H->outLines = took;
    } else if (H->owed) {
        tilesBack(H);                                                          /* sprite memory again, but of other banks, for half a second: a new scene. The old one's tiles stay as they are */
        if (H->owed && H->pose && (uint16_t)(H->frame - H->owed) > OWED_SCENE && memoryMap(H->engine, (const volatile uint8_t *)HW(0x04000240u))) H->owed = 0;
    }
    H->goAt = goNext(H);
}

#if HOME_HOP
extern void hsvWatchPress(void);
#endif
static void rest(HudState *H, uint32_t at)                                     /* until the next frame */
{
    H->goAt = goNext(H); wake(H, at); H->rest = 1;
}

/* A game that has come from the card (HsvHud.rise): dark for its first pictures, in which it builds its 3D scene anew, then up in a few steps. What the
 * game writes to a brightness word meanwhile is where that one goes. True: it is over. */
#define RISE_DARK  4u
#define RISE_STEPS 6u
static uint32_t riseWord(uint32_t to, uint32_t n)                              /* in its nth picture; from its own white: at the end */
{
    uint32_t most = to >> 14 ? to & 31u : 0;
    if (most > 16u) most = 16u;
    if (n <= RISE_DARK || (to >> 14 == 1u && most)) most = 16u;
    return 0x8000u | (n <= RISE_DARK ? 16u : most + (16u - most) * (RISE_DARK + RISE_STEPS - n) / RISE_STEPS);
}
/* Home's last picture stands on the main screen (home_hud.h HSV_HOLD): sent anew each time, until the game has had time to show a whole scene and
 * none is half built (one that needs several pictures for a scene still sends corners in the blank). Whoever writes the display word whole ends it. */
/* ... or in a block of picture memory (home_hud.h HSV_STILL). Looked at in every row: a game may set the block's word at any time (Harvest Moon DS: in the picture's
 * 45th row). What is done there, the interrupt for it too: homehop/source/hop9.c stillGo. */
static bool stands(uint32_t how, uint32_t n, bool ends)
{
    HsvStill *s = (HsvStill *)HSV_STILL_AT(how);
    if (s->go(s, n, ends)) return true;
    hears((volatile HsvLink *)HW(HSV_LINK_BASE), HSV_A7_HUD | 1u | IRQ_HBLANK);
    return false;
}
#define HOLD_MOST  12u                          /* (hop9.c stillGo has the same) */
__attribute__((noinline, optimize("Os"), target("thumb"))) static bool holds(HudState *H, volatile HsvHud *m, bool ends)
{
    const uint8_t picture = (uint8_t)m->pictures;                              /* (the other processor's count: it may come a moment after our own blank. So it only counts here, and each call in a blank sends) */
    const bool still = m->riseTo[0] & HSV_STILL;
    if (!still && !ends && REG16(R_VCOUNT) - 192u > 68u) return false;                    /* not in the last two lines either: off and on again while the first line begins, its first request is missed and the whole picture is out of step */
    if (!H->risen || picture != H->risePicture) { H->risePicture = picture; H->risen++; }
    const uint32_t how = m->riseTo[0], n = H->risen;
    if (still) {
        if (!stands(how, n, ends)) return false;
        goto over;
    }
    const uint32_t dma = 0x040000B0u + 12u * (how & 3u), shows = REG32(0x04000000u);
    const bool ours = (shows >> 16 & 3u) == 3u;
    REG16(dma + 10u) = 0;
    if (!ends && ours && n < HOLD_MOST && (n < how >> 8 || (REG32(0x04000604u) & 0xFFFu))) { REG16(dma + 10u) = (uint16_t)(HSV_HOLD_CNT >> 16); return false; }
    REG32(dma) = REG32(dma + 4u) = REG32(dma + 8u) = 0;                        /* as it has always been */
    if (ours) REG32(0x04000000u) = shows & ~0x00020000u;
over:
    hsvDcInvalidateLine(m);                                                    /* (read above, so it is held here: the word would go no further than that) */
    H->risen = 0; m->rise = 0;
    return true;
}
__attribute__((noinline, optimize("Os"), target("thumb"))) static bool rise(HudState *H, volatile HsvHud *m, bool ends)
{
    if (m->riseTo[1] == HSV_HOLD) { hsvDcInvalidateLine(m); return holds(H, m, ends); }
    const uint8_t picture = (uint8_t)m->pictures, was = H->risen;
    if (was && picture == H->risePicture && !ends) return false;
    uint32_t to[2] = { m->riseTo[0], m->riseTo[1] };
    H->risePicture = picture;
    H->risen = (uint8_t)(was + 1u);
    if (H->risen >= RISE_DARK + RISE_STEPS) ends = true;
    for (unsigned e = 0; e < 2u; ++e) {
        const uint32_t at = 0x0400006Cu + 0x1000u * e, now = REG16(at);
        if (now != riseWord(to[e], was)) to[e] = now;
        REG16(at) = (uint16_t)(ends ? to[e] : riseWord(to[e], was + 1u));
    }
    hsvDcInvalidateLine(m);                                                    /* (the line is ce7's: only the words go out) */
    m->riseTo[0] = (uint16_t)to[0]; m->riseTo[1] = (uint16_t)to[1];
    if (ends) { H->risen = 0; m->rise = 0; }
    return ends;
}

__attribute__((noinline, optimize("Os"))) static void step(const uint32_t *sp)
{
    HudState *H = &hud;
    volatile HsvLink *L = (volatile HsvLink *)HW(HSV_LINK_BASE);
    volatile HsvHud *m = (volatile HsvHud *)HW(HSV_LINK_BASE + HSV_HUD_OFFSET);
    const uint32_t v = REG16(R_VCOUNT), at = FROM_BLANK(v), due = FROM_BLANK(H->target), flags = REG32(R_IF);
    hsvDcInvalidateLine(&L->a7);
    const bool home = L->a7.seq != L->a9.seq;                                  /* Home is asked for: it goes first */
    hsvDcInvalidateLine(m);
    if (m->rise) {
        if (!rise(H, m, home || m->seq != H->seen)) return;
        hsvDcInvalidateLine(m);
        if (!home && m->seq == H->seen) { finish(H, L, m); return; }
    }

    const bool lost = H->on && (flags & 1u) && at <= H->at && H->match && (REG16(R_STAT) & STAT_MASK) != H->match;      /* only the blank is left to us: always the same line */
    bool rang = false;                                                         /* our interrupt; the game never sees it */
    if (H->on) {
        if ((flags & IRQ_VCOUNT) && H->match && (REG16(R_STAT) & STAT_MASK) == H->match) { REG32(R_IF) = IRQ_VCOUNT; rang = true; }
        if (H->timer && (flags & (IRQ_TIMER << (H->timer - 1u))) && timerOurs(H)) { timerStop(H); rang = true; }
        if (!rang && !home && !lost && at >= H->at && (H->rest || at < due)) { H->at = (uint16_t)at; return; }      /* one of the game's: nothing to do yet */
    }

    bool fresh = false;                                                        /* a new frame: its blank has begun */
    if (!H->on) {
        if (L->a7.phase == (HSV_A7_HUD | 1u)) {                                /* the power button went down (hsvHud7): Home may be next */
            ((const HsvLines *)((const volatile HsvImageHeader *)HSV_BASE)->lines)->rows();
#if HOME_HOP
            hsvWatchPress();                                                    /* (sv_watch.c) */
#endif
            finish(H, L, m); return;
        }
        hsvDcInvalidateLine(m);
        if (home || m->seq == H->seen) return;
        if (H->owed) { tilesBack(H); H->owed = 0; }                            /* the last press's: now, or they stay as they are. Before anything new is drawn or saved */
        H->magic = 0x47445548u; H->on = 1; H->in = 0; H->drawn = 0; H->frame = 1001; H->ready = H->put = 1000;
        H->looked = H->sure = H->due = H->mask = H->late = H->born = H->robbed = 0; H->early = !lateRoom(H, FROM_BLANK(GO_ROW));
        if (!H->goMost) H->goMost = GO_ROW;
        H->tryFrom = TRY_FROM; H->goAt = H->goFirst = goUsual(H);
        H->away = H->need = 1; H->works = H->calm = H->idled = 0;              /* not before the game has been seen waiting */
    } else if (lost || at < H->at || (rang && (H->rest || at < due))) {                /* the last frame's all done, or due has gone by since and it is before it again */
        if (H->due) {                                                          /* no interrupt was open in time */
            H->skipped[NO_LATE]++; H->robbed = 1; H->goFirst = GO_FROM;
            if (H->frame - H->put > (H->away && H->need <= 1u ? GIVE_UP0 : GIVE_UP)) { H->seen = m->seq; finish(H, L, m); return; }
        }
        H->frame++; H->due = 1; fresh = true; judge(H);
        H->early = !lateRoom(H, FROM_BLANK(GO_ROW));
    }
    H->at = (uint16_t)at; H->rest = 0;

    if (H->mask && home) { if (H->mask == 2u && !H->dry) maskShut(H); H->mask = 0; }
    else if (H->mask) maskStep(H, at, fresh);
    if (fresh || home) leave(H, at);
    if (home) { finish(H, L, m); return; }

    if (H->looked && !H->mask && v < 192u && v >= H->tryAt) {                  /* below the pill: is the game waiting? */
        if (waits(sp)) {
            H->waited++; H->tryFrom = H->tryAt; H->idled = 1;
            leave(H, at);
            if (!next(H, L, m, H->frame + 1u)) return;
        } else { H->worked++; H->tryAt = H->tryAt + TRY_STEP <= TRY_LAST ? (uint8_t)(H->tryAt + TRY_STEP) : 255u; }
    }
    if (!wake(H, at)) { if (!H->in) { H->seen = m->seq; H->skipped[NO_MATCH]++; finish(H, L, m); } return; }
    if (H->frame == H->put) { H->rest = !H->mask && !(H->looked && H->tryAt < 192u); return; }
    if (at < FROM_BLANK(goLine(H))) return;
    const bool idle = waits(sp);
    if (idle) H->idled = 1;
    if (H->goAt == AWAY_ROW) {                                                 /* it has given way; its time runs on */
        if (!(H->frame & 7u) && !next(H, L, m, H->frame)) return;
        H->put = H->frame; H->due = 0; rest(H, at); return;
    }
    if (idle && H->need <= 1u) H->away = 0;
    if (!H->early) {                                                           /* above the pill: is the game waiting? */
        if (!idle && v < H->goMost) { H->goAt = v + GO_STEP < H->goMost ? (uint8_t)(v + GO_STEP) : H->goMost; wake(H, at); return; }
        if (H->goFirst < goUsual(H)) H->goFirst += GO_STEP;
    }
    if (H->away) { H->goAt = AWAY_ROW; wake(H, at); return; }
    if (at > GO_LAST) return;

    if (H->ready != H->frame && !next(H, L, m, H->frame)) return;
    H->put = H->frame; H->due = 0;
    if (!H->pose || H->owed) { rest(H, at); return; }
    unsigned no = at > HUD_LAST && !lateRoom(H, at) ? NO_LATE : H->late ? NO_MOVING : NO_COUNT;
    if (no == NO_COUNT) { CLOCK(P_LOOK, no = look(H)); const uint32_t now = REG16(R_VCOUNT); if (no == NO_COUNT && now < 192u && now > GO_ROOM + (H->sure ? 0u : 2u)) no = NO_LATE; }
    if (no == NO_LATE && H->sure && !H->early && at <= FROM_BLANK(H->goMost) + 1u && H->goMost > GO_FROM) { H->goMost -= GO_STEP; H->goFirst = goUsual(H); }      /* too slow for this game: sooner */
    if (no != NO_COUNT) { H->skipped[no]++; rest(H, at); return; }
    H->looked = 1; H->dry = !H->sure; H->tryAt = H->tryFrom; H->mask = H->masked;
    if (H->sure) {                                                             /* the first frame only watches, and rehearses the masks */
        CLOCK(P_IN, putIn(H, REG32(ENGINE(H->engine))));
        const uint32_t took = since(at);
        if (took > H->inLines) H->inLines = took;
    }
    for (unsigned n = 0; n < 2u; ++n) {                                        /* the masks' row may have come by now, and again while wake() was at it */
        const uint32_t now = REG16(R_VCOUNT);
        if (H->mask == 1u && now < 192u && now >= H->openAt) maskStep(H, FROM_BLANK(now), false);
        else if (n) break;
        wake(H, FROM_BLANK(now));
    }
}

/* Which interrupts we are to be called for until the next time: our own; the blank's too while something of ours is in the
 * picture, in a pill's first frames, and once the game has taken our own away. Not always: the game sends its sound words in
 * the blank, and a call there each frame makes them 5 us later. A game with the blank's off: any. */
static void listen(HudState *H, volatile HsvLink *L)
{
    if (!H->on) return;                                                        /* finish() has seen to it */
    if (H->match ? (REG16(R_STAT) & STAT_MASK) != H->match || !(REG32(R_IE) & IRQ_VCOUNT) : !timerOurs(H)) H->robbed = 1;
    uint32_t phase = ours(H);
    if (H->in || H->mask || H->robbed || H->frame < 1004u) phase |= REG32(R_IE) & 1u ? 1u : ~0u;
    hears(L, phase);
}

void hsvHud(const uint32_t *sp)
{
#ifdef HUD_CLOCK
    if (REG16(R_TIMER + 14u) != 0x80u) { if (REG16(R_TIMER + 14u) & 0x80u) return; REG16(R_TIMER + 12u) = 0; REG16(R_TIMER + 14u) = 0x80u; }
    hsvHudClock.magic = 0x4B4C4348u; hsvHudClock.idle = hud.waited; hsvHudClock.busy = hud.worked;
#endif
    CLOCK(P_CALL, step(sp));
    listen(&hud, (volatile HsvLink *)HW(HSV_LINK_BASE));
}

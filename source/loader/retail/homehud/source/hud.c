/* hud.c: the level pill over a running game (HOME_HUD; home_hud.h says how a press gets here).
 *
 * From the press until the pill has slid out again it is in every picture: nothing the game does or has makes it give way (that is what the owner of the
 * console asked for; before, it only took what the game left over, and went missing in the busiest scenes). ce9's stub calls hsvHud at the interrupts
 * hears() names and at any other that comes at our line, before the game's own handler: interrupts off, the game's memory map, a stack of our own
 * (hud_start.s). In each picture:
 *
 *   PUT_LINE, an interrupt of our own: the game's blank is over (99 of 100 write their sprites by line 211). What it has set up for the coming picture
 *             is looked at, and the pill goes in for the whole of it. If interrupts are closed then, at the next one, up to row 58.
 *   LOOK_ROW: is it all still there? If the game has written over it, once more; and from then on (must) also every AGAIN_ROWS rows down through the pill.
 *             (Not where the game counts on interrupts in the picture, unless it has to be.)
 *   SHUT_ROW: its rows are through. All is put back (but for a list that was moved), and how it is to look in the coming picture is worked out and drawn.
 *   line 192, the blank's first interrupt: what is still ours is put back. So whatever the game does in its blank, it finds everything as it left it, and
 *             it is not held up: some wait for one single line there.
 *
 * It is the first sprite of all, one of 32x64 dots. If no entry in front is free the game's move up by one, in their order, into the first that shows
 * nothing (spread); so the order in which they cover each other stays. What it needs besides is taken where the game shows nothing with it: a palette
 * line, or else it is a bitmap, which needs none; 1 KB of sprite memory, or else a block of picture memory that stands idle (idle, lend) is mapped behind
 * the sprites. Sprites switched off: a list of our own. The main engine shows a block of dots, or no room at all and its picture is recorded: it is
 * drawn into that block (PAINTED). Windows that keep sprites out: a second entry of the same shape makes a window of its own for it.
 * A dark or a white screen, or one that is switched off: nothing but the pill, for its rows only. (All that a game may go by or change unseen is changed
 * for those rows only: whether its sprites are on, its brightness.)
 *
 * All that is changed is noted with what we wrote, and only what still has our value is put back: the rest is the game's by now.
 *
 * A game that records its own pictures to show them again (both screens in 3D) gets them with the pill in it, and is not asked for another one while
 * that is shown. One that takes a single photo gets it without: the only picture that is left out on purpose.
 *
 * When and where the pill moves: hudCore.h, the menu's and Home's. Its dots: hud_rows.h, made from the menu's picture; hud_look.h. */
#include <stdbool.h>
#include <stddef.h>
#include "home_supervisor.h"
#include "home_hud.h"
#include "sv_lines.h"
#include "sv_watch.h"
#ifdef __arm__
#pragma GCC push_options
#pragma GCC optimize ("Os")                   /* half the size; it runs once a picture, the pill's own loops are the ones that count */
#pragma GCC target ("thumb")
#endif
#include "hudCore.h"
#ifdef __arm__
#pragma GCC pop_options
#define SMALL __attribute__((noinline, optimize("Os"), target("thumb")))      /* for the room; and what runs once a picture is not in the cache: the shorter, the sooner */
#define SMALL_ARM __attribute__((noinline, optimize("Os")))
#else
#define SMALL __attribute__((noinline))       /* the desk test */
#define SMALL_ARM SMALL
#endif
#include "hud_art.h"
#include "hud_rows.h"
#ifdef __arm__
#pragma GCC push_options
#pragma GCC optimize ("Os")
#pragma GCC target ("thumb")
#endif
#include "hud_look.h"
#ifdef __arm__
#pragma GCC pop_options
#endif

#ifndef HW
#define HW(a) (a)                             /* tools/home_hud_test.py puts its own memory here */
#endif
#define REG8(a)  (*(volatile uint8_t *)HW(a))
#define REG16(a) (*(volatile uint16_t *)HW(a))
#define REG32(a) (*(volatile uint32_t *)HW(a))
#define R_STAT   0x04000004u
#define R_VCOUNT 0x04000006u
#define R_CAPCNT 0x04000064u
#define R_TIMER  0x04000100u
#define R_IE     0x04000210u
#define R_IF     0x04000214u
#define R_BANKS  0x04000240u
#define R_POWCNT 0x04000304u
#define IRQ_HBLANK 2u
#define IRQ_VCOUNT 4u
#define IRQ_TIMER  8u

/* Lines count from the blank's start here: 0 is VCOUNT 192, 71 the picture's first row. */
#define LINES    263u
#define FROM_BLANK(v) ((v) >= 192u ? (v) - 192u : (v) + 71u)
#define FIRST_LINE 225u      /* what can be done ahead for the very first picture: 99 of 100 pictures' sprites are written by then */
#define PUT_LINE 250u        /* VCOUNT: 13 lines for what takes less than 10 */
#define PUT_LATER 254u       /* where the game itself writes at 250: after it */
#define PUT_LAST 129u        /* the last moment to begin, row 58: it is there before the pill's first row, 75 */
#define LOOK_ROW 56u         /* is it still there? */
#define LOOK_LAST 131u
#define AGAIN_ROWS 10u       /* a game that writes its list while the picture is shown: a short look every so many rows, down through the pill; every other one before where it was hurt */
#define SHUT_ROW 148u        /* the pill's rows are through. A dark screen is lit only from LOOK_ROW to here */
#define AHEAD_LAST 176u
#define LOOK_TAKES 14u       /* lines, more than it ever took: no interrupt of the game's at a line may be due in them */
#define UNSEEN   240u        /* pictures in a row that did not let us in at all: the press is over */
#define HELD_MOST 120u       /* pairs of pictures, 4 s: so long a press waits for the first one that can show the pill */
#define STEADY   4u          /* pictures between two that are recorded: a game that builds its pictures out of recordings, not one that takes a photo */
#define AREA_X0  0           /* what the pill can cover: its body slides from x -28 to 4, rows 77-138, 2 more with the bump */
#define AREA_X1  26
#define AREA_Y0  75
#define AREA_Y1  141
#define COLOURS  15

enum { NO_OFF = 0, NO_LAYERS, NO_RECORDED, NO_WINDOW, NO_PALETTE, NO_MEMORY, NO_LATE, NO_MATCH, NO_COUNT };
enum { TILES = 0, BITMAP, PAINTED };           /* what it is made of */
#define PIECES 5

typedef struct Change { uint32_t at, mask, was, ours; } Change;      /* at: the address, and in bits 28-30 its size in bytes */
#define CHANGES 12u
#define AT8(a)  ((a) | 1u << 28)
#define AT16(a) ((a) | 2u << 28)
#define AT32(a) ((a) | 4u << 28)

/* Where its dots are, or are to be */
typedef struct Spot {
    uint8_t  kind, engine, flat, pieces;     /* flat: a tile row of a sprite follows the one before, else 1 KiB on */
    uint8_t  block[4], blockWas[4];          /* where a piece lies: the block, its mapping */
    uint32_t where[4];                       /* bytes into the engine's sprite memory (or PAINTED: the block's address) */
} Spot;
#define PIECE(o) ((o)->pieces == 1u ? 0u : 1u)                                 /* the first, of kPiece */

typedef struct HudState {
    /* the bytes first: the first 32 are the ones that short code reaches */
    uint8_t  on;                             /* it is up. From here to line250: all 0 at the start of a pill */
    uint8_t  in, did;                        /* it is in the picture now; this picture: 1 put in (or not), 2 looked at once more, 3 its rows are through */
    uint8_t  must;                           /* the game writes its display words or its list after us (2), or may under a white or black screen (3): looks at them down through the picture */
    uint8_t  opens, slips;                   /* so many changes are for the pill's rows only, and wait for them; MADE: they are in. slips: the moment for them did not come once: what can go in for the whole picture does */
#define MADE 0x80u
    uint8_t  changes, late, lent;            /* of change[]; from late on they are made when all is in; lent: the first is a block's mapping */
    uint8_t  first, last, twin, alone;       /* the places in the sprite list that are changed, first to last - 1; each piece twice, as a window too; the game shows no sprites: the list is all ours */
    uint8_t  holds, changed;                 /* its dots lie in the picture's memory, and what the game had there in room; they look different now */
    uint8_t  dim;                            /* the brightness the pill has of the screen's own: how far down (or up) of 16 */
    uint8_t  shift, palette;                 /* a tile number is 32 << shift bytes; our line */
    uint8_t  born, ready, tried;             /* the core knows of this pill; how it is to be in the coming picture is worked out: 1, and 2: it is over; the first try at that is made */
    uint8_t  record;                         /* 1: this picture is to be recorded, 2: it is not (its textures are lent, and it is dark) */
    uint8_t  recorded, recordedIn;           /* pictures since one was recorded; the last one was, with the pill in it */
    uint8_t  has;                            /* the block with the last recorded picture of this screen, and 1; 0: none */
    uint8_t  pose, had;                      /* there is something to show; the game had the match interrupt on in IE */
    uint8_t  timer;                          /* or 1 + the timer that runs for us */
    uint8_t  avoids, avoid[4];               /* 1 KiB rows of sprite memory the game has written into while the pill was there */
    uint8_t  anew;                           /* so often it was put in once more in this picture; ANEW: and that did not come off yet */
    uint8_t  deaf, every;                    /* (see film()) the last picture that let us in too late, and how many after the one before it */
    uint8_t  hurt;                           /* the row at which it was last seen that the game had written over it: most do so at the end of their work, every so many pictures about there */
#define ANEW 0x80u
    uint8_t  open;                           /* so many pictures the small blocks of picture memory have been as they are (small) */
    uint8_t  line250;                        /* the line at which it goes in */
    uint8_t  robbed;                         /* 1: our match did not come. 2: for the game had switched it off, and that stays for the next pill (Jump! Ultimate Stars, in each of its blanks). 8: the power button is down, and minds() has been. Bits 5, 6: zeros() */
    uint8_t  why;                            /* what was in the way in the last picture, NO_COUNT: nothing */
    uint8_t  since, heard;                   /* holdEnds(): when the press came, in pairs of pictures; the last press */
    uint8_t  risen, risePicture;             /* rise(): how many pictures; the last one's number */
    uint16_t at;                             /* lines from the blank's start at the last look: a smaller one is a new picture */
    uint16_t stat;                           /* the match line and its enable as the game had them */
    uint16_t match;                          /* and as they are ours; 0: the game's */
    uint16_t target;                         /* VCOUNT our next interrupt is set to */
    int16_t  x, y, nextX, nextY;
    Spot     spot, held;                     /* for the coming picture; and where they lie */
    uint32_t small;                          /* the words of E to G and I, as the game has them */
    uint32_t seen;                           /* HsvHud.seq told to the core */
    uint32_t frame;                          /* pictures since the pill came up */
    uint32_t put;                            /* the last one we were let in in time */
    uint32_t count;                          /* HsvHud.pictures then */
    uint32_t magic;                          /* 'HUDG', for the tools */
    uint32_t shown, again, kept, ends;       /* counted for the desk test only, and the next two (TELL) */
#ifdef HUD_HOST
    uint16_t skipped[NO_COUNT], kinds[3];
#endif
    uint16_t colour[1 + COLOURS];            /* of the line; 0: none */
    uint8_t  line[HA_ROWS];                  /* its rows, by number (hud_rows.h) */
    uint8_t  from[128];                      /* what stands in a place of the list: the game's entry of this number, SELF + one of ours, or HIDDEN */
    Change   change[CHANGES];
    uint32_t was[256];                       /* the game's sprite list */
    HudCore core;
} HudState;
static HudState hud;
#ifdef HUD_HOST
#define TELL(x) (void)(x)
#else
#define TELL(x) (void)0                        /* (the console's image is full) */
#endif
#define SELF   0x80u
#define HIDDEN 0xFFu
/* What lay where the pill's dots are. As tiles also the pill itself, 3 beside each other in each of 8 rows. In the last KiB, now and then: a bit for each
 * tile of the first 32 KiB of sprite memory that the game shows (Seen.fine). */
static union { uint32_t was[768]; struct { uint32_t was[256], tile[192]; uint16_t colour[1 + COLOURS], ours[1 + COLOURS]; } tiles; } room;
#define FINE (room.was + 512)
#ifdef HUD_CLOCK                                /* test builds: 33.5 MHz counts of each part, by timer 3 if the game leaves it alone */
enum { P_CALL, P_OUT, P_LIST, P_TICK, P_DRAW, P_LOOK, P_IN, P_COUNT };
struct HudClock { uint32_t magic, sum[P_COUNT], most[P_COUNT], times[P_COUNT], idle, busy; } hsvHudClock;
#define CLOCK(p, work) do { const uint32_t t_ = REG16(R_TIMER + 12u); work; const uint32_t n_ = (REG16(R_TIMER + 12u) - t_) & 0xFFFFu; \
    hsvHudClock.sum[p] += n_; hsvHudClock.times[p]++; if (n_ > hsvHudClock.most[p]) hsvHudClock.most[p] = n_; } while (0)
#else
#define CLOCK(p, work) work
#endif
uint32_t hsvHudStack[192] __attribute__((aligned(8)));     /* hud_start.s, hsvHudEntry */

extern void hsvDcInvalidateLine(const volatile void *p);
extern void hsvDcCleanLine(const volatile void *p);
extern void hsvWatchRegion(uint32_t region, uint32_t word);

static const uint8_t kWide[16] = {1, 2, 1, 1, 2, 4, 1, 1, 4, 4, 2, 1, 8, 8, 4, 1};      /* tiles, by shape | size << 2 */
static const uint8_t kHigh[16] = {1, 1, 2, 1, 2, 1, 4, 1, 4, 2, 4, 1, 8, 4, 8, 1};
static const struct { uint8_t x, y, wide, high; uint32_t size; } kPiece[PIECES] = {      /* the whole; or in four, for less room in a row (its last 8 columns are empty) */
    {0, 0, 4, 8, 0xC0008000u}, {0, 0, 2, 4, 0x80008000u}, {0, 32, 2, 4, 0x80008000u}, {16, 0, 1, 4, 0x40008000u}, {16, 32, 1, 4, 0x40008000u} };
#define ENGINE(e)  (0x04000000u + 0x1000u * (e))
#define PALETTE(e) (0x05000200u + 0x400u * (e))
#define SPRITES(e) (0x07000000u + 0x400u * (e))
#define MEMORY(e)  (0x06400000u + 0x200000u * (e))

/* ---- the picture ---- */
/* Many words at once, for speed: what is done here in each picture the game waits for. n: a multiple of 8. */
static inline void copyWords(volatile uint32_t *to, const volatile uint32_t *from, unsigned n)
{
#ifdef __arm__
    do __asm__ volatile ("ldmia %1!, {r4-r7}\n\tstmia %0!, {r4-r7}\n\tldmia %1!, {r4-r7}\n\tstmia %0!, {r4-r7}" : "+r"(to), "+r"(from) : : "r4", "r5", "r6", "r7", "memory"); while (n -= 8u);
#else
    while (n--) *to++ = *from++;
#endif
}
static inline uint32_t differ8(const volatile uint32_t *a, const uint32_t *b)
{
    uint32_t d = 0;
#ifdef __arm__
    for (unsigned n = 2; n--;) __asm__ volatile ("ldmia %1!, {r4-r7}\n\tldmia %2!, {r8-r10, r12}\n\teor r4, r4, r8\n\teor r5, r5, r9\n\teor r6, r6, r10\n\teor r7, r7, r12\n\t"
        "orr %0, %0, r4\n\torr %0, %0, r5\n\torr %0, %0, r6\n\torr %0, %0, r7" : "+r"(d), "+r"(a), "+r"(b) : : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "memory");
#else
    for (unsigned n = 8; n--;) d |= *a++ ^ *b++;
#endif
    return d;
}
SMALL static void draw(HudState *H, const HudLaneFrame *f)
{
    const bool light = f->key == HUD_LEVEL_BRIGHTNESS, mute = !light && f->value == 0;
    int rows; const uint32_t alpha = hudRows(light ? f->fill * HUD_VOLUME_MAX >> 2 : f->fill, &rows);      /* on the volume's scale, as the menu draws it */
    const uint8_t *look = light ? haRowsSun : mute ? haRowsMute : haRowsVolume;
    uint16_t colour[1 + COLOURS];
    hudColours(colour + 1, (const HudLook *)HW(HSV_HUD_LOOK), alpha, f->stepAge, f->stepDir);
    for (unsigned i = 1; i <= COLOURS; ++i) {                                  /* no screen shows the highest bit, and no game sets it: whoever finds it knows that the colour is ours */
        const uint16_t c = colour[i] | 0x8000u;
        if (H->colour[i] != c) { H->colour[i] = c; H->changed |= 1u; }
    }
    for (int y = 0; y < HA_ROWS; ++y) {
        const int up = HA_TRACK_Y + HA_TRACK_H - 1 - y;
        const uint8_t is = (unsigned)up >= HA_TRACK_H ? look[y] : (up < rows ? haRowsFull : up == rows && alpha ? haRowsPart : haRowsEmpty)[y - HA_TRACK_Y];
        if (H->line[y] != is) { H->line[y] = is; H->changed |= 2u; }
    }
}

/* ---- what the game leaves free in this picture ---- */
typedef struct Seen {
    uint32_t free[4];                        /* places of the list that show nothing */
    uint32_t used[8];                        /* a bit for each KiB of sprite memory with something in it that is shown */
    uint32_t first;                          /* the first of the game's own in front where the pill is; 128: none */
    uint32_t palettes;                       /* lines in use */
    uint32_t round;                          /* the KiB after which the engine's sprite memory comes round, less 1 */
    uint32_t cover;                          /* a recorded picture fills the screen, as a layer of this priority: sprites behind it are not seen; 4: none does */
    bool fine, hit;                          /* each tile is wanted (FINE, numbers in rows of 32 only); the game shows something where the pill's dots lie (for one of 4 by 8 tiles in rows of 1 KiB) */
    bool tiled, bitmaps, windows, plain, deep;      /* it shows tiles (but for an 8x8 one of tile 0), bitmaps, windows made of sprites, anything at all; tiles of 256 colours */
} Seen;
SMALL static void mark(Seen *s, uint32_t first, uint32_t count)                /* tiles; past the end they come round */
{
    for (uint32_t r = first >> 5, z = (first + count - 1u) >> 5; r <= z; ++r) s->used[(r & s->round) >> 5] |= 1u << (r & s->round & 31u);
}
/* from: the engine's own list (read once only, it is slow), or what the first look has kept of it */
SMALL static void scan(HudState *H, const volatile uint32_t *from, uint32_t d, Seen *s)
{
    uint32_t *l = H->was;
    uint32_t before = ~0u, before2 = 0;
    const uint32_t row = H->holds ? H->held.where[0] >> 10 : 999u, col = H->held.where[0] >> 5 & 31u;
    s->first = 128u; s->palettes = 0; s->tiled = s->bitmaps = s->windows = s->plain = s->deep = s->hit = false;
    for (unsigned g = 0; g < 4u; ++g) {
        uint32_t none = 0;
        for (uint32_t bit = 1; bit; bit <<= 1, l += 2, from += 2) {
            const uint32_t a = from[0], whole = from[1], a2 = whole & 0xFFFFu;
            l[0] = a; l[1] = whole;
            if ((a & 0x2FFu) == 192u || (a & 0x300u) == 0x200u || (a == before && a2 == before2)) { none |= bit; continue; }       /* put below the picture, or off; or the same once more */
            const uint32_t k = (a >> 14 & 3u) | (a >> 28 & 12u), zoom = (a >> 9) & 1u, mode = a >> 10 & 3u;       /* only a turned one has bit 9 by now */
            const int32_t w = kWide[k] * 8, h = kHigh[k] * 8, x = (int32_t)(a << 7) >> 23, y = (int32_t)(a & 0xFFu);
            if (x + (w << zoom) <= 0 || (y >= 192 && y + (h << zoom) <= 256) || (mode == 2u ? !(d & 0x8000u) : (a2 >> 10 & 3u) > s->cover)) { none |= bit; continue; }
            before = a; before2 = a2;
            const uint32_t tile = a2 & 1023u, deep = a >> 13 & 1u, tw = kWide[k], th = kHigh[k];
            if (mode == 3u) {                                                  /* a bitmap */
                s->bitmaps = s->plain = true;
                if (d & 0x40u) mark(s, tile << (2u + (d >> 22 & 1u)), tw * th * 4u);
                else {
                    const uint32_t wide = d & 0x20u, base = wide ? ((tile & 31u) << 4) + ((tile & 0x3E0u) << 7) : ((tile & 15u) << 4) + ((tile & 0x3F0u) << 7);
                    mark(s, base >> 5, th * (wide ? 128u : 64u));              /* whole rows of it */
                }
            } else {
                if (tile || (a & 0xC000C000u) || deep) s->tiled = true;
                if (deep) s->deep = true;
                if (mode == 2u) s->windows = true;
                else { s->plain = true; if (!deep) s->palettes |= 1u << (a2 >> 12); else if (!(d & 0x80000000u)) s->palettes |= 0xFFFFu; }
                if (d & 0x10u) mark(s, tile << (d >> 20 & 3u), (tw * th) << deep);
                else {
                    const uint32_t t = deep ? tile & ~1u : tile, at = t & 31u, n = tw << deep, m = (n == 32u ? ~0u : (1u << n) - 1u) << at;
                    if (t >> 5 < row + 8u && ((t >> 5) + th > row || (t >> 5) + th > s->round) && ((at < col + 4u && at + n > col) || at + n > 32u)) s->hit = true;
                    const bool over = at + n > 32u;                            /* (into the next row: both count as full) */
                    for (uint32_t r = t >> 5, z = r + th + over; r < z; ++r) {
                        s->used[(r & s->round) >> 5] |= 1u << (r & s->round & 31u);
                        if (s->fine) FINE[r & 31u] |= over ? ~0u : m;
                    }
                }
            }
            if (s->first == 128u && !(a2 & 0xC00u) && mode != 2u && x < AREA_X1 && x + (w << zoom) > AREA_X0) {
                const int32_t top = y + (h << zoom) > 256 ? y - 256 : y;       /* it hangs over the top edge */
                if (top < AREA_Y1 && top + (h << zoom) > AREA_Y0) s->first = (unsigned)(l - H->was) >> 1;
            }
        }
        s->free[g] = none;
    }
}

/* ---- picture memory ---- */
/* The blocks that can lie behind the sprites: A, B, E, F, G for the main engine, D and I for the other. Each of the main one's 256 KiB has 16 pages. */
static const uint8_t kBlock[2][5] = { {5, 6, 4, 0, 1}, {8, 3, 0xFF, 0xFF, 0xFF} };      /* by their registers (I: 8), the order in which an idle one is asked for */
static const uint8_t kDirect[9] = {0x00, 0x08, 0x10, 0x18, 0x20, 0x24, 0x25, 0, 0x28};   /* where a block lies by itself, in 16 KiB from 0x06800000 */
#define BANK(b) (R_BANKS + (b) + ((b) == 8u))                                  /* (7 is the shared work memory's) */
SMALL static uint32_t pagesOf(unsigned b, uint32_t cnt)                        /* as sprite memory; 0: it is not that */
{
    if (!(cnt & 0x80u) || (cnt & (b < 2u || b == 8u ? 3u : 7u)) != (b == 3u ? 4u : 2u)) return 0;
    const uint32_t o = cnt >> 3 & 3u;
    return b < 2u ? 0xFFu << (o & 1u) * 8u : b == 3u ? 0xFFu : b == 4u ? 0x0Fu : b == 8u ? 0x01u : 0x05u << ((o & 1u) | (o & 2u) << 1);
}
/* Which pages there are; those that two blocks share count as none. F and G show again 32 KiB further on: only the first place is one. */
SMALL static uint32_t pagesNow(unsigned e, Seen *s, uint32_t *all)
{
    uint32_t once = 0, twice = 0;
    for (unsigned n = 0; n < 5u; ++n) {
        const uint32_t b = kBlock[e][n];
        if (b == 0xFFu) break;
        const uint32_t p = pagesOf(b, REG8(BANK(b)));
        twice |= once & p; once |= p;
        if (p && (b == 5u || b == 6u)) {                                       /* what is shown from the second place is used in the first */
            const uint32_t low = p & (0u - p), at = low == 1u ? 0u : low == 2u ? 1u : low == 16u ? 4u : 5u;
            for (unsigned r = at * 16u, z = r + 16u; r < z; ++r) s->used[r >> 5] |= (s->used[(r >> 5) + 1u] >> (r & 31u) & 1u) << (r & 31u);
            twice |= low << 2;
        }
    }
    *all = once;
    return once & ~twice;
}
/* Is there nothing but 0 in F or G (b 5, 6)? What is not there reads as 0, too: such a block can go from the 3D scene that has it for its colours, and not a
 * dot changes (Adventure Time: both screens in 3D, and no other room). To look it has to be ours for that moment: all of it once (step 4: 8 lines), below the
 * pill's rows, where the scene is drawn and the game's blank with all it loads is still to come; from then on (H->robbed, bits 5 and 6) here and there
 * (step 32): as long as the scene has it nobody can write there. */
SMALL static bool zeros(unsigned b, unsigned step)
{
    const uint32_t cnt = REG8(BANK(b));
    if ((cnt & 0x84u) != 0x80u) return false;
    REG8(BANK(b)) = 0x80;
    const volatile uint32_t *p = (const volatile uint32_t *)HW(0x06800000u + ((uint32_t)kDirect[b] << 14));
    uint32_t v = 0;
    for (unsigned n = 0; !v && n < (b == 4u ? 16384u : 4096u); n += step) v = p[n] | p[n + 1u] | p[n + 2u] | p[n + 3u];
    REG8(BANK(b)) = (uint8_t)cnt;
    return !v;
}
/* Does the block stand idle: is it switched off, or given to something that no picture shows now? What is given to a picture the processor cannot reach,
 * so nobody is writing into it. One that it can reach is not taken: that is how a game fills it, and what it writes meanwhile would be lost. But a small one that has
 * been open for LEFT_OPEN pictures while nothing about the small ones changed is one that the game is done with (Spectrobes and Scribblenauts leave all but two or three
 * that way, with sprites on and no memory for them): it takes a moment to fill one, and a game that does sets its word first, and has it back by that. At once
 * only while none of the small ones is in use, and with nothing but 0 in it: between two scenes a game opens all of them to clear them, and what it clears is as it was. (With the
 * others in use it may be about to load something there: Yu-Gi-Oh! Nightmare Troubadour does, eight pictures after it has opened it.)
 * deep: sprites with colours of their own are shown. */
#define LEFT_OPEN 30u
SMALL static bool idle(const HudState *H, unsigned b, uint32_t cnt, bool deep, bool dark)
{
    const uint32_t main = REG32(ENGINE(0)), sub = REG32(ENGINE(1)), mst = cnt & (b < 2u || b == 8u ? 3u : 7u);
    const bool scene = !dark && (((main & 0x108u) == 0x108u && (main >> 16 & 3u) == 1u) || (REG32(R_CAPCNT) >> 31));
    if (!(cnt & 0x80u)) return true;
    if (!mst && b > 3u) return H->open > LEFT_OPEN || (!(H->small & 0x07070707u) && zeros(b, 32u));
    if (!mst || b < 4u) return mst == 3u && !scene;                            /* open to the processor, or a large one that is not a texture's */
    if (b == 8u) return mst == 3u && !((sub & 0x80000000u) && deep);
    if (mst == 3u) return !scene || ((H->robbed >> b & 1u) && zeros(b, 32u));       /* textures, their colours */
    if (mst == 5u) return !((main & 0x80000000u) && deep);                     /* more colours */
    if (mst != 4u || !(main & 0x40000000u)) return mst == 4u;
    for (unsigned n = 0; n < 4u; ++n) {                                        /* which of the four has a layer that takes its colours from there? */
        const uint32_t c = REG16(ENGINE(0) + 8u + 2u * n), kind = main & 7u;
        const bool turned = n == 3u ? kind > 0u : n == 2u ? kind > 1u && kind != 3u : false;      /* turned or with colours for each dot */
        if (!(main >> (8u + n) & 1u) || (!n && (main & 8u)) || (turned ? (c & 0x84u) == 0x84u : !(c & 0x80u))) continue;
        const unsigned slot = n < 2u && (c & 0x2000u) ? n + 2u : n;
        if (b == 4u || slot >> 1 == (cnt >> 3 & 1u)) return false;
    }
    return true;
}
SMALL static bool empty(const Seen *s, uint32_t r, uint32_t n) { for (; n--; ++r) if (s->used[r >> 5] >> (r & 31u) & 1u) return false; return true; }
SMALL static void opened(HudState *H)                                          /* since when is nothing about the small ones changed? */
{
    const uint32_t small = REG32(R_BANKS + 4u) << 8 | REG8(BANK(8));
    if (H->small != small) { H->small = small; H->open = 0; }
}
/* An idle one, where nothing is and no sprite of the game's looks for anything. Its first change is the mapping. */
SMALL static uint32_t lend(HudState *H, const Seen *s, uint32_t all, bool dark)
{
    for (unsigned n = 0; n < 10u; ++n) {                                       /* (those that are open to the processor last) */
        const uint32_t b = kBlock[H->spot.engine][n > 4u ? n - 5u : n];
        if (b == 0xFFu) continue;
        const uint32_t cnt = REG8(BANK(b));
        if (((cnt & 0x87u) == 0x80u) != (n > 4u) || !idle(H, b, cnt, s->deep, dark)) continue;
        for (uint32_t o = 0; o < (b < 2u ? 2u : b == 5u || b == 6u ? 4u : 1u); ++o) {
            const uint32_t to = 0x80u | (b == 3u ? 4u : 2u) | o << 3, p = pagesOf(b, to), low = p & (0u - p);
            bool good = !(p & all) && empty(s, 0, H->spot.engine ? s->round + 1u : 0u);
            for (unsigned k = 0; k < 16u; ++k) if (p >> k & 1u) good &= empty(s, k * 16u, 16u);
            if (!good) continue;
            H->change[0] = (Change){ AT8(BANK(b)), 0xFFu, cnt, to }; H->changes = H->lent = 1;
            return b == 5u || b == 6u ? low : p;
        }
    }
    return 0;
}
/* May they stay where they are? */
SMALL static bool stays(HudState *H, const Seen *s, uint32_t reach)
{
    const Spot *o = &H->held;
    if (!H->holds || o->kind != H->spot.kind || o->engine != H->spot.engine || o->flat != H->spot.flat) return false;
    if (!o->flat && o->kind == TILES) { if (s->hit) return false; }
    else for (unsigned p = 0; p < o->pieces; ++p) if (o->where[p] >> 10 >= reach || !empty(s, o->where[p] >> 10, 1)) return false;
    H->spot = *o;
    return true;
}
/* The pill's own room in what there is. pages: 16 KiB each. */
SMALL static bool place(HudState *H, Seen *s, uint32_t pages, uint32_t reach)      /* reach: so many KiB have a number */
{
    unsigned p = 0;
    if (stays(H, s, reach)) return true;
    for (unsigned k = 0; k < H->avoids; ++k) { s->used[H->avoid[k] >> 5] |= 1u << (H->avoid[k] & 31u); if (s->fine) FINE[H->avoid[k] & 31u] = ~0u; }
    if (reach > 256u) reach = 256u;
#define THERE(r) (pages >> ((r) >> 4) & 1u)
    if (H->spot.kind == BITMAP) {                                              /* 1 KiB for each of the wide ones, 1 for the two narrow */
        for (uint32_t r = reach; r-- && p < 3u;) if (THERE(r) && empty(s, r, 1)) H->spot.where[p++] = r * 1024u;
        H->spot.where[3] = H->spot.where[2] + 512u;
        H->spot.pieces = 4;
        return p == 3u;
    }
    H->spot.pieces = 1;
    for (uint32_t r = H->spot.flat ? reach : 25u; r--;) {
        uint32_t c = 0;
        if (!THERE(r) || (!H->spot.flat && (r & 15u) > 8u)) continue;
        if (!empty(s, r, H->spot.flat ? 1u : 8u)) {
            uint32_t u = 0;
            if (!s->fine) continue;
            for (unsigned k = 0; k < 8u; ++k) u |= FINE[r + k];
            for (c = 28; c < 32u && (u >> c & 15u); c -= 4u) ;
            if (c > 31u) continue;
        }
        H->spot.where[0] = (r * 32u + c) * 32u;
        return true;
    }
    return false;
}
SMALL static void blocks(HudState *H)                                          /* which block each piece lies in, for the way back */
{
    for (unsigned p = 0; p < H->spot.pieces; ++p) for (unsigned n = 0; n < 5u; ++n) {
        const uint32_t b = kBlock[H->spot.engine][n];
        if (b == 0xFFu) break;
        const uint32_t cnt = H->lent && (H->change[0].at & 0x0FFFFFFFu) == BANK(b) ? H->change[0].ours : REG8(BANK(b));
        if (pagesOf(b, cnt) >> (H->spot.where[p] >> 14) & 1u) { H->spot.block[p] = (uint8_t)b; H->spot.blockWas[p] = (uint8_t)cnt; }
    }
}
SMALL static uint32_t direct(const Spot *o, unsigned p)                        /* that place in the block by itself */
{
    const uint32_t its = pagesOf(o->block[p], o->blockWas[p]);
    uint32_t low = 0;
    if (o->kind == PAINTED) return o->where[p];
    while (!(its >> low & 1u)) ++low;
    return 0x06800000u + ((uint32_t)kDirect[o->block[p]] << 14) + o->where[p] - (low << 14);
}

/* ---- the plan ---- */
SMALL static void want(HudState *H, uint32_t at, uint32_t mask, uint32_t value)
{
    if (mask && H->changes < CHANGES) H->change[H->changes++] = (Change){ at, mask, 0, value & mask };
}
/* The game's entries from the first place on that needs it move up, in their order, until n that show nothing have been taken up. */
SMALL static void spread(HudState *H, const Seen *s, unsigned n)
{
#define NONE(i) (s->free[(i) >> 5] >> ((i) & 31u) & 1u)
    unsigned base = s->first, have = 0, c = n;
    uint8_t wait[8];
    while (base && have < n) { --base; have += NONE(base); }
    if (have < n) {
        have = 0;
        for (unsigned i = s->first; i < 128u; ++i) have += NONE(i);
        base = have >= n ? s->first : 0u;
    }
    for (unsigned i = 0; i < n; ++i) wait[i] = (uint8_t)(SELF + i);
    H->first = (uint8_t)base;
    for (; base < 128u && c; ++base) {
        H->from[base] = wait[0];
        for (unsigned i = 1; i < c; ++i) wait[i - 1u] = wait[i];
        if (NONE(base)) --c; else wait[c - 1u] = (uint8_t)base;
    }
    H->last = (uint8_t)base;                                     /* all 128 show something: the game's last ones have to go */
}
SMALL static void painted(HudState *H, uint32_t b)                             /* into the block's dots */
{
    H->spot.kind = PAINTED; H->spot.pieces = 1; H->first = H->last = H->late = H->changes = 0;
    H->spot.where[0] = 0x06800000u + b * 0x20000u; H->spot.block[0] = (uint8_t)b; H->spot.blockWas[0] = REG8(R_BANKS + b);
}
/* Nowhere any room, and the picture is recorded: a game that draws both screens in turns, and shows each a second time out of the recording. Then this
 * one is shown out of it too, the one from two pictures ago, which lies just where the new one goes to: the screen reads a row before it is written. So
 * each is seen twice as before, only one picture later, and the pill is drawn into it. (And if the game has just stopped to record, we go on with it.) */
SMALL static bool lastOne(HudState *H, uint32_t d, uint32_t cap)
{
    const uint32_t b = cap >> 16 & 3u;
    if (H->has != b + 1u || H->recorded >= STEADY || (cap & 0x603C0000u) != 0x300000u || ((cap & 0x01000000u) && (d & 0x1F08u) != 0x108u) || (REG8(R_BANKS + b) & 0x87u) != 0x80u) return false;
    painted(H, b);
    want(H, AT32(ENGINE(0)), 0xF0000u, 0x20000u | b << 18);
    H->lent = H->late = 1;                                                     /* (first in, last out) */
    H->record = 1;
    return true;
}
/* NO_COUNT: H says what is to be done for the picture that comes; nothing has been written yet. Else what is in the way. */
SMALL static void poke(uint32_t at, uint32_t v);
SMALL static void release(HudState *H);
SMALL static bool quiet(const HudState *H, uint32_t row);
SMALL static unsigned look(HudState *H)
{
    const uint32_t pow = REG16(R_POWCNT), e = pow & 0x8000u ? 0u : 1u, io = ENGINE(e), cap = REG32(R_CAPCNT);
    uint32_t d = REG32(io);
    if (H->must == 3u) H->must = 0;
    const uint32_t bright = REG16(io + 0x6Cu), way = bright >> 14,
                   most = way - 1u > 1u ? 0 : (bright & 31u) < 16u ? bright & 31u : 16u;      /* so far it is white (way 1) or black (2), of 16 */
    /* A screen that is switched off, or closed, while its brightness is all the way down (or up), between two scenes: under that nothing is to be seen of whether it is
     * on. So once the pill is up it is switched on there, and stays on: put back, a game that did it in those very rows would have had it off again. (Not one that is
     * switched off under black: that is white.) */
    if (H->born && most > 15u && ((d & 0x30000u) || way == 1u)) {
        const uint32_t on = (d & 0x30000u ? d : d | 0x10000u) & ~0x80u;
        if (on != d) poke(AT32(io), d = on);
    }
    const uint32_t shows = d >> 16 & (e ? 1u : 3u);
    const uint32_t other = REG16(ENGINE(1) + 0x6Cu), blend = REG16(io + 0x50u);
    const bool takes = !e && (cap >> 31) && (cap >> 29 & 3u) != 1u, old = e && H->record == 2u;      /* the picture is recorded; what this one shows was not */
    const uint32_t b = d >> 18 & 3u;                                           /* the block whose dots are shown; one that is given to something else shows black */
    bool dark = old || (shows == 2u && (REG8(R_BANKS + b) & 0x87u) != 0x80u) || most > 14u;      /* (a step from white or black is nothing that anybody sees) */
    const bool skips = dark && takes && H->recorded < STEADY && (other & 31u) > 14u;
    if (takes && !skips) dark = false;            /* it will be seen, in a picture that is not dark: it is left as it is */
    bool own = dark || !(d & 0x1000u);
    H->spot.engine = (uint8_t)e; H->changes = H->lent = H->twin = H->opens = 0; H->record = skips ? 2 : 0; H->spot.flat = 1;
    /* (A screen that shows nothing at all waits for its first picture: a game that switched it on while the pill's rows had it on would have had it off again.) */
    if (!(pow & 1u) || !(pow & (e ? 0x200u : 2u)) || (d & 0x80u) || !shows || (dark && (shows == 3u || (shows == 2u && (cap >> 31) && (cap >> 29 & 3u) == 1u)))) return NO_OFF;      /* (or one that is recorded out of that block. What records the layers is off in this picture: skips) */
    if (!dark) {
        H->dim = (uint8_t)most;
        if (shows == 3u) return NO_LAYERS;
        if (shows == 2u) {                                                     /* a block's dots: into it */
            painted(H, b);
            return NO_COUNT;
        }
    }
    if (takes && (dark ? !skips : !(cap & 0x01000000u) && !H->recordedIn)) return NO_RECORDED;
    /* While the game fades its picture by the brightness word the pill does not fade with it: in the pill's rows the same fade is made by the engine's effects, which
     * leave the pill alone, and the word is at rest there. Not where the game has a use for the effects, and not in a picture that is recorded or was. */
    const bool twice = !H->slips && quiet(H, LOOK_ROW) && quiet(H, SHUT_ROW);      /* there may be changes for the pill's rows only */
    bool calm = twice && most && !dark && !takes && H->recorded >= STEADY && !(blend & 0x3FC0u);
    Seen s;
again:
    H->changes = H->lent = 0;
    for (unsigned i = 0; i < 8u; ++i) s.used[i] = 0;
    s.round = !e ? 255u : pagesOf(3, REG8(BANK(3))) || !pagesOf(8, REG8(BANK(8))) ? 127u : 15u;
    s.fine = s.hit = false;
    uint32_t all, pages = pagesNow(e, &s, &all), bits = 0, mask = 0, map = d;  /* bits, mask: of the display word */
    own |= !all;                                                               /* no memory for sprites: none of the game's shows */
    /* A game that shows its recorded picture as a layer may leave the sprites on that show the other screen's in turn: all of the memory would count as used
     * (Viewtiful Joe: no pill in every other picture). */
    s.cover = 4u;
    if (e && H->has == 3u && (REG8(R_BANKS + 2u) & 0x87u) == 0x84u) for (unsigned n = 2u; n < 4u; ++n) {
        const uint32_t c = REG16(io + 8u + 2u * n);
        if ((d >> (8u + n) & 1u) && (c & 0x84u) == 0x84u) s.cover = c & 3u;
    }
    if (own) { copyWords(H->was, (const volatile uint32_t *)HW(SPRITES(e)), 256u); s.palettes = 0; s.tiled = s.bitmaps = s.windows = s.plain = s.deep = false; }
    else scan(H, (const volatile uint32_t *)HW(SPRITES(e)), d, &s);

    const uint32_t windows = d >> 13 & 7u, out = REG16(io + 0x4Au);
    if (s.plain && (windows & 4u) && s.windows) calm = false;
    const bool fades = (blend & 0x10u) && (blend & 0xC0u);                     /* sprites are blended or fade */
    const bool frame = !dark && s.plain && (calm || fades || (windows && !(out & 0x10u)));      /* it needs a window of its own, and a bitmap cannot make one */
    pages = pagesNow(e, &s, &all);                                             /* (once more: where F and G show again is used now) */
    H->spot.kind = s.palettes == 0xFFFFu ? BITMAP : TILES; H->palette = 15;
    while (H->palette && s.palettes >> H->palette & 1u) --H->palette;
    bool fits = false;
    for (unsigned n = s.tiled ? 1u : 2u; n-- && !fits;) {                      /* the way the game numbers its tiles; if there is no room and it shows none, the way that has a number for all of it */
        H->spot.flat = map >> 4 & 1u; H->shift = map >> 20 & 3u;
        fits = H->spot.kind == TILES && place(H, &s, pages, H->spot.flat ? 32u << H->shift : 32u);
        if (n && !fits) { mask = 0x300010u; map = bits = e ? 0x200010u : 0x300010u; }
    }
    for (bool lent = false; !fits; lent = true) {
        if (lent && H->spot.kind == TILES && place(H, &s, pages, H->spot.flat ? 32u << H->shift : 32u)) break;
        if (frame && H->spot.kind == TILES) ;
        else if (!s.bitmaps || (d & 0x40u)) {                                       /* as a bitmap it has numbers of its own */
            const uint32_t was = H->spot.kind;
            H->spot.kind = BITMAP;
            if (!s.bitmaps) { mask |= 0x400060u; bits |= e ? 0x40u : 0x400040u; }
            H->shift = (s.bitmaps ? d : bits) >> 22 & 1u ? 3 : 2;              /* 256 or 128 bytes */
            if (place(H, &s, pages, 32u << H->shift)) break;
            if (!s.bitmaps) { mask &= ~0x400060u; bits &= ~0x400060u; }
            H->spot.kind = (uint8_t)was; H->shift = map >> 20 & 3u;
        } else if (H->spot.kind == BITMAP) return NO_PALETTE;
        if (!s.fine && !H->spot.flat && !s.bitmaps && H->spot.kind == TILES) {   /* rows of tiles, and no 8 of them are all free: tile by tile */
            if (H->held.kind == BITMAP) release(H);                            /* (it needs the room) */
            for (unsigned i = 0; i < 32u; ++i) FINE[i] = 0;
            s.fine = true; scan(H, H->was, d, &s); pagesNow(e, &s, &all);
            if (place(H, &s, pages, H->spot.flat ? 32u << H->shift : 32u)) break;
        }
        if (!lent && (pages = lend(H, &s, all, dark && !e))) continue;
        if (calm) { calm = false; goto again; }                                /* rather fading than not there, and rather there than not at all */
        if (H->avoids) { H->avoids = 0; goto again; }
        return own && !dark && !e && lastOne(H, d, cap) ? NO_COUNT : NO_MEMORY;
    }
    blocks(H);

    /* Sprites are off: on, and with them a layer or two that are off too. Those stay unseen (no window lets them through), but by them we can tell: the game
     * reads this word, changes a field and writes it back, and if that is just "sprites on" there would be nothing to see of it. */
    const bool rows = calm || (dark && (most > 15u || shows == 2u) && twice), brief = rows || (own && !dark && !H->slips && !(H->robbed & 1u));
    uint32_t dimmed = 0, extra = d & 0x1000u ? 0u : 0xE00u & ~d;
    if (extra == 0xE00u) extra = 0xA00u;
    if (own && !(d & 0x1000u)) { mask |= 0x1F00u; bits |= (d & 0xF00u) | 0x1000u | extra; }
    if (dark) {
        /* All around is as white or as black as the brightness makes it, a step more than a colour can be, or a step less while it still fades. In the pill's rows,
         * where it is at rest, the effects make the same of the picture's own colour, or there would be a faint band across the screen. */
        const bool white = way == 1u, as = rows && most && !((blend & 0xC0u) && (blend & 0x3Fu));      /* (nothing of the game's shows there; no effect, or one of nothing: then its strength is no use to it) */
        if (rows && !H->must) H->must = 3;                                      /* a game that loads its next scene under it writes its colours and all of its display words at any row: a strip of them would show */
        want(H, AT32(io), shows == 2u ? 0x80u : 0x30080u, d);                                        /* that it is on (asPut); as it is already, it stays so */
        H->dim = H->dim > 4u ? (uint8_t)(H->dim - 4u) : 0;                     /* after a fade it comes up again in a few steps */
        want(H, AT16(PALETTE(e) - 0x200u), 0xFFFFu, as && most < 16u ? 0x8000u | REG16(0x06800000u + b * 0x20000u + 512u * 110u + 120u) : white ? 0xFFFFu : 0x8000u);
        if (as) { poke(AT16(io + 0x54u), most); want(H, AT16(io + 0x50u), 0xFFu, white ? 0xA0u : 0xE0u); }
        dimmed = (way - 1u < 2u ? way << 14 : !H->dim ? 0u : white ? 0x4000u : 0x8000u) | (H->dim ? H->dim : 1u);      /* (1 is as good as 0, which a game may write: so it is told from ours) */
        if (!rows) want(H, AT16(io + 0x6Cu), 0xFFFFu, dimmed);
        want(H, AT16(io + 0x4Au), 0xFFu, as ? 0x30u : 0x10u);                  /* everything is outside of a window that is nowhere: only sprites, no effects */
        bits |= 0x8000u; mask |= 0xE000u;
    } else if (!s.plain) {                                                     /* no sprite of the game's shows: all of them through everywhere */
        if (windows & 3u) want(H, AT16(io + 0x48u), 0x1010u | extra | extra >> 8, (windows & 1u) << 4 | (windows & 2u) << 11);
        if (windows) want(H, AT16(io + 0x4Au), 0x1010u | extra | extra >> 8, 0x10u | (windows & 4u) << 10);
        else if (extra) { want(H, AT16(io + 0x4Au), 0xFFu, 0x3Fu & ~(extra >> 8)); bits |= 0x8000u; mask |= 0xE000u; }
        if (fades) want(H, AT16(io + 0x50u), 0x10u, 0);
    } else if (frame) {                         /* a window of its own */
        const bool shut = windows && !(out & 0x10u);
        if (H->spot.kind == TILES) {
            if ((windows & 4u) && s.windows) H->twin = shut && (out & 0x1000u);
            else {
                H->twin = 1;
                want(H, AT16(io + 0x4Au), 0xFF00u, 0x1F00u);
                if (!windows) want(H, AT16(io + 0x4Au), 0xFFu, 0x3Fu);
                if (!(windows & 4u)) { mask |= 0x8000u; bits |= 0x8000u; }
            }
        }
        if (shut && !H->twin) return NO_WINDOW;
    }
    if (calm && windows) { want(H, AT16(io + 0x48u), 0x2020u, ~0u); want(H, AT16(io + 0x4Au), (windows & 4u) && s.windows ? 0x2020u : 0x20u, ~0u); }
    H->late = H->changes;
    /* Sprites on: a game may switch on just them in this word meanwhile, one bit more, and as it is on already there is nothing to see of that: ours would go
     * off again and the game's with it, for good (Nintendo's Wi-Fi settings). So it is on for the pill's rows only. */
    if (mask) {
        /* The shown block's number is of no use now: a game that writes the whole word writes this too, and then all of it is its own. But one that only
         * changes the mode takes that number along, and ours stay in the rest: those leave how bitmap sprites are numbered as it is. */
        /* (A dark screen that shows a block's dots, or none, as the block is not one to be shown (Ring of Fates, while its names go by): its layers instead, in the pill's
         * rows. A game that goes over to them there writes the block's number with it, 0, for Nintendo's library writes the two as one: ours is another, and tells.) */
        if (shows == 2u) want(H, AT32(io), 0xF0000u, 0x10000u | (b == 1u ? 0x80000u : 0x40000u));
        else if (!e && !((cap >> 31) && (cap >> 29 & 3u))) want(H, AT32(io), 0xC0000u, ~d);
        if (!e && !s.bitmaps && H->spot.kind == TILES) want(H, AT32(io), 0x400000u, ~d);
        want(H, AT32(io), 0x300010u & mask, bits); want(H, AT32(io), 0x400060u & mask, bits);
        want(H, AT32(io), 0x1F00u & mask, bits); want(H, AT32(io), 0xE000u & mask, bits);
    }
    /* A game may look at its brightness, and go on from white or from black by it (Rune Factory 3): so it has its own but while the pill's rows are drawn.
     * And whether a game has switched its screen on meanwhile there is no telling: until those rows it is as white or as dark as the game has it. */
    if (calm) {
        H->dim = 0;
        poke(AT16(io + 0x54u), most);                                          /* (nobody can read it: it stays, as good as any while the game has no effects) */
        want(H, AT16(io + 0x50u), 0xFFu, (s.plain ? 0x3Fu : 0x2Fu) | (way == 1u ? 0x80u : 0xC0u));
        dimmed = 0x10u;                                                        /* no fade: the number without a kind counts for nothing, and is told from a 0 of the game's */
    }
    if (rows) want(H, AT16(io + 0x6Cu), 0xFFFFu, dimmed);
    if (brief) { H->opens = (uint8_t)(H->changes - H->late); H->changes = H->late; }
    H->alone = own;
    if (own) {
        const unsigned n = H->spot.pieces;
        for (unsigned i = 0; i < 128u; ++i) H->from[i] = i < n ? (uint8_t)(SELF + i) : HIDDEN;
        H->first = 0; H->last = 128;
    } else spread(H, &s, (unsigned)H->spot.pieces << H->twin);
    return NO_COUNT;
}

/* ---- in and out ---- */
SMALL static uint32_t peek(uint32_t at) { const uint32_t a = at & 0x0FFFFFFFu; return at >> 30 ? REG32(a) : at >> 29 ? REG16(a) : REG8(a); }
SMALL static void poke(uint32_t at, uint32_t v)
{
    const uint32_t a = at & 0x0FFFFFFFu;
#ifndef HUD_HOST
    const bool watched = hsvWatchState.on && (a & ~0xFFFu) == ENGINE(1);       /* (what we write there is not the game's: past the notes, sv_watch.h) */
    if (watched) hsvWatchRegion(hsvWatchState.region, 0);
#endif
    if (at >> 30) REG32(a) = v; else if (at >> 29) REG16(a) = (uint16_t)v; else REG8(a) = (uint8_t)v;
#ifndef HUD_HOST
    if (watched) hsvWatchRegion(hsvWatchState.region, hsvWatchState.word);
#endif
}
SMALL static void make(HudState *H, unsigned from, unsigned to)
{
    for (Change *c = H->change + from, *z = H->change + to; c < z; ++c) {
        const uint32_t now = peek(c->at);
        c->was = now & c->mask;
        if (c->mask && c->was != c->ours) poke(c->at, (now & ~c->mask) | c->ours);
    }
}
SMALL static void unmake(HudState *H, unsigned from, unsigned to)              /* the last first */
{
    bool whole = false;                                                        /* the game has written the display word anew, all of it */
    for (Change *c = H->change + from, *z = H->change + to; c < z; ++c) {
        const bool stands = !((peek(c->at) ^ c->ours) & c->mask);
        if ((c->mask & ~0x30000u) == 0xC0000u && ((peek(c->at) ^ c->ours) & 0xC0000u)) whole = true;
        if ((c->mask & 0x40400000u) == 0x400000u && stands && c->was != c->ours) whole = false;
    }
    for (Change *c = H->change + to; c-- > H->change + from;) {
        const uint32_t now = peek(c->at);
        if (c->was == c->ours) continue;
        const uint32_t to = now ^ c->ours, extra = c->ours & ~c->was & 0xE00u;
        if (whole && c->at == AT32(ENGINE(0))) { TELL(to & c->mask ? H->kept++ : 0u); continue; }
        if (c->at >> 29 & 1u) {                                                /* a window's word is two halves */
            uint32_t m = c->mask;
            if (to & m & 0xFFu) m &= 0xFF00u;
            if (to & m & 0xFF00u) m &= 0xFFu;
            TELL(m != c->mask ? H->kept++ : 0u);
            if (m) poke(c->at, (now & ~m) | (c->was & m));
            continue;
        }
        if (to & c->mask) {
            TELL(H->kept++);
            if (c->mask == 0x1F00u && extra && !(to & extra) && (now & 0x1F00u) != 0x1F00u)      /* a layer more or less than there were: it has been told off with ours */
                poke(c->at, (now & ~c->mask) | ((c->was | (now & ~c->ours)) & ~(c->ours & ~now) & c->mask));
            if (c->mask == 0xF0000u) poke(c->at, (now & ~0xC0000u) | (c->was & 0xC0000u));      /* switched off meanwhile, no more than that */
            continue;
        }
        poke(c->at, (now & ~c->mask) | c->was);
    }
}

/* A fade that goes over from the brightness to the effects (look: calm), or from a block's dots to layers, and back: between two rows, in one of them there would be
 * dots with both. */
SMALL static void between(const HudState *H, unsigned last)
{
    if (H->change[last - 1u].ours != 0x10u && H->change[H->late].mask != 0xF0000u) return;
#ifndef HUD_HOST
    while (REG16(R_STAT) & 2u) ;
    while (!(REG16(R_STAT) & 2u)) ;
#endif
}

#define OFF(w) (((w) & ~0x300u) | 0x200u)                                      /* a sprite of the game's that is not to be seen (HIDDEN) */
/* A place of the sprite list as we have it (but for those) */
SMALL static void entry(const HudState *H, unsigned i, uint32_t *a, uint32_t *b)
{
    const uint32_t f = H->from[i];
    if (f < SELF) { *a = H->was[2u * f]; *b = H->was[2u * f + 1u] & 0xFFFFu; return; }
    const unsigned n = f - SELF, twin = n >= H->spot.pieces, p = twin ? n - H->spot.pieces : n, k = PIECE(&H->spot) + p;
    *a = kPiece[k].size | ((uint32_t)(H->y + kPiece[k].y) & 0xFFu) | ((uint32_t)(H->x + kPiece[k].x) & 0x1FFu) << 16 | (twin ? 0x800u : H->spot.kind == BITMAP ? 0xC00u : 0u);
    *b = H->spot.where[p] >> (5u + H->shift) | (H->spot.kind == BITMAP ? 15u : (uint32_t)H->palette) << 12;
}
/* From the last on, so that at every moment each sprite of the game's is there at least once, and none behind one it was in front of. */
SMALL static void listIn(const HudState *H, bool seen)                               /* seen: rows of the picture are on their way: no entry is ever half the one and half the other */
{
    volatile uint32_t *const list = (volatile uint32_t *)HW(SPRITES(H->spot.engine));
    for (unsigned i = H->last; i-- > H->first;) {
        volatile uint32_t *const o = list + 2u * i;
        if (H->from[i] == HIDDEN) { const uint32_t w = H->was[2u * i]; if ((w & 0x300u) != 0x200u) *(volatile uint16_t *)o = (uint16_t)OFF(w); continue; }
        uint32_t a, b; entry(H, i, &a, &b);
        if (seen) *(volatile uint16_t *)o = 0x200u;
        *(volatile uint16_t *)(o + 1) = (uint16_t)b; *o = a;
    }
}
/* A game sends its whole list, or a few entries. If ours are gone it was the list, from the start on: up to the last place that differs it is the game's
 * as it stands, also where it is by chance what we had there. */
SMALL static void listOut(HudState *H)
{
    volatile uint32_t *const list = (volatile uint32_t *)HW(SPRITES(H->spot.engine));
    uint32_t other[4]; other[0] = other[1] = other[2] = other[3] = 0; unsigned cut = 0; bool gone = false;
    for (unsigned i = H->first; i < H->last; ++i) {
        const volatile uint32_t *const o = list + 2u * i;
        if (H->from[i] == HIDDEN) { if (*o == OFF(H->was[2u * i])) continue; }
        else {
            uint32_t a, b; entry(H, i, &a, &b);
            if (*o == a && (o[1] & 0xFFFFu) == b) continue;
            if (H->from[i] >= SELF) gone = true;
        }
        other[i >> 5] |= 1u << (i & 31u); cut = i + 1u;
    }
    TELL(cut ? H->kept++ : 0u);
    for (unsigned i = gone ? cut : H->first; i < H->last; ++i) if (!(other[i >> 5] >> (i & 31u) & 1u)) {
        volatile uint32_t *const o = list + 2u * i;
        const uint32_t w = H->was[2u * i];
        if (H->from[i] == HIDDEN) { if ((w & 0x300u) != 0x200u) *(volatile uint16_t *)o = (uint16_t)w; continue; }
        *(volatile uint16_t *)(o + 1) = (uint16_t)H->was[2u * i + 1u]; *o = w;
    }
}

enum { IN, AGAIN, OUT, LOOK, FULL };
/* The pill's dots: into the picture's memory (IN; AGAIN when they look different), back out, or only looked at: here and there (LOOK) or each one (FULL,
 * before AGAIN: a word that the game has written there meanwhile would be lost). False: somebody else has written there. to: where the piece lies. */
SMALL_ARM static bool tiles(const HudState *H, volatile uint32_t *to, uint32_t *was, unsigned how)
{
    static const uint32_t none[8];
    const unsigned step = H->held.flat ? 0u : 224u;
    const uint32_t *from = room.tiles.tile;
    bool good = true;
    for (unsigned n = 8; n--; from += 24, to += step) {
        bool mine = true;
        for (unsigned c = 0; c < 4u; ++c, to += 8, was += 8) {
            const uint32_t *is = c < 3u ? from + c * 8u : none;                /* (the pill is 24 dots wide) */
            if (how == LOOK) { if ((to[1] ^ is[1]) | (to[6] ^ is[6])) return false; continue; }
            if (how == FULL) { if (differ8(to, is)) return false; continue; }
            if (how == IN) copyWords(was, to, 8);
            if (how != OUT) { copyWords(to, is, 8); continue; }
            if (c == 3u && !mine) continue;                                    /* an empty tile goes with the one before it: it may be the game's own empty one */
            mine = !differ8(to, is);
            if (mine) { copyWords(to, was, 8); continue; }
            good = false;                                                      /* it is the game's now, all of it; but if it has written a few words only, the others are still ours */
            unsigned n = 0;
            for (unsigned i = 0; i < 8u; ++i) n += to[i] == is[i];
            mine = n > 4u;
            for (unsigned i = 0; i < 8u && mine; ++i) if (to[i] == is[i]) to[i] = was[i];
        }
    }
    return good;
}
static inline uint32_t full(uint32_t dot) { return (dot & 0x8000u ? 0xFFFFu : 0u) | (dot & 0x80000000u ? 0xFFFF0000u : 0u); }      /* where the pill has a dot */
static inline void copyDots(volatile uint32_t *to, const volatile uint32_t *from, unsigned n)      /* 4, 8 or 12 words. In fours: one by one each of them takes picture memory five times as long */
{
#ifdef __arm__
    do __asm__ volatile ("ldmia %1!, {r4-r7}\n\tstmia %0!, {r4-r7}" : "+r"(to), "+r"(from) : : "r4", "r5", "r6", "r7", "memory"); while (n -= 4u);
#else
    while (n--) *to++ = *from++;
#endif
}
SMALL static bool dots(HudState *H, unsigned k, uint32_t at, uint32_t *was, unsigned how)
{
    const bool paint = H->held.kind == PAINTED;
    const unsigned odd = paint ? H->x & 1u : 0u, first = kPiece[k].x >> 1, n = paint ? 12u : kPiece[k].wide * 4u, step = paint ? 128u : n;
    const unsigned begin = paint && H->x < 0 ? (unsigned)(1 - H->x) >> 1 : 0u;      /* what is left of the screen's edge stays out */
    volatile uint32_t *to = (volatile uint32_t *)HW(paint ? at + 512u * (uint32_t)H->y + 2u * (uint32_t)(H->x - (int)odd) : at);
    uint32_t is[12], mask[12], now[12], last = ~0u;
    const uint8_t *line = H->line + kPiece[k].y;
    bool good = true;
    for (unsigned r = kPiece[k].high * 8u; r--; ++line, to += step, was += n) {
        if (how == LOOK && (r & 7u)) continue;
        if (*line != last) {                                                   /* most rows are like the one before */
            const uint32_t *w = haRow[last = *line] + (first >> 2);
            uint32_t v = 0, before = 0;
            for (unsigned i = 0; i < n; ++i, v >>= 8) {
                if (!(i & 3u)) { v = *w++; if (odd) { const uint32_t u = v; v = v << 4 | before; before = u >> 28; } }      /* (the first dot and the last are never the pill's) */
                const uint32_t c = H->colour[v & 15u] | (uint32_t)H->colour[v >> 4 & 15u] << 16, m = !paint ? ~0u : i < begin ? 0u : full(c);
                mask[i] = m; is[i] = c & m;
            }
        }
        if (how == AGAIN && !paint) { copyDots(to, is, n); continue; }
        uint32_t *const have = how == IN ? was : now;
        copyDots(have, to, n);
        if (how >= OUT) {
            uint32_t bad = 0;
            for (unsigned i = 0; i < n; ++i) {
                const uint32_t w = now[i], m = mask[i];
                if ((w ^ is[i]) & m) bad = 1u;                                 /* it is the game's now */
                else now[i] = (w & ~m) | (was[i] & m);
            }
            if (bad) good = false;
            if (how >= LOOK) { if (bad) return false; continue; }
        } else for (unsigned i = 0; i < n; ++i) now[i] = (have[i] & ~mask[i]) | is[i];
        copyDots(to, now, n);
    }
    return good;
}
SMALL static bool pieces(HudState *H, unsigned how)
{
    const Spot *o = &H->held;
    bool good = true;
    uint32_t *was = room.was;
    for (unsigned p = 0; p < o->pieces; ++p) {
        const unsigned k = PIECE(o) + p; const uint32_t bank = BANK(o->block[p]), cnt = REG8(bank);
        uint32_t at = o->kind == PAINTED ? o->where[p] : MEMORY(o->engine) + o->where[p];
        const bool moved = cnt != o->blockWas[p];                              /* the game has given the block to something else meanwhile */
        bool its;
        if (moved && how >= LOOK) return false;
        if (moved) {
            if ((o->block[p] | 1u) == 3u && (cnt & 0x87u) == 0x82u) return false;      /* to the other processor: it stays as it is */
            REG8(bank) = 0x80; at = direct(o, p);                              /* for this moment to us */
        }
        its = o->kind == TILES ? tiles(H, (volatile uint32_t *)HW(at), was, how) : dots(H, k, at, was, how);
        if (moved) REG8(bank) = (uint8_t)cnt;
        if (!its) {
            good = false;
            if (how == OUT && o->kind != PAINTED && !moved && H->avoids < 4u) H->avoid[H->avoids++] = (uint8_t)(o->where[p] >> 10);
        }
        was += kPiece[k].wide * kPiece[k].high * 32u;
    }
    return good;
}
/* The dots stay where they are while the game shows nothing with that memory: to put them in and out for each picture would take it twice the time. Out of
 * a block that was only lent and out of a picture they go at once. Before the game shows that memory again, or anybody asks for the game's own state,
 * what was there comes back (look, finish). */
SMALL static void release(HudState *H)
{
    if (!H->holds) return;
    H->holds = 0;
    if (!pieces(H, OUT)) TELL(H->kept++);
}
SMALL static bool same(const HudState *H)                                      /* do they lie where they are to be? */
{
    const Spot *a = &H->spot, *b = &H->held;
    if (H->lent || a->kind != b->kind || a->engine != b->engine || a->flat != b->flat || a->pieces != b->pieces) return false;
    for (unsigned p = 0; p < a->pieces; ++p) if (a->where[p] != b->where[p] || a->block[p] != b->block[p] || a->blockWas[p] != b->blockWas[p]) return false;
    return true;
}
SMALL static void fresh(HudState *H)                                           /* its dots into the memory, as it is to look now */
{
    const bool as = H->spot.kind == TILES;
    if (as && (!H->holds || (H->changed & 2u))) for (unsigned y = 0; y < HA_ROWS; ++y) {
        uint32_t *t = room.tiles.tile + (y >> 3) * 24u + (y & 7u);
        const uint32_t *w = haRow[H->line[y]];
        t[0] = w[0]; t[8] = w[1]; t[16] = w[2];
    }
    if (!H->holds) { H->held = H->spot; H->holds = 1; pieces(H, IN); }
    else if (H->changed & (as ? 2u : 3u)) pieces(H, AGAIN);
    H->changed = 0;
}
SMALL static void putIn(HudState *H, bool seen)
{
    volatile uint16_t *pal = (volatile uint16_t *)HW(PALETTE(H->spot.engine)) + H->palette * 16u;
    const bool as = H->spot.kind == TILES;
    if (H->record) REG32(R_CAPCNT) = (REG32(R_CAPCNT) & 0x7FFFFFFFu) | (uint32_t)H->record << 31;
    make(H, 0, H->lent);
    fresh(H);
    if (as) for (unsigned i = 1; i <= COLOURS; ++i) { room.tiles.colour[i] = pal[i]; pal[i] = room.tiles.ours[i] = H->colour[i]; }
    make(H, H->lent, H->late);
    listIn(H, seen);
    make(H, H->late, H->changes);
    H->in = 1; TELL(H->shown++); TELL(H->kinds[H->spot.kind]++);
}
/* Is all of it there as it was put in (but for the dots)? mend: where the game has written what was there before, ours goes in once more. */
SMALL static bool asPut(HudState *H, bool mend)
{
    volatile uint32_t *const list = (volatile uint32_t *)HW(SPRITES(H->spot.engine));
    volatile uint16_t *pal = (volatile uint16_t *)HW(PALETTE(H->spot.engine)) + H->palette * 16u;
    unsigned bad = 0, gone = 0;
    for (const Change *c = H->change, *z = c + H->changes; c < z; ++c) {
        const uint32_t now = peek(c->at);
        if (!((now ^ c->ours) & c->mask)) continue;
        ++gone;
        if (((now ^ c->was) & c->mask) || c < H->change + H->lent) ++bad; else if (mend)      /* (a lent block the game has taken back: it is filling it) */
            poke(c->at, (now & ~c->mask) | c->ours);
    }
    if (H->spot.kind == TILES) for (unsigned i = 1; i <= COLOURS; ++i) {
        if (pal[i] == room.tiles.ours[i]) continue;
        ++gone;
        if (pal[i] != room.tiles.colour[i]) ++bad; else if (mend) pal[i] = room.tiles.ours[i];
    }
    bool lost = false;
    for (unsigned i = H->first; i < H->last; ++i) {                            /* the pill's own places: if they stand, nobody has written the list */
        uint32_t a, b;
        if ((uint8_t)(H->from[i] - SELF) >= 8u) continue;
        entry(H, i, &a, &b);
        if (list[2u * i] != a || (list[2u * i + 1u] & 0xFFFFu) != b) { lost = true; break; }
    }
    if (lost && mend) {
        if (H->alone) { listOut(H); copyWords(H->was, list, 256u); }           /* its sprites are not shown: a new list is as good as the old one, and so is a part of one */
        else for (unsigned i = H->first; i < H->last; ++i) {
            uint32_t a, b; entry(H, i, &a, &b);
            const uint32_t *w = H->was + 2u * i, x = list[2u * i], y = list[2u * i + 1u] & 0xFFFFu;
            if ((x != a || y != b) && (x != w[0] || y != (w[1] & 0xFFFFu))) ++bad;
        }
    }
    if (lost && mend && !bad) listIn(H, true);
    /* A film: drawn over it, or another block is shown from here on. (Not while the picture is recorded into it, row by row.) */
    if (H->spot.kind == PAINTED && !(REG32(R_CAPCNT) >> 31) && ((REG32(ENGINE(0)) >> 16 & 15u) != (2u | (uint32_t)H->spot.block[0] << 2) || !pieces(H, LOOK))) gone = bad = 1;
    if (gone | lost) { H->must = 2; H->hurt = (uint8_t)REG16(R_VCOUNT); }
    return mend ? !bad : !(gone | lost);
}
/* rows: the picture is still being drawn, only the pill's rows are through. Then a list that was moved stays until the blank: while rows are drawn some
 * sprite might be missed. All else goes at once, and the game finds its blank as long as ever: there are games that wait for one single line of it
 * (MegaMan Zero Collection, 193) and would stand still for as long as we keep them past that. */
SMALL static void takeOut(HudState *H, bool rows)
{
    volatile uint16_t *pal = (volatile uint16_t *)HW(PALETTE(H->spot.engine)) + H->palette * 16u;
    const bool list = H->in == 2u;
    H->in = 0;
    if (!list) {
        if (!H->must) asPut(H, false);
        if (H->opens & MADE) between(H, H->changes);
        unmake(H, H->lent, H->changes);
        H->opens = 0;
        if (rows && !H->alone) for (unsigned i = H->first; i < H->last; ++i) if (H->from[i] < SELF) { H->in = 2; break; }
        if (H->lent || H->spot.kind == PAINTED) release(H);
        if (H->lent && ((peek(H->change[0].at) ^ H->change[0].ours) & H->change[0].mask)) H->open = 0;      /* (the game has opened it anew) */
        unmake(H, 0, H->lent);                                                 /* before the list: there may be sprites on it that nobody has seen, for want of memory */
        if (H->spot.kind == TILES) for (unsigned i = 1; i <= COLOURS; ++i) if (pal[i] == room.tiles.ours[i]) pal[i] = room.tiles.colour[i];
    }
    if (!H->in) listOut(H);
}
/* What the game has in this register, of which v has been read: the watch over the second engine's words (sv_watch.c differs) took ours for a store that it
 * had not seen, and forgot all it knew. Then the game had no photo, and could not wait when another one was started. */
uint32_t hudGame(uint32_t at, uint32_t v);
SMALL uint32_t hudGame(uint32_t at, uint32_t v)
{
    if (hud.in) for (const Change *c = hud.change, *z = c + hud.changes; c < z; ++c) if (c->at == AT16(at) && !((v ^ c->ours) & c->mask)) v = (v & ~c->mask) | c->was;
    return v;
}
/* ---- an interrupt of our own ---- */
#define STAT_MASK 0xFFA0u
#define TIMER_RUNS 0xC1u                                                       /* on, interrupt, a count is 64 cycles */
#define TCNT(n) (R_TIMER + 2u + 4u * (n))
SMALL static bool timerOurs(const HudState *H) { return H->timer && REG16(TCNT(H->timer - 1u)) == TIMER_RUNS; }
SMALL static void timerStop(HudState *H)
{
    if (timerOurs(H)) {
        const uint32_t bit = IRQ_TIMER << (H->timer - 1u);
        REG16(TCNT(H->timer - 1u)) = 0; REG32(R_IE) &= ~bit; REG32(R_IF) = bit;
    }
    H->timer = 0;
}
/* The match interrupt while the game does not use it. If it does, or has set it anew under us: a timer that stands still with its interrupt off, once a
 * picture (all that stays of it is its start value, which a game sets before it starts one). */
SMALL static bool match(HudState *H, uint32_t line)
{
    const uint32_t s = REG16(R_STAT), its = line << 8 | 0x20u;                 /* line is under 256 */
    const bool mine = H->match && (s & STAT_MASK) == H->match;
    if (!mine && (s & 0x20u) && (REG32(R_IE) & IRQ_VCOUNT)) { H->match = 0; return false; }
    if (!mine) {                                                               /* the game's own; or it has only switched ours off: then the line is still to be put back */
        const bool off = H->match && ((s ^ H->match) & STAT_MASK) == 0x20u;
        H->stat = off ? (uint16_t)(H->stat & ~0x20u) : (uint16_t)(s & STAT_MASK);
        if (!H->match) H->had = (REG32(R_IE) & IRQ_VCOUNT) != 0;
    }
    if (!mine || H->match != its) { REG16(R_STAT) = (uint16_t)((s & 0x18u) | its); REG32(R_IF) = IRQ_VCOUNT; }      /* (it may have come while we were at it) */
    H->match = (uint16_t)its;
    if (!(REG32(R_IE) & IRQ_VCOUNT)) { REG32(R_IF) = IRQ_VCOUNT; REG32(R_IE) |= IRQ_VCOUNT; }
    return true;
}
SMALL static bool timer(HudState *H, uint32_t line, uint32_t at)
{
    if (timerOurs(H)) { if (H->target == line) return true; timerStop(H); }
    H->timer = 0;
    for (unsigned n = 4; n--;) if (!(REG16(TCNT(n)) & 0x80u) && !(REG32(R_IE) & (IRQ_TIMER << n))) {
        const uint32_t to = FROM_BLANK(line), lines = to > at ? to - at : to + LINES - at;
        REG16(R_TIMER + 4u * n) = (uint16_t)(0u - (lines * 2130u >> 6) - 2u); REG16(TCNT(n)) = TIMER_RUNS;
        REG32(R_IF) = IRQ_TIMER << n; REG32(R_IE) |= IRQ_TIMER << n;
        H->timer = (uint8_t)(n + 1u);
        return true;
    }
    return false;
}
/* May we look once more in the picture? Not where the game counts on interrupts there: ours holds them up. */
SMALL static bool quiet(const HudState *H, uint32_t row)
{
    const uint32_t s = REG16(R_STAT), ie = REG32(R_IE), v = (s >> 8) | (s & 0x80u) << 1;
    if ((s & 0x10u) && (ie & IRQ_HBLANK)) return false;
    return H->match || !(s & 0x20u) || !(ie & IRQ_VCOUNT) || v + 1u < row || v > row + LOOK_TAKES;
}
SMALL static void matchBack(HudState *H)
{
    const uint32_t s = REG16(R_STAT);
    if (H->match && !((s ^ H->match) & STAT_MASK & ~0x20u)) {                  /* ours, or ours switched off by the game */
        if (!H->had) REG32(R_IE) &= ~IRQ_VCOUNT;
        REG16(R_STAT) = (uint16_t)((s & 0x18u) | H->stat);
        REG32(R_IF) = IRQ_VCOUNT;
    }
    H->match = 0;
}
SMALL static void wake(HudState *H, uint32_t at)
{
    const uint32_t line = !H->tried && at < FROM_BLANK(FIRST_LINE) ? FIRST_LINE : !H->did ? H->line250
                        : H->did == 1u && H->in && at < FROM_BLANK(LOOK_ROW) && (H->opens || H->must || quiet(H, LOOK_ROW)) ? LOOK_ROW
                        : H->did == 2u && (H->in ? H->must : H->anew == (ANEW | 1u)) && at < FROM_BLANK(SHUT_ROW - AGAIN_ROWS) ? (at - 71u) + (at - 71u + 16u - H->hurt < 16u ? 2u : AGAIN_ROWS)
                        : H->did < 3u && at < FROM_BLANK(SHUT_ROW) && (H->in || H->why == NO_MEMORY) && (H->opens || quiet(H, SHUT_ROW)) ? SHUT_ROW
                        : REG32(R_IE) & 1u ? H->line250 : 192u;                /* (a game that takes no interrupt in the blank: ours then, too) */
    if ((H->robbed & 3u) && timer(H, line, at)) matchBack(H);
    else if (match(H, line)) timerStop(H);
    else if (!timer(H, line, at)) TELL(H->skipped[NO_MATCH]++);
    H->target = (uint16_t)line;
}

SMALL static void hears(volatile HsvLink *L, uint32_t phase)
{
    hsvDcInvalidateLine(&L->a7);
    if (L->a7.phase == phase) return;
    L->a7.phase = phase;                                                       /* as in finish() */
    hsvDcCleanLine(&L->a7); hsvDcInvalidateLine(&L->a7);
    if (L->a7.seq != L->a9.seq) L->a7.phase = HSV_A7_REQUEST;
}
SMALL static void finish(HudState *H, volatile HsvLink *L, const volatile HsvHud *m)
{
    release(H);
    matchBack(H);
    timerStop(H);
    H->on = 0; TELL(H->ends++);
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


/* hudCore.h's hudPost() for the only events there are here, volume and brightness: its table would bring every other pill's code along, 2 KB */
SMALL static void post(HudCore *h, const HudEvent *e, uint32_t now)
{
    if (hud_diff(now, h->lastTick) <= 0) now = h->lastTick + 1u;
    if (hud_diff(now, h->lastPost) < 0) now = h->lastPost;
    h->lastPost = now;
    hud_advance(h, now);
    hud_level_event(h, e, now);
}
/* The pill as it is to be in that picture. False: it has come to its end. */
SMALL static bool next(HudState *H, const volatile HsvHud *m, uint32_t frame)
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
    H->pose = lane->pose > 0;
    if (!H->pose) return lane->key && f->active;
    H->x = (int16_t)(lane->x + lane->dx - 1); H->y = (int16_t)(lane->y + lane->dy - 1);      /* the body begins 1 dot in and 1 down */
    CLOCK(P_DRAW, draw(H, lane));
    return true;
}

/* A press that no picture can show yet: the screen is switched off, or a picture out of main memory is sent to it. The pill does not begin then: it does
 * in the first picture that takes it, with the levels of that moment, and slides in as always. True: none came in HELD_MOST, and it is over. */
SMALL static bool holdEnds(HudState *H, volatile HsvLink *L, const volatile HsvHud *m)
{
    const uint8_t now = (uint8_t)(m->pictures >> 1), press = (uint8_t)m->seq;
    if (H->heard != press) { H->heard = press; H->since = now; }
    H->seen = m->seq - 1u;
    if ((uint8_t)(now - H->since) <= HELD_MOST) return false;
    H->seen = m->seq; finish(H, L, m);
    return true;
}

SMALL static void leave(HudState *H, bool rows) { if (H->in) { if (H->opens & ~MADE) H->slips = 1; CLOCK(P_OUT, takeOut(H, rows)); } }

#if HOME_HOP
extern void hsvWatchPress(void);
#endif
/* Home may be next: whoever notes for it what the game writes gets ready. The power button's word for that (hsvHud7) comes only while no pill is up: under one
 * a paused game had no photo, and could not wait when another one was started. So there we look for ourselves: ce7 counts down from 60 from the moment the
 * button goes down (a press of volume: from 3). Once, and not before: it costs a line of the game's picture that very moment (Castlevania's sky). */
SMALL static void minds(void)
{
#ifdef __arm__                                                                  /* (the desk test has neither) */
    ((const HsvLines *)((const volatile HsvImageHeader *)HSV_BASE)->lines)->rows();
#if HOME_HOP
    hsvWatchPress();                                                            /* (sv_watch.c) */
#endif
#endif
}

/* A game that has come from the card (HsvHud.rise): dark for its first pictures, in which it builds its 3D scene anew, then up in a few steps. What the
 * game writes to a brightness word meanwhile is where that one goes. True: it is over. */
#define RISE_DARK  4u
#define RISE_STEPS 6u
SMALL static uint32_t riseWord(uint32_t to, uint32_t n)                              /* in its nth picture; from its own white: at the end */
{
    uint32_t most = to >> 14 ? to & 31u : 0;
    if (most > 16u) most = 16u;
    if (n <= RISE_DARK || (to >> 14 == 1u && most)) most = 16u;
    return 0x8000u | (n <= RISE_DARK ? 16u : most + ((16u - most) * (RISE_DARK + RISE_STEPS - n) * 43u >> 8));      /* (/ RISE_STEPS, without the library's division) */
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

/* Once a picture, at PUT_LINE or as soon after it as the game lets us. False: the pill is over. */
SMALL static bool picture(HudState *H, volatile HsvLink *L, const volatile HsvHud *m, uint32_t at)
{
    const uint32_t cap = REG32(R_CAPCNT), wide = REG16(R_POWCNT) & 0x8000u, show = REG32(ENGINE(0)) >> 16 & 3u, block = (cap >> 16 & 3u) + 1u;
    const bool on = (cap >> 31) || H->record == 1u, taken = wide && show == 1u && on && (cap >> 29 & 3u) != 1u && !(cap & 0x01000000u), steady = H->recorded < STEADY;
    const bool still = H->recordedIn && !wide;                                 /* the other engine shows what was recorded, the pill too: it stays where it was, or it would be there twice */
    H->recordedIn = taken && steady;                                           /* a game that takes a single photo of its picture keeps it: not with the pill in it */
    if (H->holds && !pieces(H, H->ready ? LOOK : FULL)) release(H);
    opened(H);
    if (H->open < 255u) H->open++;
    unsigned no; CLOCK(P_LOOK, no = look(H)); H->why = (uint8_t)no;
    H->recorded = on && wide ? 0 : H->recorded < 255u ? (uint8_t)(H->recorded + 1u) : 255u;
    if (on) H->has = wide ? (uint8_t)block : H->has == block ? 0 : H->has;
    if (H->spot.kind == PAINTED || H->record == 2u) H->recordedIn = 0;
    if (H->holds && (no != NO_COUNT || !same(H))) release(H);                  /* (before it looks different: what is still ours is told by how it looks) */
    if (!H->born && on && !H->has && ++H->tried < 4u) return true;             /* it begins when it is known what is recorded where */
    if (!H->born && no != NO_COUNT) { TELL(H->skipped[no]++); H->recordedIn = 0; return !holdEnds(H, L, m); }
    if (!still) {
        const bool more = H->ready ? H->ready == 1u : next(H, m, H->frame);
        if (H->ready) { H->x = H->nextX; H->y = H->nextY; H->ready = 0; }
        if (!more) { finish(H, L, m); return false; }
    }
    if (!H->pose) return true;
    if (no != NO_COUNT) { TELL(still ? H->shown++ : H->skipped[no]++); H->recordedIn = 0; return true; }
    CLOCK(P_IN, putIn(H, at > 71u - 1u));
    if (at > FROM_BLANK(H->line250) + 2u && !H->must) H->must = 1;             /* late: the game had its interrupts closed, and may be about to write now */
    return true;
}

/* The pill's rows are through: what the coming picture needs that can be done now is done now. In the blank there is little time, and what the game does
 * there must not wait. */
SMALL static void ahead(HudState *H, const volatile HsvHud *m)
{
    if (H->ready || H->recordedIn || (REG32(R_CAPCNT) >> 31) || (H->lent && H->spot.kind == BITMAP)) return;      /* (that one is told from the game's by how it looks) */
    if (!H->born && (look(H) != NO_COUNT || H->lent || H->spot.kind == PAINTED)) return;
    if (H->holds && (H->held.kind == PAINTED || !pieces(H, FULL))) release(H);
    const bool first = !H->born;
    const int16_t x = H->x, y = H->y;                                          /* (it stands in the list as it is until the blank) */
    H->ready = next(H, m, H->frame + 1u) ? 1 : 2;
    H->nextX = H->x; H->nextY = H->y; H->x = x; H->y = y;
    if (first ? H->ready == 1u : H->holds && !H->lent) fresh(H);
}

/* A film. While a game unpacks its next picture it may let no interrupt in, from before the blank until our rows are long through, and shows the one before it
 * a second time meanwhile: in every second picture there was no pill (Harvest Moon DS, The Tale of Two Towns). When one of those is due, the pill goes in for it as
 * soon as the rows of this one are drawn, into the same dots. The next time we are let in it comes out, as at each new picture. */
SMALL static void film(HudState *H)
{
    const uint32_t d = REG32(ENGINE(0)), b = d >> 18 & 3u;
    if (H->spot.kind != PAINTED || H->record || H->in || H->ready != 1u || (d >> 16 & 3u) != 2u || (uint8_t)(H->frame + 1u - H->deaf) != H->every || (REG8(R_BANKS + b) & 0x87u) != 0x80u) return;
    H->x = H->nextX; H->y = H->nextY;
    painted(H, b);
    putIn(H, true);
}

SMALL static void step(void)
{
    HudState *H = &hud;
    volatile HsvLink *L = (volatile HsvLink *)HW(HSV_LINK_BASE);
    volatile HsvHud *m = (volatile HsvHud *)HW(HSV_LINK_BASE + HSV_HUD_OFFSET);
    const uint32_t v = REG16(R_VCOUNT), flags = REG32(R_IF);
    uint32_t at = FROM_BLANK(v);
    hsvDcInvalidateLine(&L->a7);
    const bool home = L->a7.seq != L->a9.seq;                                  /* Home is asked for: it goes first */
    hsvDcInvalidateLine(m);
    if (m->rise) {
        if (!rise(H, m, home || m->seq != H->seen)) return;
        hsvDcInvalidateLine(m);
        if (!home && m->seq == H->seen) { finish(H, L, m); return; }
    }
    if (!H->on) {
        if (L->a7.phase == (HSV_A7_HUD | 1u)) {                                /* the power button went down (hsvHud7): Home may be next */
            minds();
            finish(H, L, m); return;
        }
        hsvDcInvalidateLine(m);
        if (home || m->seq == H->seen) return;
        for (uint8_t *p = &H->on; p < &H->line250; ++p) *p = 0;
        H->magic = 0x47445548u; H->on = 1; H->line250 = PUT_LINE; H->robbed &= 2u;
        H->recorded = 255; H->frame = H->put = 1001; H->count = m->pictures; H->heard = (uint8_t)H->seen;
        if (at > FROM_BLANK(PUT_LINE)) H->did = 1;                             /* for the next picture */
    } else {
        if ((flags & IRQ_VCOUNT) && H->match && (REG16(R_STAT) & STAT_MASK) == H->match) REG32(R_IF) = IRQ_VCOUNT;      /* ours: the game never sees it */
        if (H->timer && (flags & (IRQ_TIMER << (H->timer - 1u))) && timerOurs(H)) timerStop(H);
        if (at < H->at || (m->pictures != H->count && (at == H->at || (H->did && at >= FROM_BLANK(PUT_LINE))))) {      /* a new picture: its blank has begun, or has gone by unheard; or we have been called at nothing but the blank (a game that switches our interrupt off there each time) */
            const uint32_t n = m->pictures - H->count;
            /* (Let in again only while the picture is drawn, with the last one's pill still there: it stays for this one too, or its lower end was gone from the
             * row on where that happened. It is looked at and taken out like any other.) */
            if (at <= PUT_LAST || at >= FROM_BLANK(SHUT_ROW) || H->record) leave(H, false);
            if (!H->did) { TELL(H->skipped[NO_LATE]++); H->robbed |= H->match && ((REG16(R_STAT) ^ H->match) & STAT_MASK) == 0x20u ? 3u : 1u; }
            hsvDcInvalidateLine(&L->a7p.powerCooldown);
            if ((home || L->a7p.powerCooldown > 3u) && !(H->robbed & 8u)) { H->robbed |= 8u; minds(); }
            H->did = H->anew = 0; H->count = m->pictures; H->frame += n - 1u < 8u ? n : 1u;
            if (H->frame - H->put > UNSEEN) { H->seen = m->seq; finish(H, L, m); return; }
        }
    }
    H->at = (uint16_t)at;
    if (home) {
        if (H->in && v < 192u) {                                               /* it is taken in the blank (homeGuestIpcPre9), if there is one with an interrupt in it: until then the pill stays */
            hsvDcInvalidateLine(&L->a7x);
            if (L->a7x.waitFrames < 7u) return;
        }
        leave(H, false);
        if (!H->born) H->seen = m->seq;                                        /* (what still waits is old when Home has been) */
        finish(H, L, m); return;
    }
    if (!H->tried && at + 1u >= FROM_BLANK(FIRST_LINE)) {
        H->tried = 1;
        if (at < FROM_BLANK(PUT_LINE) || quiet(H, v)) { CLOCK(P_TICK, ahead(H, m)); at = FROM_BLANK(REG16(R_VCOUNT)); }
    }
    if (!H->did && at + 1u >= FROM_BLANK(H->line250)) {
        H->did = 1; H->put = H->frame; H->count = m->pictures;
        if (at > PUT_LAST) { TELL(H->skipped[NO_LATE]++); H->every = (uint8_t)(H->frame - H->deaf); H->deaf = (uint8_t)H->frame; }
        else if (!picture(H, L, m, at)) return;
    } else if ((H->did == 1u || (H->did == 2u && (H->must || H->anew == (ANEW | 1u)))) && at + 1u >= FROM_BLANK(LOOK_ROW) && at + 1u < FROM_BLANK(SHUT_ROW)) {
        const bool more = H->did == 2u;
        H->did = 2;
        if (H->in ? more || at <= LOOK_LAST : H->anew & ANEW) {
            bool good; CLOCK(P_LIST, good = H->in && asPut(H, true) && (more || (pieces(H, LOOK) && H->spot.engine == (REG16(R_POWCNT) & 0x8000u ? 0u : 1u))));      /* (the screens may have changed places) */
            if (H->must == 1u) H->must = 0;
            /* Between two scenes a game fills its colours and its memory while the picture is drawn, and at that very row there may be no room at all: then once more ten
             * rows on, which is still above the pill (Race Driver). */
            if (!good && (more && H->spot.kind == PAINTED ? H->in : (H->anew & ~ANEW) < 2u && quiet(H, more ? v : LOOK_ROW))) {
                TELL(H->again++); if (!more) H->line250 = PUT_LATER;
                if (H->in) takeOut(H, false);
                opened(H);
                H->anew = (uint8_t)((H->anew & ~ANEW) + 1u);
                if (H->holds && !pieces(H, LOOK)) release(H);
                const unsigned no = look(H);
                if (H->holds && (no != NO_COUNT || !same(H))) release(H);
                if (no == NO_COUNT) putIn(H, true); else H->anew |= ANEW;
            }
        }
        if (H->in && (H->opens & ~MADE)) { const unsigned to = H->changes + H->opens; between(H, to); make(H, H->changes, to); H->changes = (uint8_t)to; H->opens = MADE; }
    } else if (H->did && H->did < 3u && at + 1u >= FROM_BLANK(SHUT_ROW)) {
        H->did = 3;
        bool it = H->in;
        if (!it && H->why == NO_MEMORY) for (unsigned b = 5; b < 7u && !it; ++b) if (!(H->robbed >> b & 1u) && zeros(b, 4u)) { it = true; H->robbed |= (uint8_t)(1u << b); }
        if (it && at < FROM_BLANK(AHEAD_LAST)) {
            if (H->record != 1u) leave(H, true);                               /* (that one shows another picture for all its rows) */
            CLOCK(P_TICK, ahead(H, m));
            film(H);
        }
    }
    wake(H, FROM_BLANK(REG16(R_VCOUNT)));
}

SMALL void hsvHud(const uint32_t *sp)
{
    (void)sp;
#ifdef HUD_CLOCK
    if (REG16(R_TIMER + 14u) != 0x80u) { if (REG16(R_TIMER + 14u) & 0x80u) return; REG16(R_TIMER + 12u) = 0; REG16(R_TIMER + 14u) = 0x80u; }
    hsvHudClock.magic = 0x4B4C4348u;
#endif
    CLOCK(P_CALL, step());
    /* Until the next time: our own interrupt, and the blank's. If neither can come: any. */
    const HudState *H = &hud;
    if (H->on) hears((volatile HsvLink *)HW(HSV_LINK_BASE), HSV_A7_HUD | (H->match ? IRQ_VCOUNT : H->timer ? IRQ_TIMER << (H->timer - 1u) : ~0u) | 1u);
}

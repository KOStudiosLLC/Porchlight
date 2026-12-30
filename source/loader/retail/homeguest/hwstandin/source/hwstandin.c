/*
 * The hardware session's stand-in (homeGuestAbi.h, ABI 2.5, section 6c;
 * HOME_HW_STANDIN=1). It stands in Home's place for the first console visit
 * of stage 1b, to try the hand-over itself before the real Home is on it:
 * after a Power tap in a DS-mode game it draws with the console's own two
 * engines, waits for A, B or a second Power tap, and gives the game back.
 * It does everything section 6c asks of a hardware guest, so that the visit
 * proves the loader's side of exactly that.
 *
 * Behind the black, first: it measures the game's scroll values of the main
 * engine's layers 1 and 2 (four words nobody can read back). A known pattern
 * on a 512x512 map, one layer at a time, one capture each of the main engine
 * into block C; the pattern's place in the captured picture gives the two
 * values, checked against a third reading. Only when all four are measured
 * does it hand them to the supervisor (HomeGuestHwReport.scroll[],
 * HGA_HW_REPORT_SCROLL_MEASURED) and then write those words, to other values,
 * so that the supervisor's writing back at the return is what makes the game's
 * picture right. When a measurement fails it never writes them and sets no bit.
 *
 * What it shows, the same on both screens (the main engine's picture is blue,
 * the second engine's green):
 *  - a full picture made of twelve 64x64 bitmap sprites, with a white edge all
 *    round, a grid, and one white block a visit in this game (bottom left);
 *  - a comb-shaped bar of four 64x32 bitmap sprites moving one line a frame
 *    (uneven motion shows a lost frame);
 *  - every second one more such bar is stacked on the same lines, up to
 *    eight (small squares, top left, count them). A line under the bars then
 *    asks the engine for 256 x (1 + bars) sprite dots. Where the picture
 *    behind the comb breaks up, that engine's limit a line is passed: the
 *    number of squares at that moment is the answer the emulator cannot give.
 *
 * What it writes. Second engine: ONLY the control word and the brightness
 * word, both readable. Main engine: those two, the control words of layers 1
 * and 2 and the capture word during the measurement (all readable, all 0 again
 * before its picture comes up), and the four measured scroll words. Besides:
 * four mapping words (A and D as the two engines' sprite memory; B and C for
 * the measurement, unmapped again after it), both sprite tables, the main
 * engine's first 129 palette entries and the second engine's backdrop, the
 * display status word's interrupt enable, its lent memory, its report.
 *
 * Its counts are the fourteen counter words of its HomeGuestHwReport, named to
 * the supervisor in boot->report.reserved[0] at once (tools/hwstandin_report.py
 * reads them from the visit record, words 16 to 29). The first holds the last
 * step reached and is written through to memory at every step, so a record
 * taken while it runs says where it stood.
 */
#include <stdbool.h>
#include <stdint.h>
#include "homeGuestAbi.h"
#include "home_marks.h"                 /* which of its sixteen words every hardware guest fills alike */

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

#define R_DISPCNT   0x04000000u
#define R_DISPSTAT  0x04000004u
#define R_VCOUNT    0x04000006u
#define R_BG1CNT    0x0400000Au
#define R_BG2CNT    0x0400000Cu
#define R_CAPTURE   0x04000064u
#define R_BRIGHT    0x0400006Cu
#define R_IE        0x04000210u
#define R_IME       0x04000208u
#define R_MAP_A     0x04000240u
#define R_MAP_B     0x04000241u
#define R_MAP_C     0x04000242u
#define R_MAP_D     0x04000243u
#define R_POWER     0x04000304u
#define SUB         0x00001000u         /* the second engine's words: the same offsets, 0x1000 higher */

#define SPRITES_MAIN ((volatile uint16_t *)0x07000000u)
#define SPRITES_SUB  ((volatile uint16_t *)0x07000400u)
#define DOTS_MAIN    ((volatile uint16_t *)0x06400000u)   /* block A as the main engine's sprite memory */
#define DOTS_SUB     ((volatile uint16_t *)0x06600000u)   /* block D as the second engine's */
#define LAYER_MEM    0x06000000u                          /* block B as the main engine's layer memory (measurement) */
#define CAPTURED     ((volatile uint16_t *)0x06840000u)   /* block C, plain: the captured picture, 128 dots a row */
#define PALETTE_MAIN ((volatile uint16_t *)0x05000000u)
#define PALETTE_SUB  ((volatile uint16_t *)0x05000400u)

/* control word: display on, sprites on, bitmap sprites laid out one after the other in steps of 128 bytes */
#define CONTROL      ((1u << 16) | (1u << 12) | (1u << 6) | (1u << 4))
#define HIDDEN       0x0200u            /* sprite word 0: not drawn */
#define BITMAP       0x0C00u            /* sprite word 0: a bitmap sprite */
#define BLOCK_TILES  64u                /* one 64x64 picture block = 8,192 bytes = 64 steps of 128 */
#define BAR_TILE     (12u * BLOCK_TILES)
#define MAX_BARS     8u
#define BAR_SPRITES  (MAX_BARS * 4u)    /* sprites 0-31 the bars (in front), 32-43 the picture */
#define BAR_TOP      16
#define BAR_BOTTOM   144
#define LINES        263u
/* the measuring layer: 512x512 dots, 256-colour tiles from the block's start, its map 16 KiB in */
#define MAP_AT       (LAYER_MEM + 0x4000u)
#define LAYER_WORD   ((3u << 14) | (8u << 8) | (1u << 7))

enum { STEP_ENTERED = 1, STEP_MEASURED = 2, STEP_SET_UP = 3, STEP_FIRST_LIGHT = 4, STEP_LIT = 5, STEP_KEY = 6, STEP_BLACK = 7,
       STEP_RETURNING = 8 };
enum { RESULT_OK = 0, RESULT_NOT_GRANTED = 1 };
enum { PHASE_SETUP = 0, PHASE_IN = 1, PHASE_LIT = 2, PHASE_OUT = 3, PHASE_BLACK = 4 };
#include "hwstandin_measure.h"         /* the pattern's rule and its reading (tools/hwstandin_measure_test.c runs it on the Mac) */

/* The fourteen counter words the supervisor copies into the visit record (tools/hwstandin_report.py). */
enum { C_STEP, C_MAGIC, C_LEFT, C_FOUND_BRIGHT, C_FOUND_CONTROL, C_FOUND_CONTROL2, C_FOUND_OTHER, C_SETUP, C_LIGHT, C_FRAMES,
       C_BLANK, C_BARS_KEYS, C_MEASURE, C_HIDDEN, C_COUNT };
/* HWSTANDIN_DEAF, for the proof of the supervisor's forced return only (never for a kit):
 *   1: once fully lit it hears no key and no Power tap; the vertical-blank interrupt stays on and the bar
 *      keeps moving. The supervisor's forced return must end the visit.
 *   2: once fully lit it switches the processor's interrupts off and waits for ever: the bar stops. The
 *      forced return cannot reach it; this shows what that case looks like. */
#ifndef HWSTANDIN_DEAF
#define HWSTANDIN_DEAF 0
#endif
#if HWSTANDIN_DEAF == 0
#define MAGIC HGM_MAGIC_STANDIN         /* 'HWST' */
#elif HWSTANDIN_DEAF == 1
#define MAGIC HGM_MAGIC_DEAF1
#elif HWSTANDIN_DEAF == 2
#define MAGIC HGM_MAGIC_DEAF2
#else
#error "HWSTANDIN_DEAF is 0, 1 or 2"
#endif

/* HWSTANDIN_SLEEP=1 (its own file, hwstandin-sleep.hgi): the stand-in that sleeps on the lid. Its header asks
 * for it (HGA_GUEST_F_LID_SLEEP); with the lid shut and the loader offering it, it makes the sleep request and
 * goes on where it was when the request returns. The keys' counter word carries the sleeps (bits 9-11) and the
 * last answer (bits 12-15: HGA_SD_*, 15 = answered with no frame shut). */
#ifndef HWSTANDIN_SLEEP
#define HWSTANDIN_SLEEP 0
#endif
#if HWSTANDIN_SLEEP && HWSTANDIN_DEAF
#error "HWSTANDIN_SLEEP is for the stand-in that hears"
#endif
/* HWSTANDIN_KEEP=1 (hwstandin-keep.hgi; interface 2.6, section 6d): the stand-in that stays in memory. It
 * returns HGA_EXIT_ASIDE when the loader offers to keep it, and the next visit goes on in it (hwstandinGoOn):
 * it then draws nothing again but one white block a visit (a second row), so that the picture seen is the one
 * it left in video memory, and it checks that its video memory, sprite tables, palettes and its own counts
 * came back as it left them. Bits 18 to 23 of the 'found' counter word carry the answers.
 * 2.7 (section 6e): called with HGA_BOOT_PREPARE it draws its picture behind the hold, stays PREPARE_FRAMES
 * vertical blanks (as long as a real Home needs) and puts itself aside; with HGA_BOOT_WHITE it brings that
 * screen's brightness word from white to 0; from boot->photoShrink it goes on with the photo's way to the card.
 * HWSTANDIN_KEEP=2 (hwstandin-keep-give.hgi): it also gives [0x02C00000, 0x02D00000) back to the game's card
 * store while the game plays. */
#ifndef HWSTANDIN_KEEP
#define HWSTANDIN_KEEP 0
#endif
#if HWSTANDIN_KEEP && (HWSTANDIN_DEAF || HWSTANDIN_SLEEP)
#error "HWSTANDIN_KEEP is a variant of its own"
#endif
#if HWSTANDIN_KEEP
#include "home_hw.h"
#define PREPARE_FRAMES 40u
#endif

typedef struct State {
    HomeGuestHwReport report;           /* first: 64 bytes, two cache lines of its own */
    volatile uint32_t frames;           /* vertical blanks since the interrupt was switched on */
    volatile uint32_t phase;
    uint32_t level;                     /* brightness level: 16 = black, 0 = full picture */
    uint32_t firstLight, litAt;         /* frame numbers */
    uint32_t litFrames, bars;
    int32_t  barY, barStep;
    uint32_t lineInMax, lineOutMax, late;
    uint32_t photo;                     /* 0 none; 1 + the engine whose picture is the photo: nothing of it is touched */
    uint32_t white;                     /* 2.7: the other engine's brightness, 16 = white; 0: not handed over white, or up */
    uint32_t shrink;                    /* 2.7: the photo's way to the card, as boot->photoShrink; 0: it stands whole */
} State;
HGA_STATIC_ASSERT(C_COUNT == 14 && C_STEP == HGM_G_STEP && C_MAGIC == HGM_G_MAGIC && C_MEASURE == HGM_G_MEASURE &&
                  C_HIDDEN == HGM_G_HIDDEN, "fourteen counter words, home_marks.h");
#ifdef HWSTANDIN_HARNESS                 /* the emulator harness only: its own memory */
extern uint32_t harnessState[];
#define ST ((State *)harnessState)
#else
#define ST ((State *)HGA_LENT_HI_BASE)
#endif

uint32_t hwstandinMain(const HomeGuestBoot *boot);
void hwstandinVblank(void);
#if HWSTANDIN_KEEP
typedef struct Kept {
    HomeGuestAside aside;               /* 40 bytes: what the loader reads at the return */
    uint32_t visits;                    /* calls since the fresh start, this one included */
    uint32_t videoSum[2], tableSum[2];  /* [engine]: its sprite block, its sprite table and palettes as it left them */
    uint32_t summed;                    /* bit e: engine e's sums were taken at the last return */
    uint32_t mark[10];
} Kept;
#define ROWS (HGA_LENT_HI_BASE + 0x1000u)   /* the photo as plain rows: 96 KiB of its own memory, the loader's working room */
#define KEPT ((Kept *)(HGA_LENT_HI_BASE + 0x400u))
#define PLAIN 0x2D08                    /* the plain colour: a blue-grey */
#define KEPT_GO_ON     (1u << 18)       /* this call was hwstandinGoOn */
#define KEPT_VIDEO_OK  (1u << 19)       /* ... and blocks A and D held what it left */
#define KEPT_TABLES_OK (1u << 20)       /* ... and both sprite tables and both palettes */
#define KEPT_OFFERED   (1u << 21)       /* the loader offered to keep it (HGA_BOOT_KEEP) */
#define KEPT_PHOTO     (1u << 23)       /* called with the photo standing, and its pieces are the rows it was given */
#define PIECE(b)       { (uint16_t)(BITMAP | ((b) >> 2) * 64u), (uint16_t)(3u << 14 | ((b) & 3u) * 64u), (uint16_t)((b) * BLOCK_TILES | 3u << 10 | 15u << 12) }
#define PIECES         { PIECE(0), PIECE(1), PIECE(2), PIECE(3), PIECE(4), PIECE(5), PIECE(6), PIECE(7), PIECE(8), PIECE(9), PIECE(10), PIECE(11) }
uint32_t hwstandinGoOn(const HomeGuestBoot *boot);
const HomeGuestKeep hwstandinKeep = {
    .magic = HGA_KEEP_MAGIC, .goOn = (uint32_t)hwstandinGoOn, .aside = HGA_LENT_HI_BASE + 0x400u, .rows = ROWS,
    .mainOnTop = 0, .plain = PLAIN,
    /* the game's main picture on top: its second engine's picture sprites (block D); on the bottom: its main engine's (block A) */
    .photo = { { .pieces = 0x06600000u, .blockWord = 0x84u | 3u << 8, .dispcnt = CONTROL, .engine = 1, .oamFirst = BAR_SPRITES, .oam = PIECES },
               { .pieces = 0x06400000u, .blockWord = 0x82u | 0u << 8, .dispcnt = CONTROL, .engine = 0, .oamFirst = BAR_SPRITES, .oam = PIECES } },
};
static uint32_t sum32(uint32_t at, uint32_t bytes)
{
    const volatile uint32_t *p = (const volatile uint32_t *)at;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < bytes / 4u; ++i) sum += p[i];
    return sum;
}
/* an engine's sprite block (A or D), read plain (0x06800000, 0x06860000), whatever it is mapped as */
static uint32_t videoSum(unsigned engine)
{
    const uint32_t reg = engine ? R_MAP_D : R_MAP_A;
    const uint8_t was = REG8(reg);
    REG8(reg) = 0x80;
    const uint32_t sum = sum32(engine ? 0x06860000u : 0x06800000u, 0x20000u);
    REG8(reg) = was;
    return sum;
}
static uint32_t tableSum(unsigned engine) { return sum32(0x07000000u + 0x400u * engine, 0x400u) + sum32(0x05000000u + 0x400u * engine, 0x400u); }
#endif

static void dot(volatile uint16_t *dots, int x, int y, uint16_t colour)
{
    dots[(((unsigned)y >> 6) * 4u + ((unsigned)x >> 6)) * 4096u + ((unsigned)y & 63u) * 64u + ((unsigned)x & 63u)] = colour;
}

static void square(volatile uint16_t *dots, int x0, int y0, int size, uint16_t colour)
{
    for (int y = y0; y < y0 + size; ++y)
        for (int x = x0; x < x0 + size; ++x) dot(dots, x, y, colour);
}

/* the bars of both screens: `bars` of them at line y, the others not drawn */
static void placeBars(uint32_t bars, int32_t y)
{
    for (uint32_t i = 0; i < BAR_SPRITES; ++i) {
        const uint16_t w0 = i < bars * 4u ? (uint16_t)(BITMAP | (1u << 14) | ((uint32_t)y & 255u)) : (uint16_t)HIDDEN;
        SPRITES_MAIN[i * 4u] = w0;
        SPRITES_SUB[i * 4u] = w0;
    }
}

void hwstandinVblank(void)
{
    State *s = ST;
    const uint32_t in = REG16(R_VCOUNT);
    if (in > s->lineInMax) s->lineInMax = in;
    if (in < 192u || in > 200u) s->late++;
    s->frames = s->frames + 1;
    if (s->phase == PHASE_SETUP || s->phase == PHASE_BLACK) return;
#if HWSTANDIN_KEEP
    if (s->photo && s->phase == PHASE_LIT) {    /* 2.7: the other screen out of the white, the photo on its way */
        if (s->white) { s->white -= 2u; REG16(R_BRIGHT + (s->photo == 2u ? 0u : SUB)) = (uint16_t)(s->white ? 0x4000u | s->white : 0u); }
        if (s->shrink && s->shrink < 4096u) {
            volatile uint16_t *o = (s->photo == 2u ? SPRITES_SUB : SPRITES_MAIN) + BAR_SPRITES * 4u;
            HsvHwPose pose;
            s->shrink = hsvHwShrinkTo(s->shrink, 4096u);
            hsvHwPose(&pose, s->shrink, (BAR_SPRITES + 8u) / 4u);
            for (uint32_t b = 0; b < 12u; ++b) { o[b * 4u] = pose.word[b][0]; o[b * 4u + 1u] = pose.word[b][1]; }
            o[8u * 4u + 3u] = pose.zoomX;
            o[11u * 4u + 3u] = pose.zoomY;
        }
    }
#endif
    if (s->photo) {                             /* a photo stands: no fade, no bars, nothing of its engine is written */
        if (s->phase == PHASE_OUT) s->phase = PHASE_BLACK;
        return;
    }

    if (s->phase == PHASE_IN) {
        if (s->level == 16u) s->firstLight = s->frames;
        s->level -= 2u;
        if (!s->level) { s->phase = PHASE_LIT; s->litAt = s->frames; }
    } else if (s->phase == PHASE_OUT) {
        s->level += 2u;
        if (s->level >= 16u) { s->level = 16u; s->phase = PHASE_BLACK; }
    }
    const uint16_t bright = (uint16_t)(0x8000u | s->level);
    REG16(R_BRIGHT) = bright;
    REG16(R_BRIGHT + SUB) = bright;

    if (s->phase == PHASE_LIT) {
        s->litFrames++;
        const uint32_t want = 1u + s->litFrames / 60u;
        if (s->bars < MAX_BARS && want > s->bars) {
            square(DOTS_MAIN, 8 + (int)s->bars * 12, 8, 8, 0xFFFF);
            square(DOTS_SUB, 8 + (int)s->bars * 12, 8, 8, 0xFFFF);
            s->bars++;
        }
    }
    s->barY += s->barStep;
    if (s->barY >= BAR_BOTTOM) s->barStep = -1;
    if (s->barY <= BAR_TOP) s->barStep = 1;
    placeBars(s->bars, s->barY);

    const uint32_t out = REG16(R_VCOUNT);
    if (out > s->lineOutMax) s->lineOutMax = out;
}

/* lines since the vertical blank in which the interrupt was switched on */
static uint32_t lineClock(const State *s)
{
    for (;;) {
        const uint32_t f = s->frames;
        const uint32_t v = REG16(R_VCOUNT);
        if (s->frames != f) continue;
        return f * LINES + (v >= 192u ? v - 192u : v + LINES - 192u);
    }
}

static void step(State *s, uint32_t n)
{
    s->report.counters[C_STEP] = n;
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"((uint32_t)&s->report.counters[C_STEP] & ~31u) : "memory");  /* through to memory */
}

static uint16_t keys(const volatile HomeGuestKeys *k, uint32_t *taps)
{
    for (;;) {
        __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"((uint32_t)k & ~31u) : "memory");        /* read memory, not the cache */
        const uint32_t a = k->seq;
        if (a & 1u) continue;
        const uint16_t held = k->held;
        const uint32_t t = k->powerTaps;
        if (k->seq != a) continue;
        *taps = t;
        return held;
    }
}

/* ---- the measurement ------------------------------------------------------ */

/* The pattern (hwstandin_measure.h) as tiles, map and palette of the main engine. */
static void pattern(void)
{
    volatile uint32_t *tiles = (volatile uint32_t *)LAYER_MEM;
    for (uint32_t t = 0; t <= 128u; ++t)
        for (uint32_t i = 0; i < 16u; ++i) tiles[t * 16u + i] = t * 0x01010101u;
    volatile uint16_t *map = (volatile uint16_t *)MAP_AT;
    for (uint32_t cy = 0; cy < 64u; ++cy)
        for (uint32_t cx = 0; cx < 64u; ++cx)
            map[((cy >> 5) * 2u + (cx >> 5)) * 1024u + (cy & 31u) * 32u + (cx & 31u)] = (uint16_t)hwMeasureCell(cx, cy);
    for (uint32_t n = 0; n <= 128u; ++n) PALETTE_MAIN[n] = (uint16_t)n;
}

/* One layer alone on the main engine, one capture (128x128 dots from the top
 * left corner, into block C), then the layer's two scroll values from where
 * the pattern lies. Returns M_OK or why not. */
static uint32_t measure(const State *s, uint32_t layerBit, uint16_t *hofs, uint16_t *vofs, uint32_t *detail)
{
    REG32(R_DISPCNT) = (1u << 16) | layerBit;
    uint32_t from = s->frames;
    while (s->frames == from) {}        /* asked for inside a vertical blank: the next frame is captured whole */
    REG32(R_CAPTURE) = 0x80000000u | (2u << 16);
    from = s->frames;
    while (REG32(R_CAPTURE) & 0x80000000u)
        if (s->frames - from > 4u) { REG32(R_CAPTURE) = 0; REG32(R_DISPCNT) = HGA_HW_DISPCNT_ENTRY; return M_NO_CAPTURE; }
    REG32(R_DISPCNT) = HGA_HW_DISPCNT_ENTRY;       /* display on, no layer; never 0 (0 is 'display off': white) */

    return hwMeasureRead(CAPTURED, hofs, vofs, detail);
}

/* ---- the picture ---------------------------------------------------------- */

static void picture(volatile uint16_t *dots, volatile uint16_t *sprites, bool second, uint32_t session)
{
    for (int y = 0; y < 192; ++y)
        for (int x = 0; x < 256; ++x) {
            uint16_t c;
            const unsigned shade = 6u + ((unsigned)y >> 4) + ((unsigned)x >> 5);          /* 6 to 24 */
            if (x == 0 || x == 255 || y == 0 || y == 191) c = 0x7FFF;
            else if (!(x & 31) || !(y & 31)) c = second ? 0x0100 : 0x2000;
            else c = second ? (uint16_t)(shade << 5 | 2u << 10) : (uint16_t)(shade << 10 | 2u << 5);
            dot(dots, x, y, (uint16_t)(c | 0x8000u));
        }
    for (uint32_t i = 0; i < session && i < 16u; ++i) square(dots, 8 + (int)i * 15, 170, 12, 0xFFFF);
    /* the comb: four dots drawn, four clear, so the picture shows through */
    volatile uint16_t *bar = dots + BAR_TILE * 64u;
    for (int i = 0; i < 64 * 32; ++i) bar[i] = ((i & 63) >> 2) & 1 ? 0xFFFF : 0x0000;

    for (uint32_t i = 0; i < 128u; ++i) sprites[i * 4u] = HIDDEN;
    for (uint32_t i = 0; i < BAR_SPRITES; ++i) {
        sprites[i * 4u + 1u] = (uint16_t)(3u << 14 | (i & 3u) * 64u);                       /* 64x32, at x */
        sprites[i * 4u + 2u] = (uint16_t)(BAR_TILE | 15u << 12);                            /* in front, solid */
    }
    for (uint32_t b = 0; b < 12u; ++b) {
        volatile uint16_t *o = sprites + (BAR_SPRITES + b) * 4u;
        o[1] = (uint16_t)(3u << 14 | (b & 3u) * 64u);                                       /* 64x64, at x */
        o[2] = (uint16_t)(b * BLOCK_TILES | 3u << 10 | 15u << 12);                          /* behind, solid */
        o[0] = (uint16_t)(BITMAP | (b >> 2) * 64u);
    }
}

static uint32_t run(const HomeGuestBoot *boot, bool goOn);
uint32_t hwstandinMain(const HomeGuestBoot *boot) { return run(boot, false); }
#if HWSTANDIN_KEEP
uint32_t hwstandinGoOn(const HomeGuestBoot *boot) { return run(boot, true); }
#endif

static uint32_t run(const HomeGuestBoot *boot, bool goOn)
{
    State *s = ST;
#if HWSTANDIN_KEEP
    /* first of all, before anything of its own is written again: did everything come back? */
    Kept *K = KEPT;
    uint32_t keptBits = (boot->flags & HGA_BOOT_KEEP) ? KEPT_OFFERED : 0u;
    /* with a photo standing, its engine's sprite block, table and backdrop are the loader's work: not compared */
    const bool photo = (boot->flags & HGA_BOOT_PHOTO) != 0;
    const unsigned photoEngine = hwstandinKeep.photo[boot->gameFrameBank & 1u].engine;
    if (goOn) {
        keptBits |= KEPT_GO_ON;
        bool video = true, tables = true;
        for (unsigned e = 0; e < 2; ++e) {
            if ((photo && e == photoEngine) || !(K->summed & 1u << e)) continue;
            if (videoSum(e) != K->videoSum[e]) video = false;
            if (tableSum(e) != K->tableSum[e]) tables = false;
        }
        if (video) keptBits |= KEPT_VIDEO_OK;
        if (tables) keptBits |= KEPT_TABLES_OK;
        K->visits++;
    } else {
        for (uint32_t i = 0; i < sizeof(Kept) / 4u; ++i) ((volatile uint32_t *)K)[i] = 0;
        K->visits = 1;
        for (uint32_t i = 0; i < 10u; ++i) K->mark[i] = 0x4B455000u + i;
    }
    if (photo) {                                /* the pieces it was handed are the rows it was handed? */
        const volatile uint16_t *rows = (const volatile uint16_t *)ROWS, *dots = (const volatile uint16_t *)boot->gameFrame;
        bool same = boot->gameFrame == hwstandinKeep.photo[boot->gameFrameBank & 1u].pieces;
        for (uint32_t b = 0; b < 12u && same; ++b)
            for (uint32_t y = 0; y < 64u && same; ++y)
                for (uint32_t x = 0; x < 64u; x += 7u)
                    if (dots[b * 4096u + y * 64u + x] != rows[((b >> 2) * 64u + y) * 256u + (b & 3u) * 64u + x] ||
                        !(dots[b * 4096u + y * 64u + x] & 0x8000u)) { same = false; break; }
        if (same) keptBits |= KEPT_PHOTO;
    }
#else
    (void)goOn;
#endif
    HomeGuestReport *report = &((HomeGuestBoot *)boot)->report;
    for (uint32_t i = 0; i < sizeof(State) / 4u; ++i) ((volatile uint32_t *)s)[i] = 0;
    uint32_t *c = s->report.counters;
    const uint32_t entryLine = REG16(R_VCOUNT);
    const uint16_t statusAtEntry = REG16(R_DISPSTAT);
    c[C_MAGIC] = MAGIC;
    c[C_HIDDEN] = HGM_NOT_COUNTED;              /* it has no write watch; its code writes no such word */
    /* what it finds (section 6c: brightness 0x8010 twice, both control words HGA_HW_DISPCNT_ENTRY, the capture word 0) */
    c[C_FOUND_BRIGHT] = REG16(R_BRIGHT) | (uint32_t)REG16(R_BRIGHT + SUB) << 16;
    c[C_FOUND_CONTROL] = REG32(R_DISPCNT);
    c[C_FOUND_CONTROL2] = REG32(R_DISPCNT + SUB);
    c[C_FOUND_OTHER] = (REG16(R_POWER) & 0xFFFFu) | (REG32(R_CAPTURE) ? 1u << 16 : 0u) | (REG32(R_IE) ? 1u << 17 : 0u) |
                       ((uint32_t)statusAtEntry & 0xFFu) << 24;
    report->reserved[0] = (uint32_t)&s->report; /* named at once: a record taken while it runs finds the step */
    report->reserved[1] = 0;
    step(s, STEP_ENTERED);
    if (!(boot->flags & HGA_BOOT_HARDWARE)) {
        /* not a hardware session: the engines are not ours. Touch nothing and give the game back. */
        report->exitDetail = RESULT_NOT_GRANTED;
        return HGA_EXIT_RESUME;
    }

    /* the vertical-blank interrupt first, so that every later moment has a frame and a line */
    REG16(R_DISPSTAT) = (uint16_t)(statusAtEntry | 8u);
    REG32(R_IE) = HGA_IRQ_VBLANK;
    REG32(R_IE + 4u) = HGA_IRQ_VBLANK;           /* a blank that began while it was still checking is not counted late */
    REG32(R_IME) = 1;
    __asm__ volatile ("msr cpsr_c, #0x5F" ::: "memory");
    const uint32_t t0 = lineClock(s);

#if HWSTANDIN_KEEP
#define PHOTO photo                             /* with a photo standing nothing is black: no measuring, and that engine's picture is the photo */
#else
#define PHOTO false
#endif
    /* under the black, first: the game's four scroll values */
    static const uint32_t scrollWords[HGA_HW_MAIN_WO_COUNT] = HGA_HW_MAIN_WO;   /* layer 1 x, y; layer 2 x, y */
    uint16_t *scroll = s->report.scroll;
    uint32_t detail1 = 0, detail2 = 0, why1 = 7u, why2 = 7u;   /* 7: not tried */
#if HWSTANDIN_KEEP
    const bool prepare = (boot->flags & HGA_BOOT_PREPARE) != 0;
#else
    const bool prepare = false;
#endif
    if (!PHOTO && !prepare) {
        REG8(R_MAP_B) = 0x81;                   /* block B: the main engine's layer memory at 0x06000000 */
        REG8(R_MAP_C) = 0x80;                   /* block C: plain, the capture goes there */
        pattern();
        REG16(R_BG1CNT) = LAYER_WORD;
        REG16(R_BG2CNT) = LAYER_WORD;
        why1 = measure(s, 1u << 9, &scroll[0], &scroll[1], &detail1);
        why2 = measure(s, 1u << 10, &scroll[2], &scroll[3], &detail2);
        REG32(R_CAPTURE) = 0;
        REG16(R_BG1CNT) = 0;
        REG16(R_BG2CNT) = 0;
        REG8(R_MAP_B) = 0;
        REG8(R_MAP_C) = 0;
    }
#if HWSTANDIN_KEEP
    else if (boot->flags & HGA_BOOT_SCROLL) {   /* the loader read them behind the photo: its values, no measuring */
        for (uint32_t i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) scroll[i] = boot->gameScroll[i];
        why1 = why2 = M_OK;
    }
#endif
    const bool measured = why1 == M_OK && why2 == M_OK;
    c[C_MEASURE] = why1 | why2 << 4 | ((why1 ? detail1 : why2 ? detail2 : 0u) & 0xFFFFFF00u);
    const uint32_t t1 = lineClock(s);
    step(s, STEP_MEASURED);
    /* measured: the values are the supervisor's from here (it writes them back at every return), and only
     * now may the four words be written. Other values than the game's, so that the writing back is what makes
     * the game's picture right. Not measured: they are never written, and no bit is set. */
    if (measured) {
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"((uint32_t)&s->report & ~31u) : "memory");   /* through to memory */
        report->reserved[1] = HGA_HW_REPORT_SCROLL_MEASURED;
    }
    if (measured)
        for (uint32_t i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) REG16(scrollWords[i]) = (uint16_t)((scroll[i] + 37u + 64u * i) & 511u);

    s->barY = BAR_TOP;
    s->barStep = 1;
#if HWSTANDIN_KEEP
    if (photo) {
        /* the photo's engine is left exactly as found; the other engine gets its picture at once */
        REG8(photoEngine ? R_MAP_A : R_MAP_D) = photoEngine ? 0x82 : 0x84;
        if (goOn) square(photoEngine ? DOTS_MAIN : DOTS_SUB, 8 + (int)((K->visits - 2u) & 15u) * 15, 150, 12, 0xFFFF);
        else picture(photoEngine ? DOTS_MAIN : DOTS_SUB, photoEngine ? SPRITES_MAIN : SPRITES_SUB, !photoEngine, boot->session);
        s->level = 0;
        s->white = (boot->flags & HGA_BOOT_WHITE) ? 16u : 0u;
        s->shrink = boot->photoShrink;
        s->photo = 1u + photoEngine;
        REG32(R_DISPCNT + (photoEngine ? 0u : SUB)) = CONTROL;
    } else
#endif
    {
        /* sprite memory, sprite tables, backdrops, then the two control words */
        REG8(R_MAP_A) = 0x82;                   /* block A: the main engine's sprites at 0x06400000 */
        REG8(R_MAP_D) = 0x84;                   /* block D: the second engine's sprites at 0x06600000 */
#if HWSTANDIN_KEEP
        PALETTE_MAIN[0] = PLAIN;
        PALETTE_SUB[0] = PLAIN;
        if (goOn) {                             /* the picture it left, and one block more for this call */
            square(DOTS_MAIN, 8 + (int)((K->visits - 2u) & 15u) * 15, 150, 12, 0xFFFF);
            square(DOTS_SUB, 8 + (int)((K->visits - 2u) & 15u) * 15, 150, 12, 0xFFFF);
        } else
#else
        PALETTE_MAIN[0] = 0x0000;
        PALETTE_SUB[0] = 0x0000;
#endif
        {
            picture(DOTS_MAIN, SPRITES_MAIN, false, boot->session);
            picture(DOTS_SUB, SPRITES_SUB, true, boot->session);
        }
        s->level = 16u;
        REG32(R_DISPCNT) = CONTROL;             /* bit 3 (the 3D picture on layer 0) stays 0 */
        REG32(R_DISPCNT + SUB) = CONTROL;
    }
    const uint32_t t2 = lineClock(s);
    c[C_SETUP] = (entryLine & 0x1FFu) | ((t1 - t0) & 0x7FFu) << 9 | ((t2 - t1) & 0xFFFu) << 20;   /* lines: measuring, drawing */
    step(s, STEP_SET_UP);
    if (!prepare) s->phase = PHASE_IN;          /* from the next vertical blank on the picture comes up */
#if HWSTANDIN_KEEP
    if (s->photo) { s->firstLight = s->litAt = s->frames + 1u; s->phase = PHASE_LIT; }   /* nothing to fade: it is up */
#endif

    const volatile HomeGuestKeys *k = (const volatile HomeGuestKeys *)boot->keysAddress;
    const uint16_t back = HGA_KEY_A | HGA_KEY_B | HGA_KEY_POWER;
    uint32_t taps = 0, tapsBefore = 0, reached = STEP_SET_UP;
    uint16_t held = 0;
    bool released = false;
#if HWSTANDIN_SLEEP
    uint32_t sleeps = 0, sleepAnswer = 0;
#endif
#if HWSTANDIN_KEEP
    while (prepare && s->frames < PREPARE_FRAMES) {}
#endif
    while (!prepare) {
        const uint32_t phase = s->phase;
        if (reached < STEP_FIRST_LIGHT && s->firstLight) step(s, reached = STEP_FIRST_LIGHT);
        if (reached < STEP_LIT && phase >= PHASE_LIT) step(s, reached = STEP_LIT);
        if (phase == PHASE_BLACK) break;
        if (phase != PHASE_LIT) continue;
#if HWSTANDIN_DEAF == 1
        continue;                               /* deaf: no key and no tap is read */
#elif HWSTANDIN_DEAF == 2
        __asm__ volatile ("msr cpsr_c, #0xDF" ::: "memory");
        for (;;) {}                             /* interrupts off, for ever */
#endif
        held = keys(k, &taps);
        if (!released) {                        /* the tap that brought us here may still read as held */
            if (!(held & back)) { released = true; tapsBefore = taps; }
            continue;
        }
#if HWSTANDIN_SLEEP
        if ((held & HGA_KEY_LID) && (boot->flags & HGA_BOOT_LID_SLEEP)) {
            volatile HomeGuestSd *sd = (volatile HomeGuestSd *)boot->sdMailbox;
            sd->req.op = HGA_SD_SLEEP;
            sd->req.sector = sd->req.count = sd->req.buffer = 0;
            __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"((uint32_t)&sd->req & ~31u) : "memory");
            const uint32_t seq = sd->req.seq + 1u;
            sd->req.seq = seq;
            __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"((uint32_t)&sd->req & ~31u) : "memory");
            do { __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"((uint32_t)&sd->rep & ~31u) : "memory"); } while (sd->rep.seq != seq);
            sleeps = (sleeps & 7u) + 1u;
            sleepAnswer = sd->rep.sectors ? sd->rep.status : 15u;   /* 15: answered with no frame shut */
            continue;                           /* the keys are read again: the lid is open now */
        }
#endif
        if ((held & back) || taps != tapsBefore) {
            s->phase = PHASE_OUT;               /* the closing motion: eight frames down to black */
            step(s, reached = STEP_KEY);
        }
    }
    step(s, STEP_BLACK);

    /* the exit state the interface asks for: both brightness words at full black. The four scroll words
     * stay as this program left them: putting the game's values back is the supervisor's step. */
    __asm__ volatile ("msr cpsr_c, #0xDF" ::: "memory");
    REG32(R_IME) = 0;
    REG32(R_IE) = 0;
    REG16(R_DISPSTAT) = statusAtEntry;
    c[C_LIGHT] = (s->firstLight & 0xFFFFu) | (s->litAt & 0xFFFFu) << 16;        /* frame numbers: first lit, fully lit */
    c[C_FRAMES] = s->frames;                                                    /* frames of the whole stay */
    c[C_BLANK] = (s->lineInMax & 0x1FFu) | (s->lineOutMax & 0x1FFu) << 9 | (s->late > 0x3FFFu ? 0x3FFFu : s->late) << 18;
    c[C_BARS_KEYS] = s->bars | (taps != tapsBefore ? 1u << 8 : 0u) | (uint32_t)held << 16;
#if HWSTANDIN_SLEEP
    c[C_BARS_KEYS] |= (sleeps & 7u) << 9 | (sleepAnswer & 15u) << 12;           /* sleeps on the lid in this stay; the last answer */
#endif
    c[C_LEFT] = REG16(R_BRIGHT) | (uint32_t)REG16(R_BRIGHT + SUB) << 16;        /* as it leaves: 0x8010 twice */
#if HWSTANDIN_KEEP
    c[C_FOUND_OTHER] |= keptBits | (K->visits & 1u) << 22;
    if (s->photo) REG32(R_DISPCNT + (s->photo == 2u ? 0u : SUB)) = HGA_HW_DISPCNT_ENTRY;   /* its own picture off: the plain colour */
    if (s->shrink) {                            /* the photo whole again, as the loader's way back expects it (no closing motion here) */
        volatile uint16_t *o = (s->photo == 2u ? SPRITES_SUB : SPRITES_MAIN) + BAR_SPRITES * 4u;
        const HomeGuestPhotoCase *plan = &hwstandinKeep.photo[boot->gameFrameBank & 1u];
        while (REG16(R_VCOUNT) != 192u) {}
        for (uint32_t b = 0; b < 12u; ++b) { o[b * 4u] = plan->oam[b][0]; o[b * 4u + 1u] = plan->oam[b][1]; }
    }
    K->summed = 0;                              /* the photo's engine is not summed: its block must stay mapped, it is on the screen */
    for (unsigned e = 0; e < 2; ++e) {
        if (s->photo == 1u + e) continue;
        K->videoSum[e] = videoSum(e);
        K->tableSum[e] = tableSum(e);
        K->summed |= 1u << e;
    }
    K->aside.magic = HGA_ASIDE_MAGIC;
    K->aside.session = boot->session;
    K->aside.photo = s->photo ? ROWS : 0u;
    K->aside.plain = PLAIN;
    K->aside.reserved0 = 0;
    K->aside.giveStart = HWSTANDIN_KEEP == 2 ? 0x02C00000u : 0u;
    K->aside.giveEnd = HWSTANDIN_KEEP == 2 ? 0x02D00000u : 0u;
    K->aside.sumAddress = (uint32_t)&K->visits;
    K->aside.sumBytes = sizeof(Kept) - sizeof(HomeGuestAside);
    K->aside.sum = sum32(K->aside.sumAddress, K->aside.sumBytes);
    K->aside.worn = 0;
    step(s, STEP_RETURNING);
    report->framesShown = s->frames;
    return (boot->flags & HGA_BOOT_KEEP) ? HGA_EXIT_ASIDE : HGA_EXIT_RESUME;
#else
    step(s, STEP_RETURNING);
    report->framesShown = s->frames;
    return HGA_EXIT_RESUME;
#endif
}

/* hop9.c - a TRIAL (home_hop.h): the first processor's half of a game that is written to the card whole and taken from there again. Called by the
 * supervisor (sv_main.c hopHere) when Home has ended and the way out is settled, before the card store is filled again. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "home_supervisor.h"
#include "home_hop.h"
#include "sv_watch.h"
#include "hopgx.h"
#include "home_hud.h"
#include "home_hw_words.h"
#define ARM __attribute__((noinline, target("arm")))
#define UNC(a) ((a) + 0x0A000000u)            /* the same memory past the cache */
#define R8(a)  (*(volatile uint8_t *)(a))
#define R16(a) (*(volatile uint16_t *)(a))
#define R32(a) (*(volatile uint32_t *)(a))
#define BOX  ((HopBox *)UNC(HOP_BOX_AT))
#define REC  ((HopRecord *)UNC(HOP_REC_AT))
#define GX3  ((HopGx *)UNC(HOP_GX_AT))
_Static_assert(sizeof(HopGx) <= HOP_GX_BYTES, "the 3D unit's words fit");
extern uint32_t hopCpuTake(uint32_t *where) __attribute__((returns_twice));
extern void hopCpuCome(volatile HopBox *box, const uint32_t *where, bool lit);
extern void hopAsk(volatile HopBox *box, uint32_t op);
static void turns(void)                                        /* three of the second processor's loop: whatever it was at has ended */
{
    const volatile HsvLink *L = (const volatile HsvLink *)UNC(HSV_LINK_BASE);
    for (const uint32_t from = L->a7.loops; L->a7.loops - from < 3u;) {}
}
ARM static void blocks(uint32_t to, uint32_t from, uint32_t bytes)      /* whole 32 */
{
    for (; bytes; bytes -= 32u) __asm__ volatile ("ldmia %1!, {r3-r10}\n stmia %0!, {r3-r10}" : "+r"(to), "+r"(from) : : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "memory");
}
ARM static void trade(uint32_t a, uint32_t b, uint32_t bytes)           /* whole 16: the two change places */
{
    for (; bytes; bytes -= 16u) __asm__ volatile ("ldmia %0, {r3-r6}\n ldmia %1, {r7-r10}\n stmia %0!, {r7-r10}\n stmia %1!, {r3-r6}" : "+r"(a), "+r"(b) : : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "memory");
}
/* The DSi's own memory at HOP_WRAM_FROM answers only here, and the supervisor has no window on it: one is opened for the copy (region 6, past the cache). */
ARM static void served(void)
{
    const uint32_t n = BOX->wram;
    if (!n || n == BOX->wramDone) return;
    uint32_t place, may, cached, late;
    __asm__ volatile ("mrc p15, 0, %0, c6, c6, 0\n mrc p15, 0, %1, c5, c0, 2\n mrc p15, 0, %2, c2, c0, 0\n mrc p15, 0, %3, c3, c0, 0" : "=r"(place), "=r"(may), "=r"(cached), "=r"(late));
    __asm__ volatile ("mcr p15, 0, %0, c2, c0, 0\n mcr p15, 0, %1, c3, c0, 0\n mcr p15, 0, %2, c5, c0, 2\n mcr p15, 0, %3, c6, c6, 0" : : "r"(cached & ~0x40u), "r"(late & ~0x40u), "r"((may & ~0x0F000000u) | 0x01000000u), "r"(HOP_WRAM_FROM | 18u << 1 | 1u));
    _Static_assert(HOP_WRAM_BYTES == 1u << 19, "region 6");
    uint32_t to = UNC(HOP_WRAM_AT), from = HOP_WRAM_FROM + ((n & 0xFFu) - 1u) * HOP_WRAM_STEP;
    if (n & 0x100u) { const uint32_t t = to; to = from; from = t; }
    blocks(to, from, HOP_WRAM_STEP);
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4\n mcr p15, 0, %1, c6, c6, 0\n mcr p15, 0, %2, c5, c0, 2\n mcr p15, 0, %3, c3, c0, 0\n mcr p15, 0, %4, c2, c0, 0" : : "r"(0), "r"(place), "r"(may), "r"(late), "r"(cached));
    BOX->wramDone = n;
}
static uint32_t answer(void) { while (BOX->state < HOP_ST_DONE) served(); const uint32_t s = BOX->state; BOX->op = HOP_OP_NONE; return s; }
static uint32_t hopAskFor(volatile HopBox *box, uint32_t op) { hopAsk(box, op); return answer(); }

__attribute__((optimize("no-tree-loop-distribute-patterns"))) void *memset(void *to, int v, size_t n) { uint8_t *p = to; while (n--) *p++ = (uint8_t)v; return to; }   /* (hopgx.c's) */
static void copy(volatile uint32_t *to, const volatile uint32_t *from, uint32_t bytes) { for (uint32_t i = 0; i < bytes >> 2; ++i) to[i] = from[i]; }

static void chipsTake(HopRecord *r)
{
    for (unsigned c = 0; c < 4; ++c) for (unsigned i = 0; i < 3; ++i) r->dma9[c][i] = R32(0x040000B0u + 12u * c + 4u * i);
    r->dispcnt3d = R32(0x04000060u);
    r->powcnt1 = R16(0x04000304u);
    r->ext9 = R32(0x04004008u); r->wramcnt = R8(0x04000247u) & 3u;
    R8(0x04000247u) = 3;                                       /* all of the shared 32 KB to the second processor: it takes them along whosever they are */
    r->keycnt9 = R16(0x04000132u); r->exmem9 = R16(0x04000204u); r->auxspi9 = R16(0x040001A0u); r->romctrl9 = R32(0x040001A4u);
    r->ipcsync9 = R16(0x04000180u); r->ipcfifo9 = R16(0x04000184u);
    r->ie9 = R32(0x04000210u); r->if9 = R32(0x04000214u);
    for (r->in9 = 0; r->in9 < 16u && !(R16(0x04000184u) & 0x0100u); ++r->in9) r->queue9[r->in9] = R32(0x04100000u);
}
/* Is block b (A to D) part of what the screens show? */
static bool seen(unsigned b)
{
    const uint32_t main = R32(0x04000000u), sub = R32(0x04001000u), how = R8(0x04000240u + b), at = how & (b < 2u ? 3u : 7u);
    if (!(how >> 7)) return false;
    if (!at) return (main >> 16 & 3u) == 2u && (main >> 18 & 3u) == b;
    if (at == 4u) return (sub >> 16 & 1u) && (sub & (b == 2u ? 0xF00u : 0x1000u));
    return at < 3u && (main >> 16 & 3u) == 1u && (main & (at == 1u ? 0xF00u : 0x1000u));
}
/* The 3D chip's hidden words, some eight pictures: while the second processor writes all the rest. Two blocks of picture memory for its test pictures:
 * the game's own are put aside, and Home's last picture stands meanwhile, as sprites, layers or a block: two that are no part of it. */
static void gxTake(void)
{
    static const uint8_t order[4] = { 2, 3, 1, 0 };
    unsigned two[2] = { 2, 3 }, n = 0;
    for (unsigned i = 0; i < 4u && n < 2u; ++i) if (!seen(order[i])) two[n++] = order[i];
    if (n == 1u && two[0] == two[1]) two[1] = 2u;
    R16(0x04000010u) = 0;                                      /* the test pictures are read where they were drawn. Not to be read back; 0 is what a 3D game has there */
    BOX->gx = hopGxTake(GX3, two[0], two[1]) ? 1u : 2u;       /* 2: not at rest (hopMay looked before anybody chose): then it does not wait */
}
static void chipsGive(const HopRecord *r)
{
    while (BOX->step != 1u) {}
    R16(0x04000184u) = 0xC008u;
    for (uint32_t i = 0; i < r->in7 && i < 16u; ++i) R32(0x04000188u) = r->queue7[i];
    R16(0x04000184u) = r->ipcfifo9 & 0x8404u;
    R16(0x04000180u) = r->ipcsync9 & 0x4F00u;
    BOX->step = 2;
    while (BOX->state != HOP_ST_DONE) {}
    for (unsigned c = 0; c < 4; ++c) for (unsigned i = 0; i < 3; ++i) R32(0x040000B0u + 12u * c + 4u * i) = r->dma9[c][i];
    R8(0x04000247u) = (uint8_t)r->wramcnt;
    if (R32(0x04004008u) != r->ext9) R32(0x04004008u) = r->ext9;
    R16(0x04000304u) = (uint16_t)((R16(0x04000304u) & ~0x000Cu) | (r->powcnt1 & 0x000Cu));      /* the 3D chip on before anything is given to it: a console never shows the first scene after it is switched on (hopgx.c sends an empty one first), and that must not be the game's */
    R32(0x04000060u) = r->dispcnt3d & 0x4FFFu;
    hopGxGive(GX3);
    R32(0x04000010u) = R32(0x0400001Cu) = 0;                   /* the main screen's layers 0 and 3: their scroll can not be read back and is not noted; most games write it at every picture */
    R16(0x04000132u) = r->keycnt9; R16(0x04000204u) = r->exmem9; R16(0x040001A0u) = r->auxspi9 & 0xE043u;
}

#define W   ((HsvHwWords *)HSV_HW_WORDS)
#define SCENE ((W->dispcnt[0] & 0x108u) == 0x108u)     /* the main engine shows the 3D chip's picture */
/* The block of picture memory the main picture can stand in until the game's own is there (home_hud.h HSV_STILL), + 1; 0: none. Without a 3D scene B, where Home's
 * last one is already: the game's own is whole then, and B comes back before it plays. With one the game must play for some pictures first, so it has to be a block
 * that it has for its 3D surfaces or not at all: B first. Not C: the second screen's is there. 34 of 35 games seen with 3D have one (26 Dec 2026). */
static uint32_t blockFor(void)
{
    static const uint8_t order[3] = { 1, 0, 3 };
    if (!SCENE) return 2u;
    if (R32(HSV_HUD_BASE + 4u) != HSV_HUD_VERSION) return 0u;      /* (the game's own loader must know it) */
    for (unsigned pass = 0; pass < 2u; ++pass) for (unsigned i = 0; i < 3u; ++i) {
        const uint32_t v = W->vramcnt[order[i]];
        if (!(v & 0x80u) || (pass && ((v & 7u) == 3u || !(v & 7u)))) return order[i] + 1u;
    }
    return 0u;
}
/* In the game, out of hud.c stands(): at each blank's start and in every row, by the row's interrupt, which is ours if the game has it off. Copied to where the second screen's picture was put
 * aside: so nothing here may call anything or have a constant of its own elsewhere. 1: it is over. If the game has set the block's word or the display's, that
 * is noted, and the picture stands again from the next row on; what it has written into the block goes to the block's own content, and the picture is
 * whole again (sweep: it runs ahead of the beam). Over: once the game has had time to show a whole scene and none is half built, or if it wants the block for
 * something else (to load into it, 80, is no end: our own word for it is STILL_MARK, whose two bits of offset count for nothing at that kind, so that the game's 80 can be told and
 * comes back at the end). What the game writes is found by comparing 8 bytes at a time, the step of texture places; that an even area never equals the picture, bit 15, which
 * is not shown, stands in one dot of two (hopLeave). Then for one more picture the game is held, the block gets its content back behind the beam, some 4 lines for 16 rows, and in the blank it is the game's. */
#define HERE __attribute__((always_inline, target("arm"))) static inline
#define STILL_MARK 0x98u
HERE void sweep(const HsvStill *s)
{
    uint32_t a = s->block, b = s->copy, own = s->from, left = HGA_FRAME_BYTES;
    for (uint32_t o = 0; o < HGA_FRAME_BYTES; o += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1\n mcr p15, 0, %1, c7, c14, 1" : : "r"(b + o), "r"(own + o));
    __asm__ volatile ("1: ldmia %0!, {r4-r7}\n ldmia %1!, {r2, r3, r8, r9}\n cmp r4, r2\n cmpeq r5, r3\n strned r4, [%2]\n strned r2, [%0, #-16]\n"
                      "cmp r6, r8\n cmpeq r7, r9\n strned r6, [%2, #8]\n strned r8, [%0, #-8]\n"
                      "add %2, %2, #16\n subs %3, %3, #16\n bne 1b" : "+r"(a), "+r"(b), "+r"(own), "+r"(left) : : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "cc", "memory");
}
__attribute__((section(".still"), used, noinline, target("arm"), optimize("no-tree-loop-distribute-patterns"))) static uint32_t stillGo(HsvStill *s, uint32_t n, uint32_t ends)
{
    volatile uint8_t *const cnt = (volatile uint8_t *)(0x04000240u + s->q);
    const uint32_t v = *cnt, ours = 0x00020000u | (uint32_t)s->q << 18, shows = R32(0x04000000u);
    if (!s->irq) s->irq = 4u | (R16(0x04000004u) >> 4 & 1u) | (R32(0x04000210u) & 2u);
    if (s->irq != 7u && !ends) { R16(0x04000004u) |= 0x10u; R32(0x04000210u) |= 2u; R32(0x04000214u) = 2u; }      /* (every time: the game may have set either whole) */
    if ((shows & 0x000F0000u) != ours) { s->mode = shows & 0x000F0000u; R32(0x04000000u) = (shows & ~0x000F0000u) | ours; s->taken++; }
    if (v != STILL_MARK) {
        s->cnt = (uint8_t)v; *cnt = STILL_MARK; s->taken++;
        if ((v & 0x80u) && (v & 7u) && (v & 7u) != 3u) ends = 1u;
        if (!ends && (v & 0x87u) != 0x80u) sweep(s);
    }
    const uint32_t line = R16(0x04000006u);
    if (!ends && (line < 192u || line > 200u || (n < 12u && (n < s->least || (R32(0x04000604u) & 0xFFFu))))) return 0u;
    if (!(s->irq & 1u)) R16(0x04000004u) &= (uint16_t)~0x10u;
    if (!(s->irq & 2u)) R32(0x04000210u) &= ~2u;
    if (s->irq != 7u) R32(0x04000214u) = 2u;
    while (R16(0x04000006u) < 192u) {}
    sweep(s);
    while (R16(0x04000006u) >= 192u) {}
    uint32_t a = s->block, own = s->from;
    for (uint32_t row = 16; row <= 192u; row += 16u) {
        uint32_t left = 0x2000u;
        while (R16(0x04000006u) < row) {}
        __asm__ volatile ("1: ldmia %1!, {r3-r10}\n stmia %0!, {r3-r10}\n subs %2, %2, #32\n bne 1b" : "+r"(a), "+r"(own), "+r"(left) : : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "cc", "memory");
    }
    *cnt = s->cnt;
    R32(0x04000000u) = (R32(0x04000000u) & ~0x000F0000u) | s->mode;
    return 1u;
}
/* Can the pictures of the game whose words these are take the place of others at once? 5: yes, and the main one stands in a block (blockFor); 4: channel 3 sends it, + 1; 0: no.
 * A game that draws both screens' 3D in turn captures each picture (bit 31: in the saved moments of 47 games always or never) and shows half built ones on the
 * other screen: not this way. A channel only if it is the last one: the maker's library ends a game that begins a transfer of its own while a strange one stands in
 * channel 0, 1 or 2 (Mario Kart DS, left in its demo race, stood still on its return, 26 Dec 2026; 40 of 46 games have that check). */
static uint32_t channelFor(const uint32_t *dma, uint32_t words)
{
    if (SCENE && ((W->dispcap >> 31) || (W->dispcnt[0] >> 16 & 3u) != 1u)) return 0u;
    if (blockFor()) return 5u;
    const uint32_t *d = dma + words * 3u;
    return d[0] | d[1] | d[2] ? 0u : 4u;
}
/* Two pictures stand: 1, Home's last ones, as home_hop.h HOP_STAND_SUB says; 2, those a start from the menu brought along (waitscene.h WAIT_STILL): the
 * second engine's in blocks H and I, in 256 colours, since block C is the second processor's at a start. 0: something else is seen. */
static uint32_t stands(void)
{
    if ((R16(0x0400006Cu) | R16(0x0400106Cu)) || (R32(0x04000000u) & 0x000F0000u) != 0x00060000u) return 0u;
    if (R32(0x04001000u) == HOP_STAND_SUB && (R16(0x0400100Eu) & 0xFFFCu) == HOP_STAND_BG3 && R8(0x04000242u) == 0x84u) return 1u;
    return R32(0x04001000u) == HOP_STILL_SUB && R16(0x0400100Eu) == HOP_STILL_BG3 && R8(0x04000248u) == 0x81u && R8(0x04000249u) == 0x81u ? 2u : 0u;
}
#if HOP_TEST_STAND                                             /* a test build draws them itself: a grid in which each row and column can be told */
static void standTest(void)
{
    R8(0x04000241u) = R8(0x04000242u) = 0x80;
    for (uint32_t y = 0; y < 192u; ++y) for (uint32_t x = 0; x < 256u; ++x) {
        const bool line = !(x & 15u) || !(y & 15u);
        R16(0x06820000u + 512u * y + 2u * x) = (uint16_t)(0x8000u | (line ? 0x7FFFu : (x >> 3) | (y >> 3) << 5 | 0x2000u));
        R16(0x06840000u + 512u * y + 2u * x) = (uint16_t)(0x8000u | (line ? 0x7FFFu : (y >> 3) << 10 | (x >> 3) << 5 | 6u));
    }
    while (R16(0x04000006u) >= 192u) {}
    while (R16(0x04000006u) < 192u) {}
    for (unsigned k = 0; k < 10u; ++k) if (k != 1u && k != 2u && k != 7u) R8(0x04000240u + k) = 0x80;
    R8(0x04000242u) = 0x84u;
    R32(0x04000000u) = 0x00060000u;
    R16(0x0400100Eu) = HOP_STAND_BG3;
    R32(0x04001030u) = 0x100u; R32(0x04001034u) = 0x01000000u; R32(0x04001038u) = R32(0x0400103Cu) = 0;
    R16(0x04001050u) = 0;
    R32(0x04001000u) = HOP_STAND_SUB;
    R16(0x0400006Cu) = R16(0x0400106Cu) = 0;
}
#endif

/* Do Home's last pictures go on standing while the last of the coming game is read? Only if its main engine is on the screen where they have it: Home learns that
 * from the list (HopRow.lit). Else they go down to dark meanwhile, a step at a time. */
static bool stay(void) { return stands() && BOX->comesLit && !((BOX->comesLit ^ R16(0x04000304u)) & 0x8000u); }

/* mode: HOP_MODE_LEAVE or HOP_MODE_SWAP, and then the choice was made while Home stood: checked, marked, and its 4 MB are here already. Returns: HopCode
 * (home_hop.h). 2: it is the come game's supervisor that goes on here, out of the visit in which it was written. dtcm: where the first processor's data
 * memory answers in a visit. */
uint32_t hopGo(uint32_t mode, uint32_t dtcm, const uint32_t *kept)
{
    /* kept: Home has put itself aside (0: not). Its place for the photo's rows holds its last upper picture while the game's own comes up (hopLeave), so
     * it must be one the game's card store does not get. */
    const HomeGuestKeep *k = (const HomeGuestKeep *)(HGA_GUEST_BASE + ((const HomeGuestHeader *)HGA_GUEST_BASE)->keep);
    const HomeGuestAside *a = (const HomeGuestAside *)kept;
    BOX->keeps = kept && mode == HOP_MODE_SWAP && k->rows && (k->rows >= a->giveEnd || k->rows + HGA_FRAME_BYTES <= a->giveStart) && k->rows + HGA_FRAME_BYTES <= HOP_HIGH_FROM ? k->rows : 0u;
    if (BOX->keeps) copy(BOX->kept, kept, 4u * HOP_KEPT_WORDS);
    chipsTake(REC);
    copy((volatile uint32_t *)UNC(HOP_TCM_AT), (const volatile uint32_t *)0x01FF8000u, 0x8000u);
    copy((volatile uint32_t *)UNC(HOP_TCM_AT + 0x8000u), (const volatile uint32_t *)(dtcm & 0xFFFFF000u), 0x4000u);
    if (hopCpuTake(REC->cpu9)) return 2u;
    const bool comes = BOX->may == HOP_MAY_GO;                 /* nothing is left behind: it had not begun */
    BOX->gx = 0;
    BOX->lit = channelFor(REC->dma9[0], 3u);
    if (BOX->lit) BOX->lit |= W->powcnt1 & 0x8000u;
    hopAsk(BOX, HOP_OP_PUT);
    if (!comes && !BOX->shut) gxTake();
    (void)answer();                                            /* written or not: at a Switch its Switch follows and nothing of it sounds again; else its 4 MB are the other's already */
    if (mode == HOP_MODE_LEAVE) return 0u;
    (void)hopAskFor(BOX, HOP_OP_WRAM);
#if HOP_TEST_STAND
    standTest();
#endif
    hopCpuCome(BOX, REC->cpu9, stay());
    for (;;) {}                                                /* reading failed, and the memory is no game's: the second processor starts the console anew */
}
/* What the game last wrote to the second engine's write-only words (sv_watch.h): Home leaves them alone, another game does not. All of them are known, or
 * it would not have waited (hop7.c cannot); of one that a list writes line by line, the top line's. */
static void notesBack(void)
{
    const HsvTop *top = (const HsvTop *)((const volatile HsvImageHeader *)HSV_BASE)->top;
    const HsvWatch *w = top ? top->state : NULL;
    if (!w || !w->on) return;
    for (uint32_t o = 0x10u; o < 0x56u; o += 2u) if (w->known[o] && w->known[o + 1u]) R16(0x04001000u + o) = (uint16_t)(w->value[o] | w->value[o + 1u] << 8);
}
#define HUD ((volatile HsvHud *)UNC(HSV_LINK_BASE + HSV_HUD_OFFSET))
static uint32_t (*hold)[4];                                    /* what the visit's end writes back into the channel that sends the picture that stands; 0: none does */
static uint32_t holdOf, block, subBright, form, keeps;                /* block: the one the main picture stands in while the game plays, + 1, and nothing is sent (blockFor). form: stands(). keeps: Home stays: its place for the photo's rows */
/* in the game that has come, its memory map in place. bright: its two brightness words as the visit's end will write them. dma: what its four channels
 * held when it was paused, and will again. Its card store is empty. If Home's last pictures stand, they go on standing (hopLeave); else it is dark, and
 * the real brightness goes to the piece that brings its pictures up while it plays (home_hud.h rise). */
static uint32_t hopCome(uint32_t dtcm, uint32_t *bright, const HsvCe9Link *ce9, uint32_t (*dma)[4], uint32_t *kept)
{
    keeps = BOX->keeps;
    if (keeps) copy(kept, BOX->kept, 4u * HOP_KEPT_WORDS);
    subBright = bright[1];
    form = stands();
    holdOf = form ? channelFor(dma[0], 4u) : 0u;
#if !HOP_TEST_STAND
    if ((R16(0x04000304u) ^ W->powcnt1) & 0x8000u) holdOf = 0;
#endif
    block = holdOf ? blockFor() : 0u;
    hold = holdOf ? dma + --holdOf : 0;                        /* (with a block nobody writes there) */
    HUD->rise = HSV_A7_HUD | 1u;
    if (!hold) {
        HUD->riseTo[0] = (uint16_t)bright[0]; HUD->riseTo[1] = (uint16_t)bright[1];
        bright[0] = bright[1] = HGA_HW_BRIGHT_BLACK;
    }
    for (uint32_t i = 0; i < ce9->cacheSlots; ++i) ce9->cacheDescriptor[i] = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < HSV_CACHESNAP_SLOTS; ++i) ((uint32_t *)HSV_RES_CACHESNAP)[i] = 0xFFFFFFFFu;
    chipsGive(REC);
    if (!hold) notesBack();
    copy((volatile uint32_t *)0x01FF8000u, (const volatile uint32_t *)UNC(HOP_TCM_AT), 0x8000u);
    copy((volatile uint32_t *)(dtcm & 0xFFFFF000u), (const volatile uint32_t *)UNC(HOP_TCM_AT + 0x8000u), 0x4000u);
    BOX->op = 0;
    return keeps != 0u;
}
/* The repeating transfers, anew at each blank's start: whoever copies looks here often enough. */
static void again(volatile HsvPresentState *ps)
{
    for (volatile HsvRearm *r = ps->rearm; r->cntHigh; ++r) { R16(r->cntHigh) = r->value & 0x7FFFu; R16(r->cntHigh) = (uint16_t)r->value; }
}
static void look(volatile HsvPresentState *ps)
{
    static bool in;
    const bool now = R16(0x04000006u) >= 192u;
    if (now && !in) again(ps);
    in = now;
}
static void upTo(volatile HsvPresentState *ps, uint32_t line) { do look(ps); while (R16(0x04000006u) != line); look(ps); }
static void bring(uint32_t to, uint32_t from, uint32_t bytes) { if (keeps) trade(to, from, bytes); else blocks(to, from, bytes); }      /* the game's to its place; and Home's to where the game's was, if it stays */
static void put(volatile HsvPresentState *ps, uint32_t to, uint32_t from, uint32_t kib) { for (; kib; kib -= 16u, to += 0x4000u, from += 0x4000u) { bring(to, from, 0x4000u); look(ps); } }
/* While a picture is sent, only between two of them, and never into the next one: whoever fills the bus else is in the way of its first dots of a row. */
static void putDark(volatile HsvPresentState *ps, uint32_t to, uint32_t from, uint32_t kib)
{
    for (; kib; kib -= 4u, to += 0x1000u, from += 0x1000u) { uint32_t v; do { look(ps); v = R16(0x04000006u); } while (v < 192u || v >= 244u); blocks(to, from, 0x1000u); }
}
ARM static void forget(uint32_t at, uint32_t bytes)            /* what the caches know of it */
{
    for (const uint32_t end = at + bytes; at < end; at += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1\n mcr p15, 0, %0, c7, c5, 1" : : "r"(at));
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r"(0));
}
_Static_assert(sizeof(HsvStill) == 32u && offsetof(HsvStill, from) == 4u, "a line, and the code behind it");
/* THE WAY BACK UNDER THE PICTURES THAT STAND, instead of sv_main.c hwLeave: true if it was taken. All that no screen shows first; then the main one's
 * picture is copied to main memory, and the second one's is overwritten behind the beam; in one blank the second engine is the game's and the main one
 * shows the copy; then its block, between the pictures. A Home that stays gets all of its own picture memory put aside but these two pictures. */
static uint32_t hopLeave(volatile void *present, uint32_t *ie)
{
    static const uint16_t scrolls[4] = { 0x14u, 0x16u, 0x18u, 0x1Au };
    static const uint8_t kib[9] = { 128, 128, 128, 128, 64, 16, 16, 32, 16 }, reg[9] = { 0, 1, 2, 3, 4, 5, 6, 8, 9 };
    volatile HsvPresentState *ps = present;
    if (!hold || W->magic != 0x31415748u) return 0u;
    ps->rearm[0].cntHigh = 0;
    if (W->flags & (HW_F_MEASURED | HW_F_UNKNOWN)) for (unsigned i = 0; i < 4u; ++i) R16(0x04000000u + scrolls[i]) = W->flags & HW_F_MEASURED ? W->scroll[i] : 0u;
    R32(0x04000064u) = W->dispcap & 0x7FFFFFFFu;
    uint32_t at = 0;
    for (unsigned k = 0; k < 9u; at += (uint32_t)kib[k++] << 10) if (k != 1u && (form == 1u ? k != 2u : k < 7u)) { R8(0x04000240u + reg[k]) = 0x80; put(ps, 0x06800000u + at, HSV_HW_VIDEO + at, kib[k]); }
    put(ps, 0x06838000u, HSV_HW_VIDEO + 0x38000u, 32u);        /* the ends of blocks B and C, behind the pictures */
    if (form == 1u) put(ps, 0x06218000u, HSV_HW_VIDEO + 0x58000u, 32u);
    /* the block that carries the main picture meanwhile, if it is not B: its own first 96 KB lie where Home's place for rows is if Home stays (Home's are aside), else where they are */
    const uint32_t q = block ? block - 1u : 1u, carries = 0x06800000u + 0x20000u * q;
    uint32_t own = HSV_HW_VIDEO + 0x20000u * q;
    if (block) for (uint32_t o = 0x06820000u; o < 0x06820000u + HGA_FRAME_BYTES; o += 4u) { R32(o) = (R32(o) | 0x8000u) & 0x7FFFFFFFu; if (!(o & 0xFFFu)) look(ps); }      /* (sweep) */
    if (q != 1u) { if (keeps) { blocks(keeps, carries, HGA_FRAME_BYTES); own = keeps; look(ps); } blocks(carries, 0x06820000u, HGA_FRAME_BYTES); look(ps); }
    const uint32_t copyAt = q != 1u ? HSV_HW_VIDEO + 0x20000u : keeps ? keeps : HSV_HW_VIDEO;
    if (q == 1u) for (uint32_t o = 0; o < HGA_FRAME_BYTES; o += 0x4000u) { blocks(UNC(copyAt) + o, 0x06820000u + o, 0x4000u); look(ps); }
    bring(0x05000000u, HSV_HW_PALETTE, 0x400u);
    bring(0x07000000u, HSV_HW_OAM, 0x400u);
    const uint32_t c = 0x040000B0u + 12u * holdOf;
    if (!block) { R32(c) = (*hold)[0] = copyAt; R32(c + 4u) = (*hold)[1] = 0x04000068u; R16(c + 8u) = (uint16_t)HSV_HOLD_CNT;
    (*hold)[2] = HSV_HOLD_CNT; }
    const HsvRearm ours = { c + 10u, HSV_HOLD_CNT >> 16, 0 };
    /* the second screen's picture is overwritten behind the beam, 16 rows at a time; the last ones and all the rest in the blank */
    upTo(ps, 0);
    const uint32_t wide = form == 1u ? 512u : 256u, its = HSV_HW_VIDEO + (form == 1u ? 0x40000u : 0x98000u);
    for (uint32_t row = 0; row < 192u; row += 16u) { while (R16(0x04000006u) < row + 16u) {} blocks(0x06200000u + wide * row, its + wide * row, 16u * wide); }
    R32(0x04001000u) = HGA_HW_DISPCNT_ENTRY;
    bring(0x05000400u, HSV_HW_PALETTE + 0x400u, 0x400u);
    bring(0x07000400u, HSV_HW_OAM + 0x400u, 0x400u);
    for (unsigned k = 0; k < 9u; ++k) if (k != 1u && k != q) R8(0x04000240u + reg[k]) = W->vramcnt[k];
    for (unsigned e = 0; e < 2u; ++e) {
        const uint32_t b = 0x04000000u + 0x1000u * e;
        for (unsigned n = 0; n < 4u; ++n) R16(b + 0x08u + 2u * n) = W->bgcnt[e][n];
        R16(b + 0x48u) = W->winin[e]; R16(b + 0x4Au) = W->winout[e]; R16(b + 0x50u) = W->bldcnt[e]; R16(b + 0x52u) = W->bldalpha[e];
    }
    notesBack();
    R16(0x0400106Cu) = (uint16_t)subBright;
    R32(0x04001000u) = W->dispcnt[1];
    R32(0x04000000u) = block ? (W->dispcnt[0] & ~0x000F0000u) | 0x00020000u | q << 18 : W->dispcnt[0] | 0x00030000u;      /* the main one's comes from its block or from main memory from here on */
    R16(0x04000304u) = W->powcnt1;
    unsigned n = 0;
    for (; W->rearm[n].cntHigh && n + 1u < HSV_REARM_MAX; ++n) ps->rearm[n] = W->rearm[n];
    if (block) {
        ps->rearm[n].cntHigh = 0;
        again(ps);
        if (q != 1u) { blocks(0x06820000u, HSV_HW_VIDEO + 0x20000u, HGA_FRAME_BYTES); R8(0x04000241u) = W->vramcnt[1]; blocks(UNC(copyAt), carries, HGA_FRAME_BYTES); }
        HsvStill *s = (HsvStill *)UNC(its);
        extern const uint32_t stillFrom[], stillTo[];
        const uint32_t bytes = 4u * (uint32_t)(stillTo - stillFrom);
        W->magic = 0;
        copy((volatile uint32_t *)UNC(its + sizeof *s), stillFrom, bytes);
        R8(0x04000240u + q) = STILL_MARK;                      /* before the first look, or it takes our 80 for the game's */
        *s = (HsvStill){ .go = (uint32_t (*)(HsvStill *, uint32_t, uint32_t))(its + sizeof *s), .from = own, .copy = copyAt, .block = carries, .mode = W->dispcnt[0] & 0x000F0000u, .q = (uint8_t)q, .cnt = W->vramcnt[q], .least = 4u };
        forget(its, sizeof *s + bytes);
        if (!SCENE) {                                          /* its picture is whole: at once */
            s->irq = 7u;                                       /* (nothing runs: no interrupt) */
            (void)stillGo(s, 0, 1u);
            R32(0x04000064u) = W->dispcap;
            again(ps);
            HUD->rise = 0;
            return 1u;
        }
        /* looked at from the game's first row on: else the first look waits for an interrupt of the game's, and one that goes on in the blank and sets the block at once is
         * black for a whole picture (Harvest Moon DS). ie: the word the supervisor gives back last; the display's is back already */
        s->irq = 4u | (R16(0x04000004u) >> 4 & 1u) | (*ie & 2u);
        R16(0x04000004u) |= 0x10u;
        *ie |= 2u;
        HUD->rise = HSV_A7_HUD | 1u | 2u;                      /* and the stub that lets us hear an interrupt has to know: the ARM7 gives it this word when the visit is over */
        HUD->riseTo[1] = HSV_HOLD;
        HUD->riseTo[0] = HSV_STILL_HOW(its);
        return 1u;
    }
    ps->rearm[n] = ours; ps->rearm[n + 1u].cntHigh = 0;
    again(ps);
    R8(0x04000241u) = 0x80;
    putDark(ps, 0x06820000u, HSV_HW_VIDEO + 0x20000u, 96u);
    R8(0x04000241u) = W->vramcnt[1];
    W->magic = 0;
    HUD->riseTo[1] = HSV_HOLD;
    HUD->riseTo[0] = HSV_HOLD_HOW(holdOf, 4u);
    return 1u;
}
/* A visit ends by HGA_EXIT_* `code`: what is to be done (HOP_MODE_*, 0 nothing)? Only what Home has asked for. No save is under way and none was written
 * in the last second: a choice was only taken under that (hopMay), and at a Switch the way out itself has looked (home_exit.h). */
static uint32_t hopWants(uint32_t code)
{
    if (BOX->may == HOP_MAY_GO) { BOX->state = HOP_ST_DONE; BOX->op = HOP_OP_AHEAD; while (!BOX->said) {} }
    if (BOX->going) {                                          /* it may have been made in the very turn in which Home ended: so asked here, with everything at rest; and the rest of its memory comes now */
        BOX->state = HOP_ST_DONE;
        BOX->op = HOP_OP_AHEAD;
        while (BOX->going && BOX->done < HOP_DONE) {}
        BOX->op = HOP_OP_NONE;
        turns();
        if (BOX->going) return HOP_MODE_SWAP;                  /* (else: the mark could not be written; nothing has come, and all is as if nobody had asked) */
    }
    return code == HGA_EXIT_SWITCH && BOX->mode == HOP_MODE_LEAVE ? HOP_MODE_LEAVE : 0u;
}
extern void hsvHop7(void);
/* The game has been written for a Switch, and the Switch does not take place: it goes on here, so it does not wait there. */
static void hopBack(void)
{
    volatile HsvLinkRomReq *q = (volatile HsvLinkRomReq *)UNC(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romReq));      /* lent once more (sv_hop.c) */
    BOX->step = 0;
    q->pad[0] = (uint32_t)hsvHop7;
    hopAsk(BOX, HOP_OP_BACK);
    chipsGive(REC);
    notesBack();
    BOX->op = HOP_OP_NONE;
    q->pad[0] = 0;
    turns();
}
__attribute__((section(".head"), used)) static const HopCode head = { HOP_CODE_MAGIC, HOP_CODE_BYTES, hopGo, hopCome, hsvHop7, hopBack, hopWants, hopLeave };

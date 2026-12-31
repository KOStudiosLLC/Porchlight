/* sv_hop.c - HOME_HOP=1, a TRIAL (home_hop.h): what the supervisor itself has of a game that is written to the card whole and taken from there
 * again: it asks the card whether a hop is wanted, and if so has the code for it read into memory lent to Home (homehop/). */
#if HOME_HOP
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "home_supervisor.h"
#include "home_hop.h"
#pragma GCC optimize ("Os")                    /* the image is full to the last line, and nothing here is in a hurry */
#define UNC(a) ((a) + 0x0A000000u)            /* the same memory past the cache */
#define R16(a) (*(volatile uint16_t *)(a))
#define R32(a) (*(volatile uint32_t *)(a))
_Static_assert(HSV_LINK_BASE + offsetof(HsvLink, romReq) + offsetof(HsvLinkRomReq, pad) == 0x02AE80D4u, "sv_hop7.s HOP_LENT");
_Static_assert(HSV_LINK_BASE + HOP_FILES_AT + offsetof(HopFiles, code) == HOP_CODE_WORD, "sv_hop7.s");
#define BOX  ((HopBox *)UNC(HOP_BOX_AT))
extern void hop7Look(void);
extern uint32_t hopAskFor(volatile HopBox *box, uint32_t op);
_Static_assert(offsetof(HsvCe9Link, cacheCounter) == offsetof(HsvCe9Link, cacheDescriptor) + 4u && offsetof(HsvCe9Link, cacheBlockSize) == offsetof(HsvCe9Link, cacheDescriptor) + 16u, "HopBox.store");

static void lend(uint32_t what)
{
    volatile HsvLinkRomReq *q = (volatile HsvLinkRomReq *)UNC(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romReq));
    q->pad[1] = HOP_BOX_AT;
    q->pad[0] = what;
}
static __attribute__((noinline)) void loopsPass(void)
{
    const volatile HsvLink *L = (const volatile HsvLink *)UNC(HSV_LINK_BASE);
    for (const uint32_t from = L->a7.loops; L->a7.loops - from < 3u;) {}
}
/* A visit begins, and the card store has let go of the piece at HOP_AHEAD_AT: the second processor looks by itself whether a hop is wanted on this
 * card, reads the code for it and begins to write (hop7.c ahead). Nobody waits for it here. */
static bool ours;                              /* the page at BOX is this visit's; else it is the game's card store */
bool hopComes(void) { return ours && BOX->may == HOP_MAY_GO; }
bool hopGoes(void) { return ours && BOX->going; }               /* chosen: Home's last pictures stand from here on */
/* The game that was started goes on out of its place instead (`go`, asked once), in the visit before its first instruction or a hidden one: Home is not
 * called. Never at the player's own POWER, minutes later: what has been played since would be gone. */
void hopAhead(bool hidden, bool early, const HsvCe9Link *ce9)
{
    volatile uint32_t *go = &((volatile HopFiles *)UNC(HSV_LINK_BASE + HOP_FILES_AT))->go;
    const uint32_t comes = early ? *go : 0u;
    *go = 0;
    if (hidden && !comes) return;
    ours = true;
    volatile uint32_t *b = (volatile uint32_t *)BOX;
    for (unsigned i = 0; i < 0x400u; ++i) b[i] = 0;
    if (ce9) for (unsigned i = 0; i < 5u; ++i) BOX->store[i] = ((const uint32_t *)&ce9->cacheDescriptor)[i];
    hopAskFor(BOX, HOP_OP_NONE);                               /* the game's memory as it is, in main memory */
    if (comes) BOX->may = HOP_MAY_GO;
    BOX->op = HOP_OP_AHEAD;
    lend((uint32_t)hop7Look);
}
/* Home has ended: nothing more of it is written, whatever comes next; unless the choice is made. (Made and taken back: not before all of the game is there again. Home waits for that too.) */
void hopStill(void) { if (ours && !BOX->going && !hopComes()) { while (BOX->done) {} BOX->op = HOP_OP_NONE; } }
/* POWER is held (ce7): the running game is to wait, as Home asks for it before another one starts. false: it can not. */
bool hopKeep(void)
{
    volatile HomeGuestSd *sd = (volatile HomeGuestSd *)UNC(HSV_RES_SD);
    if (!ours) return false;
    while (sd->req.seq != sd->rep.seq) {}
    sd->req.op = HGA_SD_HOP_KEEP; sd->req.sector = 0; sd->req.buffer = 0;
    const uint32_t seq = sd->req.seq + 1u;
    sd->req.seq = seq;
    while (sd->rep.seq != seq) {}
    return sd->rep.status == HGA_SD_OK && !sd->rep.sectors;
}
/* Has the game told the 3D chip half of something? Then nothing could be asked of the chip nor given to it, and the game can not wait. Two such moments:
 * - A polygon lacks corners. On a console the chip calls itself busy as long as they are missing (Test 3, 26 Dec 2026). It does so too while a picture change waits for
 *   the blank, and a game that asks for one in its own blank handler is always met like that: so stand until the blank has come, and 48 rows for what was
 *   sent behind the change. Still busy: a polygon.
 * - A list's word has come (04000400), numbers of it have not. No register tells, and on a console every command written to its own address is lost meanwhile
 *   (rounds 29 to 32). So: the test of a direction, which changes nothing but its result, with one direction and then the opposite one. The same result twice:
 *   they were lost. (Directions that are all 0: no game that sends lists.) */
static __attribute__((noinline)) bool chipHalf(void)
{
    const volatile uint32_t *m = (const volatile uint32_t *)0x04000680u;
    const volatile uint16_t *is = (const volatile uint16_t *)0x04000630u;      /* (in halves: the emulator gives 0 for a whole word of it) */
    if ((R16(0x04000304u) & 0xCu) != 0xCu) return false;
    for (bool drawn = false; R32(0x04000600u) & (1u << 27 | 1u << 14 | 1u);) {
        const uint32_t row = R16(0x04000006u);
        if (row < 192u) drawn = true; else if (drawn && row >= 240u) return true;
    }
    if (!(m[0] | m[1] | m[2])) return false;
    uint32_t was = 0;
    for (uint32_t v = 0x1FFu;; v = 0x201u) {
        R32(0x040005C8u) = v;
        for (uint32_t n = 3000u; n && R32(0x04000600u) & (1u << 27 | 1u); --n) {}
        const uint32_t now = is[0] + ((uint32_t)is[1] << 16) + ((uint32_t)is[2] << 8);
        if (v == 0x201u) return now == was;
        was = now;
    }
}
/* The game sends the rest itself: the visit begins at the next blank, or at the eighth look in any case, and then this game can not wait this time (hopMay). */
bool hopLater(void)
{
    static uint8_t tries;
    return tries = chipHalf() ? (tries + 1u) & 7u : 0u;
}
/* (and room for the test's own polygons and corners: homehop/source/hopgx.c, the same limits) */
void hopMay(bool may)
{
    if (!ours || hopComes()) return;
    const bool half = chipHalf();
    const uint32_t full = R32(0x04000604u);
    BOX->may = half || (full & 0xFFFu) > 1900u || (full >> 16 & 0x1FFFu) > 5700u ? 2u : may;
}
/* The visit ends. What does this card's mark ask for (HOP_MODE_*)? A piece on its way is whole when three turns have passed. */
uint32_t hopLook(void)
{
    if (!ours) return 0u;
    if (hopComes()) while (BOX->state < HOP_ST_DONE) {}           /* the code for it comes only now */
    BOX->op = HOP_OP_NONE;
    loopsPass();
    while (BOX->state == HOP_ST_BUSY) {}
    if (!BOX->mode || ((const volatile HopCode *)UNC(HOP_CODE_AT))->magic != HOP_CODE_MAGIC) return 0u;
    hopAskFor(BOX, HOP_OP_NONE);
    return BOX->mode;
}
void hopEnd(void) { lend(0); loopsPass(); ours = false; }
#endif

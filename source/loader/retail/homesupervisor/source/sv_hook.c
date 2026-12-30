/* sv_hook.c - the short way of a transfer that is of no interest to the watch.
 *
 * Transfers go past the protection unit, so the write watch stands in the game's library routine that starts them (sv_watch.c hook):
 * the store of the control word there is a branch to us. hsvWatchHook does that store with every register put aside, some 90 cycles with
 * the way there, and then asks whether the transfer goes into the second engine's page. A game may start 400 in a picture, nearly all
 * of them for the 3D engine: 2 % of its time, and one that just fits its picture loses every twentieth (Insecticide, 285 steps -> 270).
 * So each place has sixteen instructions of its own (two lines of the cache) that ask first, with two registers: neither a start at each
 * line's end nor a destination in the page, then the store is done and the game goes on. Else hsvWatchHook, as if it had come at once. */
#include "sv_lines.h"

#define SMALL __attribute__((noinline, optimize("Os"), target("thumb")))      /* once a game: room counts, not time */
uint32_t hsvWays[HSL_WAYS][16] __attribute__((section(".keep"), aligned(32)));      /* (behind the image, where there is room; nobody reads it before hsvPlace has written it) */

/* v: the register of the control word, b: of the channel, d: of the destination. r7 and r9 are none of them in any of 386 game files. */
static const uint32_t way[16] = {
    0xE92D0280u,                             /*    stmfd sp!, {r7, r9} */
    0xE10F9000u,                             /*    mrs   r9, cpsr */
    0xE200743Au,                             /*    and   r7, v, #0x3A000000    (hsvWatchHook asks the same two things) */
    0xE3570412u,                             /*    cmp   r7, #0x12000000       one for each line, wherever it goes */
    0xE1A07200u,                             /*    mov   r7, d, lsl #4         or: ldr r7, [b, #4] */
    0xE1A07827u,                             /*    mov   r7, r7, lsr #16           mov r7, r7, lsr #12 */
    0xE2277001u,                             /*    eor   r7, r7, #1 */
    0x13570901u,                             /*    cmpne r7, #0x4000           or into 0x04001000 */
    0x0A000003u,                             /*    beq   13 */
    0xE128F009u,                             /*    msr   cpsr_f, r9 */
    0xE8BD0280u,                             /*    ldmfd sp!, {r7, r9} */
    0,                                       /*    the store */
    0,                                       /*    b     where the routine goes on */
    0xE128F009u,                             /* 13 msr   cpsr_f, r9 */
    0xE8BD0280u,                             /*    ldmfd sp!, {r7, r9} */
    0,                                       /*    b     the long way */
};
SMALL static uint32_t branch(const volatile uint32_t *from, uint32_t to) { return 0xEA000000u | (to - (uint32_t)from - 8u) << 6 >> 8; }
/* Place k: c is its long way in the pill (sv_watch.c hookCode), its last word where the routine goes on; hook is hsvWatchHook.
 * The destination, "str d, [b, #4]", was stored one instruction before, or two with "ldr r, =" between them (1225 places and 368);
 * d still has it, or that load has gone over it (180 places): then it is read from the channel. The watch puts the branch there (sv_watch.c). */
SMALL void hsvPlace(uint32_t k, uint32_t *c, uint32_t hook)
{
    const volatile uint32_t *const at = (const volatile uint32_t *)(c[3] - 4u);
    uint32_t *const q = hsvWays[k];
    const uint32_t store = *at, v = store >> 12 & 15u, b = store >> 16 & 15u, before = at[-1];
    uint32_t d = before >> 12 & 15u;
    if ((before & 0xFFFF0FFFu) != (0xE5800004u | b << 16)) {
        const uint32_t r = d;
        d = at[-2] >> 12 & 15u;
        if (before >> 16 != 0xE59Fu || r == d || r == b) d = 16u;
    }
    c[0] = 0xE92DDFFFu;                      /* stmfd sp!, {r0-r12, lr, pc}: the last is only room for the way back */
    c[1] = branch(&c[1], hook) | 1u << 24;   /* (bl) */
    c[2] = store;                            /* for hsvWatchHook to read: the store that stood there; behind it lies where the routine goes on */
    for (uint32_t i = 0; i < 16u; ++i) q[i] = way[i];
    q[2] |= v << 16;
    if (d < 16u) q[4] |= d;
    else {
        q[4] = 0xE5907004u | b << 16;
        q[5] = 0xE1A07627u;
    }
    q[11] = store;
    q[12] = branch(&q[12], c[3]);
    q[15] = branch(&q[15], (uint32_t)c);
    if ((1u << v | 1u << b | 1u << d) & 0xA280u) q[0] = branch(q, (uint32_t)c);      /* one of the two after all, or r13, r15: the long way for all */
}

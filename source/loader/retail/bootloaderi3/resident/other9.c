/*
 * other9.c - what only homebrew needs of the first processor. The larger part: a program that shows the main unit's picture through the second unit (GBA emulators). First processor; called by
 * the resident part (homekeeper/source9/k9_main.c) through KprHeader.other, on its stack, with interrupts off. A game has none.
 *
 * The main unit draws for the lower screen, which its brightness keeps black, and captures every picture into block C or D
 * in turn; the second unit shows the block before, on the upper screen, as twelve bitmap sprites, moved to the middle. Home
 * takes the main unit's screen for the program's picture: it would find black.
 * So the pause is at a blank before the program's handler has run: the block just captured is whole and nobody shows it yet.
 * Its picture is moved within the block to where the sprites would show it, and the main unit shows that block on the upper
 * screen, the units and their brightnesses exchanged. For Home and its supervisor this is then a program whose picture lies
 * in a block of its own (S->turnA, sv_turn9.h). At the end the picture goes back to its place in the block behind the
 * display's beam, in the last frame before the program goes on: that shows the same picture next, by itself.
 *
 * The capture goes to the block's row 128 and on, and from its end to its start; the picture is 240 x 160.
 */
#include <stdbool.h>
#include <stdint.h>
#include "home_supervisor.h"
#include "sv_watch.h"
#include "k9_state.h"
#include "home_brew.h"
#include "home_brewsave.h"

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define R_DISPCNT_A  0x04000000u
#define R_DISPCNT_B  0x04001000u
#define R_DISPSTAT   0x04000004u
#define R_VCOUNT     0x04000006u
#define R_MBRIGHT_A  0x0400006Cu
#define R_MBRIGHT_B  0x0400106Cu
#define R_DISPCAPCNT 0x04000064u
#define R_POWCNT1    0x04000304u
#define R_IE         0x04000210u
#define R_IF         0x04000214u
enum { TURN_NONE, TURN_WAIT, TURN_TAKE };                       /* sv_turn9.h */
#define OTHER_X     8u
#define OTHER_Y     16u
#define OTHER_BYTES 480u                /* a row of the picture */
#define OTHER_FRAMES 16u                /* so long it is waited for (as HW_TURN_FRAMES) */
static uint32_t other;                                          /* 0, or the block's address (0x06840000, 0x06860000) */
static uint32_t otherB;                                         /* the second unit's control word: it shows nothing but its black meanwhile */

__attribute__((target("arm"), noinline)) static void lineForget(const volatile void *p)
{
    __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" : : "r"((uint32_t)p & ~31u) : "memory");
}
/* the data cache written back and empty (sv_start.s hsvDcFlushAll) */
__attribute__((target("arm"), noinline)) static void flush(void)
{
    for (uint32_t way = 0; way < 4u; ++way)
        for (uint32_t line = 0; line < 1024u; line += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c14, 2" : : "r"(way << 30 | line) : "memory");
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r"(0) : "memory");
}

static unsigned otherMoment(HsvState *S)
{
    const uint32_t a = REG32(R_DISPCNT_A), b = REG32(R_DISPCNT_B), cap = REG32(R_DISPCAPCNT), pw = REG16(R_POWCNT1), z = (cap >> 16) & 3u;
    const uint32_t mA = REG16(R_MBRIGHT_A), mB = REG16(R_MBRIGHT_B), mine = REG8(0x04000240u + z) & 0x87u, theirs = REG8(0x04000240u + (z ^ 1u)) & 0x87u;
    other = 0;
    if ((cap & 0x603C0000u) != 0x00380000u || z < 2u || (pw & 0x0203u) != 0x0203u || (a & 0x00030080u) != 0x00010000u ||
        (b & 0x000310E0u) != 0x00011020u || (mine | 4u) != 0x84u || (theirs | 4u) != 0x84u ||
        (mA & 0xC01Fu) < 0x8010u || (mA & 0xC000u) != 0x8000u || ((mB >> 14) && (mB & 31u))) return TURN_NONE;
    const volatile uint16_t *o = (const volatile uint16_t *)0x07000400u;    /* its first sprite: the block's row 128, 64 x 64, here */
    if ((o[0] & 0xDFFFu) != (0x0C00u | OTHER_Y) || (o[1] & 0xF1FFu) != (0xC000u | OTHER_X) || (o[2] & 0x3FFu) != 0x200u) return TURN_NONE;
    if (!(REG32(R_IE) & 1u) || !(REG16(R_DISPSTAT) & 8u)) return TURN_NONE;
    HsvLink *L = (HsvLink *)HSV_LINK_BASE;
    lineForget(&L->a7x);
    const uint32_t waited = L->a7x.waitFrames;
    /* (the block Home's own photo pieces go to: the other one's turn, a blank later) */
    const uint32_t taken = (S->turnTaken >> ((pw & 0x8000u) ? 4u : 0u)) & 15u;
    /* (the blocks as they are between two exchanges, too: in the middle of one it is still such a program) */
    if (REG16(R_VCOUNT) < 192u || !(REG32(R_IF) & 1u) || (cap & 0x80000000u) || mine != 0x80u || theirs != 0x84u || (taken == z && waited < 4u))
        return waited >= OTHER_FRAMES ? TURN_NONE : TURN_WAIT;
    S->turnA = a;
    other = 0x06800000u + z * 0x20000u;
    return TURN_TAKE;
}

__attribute__((target("arm"), noinline)) static void rowCopy(uint32_t to, uint32_t from)
{
    uint32_t n = OTHER_BYTES;
    __asm__ volatile (
        "1: ldmia %1!, {r3-r8, r12, lr}\n"
        "   subs  %2, %2, #32\n"
        "   stmia %0!, {r3-r8, r12, lr}\n"
        "   bne   1b\n"
        : "+r"(to), "+r"(from), "+r"(n) : : "r3", "r4", "r5", "r6", "r7", "r8", "r12", "lr", "cc", "memory");
}
static void rowBlack(uint32_t at, uint32_t words) { while (words--) { REG32(at) = 0x80008000u; at += 4u; } }
/* n rows to where they are shown */
static void rowsOut(uint32_t to, uint32_t from, uint32_t n)
{
    for (; n--; ++to, ++from) {
        const uint32_t d = other + to * 512u;
        rowCopy(d + 2u * OTHER_X, other + from * 512u);
        rowBlack(d, OTHER_X / 2u);
        rowBlack(d + 2u * OTHER_X + OTHER_BYTES, OTHER_X / 2u);
    }
}
/* and back; a row the screen shows only when the beam is through with it */
static void rowsBack(uint32_t to, uint32_t from, uint32_t n)
{
    for (; n--; ++to, ++from) {
        if (to < 192u) while (REG16(R_VCOUNT) < to || (REG16(R_VCOUNT) == to && !(REG16(R_DISPSTAT) & 2u))) {}
        rowCopy(other + to * 512u, other + from * 512u + 2u * OTHER_X);
    }
}
static void otherExchange(HsvState *S, bool back)               /* S: the brightnesses as the program has them */
{
    REG16(R_POWCNT1) = (uint16_t)(REG16(R_POWCNT1) ^ 0x8000u);
    REG16(R_MBRIGHT_A) = (uint16_t)(back ? S->mbA : S->mbB);
    REG16(R_MBRIGHT_B) = (uint16_t)(back ? S->mbB : S->mbA);
    REG32(R_DISPCNT_A) = back ? S->turnA : (2u << 16) | (((other >> 17) & 3u) << 18);
    if (back) {
        REG32(R_DISPCNT_B) = otherB;
        S->turnA = other = 0;
    } else {
        otherB = REG32(R_DISPCNT_B);
        REG32(R_DISPCNT_B) = 0x00010000u;
    }
}
/* The order: no row is written before it was read. */
static void otherOut(HsvState *S)
{
    flush();                                            /* (should the program's map let these addresses be cached) */
    rowsOut(32u, 144u, 96u);
    rowsOut(144u, 0u, 32u);
    rowsOut(16u, 128u, 16u);
    rowsOut(128u, 240u, 16u);
    rowBlack(other, OTHER_Y * 128u);
    rowBlack(other + 176u * 512u, OTHER_Y * 128u);
    flush();
    while (REG16(R_VCOUNT) < 192u || REG16(R_VCOUNT) > 260u) {}
    otherExchange(S, false);
}
/* The way back. What the screen does not show, at any time: */
static void otherBackHidden(void)
{
    flush();
    rowsBack(240u, 128u, 16u);
    rowsBack(192u, 80u, 48u);
}
/* Then from the start of a frame, with GO said: does the second processor go on in the next one? It says so at once. */
static bool otherLater(const HsvState *S)
{
    HsvLink *L = (HsvLink *)HSV_LINK_BASE;
    do lineForget(&L->a7x); while (L->a7x.exitSeq != S->lastSeq && REG16(R_VCOUNT) < 128u);
    return L->a7x.exitSeq == S->lastSeq && L->a7x.frames && L->a7x.resumeFrame;
}
/* In the last frame, behind the beam: up to line 190 all but the last two rows. */
static void otherBackShown(void)
{
    rowsBack(128u, 16u, 16u);
    rowsBack(0u, 144u, 32u);
    rowsBack(144u, 32u, 46u);
}

/* ---- from the program's map (c: hsvCp15Read: the control word, eight regions, what is cached for data and for code, what is buffered, the
 * rights for data and for code) */
static uint32_t bits(uint32_t region) { return ((region >> 1) & 31u) + 1u; }           /* as many address bits lie within it */
static bool apart(uint32_t a, uint32_t b, uint32_t bits) { return bits < 32u && (a ^ b) >> bits; }
static bool mapAllows(const uint32_t *c, uint32_t a)            /* to read, write and run at */
{
    if (!(c[0] & 1u)) return true;
    for (uint32_t n = 8; n-- > 0;) {                            /* the highest region that holds it counts */
        if (!(c[1u + n] & 1u) || apart(a, c[1u + n], bits(c[1u + n]))) continue;
        const uint32_t data = (c[12] >> (4u * n)) & 15u, code = (c[13] >> (4u * n)) & 15u;
        return data >= 1u && data <= 3u && code >= 1u && code <= 6u && code != 4u;
    }
    return false;
}
/* 32 KB of the instruction memory at 0x01FF8000 (newest library) or at 0x01000000 (those before) */
static uint32_t place(const uint32_t *c)
{
    static const uint32_t at[3] = { 0x01FFFC00u, 0x01007C00u, 0x00007C00u };
    for (uint32_t i = 0; i < 3u; ++i) if (mapAllows(c, at[i])) return at[i];
    return 0;                                                   /* the timers are stopped and started again plainly */
}
/* A region that says nothing else than region 0, the hardware's, if that is made to reach from 0 to 0x0FFFFFFF (or does), with no region between the
 * two that has a part of it. The addresses that had none are no program's to touch. (Whether a store may wait in the write buffer can differ: nobody
 * can tell.) Not if a region that ranks higher has a part of the two pages 0x04000000 and 0x04001000. */
static uint32_t lend(const uint32_t *c)
{
    const uint32_t kept = c[9] | c[10], narrow = c[1] == 0x04000033u ? LEND_WIDE : 0u;
    if ((!narrow && c[1] != 0x3Fu) || (kept & 1u)) return 0;
    for (uint32_t k = 7; k > 0; --k) {
        const uint32_t r = c[1u + k], size = bits(r), at = r & 0xFFFFF000u;
        if (r & 1u) {
            if (!apart(at, 0x04000000u, size > 13u ? size : 13u)) return 0;
            if ((narrow && at >> 28) || (kept >> k & 1u) || (((c[12] >> (4u * k) ^ c[12]) | (c[13] >> (4u * k) ^ c[13])) & 15u)) continue;
            uint32_t n = k;
            while (--n) {
                const uint32_t b = c[1u + n];
                if ((b & 1u) && !apart(at, b & 0xFFFFF000u, bits(b) > size ? bits(b) : size)) break;
            }
            if (n) continue;
        }
        return k | narrow;
    }
    return 0;
}

extern void brewStill9(const HsvState *S);                      /* lines9.c */
/* An emulator's save memory is not whole for some thousandths of a second (save9.c): Home comes a picture later. Should it stay so, Home comes all the
 * same, and that save is not written. Nor while the game is writing there. */
#define BUSY_FRAMES 120u
extern BrewSave brewSave;
static bool busy(void)
{
    HsvLink *L = (HsvLink *)HSV_LINK_BASE;
    lineForget(&L->a7x);
    lineForget(&L->a7);
    extern bool brewSaveMoves(uint32_t request, uint32_t waited);
    const uint32_t waited = L->a7x.waitFrames;
    return brewSave.busy ? waited < BUSY_FRAMES : brewSaveMoves(L->a7.seq, waited);
}

extern void brewSay(uint32_t what);                     /* say9.c */
/* POWER was held (brew7.c): the save is written, no Home. The other side's way back into the front end ends with the console off. */
static void offNow(void)
{
    extern volatile BrewDone brewDone;
    volatile KprReq *const q = &((volatile KprBox *)KPR_BOX)->req;
    lineForget(&brewDone);
    if (!brewDone.off) return;
    q->op = KPR_LEAVE;
    q->seq = q->seq + 1u;
    flush();
    for (;;) {}
}
uint32_t brewOther9(uint32_t step, HsvState *S)
{
    if (step == OTHER_PLACE) return place(S->cp15Game);
    if (step == OTHER_LEND) return lend(S->cp15Game);
    if (step == OTHER_MOMENT) return busy() ? TURN_WAIT : otherMoment(S);
    if (step == OTHER_STILL) { brewStill9(S); return 0; }
    if (step == OTHER_SAVE) { extern bool brewSaveKeep(void); const bool kept = brewSaveKeep(); offNow(); if (!kept) brewSay(brewSave.loaded ? BREW_SAY_AGAIN : BREW_SAY_SAVE); return 0; }
    if (step == OTHER_FILED) { extern uint32_t brewFiledBack(void); return brewFiledBack(); }
    if (step == OTHER_SAY || step == OTHER_DUMB) { extern void brewSelfStop(bool ours); brewSelfStop(false); offNow(); brewSay(step == OTHER_SAY ? BREW_SAY_CARD : BREW_SAY_DEAD); return 0; }
    if (step == OTHER_DEAD) { brewSay(BREW_SAY_DEAD); return 0; }
    if (!other) return 0;
    switch (step) {
    case OTHER_OUT:    otherOut(S); break;
    case OTHER_HIDDEN: otherBackHidden(); break;
    case OTHER_LATER:  return otherLater(S);
    case OTHER_SHOWN:  otherBackShown(); break;
    case OTHER_LAST:   rowsBack(190u, 78u, 2u); break;
    case OTHER_BACK:   otherExchange(S, true); break;
    }
    return 1;
}

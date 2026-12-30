/* sv_lines.c - see sv_lines.h. The first half runs under the game's memory map, in the console's exception mode. */
#include <stddef.h>
#include "home_supervisor.h"
#include "home_hud.h"
#include "home_trace.h"
#include "sv_lines.h"

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define SMALL __attribute__((noinline, optimize("Os")))
#define ARM __attribute__((noinline, target("arm")))
#define CODE(a) (*(const volatile uint32_t *)(a))

/* ---- the code that stores ------------------------------------------------------------------------------------------ */
#define GROUND 0x400u                        /* the second engine's first colour, 0x05000400, beside the words of its page */
#define HSL_WORDS 44u                        /* the page's halfwords 00 .. 54, then the ground */
#define AT(o) ((o) == GROUND ? HSL_WORDS - 1u : (uint32_t)(o) >> 1)
/* The instruction; where to; where in the row; AT; and what it means for the picture: a bit for each starting point of a turned layer (Run.at),
 * 16 for a word that says which others it needs. */
typedef struct Store { uint32_t from; uint16_t to; uint8_t at, size, cond, i, tells, pad; } Store;
#define T_SHAPE 16u
typedef struct Block {
    uint32_t from, was, before;              /* the changed instruction: its place, what stood there (from 0: not in use); and in the word before it, if that is changed too (Thumb) */
    uint32_t ran;                            /* not 0: a copy ran since somebody last looked (settle); the light one's: the display status and line then */
    uint32_t lit[11];                        /* the numbers the copy loads */
    uint32_t kept[HSL_ROW / 4u];             /* a row by itself: what the last run stored, if that was the light copy's, from line KEEP on */
    uint32_t code[176];                      /* the copy that writes rows; behind it, at `light`, the light one, which only opens the page */
    Store store[HSL_STORES];
    uint8_t stores, thumb;
    uint16_t light;
} Block;
/* The light copy keeps what it stored only at the foot of a picture (it goes into the other copy's stores then, `kept` for a row), and only of a routine
 * that came to another one: at each line's end it would cost the game 1 to 2 % of its time. Who has run last further up has kept nothing. */
#define KEEP 188u
#define ring ((uint8_t *)HSL_RING)
HSV_STATIC_ASSERT(HSL_ROWS * HSL_ROW == 0x2000u && !(HSL_RING & 0x1FFFu), "sv_lines.c: the copy counts down in it with two instructions");
static struct Lines {
    uint32_t row;                            /* the last row written */
    uint32_t first;                          /* the picture (the ARM7's count) in which line 0 or 1 had a run last */
    uint32_t ground;                         /* the first colour as it stood before the run for line 1: line 0's */
    uint32_t full;                           /* rows are being written (lead), */
    uint32_t since;                          /* from this picture on; */
    uint32_t *fence;                         /* the row before the first of them */
    HsvWatch *w;
    uint32_t last;                           /* the picture in which it was last seen that a copy had run */
    Block block[HSL_BLOCKS];
    uint32_t refused[4];                     /* stores whose code is not like that */
    uint32_t refusals;
    uint8_t hot[HSL_WORDS];                  /* 1: a halfword these stores go to (AT) */
    uint16_t notedAt[HSL_WORDS];             /* a store to one of them that came through the watch: the last row then, */
    uint32_t notedIn[HSL_WORDS];             /* its line and that picture (NOW) */
    uint8_t clean[HSL_WORDS];                /* 1: no copy stored it since this word's note: the note is what stands there */
    uint32_t stale;                          /* a bit for each copy that wrote rows since it last kept anything: `kept` is older than they are */
    uint32_t line;                           /* the last row's first word */
} L;
_Static_assert(sizeof L < 4096u, "the copies reach the words before and behind them");
/* The ring goes round after 256 rows, and a picture has some 192 of them: that row is still the one it was if its line is, and the picture is not four older. */
#define NOW(row) (L.first << 9 | (*(const uint32_t *)(const void *)(row) >> 16 & 0x1FFu))
static __attribute__((used, aligned(8))) uint32_t seenStack[160];

ARM static uint32_t pictures(void)
{
    const uint32_t at = HSV_LINK_BASE + HSV_HUD_OFFSET + offsetof(HsvHud, pictures);
    __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"(at) : "memory");
    return REG32(at);
}
ARM static void written(uint32_t from, uint32_t end)           /* out of the data cache; and as code it is read anew */
{
    for (from &= ~31u; from < end; from += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1\n\tmcr p15, 0, %0, c7, c5, 1" :: "r"(from) : "memory");
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
}
ARM static void put32(uint32_t to, uint32_t x) { REG32(to) = x; written(to, to + 4u); }
/* Does the program that this interrupt stopped go on in the room of a jump at first, behind its first instruction? The console's own handler puts that
 * place first on the game's interrupt stack. Its end is 3F80 in the fast data memory, or (382 of 441 games) one word lower, below the library's mark:
 * so it is one of these two words, and the other, a mark or a register, can at most make the jump wait. */
ARM static bool stood(uint32_t first)
{
    uint32_t d;
    __asm__ volatile ("mrc p15, 0, %0, c9, c1, 0" : "=r"(d));
    d = (d >> 12 << 12) + 0x3F78u;
    return REG32(d) - first - 6u < 6u || REG32(d + 4u) - first - 6u < 6u;
}
static __attribute__((used)) bool seenIn(HsvWatch *w, const uint32_t *frame);
static __attribute__((used)) void offIn(void);
extern void hsvFirst(void);                   /* sv_again.s */
static __attribute__((used)) void notedIn(uint32_t o, uint32_t size);
/* (the watch's own stack in that mode is 128 bytes) */
#define ON_STACK(what) __asm__ volatile ("push {r4, lr}\n\tmov r4, sp\n\tldr sp, =seenStack + %c0\n\tblx " what "\n\tmov sp, r4\n\tpop {r4, pc}\n\t.pool" :: "i" (sizeof seenStack))
__attribute__((naked, target("arm"))) static bool seen(HsvWatch *w, const uint32_t *frame) { (void)w; (void)frame; ON_STACK("seenIn"); }
__attribute__((naked, target("arm"))) static void off(void) { ON_STACK("offIn"); }
__attribute__((naked, target("arm"))) static void noted(uint32_t o, uint32_t size) { (void)o; (void)size; ON_STACK("notedIn"); }
#pragma GCC target ("thumb")                 /* what follows runs once in a while: half the room */

/* The registers an instruction names, a bit each; 0: one that may not stand in the stretch (a jump, a list, the stack, another
 * mode, anything not known here). r15 is named by one kind only: a number loaded from behind the code. */
SMALL static uint32_t names(uint32_t x)
{
    const uint32_t n = 1u << (x >> 16 & 15u), d = 1u << (x >> 12 & 15u), s = 1u << (x >> 8 & 15u), m = 1u << (x & 15u), kind = x >> 25 & 7u;
    uint32_t all;
    if ((x >> 28) == 15u) return 0;
    if (kind == 0 && (x & 0x90u) == 0x90u) {
        if (!(x & 0x60u)) { if (x & 0x01000000u) return 0; all = n | d | s | m; }                      /* the multiplications */
        else {
            if (!(x & 0x00100000u) && (x & 0x40u)) return 0;                                           /* two registers at once */
            all = n | d | (x & 0x00400000u ? 0 : m);
        }
    } else if (kind <= 1u) {
        const uint32_t op = x >> 21 & 15u;
        if (op - 8u < 4u && !(x & 0x00100000u)) return 0;                                              /* the status word, bx, ... */
        all = (op == 13u || op == 15u ? 0 : n) | (op - 8u < 4u ? 0 : d) | (kind ? 0 : m | (x & 0x10u ? s : 0));
        if (!all) return 0;
    } else if (kind == 2u || (kind == 3u && !(x & 0x10u))) {
        all = n | d | (kind == 3u ? m : 0);
        if ((x & 0x0F7F0000u) == 0x051F0000u && !(d & 0xA000u)) return d | 0x8000u;                    /* ldr r, [pc, #n] */
    } else return 0;
    return all & 0xA000u ? 0 : all;
}
static uint32_t rel(const uint32_t *at, const uint32_t *var)       /* a word near the code, as a load or store counts from r15 */
{
    const uint32_t d = (uint32_t)var - (uint32_t)at - 8u;
    return d >> 31 ? -d : 0x00800000u | d;
}
#define JUMP(from, to) ((((uint32_t)(to) - (uint32_t)(from) - 8u) >> 2) & 0xFFFFFFu)
/* The instruction at a place; a Thumb one as the ARM one that does the same, flags too (what is not to stand in the stretch: as a jump, 0xEA......) */
SMALL static uint32_t insn(uint32_t at, bool thumb)
{
    if (!thumb) return CODE(at);
    const uint32_t t = REG16(at), op = t >> 11, d = t & 7u, n = t >> 3 & 7u, m = t >> 6 & 7u, i = t >> 6 & 31u, r = t >> 8 & 7u, k = t >> 6 & 15u, load = op & 1u;
    uint32_t x = n << 16 | d << 12, what = 0xA0u;              /* bits 20 to 27 */
    if (op < 3u) what = 0x1Bu, x = d << 12 | i << 7 | op << 5 | n;                                      /* lsls, lsrs, asrs rd, rn, # */
    else if (op == 3u) what = (t & 0x200u ? 0x05u : 0x09u) | (t >> 5 & 0x20u), x |= m;                  /* adds, subs rd, rn, rm or # */
    else if (op < 8u) what = 0x2529353Bu >> 8u * (op & 3u) & 255u, x = (op == 4u ? 0 : r << 16) | (op == 5u ? 0 : r << 12) | (t & 255u);        /* movs, cmp, adds, subs r, # */
    else if (op == 8u) {
        if (!(t & 0x400u) && (0x5D63u >> k & 1u)) what = 1u | k << 1, x = d << 16 | (k >> 2 == 2u ? 0 : d << 12) | n;      /* ands, eors, adcs, sbcs, tst, cmp, cmn, orrs, bics */
    } else if (op == 9u) {                                     /* ldr rd, [pc, #] */
        const uint32_t to = (at & ~3u) + (t & 255u) * 4u - 4u - at;
        what = to >> 31 ? 0x51u : 0x59u, x = 15u << 16 | r << 12 | (to >> 31 ? -to : to);
    } else if (op < 12u) {                                     /* rd, [rn, rm] */
        static const uint8_t how[8][2] = { {0x78, 0}, {0x18, 0xB0}, {0x7C, 0}, {0x19, 0xD0}, {0x79, 0}, {0x19, 0xB0}, {0x7D, 0}, {0x19, 0xF0} };
        what = how[t >> 9 & 7u][0], x |= how[t >> 9 & 7u][1] | m;
    } else if (op < 16u) what = 0x58u | (op & 2u) << 1 | load, x |= op & 2u ? i : i << 2;
    else if (op < 18u) what = 0x1Cu | load, x |= 0xB0u | (i << 1 & 15u) | (i >> 3) << 8;
    return 0xE0000000u | what << 20 | x;
}
static inline uint32_t turnedRight(uint32_t v, uint32_t by) { return by ? v >> by | v << (32u - by) : v; }
static inline uint32_t literal(uint32_t at, uint32_t x) { return CODE(at + 8u + (x & 0x00800000u ? x & 0xFFFu : -(x & 0xFFFu))); }

/* What the registers hold for certain, whatever the game came with: numbers made in the stretch itself */
typedef struct Regs { uint32_t known, v[16]; } Regs;
SMALL static bool second(const Regs *r, uint32_t x, uint32_t *v)      /* the second operand */
{
    if (x & 0x02000000u) { *v = turnedRight(x & 255u, x >> 7 & 30u); return true; }
    if (!(r->known >> (x & 15u) & 1u) || (x & 0x10u)) return false;
    const uint32_t by = x >> 7 & 31u, how = x >> 5 & 3u;
    if (how == 0) *v = r->v[x & 15u] << by;
    else if (how == 1u && by) *v = r->v[x & 15u] >> by;
    else return false;
    return true;
}
SMALL static void step(Regs *r, uint32_t at, uint32_t x)
{
    const uint32_t kind = x >> 25 & 7u, n = x >> 16 & 15u, d = x >> 12 & 15u;
    uint32_t b, v = 0;
    bool sure = false;
    if (kind <= 1u && !(kind == 0 && (x & 0x90u) == 0x90u)) {
        const uint32_t op = x >> 21 & 15u;
        if (op - 8u < 4u) return;
        const bool a = r->known >> n & 1u;
        if (second(r, x, &b)) {
            sure = true;
            if (op == 13u) v = b;
            else if (op == 15u) v = ~b;
            else if (!a) sure = false;
            else if (op == 0) v = r->v[n] & b;
            else if (op == 1u) v = r->v[n] ^ b;
            else if (op == 2u) v = r->v[n] - b;
            else if (op == 3u) v = b - r->v[n];
            else if (op == 4u) v = r->v[n] + b;
            else if (op == 12u) v = r->v[n] | b;
            else if (op == 14u) v = r->v[n] & ~b;
            else sure = false;
        }
    } else if (kind == 0 && !(x & 0x60u)) {
        r->known &= ~(1u << n | (x & 0x00800000u ? 1u << d : 0u));
        return;
    } else {
        if (!(x & 0x01000000u) || (x & 0x00200000u)) r->known &= ~(1u << n);               /* the base goes on */
        if (!(x & 0x00100000u)) return;
        if (kind == 2u && n == 15u) { v = literal(at, x); sure = true; }
    }
    if ((x >> 28) != 14u) sure = false;
    r->v[d] = v;
    r->known = (r->known & ~(1u << d)) | (sure ? 1u << d : 0u);
}
static inline bool stores(uint32_t x)
{
    const uint32_t kind = x >> 25 & 7u;
    return !(x & 0x00100000u) && (kind == 2u || kind == 3u || (kind == 0 && (x & 0x90u) == 0x90u && (x & 0x60u)));
}
/* where a store goes: true if that is certain */
SMALL static bool place(const Regs *r, uint32_t x, uint32_t *to, uint32_t *size)
{
    const uint32_t n = x >> 16 & 15u, kind = x >> 25 & 7u;
    uint32_t o;
    if (!(r->known >> n & 1u)) return false;
    if (kind == 0) {
        *size = 2;
        if (x & 0x00400000u) o = (x >> 4 & 0xF0u) | (x & 15u);
        else if (r->known >> (x & 15u) & 1u) o = r->v[x & 15u];
        else return false;
    } else {
        *size = x & 0x00400000u ? 1u : 4u;
        if (kind == 2u) o = x & 0xFFFu;
        else if (!second(r, x & ~0x02000000u, &o)) return false;
    }
    *to = r->v[n] + (!(x & 0x01000000u) ? 0 : x & 0x00800000u ? o : -o);
    return true;
}
static inline bool setsFlags(uint32_t x) { const uint32_t kind = x >> 25 & 7u; return kind <= 1u && (x & 0x00100000u) && !(kind == 0 && (x & 0x90u) == 0x90u && (x & 0x60u)); }

/* The copy's way in. Interrupts off as they were found, the page closed by the watch and by nobody else: open it, take the next row, note
 * the line. Else the code runs where it always did. It runs 192 times a picture and the game waits for it: nothing is read back that was
 * just written (that alone was a third of it), and the line is read before anything is on its way to the memory.
 * wayInTo: the registers at bit 16 and at bit 12 (1 p: the row, 2 q: the status word, 3 s: the region's word, 4 t), 64 the region, 128 a word before the copies */
static const uint32_t wayIn[] = {
    0xE92D0000u,                             /*  0 stmfd sp!, {p, q, s, t} */
    0xE10F0000u,                             /*    mrs q, cpsr */
    0xEE160F10u,                             /*    mrc p15, 0, s, c6, c<region>, 0 */
    0xE0200C00u,                             /*  3 eor p, s, q, lsl #24 */
    0xE2200400u,                             /*  4 eor p, p, #<the watch's word and the status word, as they should be> */
    0xE2200A01u,                             /*    eor p, p, #0x1000 */
    0xE3300017u,                             /*    teq p, #0x17 */
    0x1A000000u,                             /*  7 bne away */
    0xE3A00000u,                             /*    mov p, #0 */
    0xEE060F10u,                             /*    mcr p15, 0, p, c6, c<region>, 0 */
    0xE50F0000u,                             /* 10 str s, ran (and the page has time to open) */
    0xE1A00000u,                             /*    nop */
    0xE3A00301u,                             /* 12 mov t, #0x04000000 */
    0xE5900004u,                             /*    ldr t, [t, #4] */
    0xE51F0000u,                             /* 14 ldr p, line */
    0xE0200000u,                             /* 15 eor p, p, t */
    0xE31008FEu,                             /*    tst t, #0x00FE0000: line 0 or 1 */
    0x03A00002u,                             /*    moveq p, #2 (each has its own row there: a picture begins) */
    0xE31008FFu,                             /*    tst p, #0x00FF0000 */
    0x03100002u,                             /*    tsteq p, #2 */
    0x0310020Fu,                             /* 20 tsteq p, #<the routines it shares no row with> << 28 (share) */
    0xE51F0000u,                             /*    ldr p, row */
    0x0A000000u,                             /* 22 beq same */
    0xE3800200u,                             /* 23 orr t, t, #<a bit for this copy> << 28 */
    0xE2400000u | HSL_ROW,                   /*    sub p, p, #32 */
    0xE3800A02u,                             /*    orr p, p, #0x2000 */
    0xE50F0000u,                             /*    str p, row */
    0xE5800000u,                             /*    str t, [p] */
    0xE50F0000u,                             /* 28 str t, line */
    0xE31008FEu,                             /*    tst t, #0x00FE0000 */
    0x0A000000u,                             /* 30 beq zero */
    0xE128F000u,                             /* 31 on: msr cpsr_f, q */
};
#define MEET 20u
#define TO(n, d) ((n) | (d) << 3)
static const uint8_t wayInTo[sizeof wayIn / 4u] = { 0, TO(0, 2), TO(0, 3) | 64, TO(3, 1), TO(1, 1), TO(1, 1), TO(1, 0), 0, TO(0, 1), TO(0, 1) | 64, TO(0, 3) | 128, 0, TO(0, 4), TO(4, 4),
    TO(0, 1) | 128, TO(1, 1), TO(4, 0), TO(0, 1), TO(1, 0), TO(1, 0), TO(1, 0), TO(0, 1) | 128, 0, TO(4, 4), TO(1, 1), TO(1, 1), TO(0, 1) | 128, TO(1, 4), TO(0, 4) | 128, TO(4, 0), 0, 0 };
/* Two routines that run at each line's end write one row together, or the ring would not hold a picture (143 while its picture is wiped away): if they
 * store to different words, have different places in the row, and only one asks for a condition. Which of them ran, its first word's upper bits say. */
SMALL static bool apart(const Block *a, const Block *b)
{
    for (const Store *s = a->store; s < a->store + a->stores; ++s)
        for (const Store *t = b->store; t < b->store + b->stores; ++t)
            if ((s->at < t->at + t->size && t->at < s->at + s->size) || (s->i < t->i + (t->size + 1u) / 2u && t->i < s->i + (s->size + 1u) / 2u) || (s->cond != 14u && t->cond != 14u)) return false;
    return true;
}
SMALL static void share(void)
{
    for (uint32_t k = 0; k < HSL_BLOCKS; ++k) {
        Block *const b = &L.block[k];
        uint32_t no = 15u;
        if (!b->from) continue;
        for (uint32_t j = 0; j < HSL_BLOCKS; ++j) if (j != k && L.block[j].from && apart(b, &L.block[j])) no ^= 1u << j;
        put32((uint32_t)&b->code[MEET], (b->code[MEET] & ~15u) | no);
    }
}
/* Read the code around the store at pc; if it is as sv_lines.h says, make the copy and lead the game to it. */
#define REACH 64u
#define JUMPS 256u                           /* so many instructions before and behind are looked through for jumps */
/* An instruction of the stretch, to stand at c: a number behind the code is taken along */
SMALL static uint32_t moved(Block *b, uint32_t *lits, const uint32_t *c, uint32_t at, uint32_t x)
{
    if (!(names(x) & 0x8000u)) return x;
    const uint32_t v = literal(at, x);
    uint32_t k = 1;
    while (k < *lits && b->lit[k] != v) k++;
    if (k == sizeof b->lit / 4u) return 0;
    if (k == *lits) b->lit[(*lits)++] = v;
    return (x & 0xF000F000u) | 0x051F0000u | rel(c, &b->lit[k]);
}
/* Back into the game's code */
SMALL static uint32_t *home(uint32_t *c, uint32_t to, bool thumb)
{
    if (thumb) { *c++ = 0xE51FF004u; *c++ = to | 1u; }         /* ldr pc, the word after it */
    else { *c = 0xEA000000u | JUMP(c, to); c++; }
    return c;
}
/* Is this word no code but a number of the routine before: does that load it? */
SMALL static bool number(uint32_t to, bool thumb, uint32_t w)
{
    to &= ~3u;
    for (uint32_t at = to - w * JUMPS; at < to; at += w) {
        const uint32_t x = insn(at, thumb), d = x & 0xFFFu;
        if ((x & 0x0F7F0000u) == 0x051F0000u && at + 8u + (x & 0x00800000u ? d : -d) == to) return true;
    }
    return false;
}
#define BX_PC 0x46C04778u                    /* a Thumb routine is led to its copy with 8 bytes: bx pc; nop; and the ARM jump */
/* The library's 16-bit copy, a half word a round. A game that calls it at each line's end for one half word (333) gets this instead of the whole routine,
 * when it is that word and two bytes; any other call goes on as ever, four instructions later. */
static const uint32_t copy16[] = { 0xE3A0C000u, 0xE15C0002u, 0xB19030BCu, 0xB18130BCu, 0xB28CC002u, 0xBAFFFFFAu, 0xE12FFF1Eu };      /* mov r12, #0; cmp r12, r2; ldrlth r3, [r0, r12]; strlth r3, [r1, r12]; addlt r12, r12, #2; blt; bx lr */
static const uint32_t one16[] = { 0xE1D030B0u, 0xE1C130B0u };      /* ldrh r3, [r0]; strh r3, [r1] */
SMALL static bool library(uint32_t pc)
{
    for (uint32_t i = 0; i < 7u; ++i) if (CODE(pc - 12u + 4u * i) != copy16[i]) return false;
    return true;
}
/* 0: no; 2: not now. Else where the game goes on behind the store at pc: 1 where it always did; if a Thumb routine's jump has taken that place, the same
 * instruction in the copy, as ARM code (in the jump's middle its two halves would be done as Thumb instructions: 394's opening). */
SMALL static uint32_t take(Block *b, uint32_t id, uint32_t pc, uint32_t status, uint32_t region, uint32_t word)
{
    const bool thumb = status & 0x20u, lib = !thumb && library(pc);
    const uint32_t w = thumb ? 2u : 4u;
    uint32_t go = 1u;
    if (!(status & 0x80u) || ((pc >> 24) != 1u && (pc >> 24) != 2u) || !names(insn(pc, thumb))) return false;    /* interrupts off */
    uint32_t begin = pc, end = pc + w;
    while (pc - begin < w * REACH && names(insn(begin - w, thumb))) begin -= w;
    while (end - pc < w * REACH && names(insn(end, thumb))) end += w;
    /* its stores: every one's place is certain; those into the engine's page are ours */
    Regs r;
    uint32_t first, last, count, room, size, to, low = 4u;     /* (low: behind what the other copies write into a row, if that fits) */
    for (const Block *o = L.block; o < L.block + HSL_BLOCKS; ++o)
        for (const Store *t = o->store; o->from && t < o->store + o->stores; ++t) if (t->at + t->size > low) low = t->at + t->size;
again:
    r.known = 0;
    first = last = count = 0;
    room = low;
    if (lib) {
        const uint32_t *save = (const uint32_t *)L.w - HSV_WATCH_SAVE / 4u;      /* the game's registers (homehud.ld) */
        const uint32_t o = save[1] & 0xFFFu;
        if ((save[1] >> 12) != 0x04001u || (o & 1u) || o >= 0x56u || save[2] != 2u || save[12] || low + 2u > 28u) return false;
        first = pc - 12u;                                      /* (as if one16 stood there) */
        last = first + 4u;
        b->store[count++] = (Store){ last, (uint16_t)o, (uint8_t)low, 2u, 14u, (uint8_t)(o / 2u), (uint8_t)((o & ~0x17u) == 0x28u ? 1u << ((o >> 3 & 2u) | (o >> 2 & 1u)) : o < 0x10u || o - 0x48u < 0x10u ? T_SHAPE : 0), 0 };
        begin = end;                                           /* (nothing to go through) */
    }
    for (uint32_t at = begin; at < end; at += w) {
        const uint32_t x = insn(at, thumb);
        if (stores(x)) {
            if (!place(&r, x, &to, &size)) {
                if (at >= pc || !number(at, thumb, w)) return false;
                begin = (at & ~3u) + 4u;                       /* the stretch begins behind it */
                goto again;
            }
            const uint32_t area = to >> 24;
            if ((to >> 12) == 0x04001u || (area == 5u && (to & 0x400u))) {
                const uint32_t o = area == 5u ? to & 0x7FFu : to & 0xFFFu;
                if (size == 1u || (o & (size - 1u)) || count == HSL_STORES || (area == 5u ? o != GROUND || size != 2u : o + size > 0x56u)) return false;
                room = (room + size - 1u) & ~(size - 1u);
                if (room + size > 28u) {
                    if (low == 4u) return false;
                    low = 4u;
                    goto again;
                }
                if (!count) first = at;
                last = at;
                b->store[count++] = (Store){ at, (uint16_t)o, (uint8_t)room, (uint8_t)size, (uint8_t)(x >> 28), (uint8_t)AT(o),
                    (uint8_t)((o & ~0x17u) == 0x28u ? 1u << ((o >> 3 & 2u) | (o >> 2 & 1u)) : o < 0x10u || o - 0x48u < 0x10u ? T_SHAPE : 0), 0 };
                room += size;
            } else if (area > 5u) return false;                /* sprites or video memory: this picture has more than words in it */
        }
        step(&r, at, x);
    }
    if (!lib && (!count || pc < first || pc > last)) return false;
    if (thumb) {                                               /* four instructions make room for the jump, all of the stretch */
        const uint32_t at = (last - 6u) & ~3u;
        if (first > at) first = at;
        first &= ~3u;
        if (first - begin > last - begin) return false;        /* (it begins behind) */
    }
    /* somebody jumps in between: what was made before that place is not certain. (Behind the first store he runs the game's own code, not the copy.) */
    for (uint32_t at = (pc >> 24) == 1u && begin - 0x01FF8000u < w * JUMPS ? 0x01FF8000u : begin - w * JUMPS, n = lib ? 0 : 2u * JUMPS; n--; at += w) {
        if (at >> 24 != pc >> 24) continue;                    /* (another memory) */
        const uint32_t x = thumb ? REG16(at) : CODE(at);
        uint32_t t = at + 8u + (uint32_t)((int32_t)(x << 8) >> 6);
        if (thumb) {
            if (x >> 12 == 0xDu) t = at + 4u + (uint32_t)((int32_t)(x << 24) >> 23);
            else if (x >> 11 == 0x1Cu) t = at + 4u + (uint32_t)((int32_t)(x << 21) >> 20);
            else continue;
            if (t - first - 2u < 6u) return false;             /* into the jump's own room */
        } else if ((x & 0x0E000000u) != 0x0A000000u) continue;
        if (t > begin && t <= first) { begin = t; goto again; }
    }
    if (thumb && stood(first)) return 2u;         /* the program itself stands in the jump's room (it uses the same routine) */
    b->stores = (uint8_t)count;
    b->thumb = thumb;
    bool ground = false;                                       /* it stores the first colour */
    for (const Store *t = b->store; t < b->store + count; ++t) ground |= t->i == HSL_WORDS - 1u;
    uint32_t used = 0, reg[5] = { 0 }, all = 0, n = 0;
    for (uint32_t at = first; at <= last; at += w) used |= names(lib ? one16[(at - first) / 4u] : insn(at, thumb));
    for (uint32_t k = 13; k-- > 0 && n < 4u;) if (!(used >> k & 1u)) { reg[++n] = k; all |= 1u << k; }
    if (n < 4u) return false;
    const uint32_t p = reg[1], q = reg[2], t = reg[4];
    uint32_t *c = b->code, *const full = b->code + sizeof b->code / 4u, lits = 2u;
    b->lit[0] = HSV_LINK_BASE + HSV_HUD_OFFSET + offsetof(HsvHud, pictures);
    b->lit[1] = (uint32_t)b->kept;
    uint32_t *on = 0;
    bool keeps = false;                                        /* another routine is looked after: this one may end while that one goes on (KEEP) */
    for (const Block *o = L.block; o < L.block + HSL_BLOCKS; ++o) keeps |= o != b && o->from;
    for (uint32_t light = 0; light < 2u; ++light) {            /* the copy that writes rows; the light one */
        if (light) {
            while ((uint32_t)c & 31u) c++;                     /* (a line of code fewer to fetch, at each line's end) */
            b->light = (uint16_t)(c - b->code);
            lits = 2u;
        }
        /* the way in */
        uint32_t *away = 0, *zero = 0, *joint = 0, *foot = 0, *other = 0;
        if (lib) {
            *c++ = 0xE221C301u;                                /* eor r12, r1, #0x04000000 */
            *c++ = 0xE22CCA01u;                                /* eor r12, r12, #0x1000 */
            *c++ = 0xE35C0000u | b->store[0].to;               /* cmp r12, #<the word> */
            *c++ = 0x03520002u;                                /* cmpeq r2, #2 */
            other = c++;                                       /* bne other */
        }
        for (uint32_t i = 0; i < sizeof wayIn / 4u; ++i) {
            if (light && i - 12u < 19u) continue;
            if (light && keeps && i == 10u) {
                *c++ = 0xE3A00301u | p << 12;                  /* mov p, #0x04000000 */
                *c++ = 0xE5900004u | p << 16 | p << 12;        /* ldr p, [p, #4] */
                *c = 0xE50F0000u | p << 12 | rel(c, &b->ran); c++;     /* str p, ran */
                *c++ = 0xE3500800u | p << 16 | KEEP;           /* cmp p, #KEEP << 16 */
                foot = c++;                                    /* bhs foot */
                i = 31u;
            }
            const uint32_t k = wayInTo[i];
            uint32_t x = wayIn[i] | reg[k & 7u] << 16 | reg[k >> 3 & 7u] << 12 | (k & 64u ? region : 0);
            if (k & 128u) x |= rel(c, i == 10u ? &b->ran : i == 14u || i == 28u ? &L.line : &L.row);
            if (i == 0) x |= all;
            if (i == 3u || i == 31u) x |= q;
            if (i == 4u) x |= (word >> 24) ^ (status & 0xDFu);
            if (i == 15u) x |= t;
            if (i == 23u) x |= 1u << id;
            if (i == 7u) away = c;
            if (i == 22u) joint = c;
            if (i == 30u) zero = c;
            if (i == 31u && !light) on = c;
            *c++ = x;
        }
        /* the stretch itself, and beside each store of ours the same store into the row */
        const Store *s = b->store;
        bool same = true, asked = false;                           /* the row's status word is the one of here; a condition is asked with it */
        for (uint32_t at = first; at <= last; at += w) {
            uint32_t x = lib ? one16[(at - first) / 4u] : insn(at, thumb);
            if (c + (light ? 11 : 30) + 5 * thumb > full) return false;             /* (four words here, 25 for the ways out; of the light one 2 and 9; with Thumb 5 more) */
            const bool ours = s < b->store + count && s->from == at;
            if (ours && s->cond != 14u && !light) {
                if (!same) {
                    if (asked) return false;
                    *c++ = 0xE10F0000u | q << 12;                  /* mrs q, cpsr */
                }
                if (!asked) *c++ = 0xE580001Cu | p << 16 | q << 12;                /* str q, [p, #28] */
                same = asked = true;
            }
            if (!(x = moved(b, &lits, c, at, x))) return false;
            *c++ = x;
            if (setsFlags(x)) same = false;
            if (!ours) continue;
            if (!light) *c++ = (x & 0xF000F000u) | p << 16 | (s->size == 4u ? 0x05800000u | s->at : 0x01C000B0u | (s->at & 15u) | (uint32_t)(s->at >> 4) << 8);
            s++;
        }
        *c++ = 0xEE060F10u | reg[3] << 12 | region;                /* mcr p15, 0, s, c6, c<region>, 0 */
        *c++ = 0xE8BD0000u | all;                                  /* ldmfd sp!, {p, q, s, t} */
        if (lib) {
            *c++ = 0xE3A0C002u;                                /* mov r12, #2, as the routine leaves it */
            *c++ = 0xE12FFF1Eu;                                /* bx lr */
        } else c = home(c, last + w, thumb);
        *away = 0x1A000000u | JUMP(away, c);
        *c++ = 0xE128F000u | q;
        *c++ = 0xE8BD0000u | all;
        if (lib) *other = 0x1A000000u | JUMP(other, c);
        const uint32_t behind = first + (thumb ? 8u : 4u);
        for (uint32_t at = first; at < behind; at += w, c++) {
            if (at == pc + w) go = (uint32_t)c;
            *c = moved(b, &lits, c, at, insn(at, thumb));      /* (their numbers are there already) */
        }
        c = home(c, behind, thumb);
        if (light && !foot) break;
        if (light) {
            *foot = 0x2A000000u | JUMP(foot, c);
            *c = 0xE51F0000u | p << 12 | rel(c, &b->lit[1]); c++;  /* ldr p, =kept */
            *c = 0xEA000000u | JUMP(c, on);
            break;
        }
        *zero = 0x0A000000u | JUMP(zero, c);                       /* a picture begins: which one? */
        *c = 0xE51F0000u | p << 12 | rel(c, &b->lit[0]); c++;
        *c++ = 0xEE070F36u | p << 12;                              /* mcr p15, 0, p, c7, c6, 1 */
        *c++ = 0xE5900000u | p << 16 | p << 12;
        *c = 0xE50F0000u | p << 12 | rel(c, &L.first); c++;
        if (ground) {
            *c++ = 0xE02007A0u | t << 16 | p << 12 | t;            /* eor p, t, t, lsr #15: the line's last bit and the end-of-line flag, */
            *c++ = 0xE3100002u | p << 16;                          /* tst p, #2: only one of them, so this run counts for line 1 (LINE) */
            *c++ = 0x13A00405u | p << 12;                          /* movne p, #0x05000000 */
            *c++ = 0x15900400u | p << 16 | p << 12;                /* ldrne p, [p, #0x400] */
            *c = 0x150F0000u | p << 12 | rel(c, &L.ground); c++;   /* strne p, ground */
        }
        *c = 0xE51F0000u | p << 12 | rel(c, &L.row); c++;
        *c = 0xEA000000u | JUMP(c, on); c++;
        *joint = 0x0A000000u | JUMP(joint, c);                     /* another copy ran at this line's end already: its row, and that this one ran too */
        *c = 0xE51F0000u | t << 12 | rel(c, &L.line); c++;
        *c++ = 0xE3800200u | t << 16 | t << 12 | 1u << id;
        *c++ = 0xE5800000u | p << 16 | t << 12;
        *c = 0xE50F0000u | t << 12 | rel(c, &L.line); c++;
        *c = 0xEA000000u | JUMP(c, on); c++;
    }
    written((uint32_t)b, (uint32_t)(b + 1));
    if (thumb) { b->before = CODE(first); put32(first, BX_PC); first += 4u; }
    if (lib) b->store[0].from = pc;
    b->was = CODE(first);
    b->from = first;
    for (const Store *s = b->store; s < b->store + count; ++s) L.hot[AT(s->to)] = L.hot[AT(s->to) + (s->size >> 2)] = 1;
    L.stale |= 1u << id;                                       /* (nothing kept yet) */
    b->ran = 0;
    share();
    put32(first, 0xEA000000u | JUMP(first, L.full ? b->code : b->code + b->light));
    return go;
}
static bool ours(const Block *b)
{
    if (!b->from) return false;
    const uint32_t x = CODE(b->from);
    return (x == (0xEA000000u | JUMP(b->from, b->code)) || x == (0xEA000000u | JUMP(b->from, b->code + b->light)));
}
static void fence(void) { L.fence = (uint32_t *)L.row; *L.fence = L.line = ~0u; }       /* no row before the next one counts */
SMALL static void settle(uint32_t now)       /* which copies ran since the last time? No older note counts for the words they store */
{
    for (uint32_t k = 0; k < HSL_BLOCKS; ++k) {
        Block *b = &L.block[k];
        const uint32_t ran = b->ran;
        if (!ran) continue;
        b->ran = 0;
        L.last = now;
        L.stale = (L.stale & ~(1u << k)) | (uint32_t)(L.full || (ran >> 16 & 0x1FFu) < KEEP) << k;
        for (const Store *s = b->store; s < b->store + b->stores; ++s) L.clean[s->i] = L.clean[s->i + (s->size >> 2)] = 0;
    }
}
SMALL static bool note(const HsvWatch *w, uint32_t i, uint16_t *v)     /* what the watch has of a halfword */
{
    *v = (uint16_t)(w->value[2u * i] | w->value[2u * i + 1u] << 8);
    return w->known[2u * i] == 1u && w->known[2u * i + 1u] == 1u;
}
/* What a halfword the copies store has now (settled), if no row says it: noted since, or what the only store to it has kept. (One with a condition may not
 * have stored for long, and rows were written since.) */
SMALL static bool lastOf(const HsvWatch *w, uint32_t i, uint16_t *v)
{
    bool one = false;
    if (L.clean[i]) return note(w, i, v);
    for (uint32_t k = 0; k < HSL_BLOCKS; ++k) {
        const Block *b = &L.block[k];
        for (const Store *s = b->store; b->from && s < b->store + b->stores; ++s) {
            if (i - s->i >= s->size / 2u) continue;
            if (one || s->cond != 14u || (L.stale >> k & 1u)) return false;
            *v = *(const uint16_t *)(const void *)((const uint8_t *)b->kept + s->at + 2u * (i - s->i));
            one = true;
        }
    }
    return one;
}
SMALL static void fresh(uint32_t now)
{
    for (uint32_t i = 0; i < HSL_WORDS; ++i) L.notedIn[i] = (now - 0x1000u) << 9;
    L.first = now - 0x1000u;
    L.since = now;
    fence();
}
/* The game's jumps, to the copies that write rows or to the ones that do not: rows cost it 3 % of its time, the page alone 1 %. */
SMALL static void lead(uint32_t full)
{
    settle(L.last);
    for (Block *b = L.block; b < L.block + HSL_BLOCKS; ++b) if (ours(b)) put32(b->from, 0xEA000000u | JUMP(b->from, full ? b->code : b->code + b->light));
    L.full = full;
}
/* (Every game's power button comes here, and nearly every one has no copy: L.row leads nowhere then.) */
SMALL static void rows(void)
{
    bool any = false;
    for (const Block *b = L.block; b < L.block + HSL_BLOCKS; ++b) any |= ours(b);
    if (!any || L.full) return;
    fresh(pictures());
    lead(1);
}
SMALL static __attribute__((used)) void offIn(void)
{
    for (Block *b = L.block; b < L.block + HSL_BLOCKS; ++b) {
        if (ours(b)) {
            put32(b->from, b->was);
            if (b->thumb) put32(b->from - 4u, b->before);
        }
        b->from = 0;
    }
}
/* The game has stopped doing it: its code as it was, and an ordinary game for the watch again, which notes what the copies stored last. */
SMALL static void over(void)
{
    settle(L.last);
    for (uint32_t i = 0; i < HSL_WORDS - 1u; ++i) {
        uint16_t v = 0;
        if (!L.hot[i] || L.clean[i]) continue;
        L.w->known[2u * i] = L.w->known[2u * i + 1u] = lastOf(L.w, i, &v);
        L.w->value[2u * i] = (uint8_t)v;
        L.w->value[2u * i + 1u] = (uint8_t)(v >> 8);
    }
    offIn();
    L.w->hot = 0;
}
/* Home is asked for. now: this moment would do. True when the ring is full of rows (it holds more than one picture), or no more are to be had. */
SMALL bool hsvLinesReady(bool now)
{
    rows();
    const uint32_t n = pictures() - L.since;
    if (!now || (*L.fence == ~0u && n < (L.row == (uint32_t)L.fence ? 2u : 4u))) return false;
    if (*L.fence == ~0u && L.row == (uint32_t)L.fence) over();
    return true;
}
/* Home opens: the rows are complete, and the game goes on without them */
void hsvLinesTaken(void) { if (L.full) lead(0); }
SMALL static __attribute__((used)) bool seenIn(HsvWatch *w, const uint32_t *frame)
{
    const uint32_t pc = frame[3] - 8u, now = pictures();
    Block *room = 0;
    for (uint32_t k = 0; k < L.refusals && k < sizeof L.refused / 4u; ++k) if (L.refused[k] == pc) return false;
    if (L.refusals >= 16u) return false;
    for (Block *b = L.block + HSL_BLOCKS; b-- > L.block;) {
        if (b->from && !ours(b)) { b->from = 0; fence(); }  /* the game has put other code there: the rows cannot be read any more */
        if (!b->from) room = b;
        else if (pc - b->store[0].from <= b->store[b->stores - 1u].from - b->store[0].from) room = b + HSL_BLOCKS;   /* (it ran past the copy) */
    }
    if (!w->hot) {                                             /* the first of them */
        for (uint32_t i = 0; i < HSL_WORDS; ++i) L.hot[i] = 0;
        L.row = (uint32_t)ring;
        L.full = L.stale = 0;
        for (uint32_t k = 0; k < HSL_BLOCKS; ++k) L.block[k].ran = 0;
        L.w = w;
        L.last = now;
        fresh(now);
        for (uint32_t i = 0; i < HSL_WORDS; ++i) L.clean[i] = 0;
    }
    const uint32_t go = room && room < L.block + HSL_BLOCKS ? take(room, (uint32_t)(room - L.block), pc, frame[1], w->region, w->word) : 0;
    if (go == 2u) { w->in = HWT_LINES - 16u; return true; }    /* (asked again some stores later; one store may count for 16) */
    if (go) {
        if (go > 1u) {
            uint32_t *back = (uint32_t *)frame;
            back[1] &= ~0x20u;                                 /* ARM code */
            back[3] = go + 6u;                                 /* the handler takes 2 off, as behind each Thumb store, and 4 */
        }
        w->hot = 1;
        w->in = 0;
        ((uint32_t *)w)[-2] = (uint32_t)hsvFirst;               /* hsvWatchSave[16] (homehud.ld): what the short ways are known by may be this routine's now */
        return true;
    }
    L.refused[L.refusals++ % (sizeof L.refused / 4u)] = pc;
    return false;
}
#define OVER 30u                             /* so many pictures without a run, and it is over */
#define IDLE 60u                             /* so long rows are written with nobody asking for Home */
SMALL static __attribute__((used)) void notedIn(uint32_t o, uint32_t size)
{
    const uint32_t now = pictures();
    settle(now);
    if (now - L.last > OVER) { over(); return; }
    if (L.full && now - L.since > IDLE) lead(0);
    for (uint32_t i = o >> 1; i < (o + size + 1u) >> 1 && i < HSL_WORDS - 1u; ++i)
        if (L.hot[i]) { L.notedAt[i] = (uint16_t)L.row; L.notedIn[i] = NOW(L.row); L.clean[i] = 1; }
}
/* ---- the short way (sv_again.s) ---- */
typedef struct Again {                       /* the last store of its place that took the long way in this picture */
    uint32_t pc, code, n, power, to;         /* lr of the abort, what stands 8 before it, the picture, the engines' switches, the address */
    const uint32_t *base, *off, *value;      /* where these three are, for the address and what goes there */
    uint32_t imm;
    uint32_t pictures;                       /* where the ARM7 counts them */
    HsvWatch *w;
    uint8_t *known;                          /* the note */
    uint32_t size, region, word, ones;
} Again;
__attribute__((aligned(32))) Again hsvAgainAt[4];
extern void hsvAgain(void);
_Static_assert(offsetof(HsvWatch, on) == 4u && offsetof(HsvWatch, region) == 8u && offsetof(HsvWatch, word) == 12u && offsetof(HsvWatch, known) == 80u && offsetof(HsvWatch, hot) == 492u &&
               HSV_WATCH_SAVE == 72u && offsetof(HsvLines, hot) == 12u && offsetof(HsvLines, noted) == 4u && offsetof(HsvWatch, recent) == 76u && offsetof(HsvWatch, count) == 44u && HWT_TOP_RUN == 8192u, "sv_again.s hsvFirst");
_Static_assert(sizeof(Again) == 64u && offsetof(Again, imm) == 32u && offsetof(HsvWatch, topRun) == 60u && offsetof(HsvWatch, in) == 68u && offsetof(HsvWatch, reset) == 77u &&
               offsetof(HsvWatch, value) == offsetof(HsvWatch, known) + 88u && HWT_LINES == 64u && HWT_MANY == 256u, "sv_again.s");
SMALL static __attribute__((used)) void again(HsvWatch *w, const uint32_t *frame, uint32_t a, uint32_t *save)
{
    const uint32_t lr = frame[3], o = a & 0xFFFu, size = a >> 29;
    a &= 0x1FFFFFFFu;
    uint32_t x, b, d, m = 16u, imm = 0;
    if (w->hot && (L.hot[o / 2u] | L.hot[(o + size - 1u) / 2u])) return;
    if (frame[1] & 0x20u) {
        x = REG16(lr - 8u);
        b = x >> 3 & 7u;
        d = x & 7u;
        if (x >> 11 == 0x10u || x >> 11 == 0x0Cu) imm = (x >> 6 & 31u) * size;                                                 /* strh, str rd, [rb, #] */
        else if (x >> 9 == 0x28u || x >> 9 == 0x29u) m = x >> 6 & 7u;                                                           /* str, strh rd, [rb, rm] */
        else return;
    } else {
        x = REG32(lr - 8u);
        b = x >> 16 & 15u;
        d = x >> 12 & 15u;
        if ((x & 0x0FF000F0u) == 0x01C000B0u) imm = (x & 15u) | (x >> 4 & 0xF0u);                                               /* strh rd, [rb, #] */
        else if ((x & 0x0FF00FF0u) == 0x018000B0u || (x & 0x0FF00FF0u) == 0x07800000u) m = x & 15u;                             /* strh, str rd, [rb, rm] */
        else if ((x & 0x0FF00000u) == 0x05800000u) imm = x & 0xFFFu;                                                            /* str rd, [rb, #] */
        else return;
    }
    if (b > 12u || d > 12u || (m > 12u && m != 16u)) return;            /* (r12 lies beside r0-r11: the library's 16-bit copy has its offset there, 333) */
    Again *g = &hsvAgainAt[(lr ^ lr >> 2) >> 1 & 3u];
    if (save[16] != (uint32_t)hsvAgain) for (uint32_t i = 0; i < 4u; ++i) hsvAgainAt[i].pc = 0;
    g->imm = imm;
    g->base = save + b;
    g->off = m == 16u ? &g->imm : save + m;
    g->value = save + d;
    if (*g->base + *g->off != a) { g->pc = 0; return; }
    __asm__ volatile ("ldr %0, [%1]" : "=l"(g->code) : "l"(lr - 8u) : "memory");      /* (as it is read there: of a Thumb one the word around it) */
    *g = (Again){ lr, g->code, w->drawn, REG16(0x04000304u), a, g->base, g->off, g->value, imm, HSV_LINK_BASE + HSV_HUD_OFFSET + offsetof(HsvHud, pictures),
                  w, w->known + o, size, w->region | (w->split == w->drawn ? 0x80u : 0) | (REG16(0x04000304u) & 0x8000u ? 0x100u : 0), w->word, 0x01010101u };       /* (SPLIT, MAIN) */
    save[16] = (uint32_t)hsvAgain;
}
__attribute__((naked, target("arm"))) static void againOn(HsvWatch *w, const uint32_t *frame, uint32_t a, uint32_t *save)
{
    (void)w; (void)frame; (void)a; (void)save;
    ON_STACK("again");
}
/* ---- a game that writes its brightness on and on ---- *
 * The word can be read back, so the notes do not need it, but it lies in the page. Game 23 darkens its picture by calling the library's routine
 * 2,000 times for each step, and a step took three times as long. So after 64 times the same value in one picture the routine is written anew where it
 * stands (355 of 467 game files have it in one of these two forms, ten words, or eleven with the comparison made twice): it stores only what is not there
 * already. The three places it can go on from after the store that is being done just now lead to its end in the new one too. */
static uint32_t brightFrom;                  /* the picture in which this value came first */
static uint16_t brightWas, brightTimes;
SMALL static __attribute__((used)) void brightIn(uint32_t v, const uint32_t *frame)
{
    static const uint32_t old[11] = { 0xE3510000u, 0x03A01000u, 0x01C010B0u, 0x012FFF1Eu,      /* cmp r1, #0; moveq r1, #0; strheq r1, [r0]; bxeq lr */
        0xE3510000u, 0xC3811901u, 0xC1C010B0u,                                                 /* (cmp r1, #0;) orrgt r1, r1, #0x4000; strhgt r1, [r0] */
        0xD2611000u, 0xD3811902u, 0xD1C010B0u, 0xE12FFF1Eu };                                  /* rsble r1, r1, #0; orrle r1, r1, #0x8000; strhle r1, [r0]; bx lr */
    static const uint32_t new[8] = { 0xE3510000u, 0xC3811901u, 0xB2611000u, 0xB3811902u,       /* cmp r1, #0; orrgt r1, r1, #0x4000; rsblt r1, r1, #0; orrlt r1, r1, #0x8000 */
        0xE1D0C0B0u, 0xE15C0001u, 0x11C010B0u, 0xE12FFF1Eu };                                  /* ldrh r12, [r0]; cmp r12, r1; strhne r1, [r0]; bx lr */
    if (brightWas != (uint16_t)v || !brightTimes) {
        brightWas = (uint16_t)v;
        brightTimes = 1;
        brightFrom = pictures();
        return;
    }
    if (++brightTimes < 64u) return;
    brightTimes = 0;
    if (pictures() != brightFrom || (frame[1] & 0x3Fu) != 0x1Fu) return;      /* ARM, and not from an interrupt: that may have stopped the program in the middle of the routine */
    const uint32_t *p = (const uint32_t *)(frame[3] - 8u);      /* the store; the routine begins 2 to 9 words before it */
    uint32_t k = 2;
    for (p -= 2; p[0] != old[0] || p[1] != old[1]; --p) if (++k > 9u) return;
    const uint32_t less = p[4] != old[4];
    for (uint32_t i = 2; i < 11u - less; ++i) if (p[i] != old[i + (less && i >= 4u)]) return;
    for (uint32_t i = 0; i < 8u; ++i) put32((uint32_t)(p + i), new[i]);
}
extern void hsvBright(uint32_t v, const uint32_t *frame);        /* (sv_again.s: for each such store while a picture is drawn) */
__attribute__((naked, target("arm"))) void hsvBright(uint32_t v, const uint32_t *frame) { (void)v; (void)frame; ON_STACK("brightIn"); }
const HsvLines hsvLines = { seen, noted, off, L.hot, rows, againOn, hsvFirst, hsvPlace, (const uint32_t (*)[16])hsvWays };

/* ---- the picture just shown ---------------------------------------------------------------------------------------- *
 * From here on under the supervisor's memory map, the game paused in a blank before its handler has run. */
typedef struct Run {                         /* going down the picture */
    uint32_t left;                           /* rows still to come (rowAt) */
    int32_t at[4];                           /* the engine's own counters: the turned layers' starting points, X and Y of 2, of 3 */
    uint16_t v[HSL_WORDS];
} Run;
typedef struct Item { uint32_t *to; uint16_t step; uint8_t i; } Item;    /* a word of a list: its next entry; words to the one after; the word of the page */
static struct {
    uint32_t rows;                           /* of the picture just shown */
    uint32_t channels, bytes;                /* transfers that go on with it during the hold; their lists */
    uint16_t begin[HSL_WORDS], now[HSL_WORDS];           /* at its line 0; as the game was paused */
    uint8_t known[HSL_WORDS];                /* 1: the value at line 0 is certain */
    Run run;
    uint32_t items;
    Item item[24];
    uint16_t *ground;                        /* the list for the first colour, if there is one */
    struct { uint32_t from, to, words; } list[4];        /* for each channel */
} H;
#define R_DMA(n) (0x040000B0u + 12u * (n))
#define TURNED(k) ((k) & 2u ? 0x18u : 0x10u) /* a turned layer's words 20 .. 2F, 30 .. 3F; in at[]: k = 0, 1 layer 2's X and Y */
#define ROW(i) ((const uint32_t *)(const void *)(ring + ((L.row + HSL_ROW * (i)) & 0x1FE0u)))      /* 0: the last written */
/* The line a run counts for: the one after the line it came at the end of. One that came late, with the next line already begun (in game 143 three in a
 * hundred, whenever other interrupts were in the way), has that line's number and counts for it. */
#define LINE(r) (((r)[0] >> 16 & 0x1FFu) + ((r)[0] >> 1 & 1u))
#define RAN(r) ((r)[0] >> 28)                /* a bit for each copy that wrote it */
SMALL static bool holds(uint32_t cond, uint32_t status)
{
    const uint32_t n = status >> 31, z = status >> 30 & 1u, c = status >> 29 & 1u, v = status >> 28 & 1u;
    const uint32_t t = z | c << 1 | n << 2 | v << 3 | (c & (z ^ 1u)) << 4 | (n ^ v ^ 1u) << 5 | ((z ^ 1u) & (n ^ v ^ 1u)) << 6 | 0x80u;
    return (t >> (cond >> 1) & 1u) != (cond & 1u);
}
#define PLACE(r, k) ((int32_t)(((r)->v[TURNED(k) + 4u + 2u * ((k) & 1u)] | (uint32_t)(r)->v[TURNED(k) + 5u + 2u * ((k) & 1u)] << 16) << 4) >> 4)
SMALL static void begin(void)                /* at line 0 */
{
    H.run.left = H.rows;
    for (uint32_t i = 0; i < HSL_WORDS; ++i) H.run.v[i] = H.begin[i];
    for (uint32_t k = 0; k < 4u; ++k) H.run.at[k] = PLACE(&H.run, k);
}
/* From the line before to line y. What changed: Store.tells. (This and `put` run for each line, with 40 lines of the screen for all of them.) */
__attribute__((noinline, target("arm"), optimize("Os"))) static uint32_t next(Run *r, uint32_t y)
{
    uint32_t tells = 0;
    r->at[0] += (int16_t)r->v[TURNED(0) + 1u];
    r->at[1] += (int16_t)r->v[TURNED(1) + 3u];
    r->at[2] += (int16_t)r->v[TURNED(2) + 1u];
    r->at[3] += (int16_t)r->v[TURNED(3) + 3u];
    for (; r->left; --r->left) {                               /* (one for each routine that ran) */
        const uint32_t *w = ROW(r->left - 1u);
        if (LINE(w) != y) break;
        const Block *b = L.block;
        for (uint32_t ran = RAN(w); ran; ran >>= 1, ++b) if (ran & 1u) for (const Store *s = b->store, *end = s + b->stores; s < end; ++s) {
            if (s->cond != 14u && !holds(s->cond, w[7])) continue;
            const uint16_t *from = (const uint16_t *)(const void *)w + s->at / 2u;
            uint16_t *v = &r->v[s->i];
            if (v[0] != from[0]) { v[0] = from[0]; tells |= s->tells & T_SHAPE; }
            if (s->size == 4u && v[1] != from[1]) { v[1] = from[1]; tells |= s->tells & T_SHAPE; }
            tells |= s->tells & 15u;
        }
    }
    for (uint32_t k = 0, t = tells & 15u; t; ++k, t >>= 1) if (t & 1u) r->at[k] = PLACE(r, k);
    return tells;
}
__attribute__((noinline, target("arm"), optimize("Os"))) static void put(const Run *r)       /* the lists' entries for the line it is at */
{
    for (Item *t = H.item, *end = t + H.items; t < end; ++t) {
        const uint32_t i = t->i;
        *t->to = (i & 0x1Au) == 0x0Au ? (uint32_t)r->at[(i >> 1 & 2u) + (i & 1u)] & 0x0FFFFFFFu : r->v[2u * i] | (i == 21u ? 0 : (uint32_t)r->v[2u * i + 1u] << 16);
        t->to += t->step;
    }
    if (H.ground) *H.ground++ = r->v[HSL_WORDS - 1u];
}
/* the words that can be read, and what of them */
static const struct { uint16_t o, mask; } back[] = { {0x00, 0xFFF7}, {0x02, 0xC0B1}, {0x08, 0xFFFF}, {0x0A, 0xFFFF}, {0x0C, 0xFFFF}, {0x0E, 0xFFFF},
    {0x48, 0x3F3F}, {0x4A, 0x3F3F}, {0x50, 0x3FFF}, {0x52, 0x1F1F}, {GROUND, 0x7FFF} };
#define BACK (sizeof back / sizeof back[0])
static volatile uint16_t *wordAt(uint32_t i) { return (volatile uint16_t *)(i == HSL_WORDS - 1u ? 0x05000400u : 0x04001000u + 2u * i); }
/* the last of the rows from `i` on (older and older) that stored halfword k; HSL_ROWS: none */
SMALL static uint32_t storedBy(uint32_t i, uint32_t k, uint16_t *v)
{
    for (; i < HSL_ROWS; ++i) {
        const uint32_t *r = ROW(i);
        if (r[0] == ~0u) break;
        const Block *b = L.block;
        for (uint32_t ran = RAN(r); ran; ran >>= 1, ++b) if (ran & 1u) for (const Store *s = b->store + b->stores; s-- > b->store;)
            if (k - s->i < s->size / 2u && holds(s->cond, r[7])) { *v = ((const uint16_t *)(const void *)r)[s->at / 2u + k - s->i]; return i; }
    }
    return HSL_ROWS;
}

SMALL uint32_t hsvLinesTake(const HsvWatch *w)
{
    const uint32_t P = pictures();
    uint32_t n = 0;
    H.channels = 0;
    /* its rows: the last ones, their lines falling to 1; for a line one of each routine */
    for (uint32_t last = 193u, ran = 0; n < HSL_ROWS; ++n) {
        const uint32_t *r = ROW(n), y = LINE(r), one = RAN(r);
        if (r[0] == ~0u || !y || y > last || (y == last && (ran & one))) break;
        ran = y == last ? ran | one : one;
        last = y;
    }
    if (!n) return HSL_NONE;
    if (n == HSL_ROWS) return HSL_LONG;
    if (LINE(ROW(n - 1u)) != 1u || P - L.first > 1u) return HSL_OLD;
    H.rows = n;
    /* what stands still: the notes, or the word itself */
    for (uint32_t i = 0; i < HSL_WORDS; ++i) H.known[i] = i < HSL_WORDS - 1u && note(w, i, &H.begin[i]) && !L.hot[i];
    for (uint32_t k = 0; k < BACK; ++k) { const uint32_t i = AT(back[k].o); if (!L.hot[i]) { H.begin[i] = *wordAt(i); H.known[i] = 1; } }
    H.known[2] = H.known[3] = H.known[0x27] = 1;               /* (nothing there) */
    /* the others at line 0: the last run before it that stored them, or a store in between that came through the watch */
    for (uint32_t k = 0; k < HSL_WORDS; ++k) {
        if (!L.hot[k]) continue;
        const uint32_t i = storedBy(n, k, &H.begin[k]);
        H.known[k] = i < HSL_ROWS;
        const uint32_t d = ((uint32_t)(L.notedAt[k] - L.row) & 0x1FE0u) / HSL_ROW, age = NOW(ROW(d)) - L.notedIn[k];       /* so many rows came after it, */
        if (k == HSL_WORDS - 1u) {                             /* nobody watches the palette: the copy looked, before it stored line 1's */
            H.begin[k] = (uint16_t)L.ground;
            H.known[k] = 1;
            continue;
        }
        if ((age & 0x1FFu) || age >> 9 > 3u) continue;                                             /* unless more than the ring has */
        if (d < n) return HSL_BETWEEN;
        if (d <= i) H.known[k] = note(w, k, &H.begin[k]);
    }
    settle(P);                                                 /* a routine that has stopped while another goes on (143 after its wipe): what it left */
    for (uint32_t k = 0; k < HSL_WORDS - 1u; ++k) if (L.hot[k] && !H.known[k]) H.known[k] = lastOf(w, k, &H.begin[k]);
    /* nobody stored it before that picture: it was what it is now, if that can be read and no run changed it */
    for (uint32_t k = 0; k < BACK; ++k) {
        const uint32_t i = AT(back[k].o);
        uint16_t v;
        if (!H.known[i] && storedBy(0, i, &v) == HSL_ROWS) { H.begin[i] = *wordAt(i); H.known[i] = 1; }
    }
    if (H.begin[0x26] & 0xF0u)                                 /* coarse and turned line by line: not done */
        for (uint32_t i = 0x10; i < 0x20u; ++i) if (L.hot[i] && (H.begin[i < 0x18u ? 6 : 7] & 0x40u)) return HSL_SPRITES;
    return HSL_OK;
}
/* the painter's words as they are at this line */
SMALL static void into(SvPaint *in, uint32_t y)
{
    const Run *r = &H.run;
    for (uint32_t i = 0; i < HSL_WORDS; ++i) {
        if (!L.hot[i]) continue;
        const uint16_t v = r->v[i];
        if (i == HSL_WORDS - 1u) { if (in->pal) in->pal[0] = v; }
        else if (i >= 8u) in->hidden[i - 8u] = v;
    }
    in->dispcnt = r->v[0] | (uint32_t)r->v[1] << 16;
    for (uint32_t i = 0; i < 4u; ++i) in->bgcnt[i] = r->v[4u + i];
    in->winin = r->v[0x24]; in->winout = r->v[0x25]; in->bldcnt = r->v[0x28]; in->bldalpha = r->v[0x29];
    for (uint32_t k = 0; k < 4u; ++k) {                        /* (the painter reckons a turned layer's line from line 0) */
        const uint32_t o = TURNED(k), a = o + 4u + 2u * (k & 1u), v = (uint32_t)(r->at[k] - (int32_t)y * (int16_t)r->v[o + 1u + 2u * (k & 1u)]);
        in->hidden[a - 8u] = (uint16_t)v;
        in->hidden[a - 7u] = (uint16_t)(v >> 16 & 0x0FFFu);
    }
}
SMALL void hsvLinesRow(SvPaint *in, uint32_t y) { if (y) next(&H.run, y); else begin(); into(in, y); }

/* While the game stands the first processor does not come at each line's end, so transfers do: a list for each stretch of words, its last
 * entry the state at line 0 (it stands through the blank). free: channels nobody uses. False: not possible, the picture would stand without its
 * line effects. */
SMALL static bool plan(uint8_t *to, uint32_t bytes, uint32_t free)
{
    uint8_t way[24];                         /* each word of the page: 0 leave it, 1 a list has it, 2 it may be in one (known, and stands still) */
    uint32_t n = 0, many = 0, was = 0, c = 0;
    const uint32_t ground = L.hot[HSL_WORDS - 1u];
    H.channels = H.items = 0;
    H.ground = 0;
    for (; c < 4u; ++c) many += free >> c & 1u;
    for (uint32_t i = 0; i < 24u; ++i) {
        const bool half = i == 21u;                            /* the brightness; beside it is nothing (and here the first colour) */
        const bool sure = i < 22u && H.known[2u * i] && (half || H.known[2u * i + 1u]);
        way[i] = i > 21u ? 0 : L.hot[2u * i] | (half ? 0 : L.hot[2u * i + 1u]) ? 1u : sure && (i & 0x1Au) != 0x0Au ? 2u : 0;
        if (way[i] == 1u && !sure) return false;
        if (way[i] == 1u && was != 1u) ++n;
        was = way[i];
    }
    while (n + ground > many) {                                /* two stretches become one, the nearest two with nothing uncertain between them */
        uint32_t best = 0, gap = 99u, last = 99u;
        for (uint32_t i = 0; i < 22u; ++i) {
            if (way[i] == 1u) { if (last < i - 1u && i - last < gap) { gap = i - last; best = last; } last = i; }
            else if (!way[i]) last = 99u;
        }
        if (gap == 99u) return false;
        while (way[++best] != 1u) way[best] = 1u;
        --n;
    }
    if (!many) return false;
    uint32_t from = (uint32_t)to;
    c = 0;
    for (uint32_t i = 0; i < 23u; ++i) {
        uint32_t len = 0;
        if (i < 22u) while (way[i + len] == 1u) ++len; else len = ground;
        if (!len) continue;
        while (!(free >> c & 1u)) ++c;
        H.list[c].from = from;                                 /* (into the channel only when it begins: the watch looks where they all point) */
        H.list[c].to = i == 22u ? 0x05000400u : 0x04001000u + 4u * i;
        H.list[c].words = len;
        H.channels |= 1u << c++;
        if (i == 22u) { H.ground = (uint16_t *)from; from += 384u; break; }
        for (uint32_t k = 0; k < len; ++k) H.item[H.items++] = (Item){ (uint32_t *)from + k, (uint16_t)len, (uint8_t)(i + k) };
        from += 768u * len;
        i += len - 1u;
    }
    H.bytes = from - (uint32_t)to;
    if (H.bytes <= bytes) return true;
    H.channels = 0;
    return false;
}
/* Once down the picture: what it needs, over all its lines (needs 0: nobody asks), and the lists. *unknown: of these words the ones these stores go to
 * and nobody knows. Not 0: what stands in the engine now is not what the rows lead to. */
SMALL uint32_t hsvLinesHold(SvPaint *in, const HsvTop *top, HsvLinesNeed *N, uint8_t *to, uint32_t bytes, uint32_t free)
{
    uint64_t need = 0, hot = 0, no = 0;
    uint32_t cnt = 0, all = 0, some = 0, none = 0, tells = T_SHAPE;
    const bool lists = plan(to, bytes, free);
    if (!lists && !in) return HSL_NO_ROOM;
    begin();
    for (uint32_t y = 0;;) {
        if (in && (tells & T_SHAPE)) {
            uint32_t what = 0;
            into(in, y);
            if (!y) cnt = in->dispcnt;
            all |= in->dispcnt;
            if ((cnt ^ in->dispcnt) & 0xFFFF00FFu) what = SVP_MODE; else need |= top->needs(in, &what);
            if (what == SVP_NOTHING) ++none; else ++some;
            if (what == SVP_MODE) N->why = what;
        }
        if (lists) {
            if (y) put(&H.run);
            else {                                             /* line 0's is the last */
                for (uint32_t k = 0; k < H.items; ++k) H.item[k].to += 191u * H.item[k].step;
                if (H.ground) H.ground += 191;
                put(&H.run);
                for (uint32_t k = 0; k < H.items; ++k) H.item[k].to -= 192u * H.item[k].step;
                if (H.ground) H.ground -= 192;
            }
        }
        tells = next(&H.run, ++y);
        if (y == 192u) break;
    }
    if (lists) written((uint32_t)to, (uint32_t)to + H.bytes);
    for (uint32_t i = 0; i < HSL_WORDS; ++i) H.now[i] = H.run.v[i];
    if (!in) return HSL_OK;
    in->dispcnt = all;                                         /* (every layer some line shows: the caller fetches what they need) */
    for (uint32_t k = 0; k < BACK; ++k) {
        const uint32_t i = AT(back[k].o);
        if (L.hot[i] && ((H.now[i] ^ *wordAt(i)) & back[k].mask)) { H.channels = 0; return HSL_DIFFERS; }
    }
    if (none && !N->why) N->why = some ? SVP_MODE : SVP_NOTHING;
    for (uint32_t i = HSL_WORDS - 1u; i-- > 8u;) { hot = hot << 1 | L.hot[i]; no = no << 1 | (H.known[i] ^ 1u); }
    N->unknown = need & hot & no;
    N->need = need & ~hot;
    return lists ? HSL_OK : HSL_NO_ROOM;
}
/* In a blank, the engine the game's: its words as at line 0, and the lists among what the supervisor starts anew at each blank (behind the game's own) */
SMALL void hsvLinesArm(HsvRearm *list)
{
    if (!H.channels) return;
    for (uint32_t i = 0; i < HSL_WORDS; ++i) if (L.hot[i]) *wordAt(i) = H.begin[i];
    while (list->cntHigh) ++list;
    for (uint32_t c = 0; c < 4u; ++c) {
        if (!(H.channels >> c & 1u)) continue;
        REG32(R_DMA(c)) = H.list[c].from;
        REG32(R_DMA(c) + 4u) = H.list[c].to;
        REG16(R_DMA(c) + 8u) = (uint16_t)H.list[c].words;
        list->cntHigh = R_DMA(c) + 10u;
        list->value = (H.list[c].to >> 24) == 5u ? 0x9260u : 0x9660u;            /* at each line's end, again and again, the destination anew */
        list->engineB = 1u;
        (++list)->cntHigh = 0;
    }
}
/* The lists go to another place, at once: each channel starts anew from its entry for the line that comes, with the first dots of a line (nothing is
 * sent before that line's end), and from the next blank on from the beginning again. */
SMALL void hsvLinesMove(const uint8_t *from, uint8_t *to)
{
    for (uint32_t i = 0; i < H.bytes; i += 4u) *(uint32_t *)(void *)(to + i) = *(const uint32_t *)(const void *)(from + i);
    written((uint32_t)to, (uint32_t)to + H.bytes);
    while (!(REG16(0x04000004u) & 2u)) ;
    while (REG16(0x04000004u) & 2u) ;
    const uint32_t y = REG16(0x04000006u);
    for (uint32_t c = 0; c < 4u; ++c) {
        if (!(H.channels >> c & 1u)) continue;
        const uint32_t base = H.list[c].from += (uint32_t)to - (uint32_t)from, ctl = REG16(R_DMA(c) + 10u);
        REG16(R_DMA(c) + 10u) = 0;
        REG32(R_DMA(c)) = base + (y < 192u ? y : 0) * H.list[c].words * (ctl & 0x400u ? 4u : 2u);
        REG16(R_DMA(c) + 10u) = (uint16_t)ctl;
        (void)REG16(R_DMA(c) + 10u);
        REG32(R_DMA(c)) = base;
    }
}
/* they end, in a blank: every word as the game was paused */
SMALL bool hsvLinesEnd(HsvRearm *list)
{
    if (!H.channels) return false;
    for (; list->cntHigh; ++list) if (H.channels >> ((list->cntHigh - R_DMA(0)) / 12u) & 1u) list->cntHigh = 0;      /* (the last ones: hsvLinesArm) */
    for (uint32_t c = 0; c < 4u; ++c) if (H.channels >> c & 1u) REG16(R_DMA(c) + 10u) = 0;
    H.channels = 0;
    for (uint32_t i = 0; i < HSL_WORDS; ++i) if (L.hot[i]) *wordAt(i) = H.now[i];
    return true;
}
/* How deep the two stacks were used: what lies below is as it was painted at the last visit (before the first: 0, as the memory was cleared). */
SMALL static uint32_t used(uint32_t *low, uint32_t words)
{
    const uint32_t paint = low[0] ? 0x5AC35AC3u : 0;
    uint32_t n = 0;
    while (n < words && low[n] == paint) ++n;
    for (uint32_t i = 0; i < words; ++i) low[i] = 0x5AC35AC3u;
    return 4u * (words - n);
}
SMALL uint32_t hsvLinesStacks(HsvWatch *w)
{
    return used((uint32_t *)(void *)((uint8_t *)w - HSV_WATCH_SAVE - HSV_WATCH_STACK), HSV_WATCH_STACK / 4u) | used(seenStack, sizeof seenStack / 4u) << 16;
}

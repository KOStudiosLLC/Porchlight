/* What is changed in a homebrew program when it is loaded (hbPatch.h). */
#include "hbPatch.h"
#include "home_brewsave.h"

static uint32_t half(const HbImage *m, uint32_t o) { return m->at[o / 4] >> (o & 2 ? 16 : 0) & 0xFFFF; }

/* An instruction's register that holds the pointer was loaded: 1 when its first use within the next instructions is a
 * plain load or store at the address itself, 0 when it is anything else. */
static int plainArm(const HbImage *m, uint32_t o, uint32_t r)
{
    for (uint32_t n = 0; n < 24 && o + 4 <= m->bytes; ++n, o += 4) {
        const uint32_t i = m->at[o / 4];
        if ((i & 0x0E000000) == 0x04000000 && (i >> 16 & 15) == r) return (i & 0x01600FFF) == 0x01000000 && (i >> 12 & 15) != r;
        if ((i & 0x0E000000) == 0x0A000000 || (i & 0x0FFFFFD0) == 0x012FFF10) continue;     /* a branch: what follows is looked at all the same */
        if ((i & 0x0C000000) == 0 && ((i >> 16 & 15) == r || (!(i & 0x02000000) && (i & 15) == r))) return 0;
    }
    return 0;
}
static int plainThumb(const HbImage *m, uint32_t o, uint32_t r)
{
    for (uint32_t n = 0; n < 24 && o + 2 <= m->bytes; ++n, o += 2) {
        const uint32_t i = half(m, o);
        if ((i & 0xF000) == 0x6000 && (i >> 3 & 7) == r) return (i & 0x07C0) == 0 && (i & 7) != r;
        if (((i & 0xF000) == 0x7000 || (i & 0xF000) == 0x8000 || (i & 0xF000) == 0x5000) && (i >> 3 & 7) == r) return 0;
        if ((i & 0xE000) == 0x2000 && (i >> 8 & 7) == r) return 0;
        if ((i & 0xF800) == 0x4800 && (i >> 8 & 7) == r) return 0;
    }
    return 0;
}

/* Every load of the word at offset w: how many there are, and whether all are the known form. */
static uint32_t loads(const HbImage *m, uint32_t w, uint32_t *odd)
{
    uint32_t n = 0;
    for (uint32_t o = w > 4100 ? (w - 4100) & ~3u : 0; o < w; o += 4) {
        const uint32_t i = m->at[o / 4];
        if ((i & 0x0F7F0000) == 0x051F0000 && (i & 0x00800000) && o + 8 + (i & 0xFFF) == w) {
            ++n;
            if (!plainArm(m, o + 4, i >> 12 & 15)) ++*odd;
        }
    }
    for (uint32_t o = w > 1028 ? (w - 1028) & ~1u : 0; o < w; o += 2) {
        const uint32_t i = half(m, o);
        if ((i & 0xF800) == 0x4800 && ((o + 4) & ~3u) + (i & 0xFF) * 4 == w) {
            ++n;
            if (!plainThumb(m, o + 2, i >> 8 & 7)) ++*odd;
        }
    }
    return n;
}
static uint32_t redirect(const HbImage *m, uint32_t a, uint32_t b, uint32_t to, uint32_t *odd)
{
    uint32_t n = 0;
    for (uint32_t w = 0; w + 4 <= m->bytes; w += 4) {
        if (m->at[w / 4] != a && m->at[w / 4] != b) continue;
        uint32_t wrong = 0;
        if (!loads(m, w, &wrong)) continue;             /* a number that looks the same */
        if (wrong) { ++*odd; continue; }
        m->at[w / 4] = to;
        ++n;
    }
    return n;
}

/* The same word reached from the start of its page: ldr rB, =0x0380F000; str rS, [rB, #0xFFC]; ldr rB, =(another). Only if
 * nothing else loads that number from there. */
static uint32_t paged(const HbImage *m, uint32_t to)
{
    uint32_t n = 0;
    for (uint32_t o = 0; o + 12 <= m->bytes; o += 4) {
        const uint32_t *i = m->at + o / 4, b = i[0] >> 12 & 15, l = o + 8 + (i[0] & 0xFFF);
        if ((i[0] & 0xFFFF0000) != 0xE59F0000 || (l & 3) || l + 4 > m->bytes || (m->at[l / 4] != 0x0380F000 && m->at[l / 4] != 0x03FFF000)) continue;
        if ((i[1] & 0xFFFF0FFF) != (0xE5800FFC | b << 16) || (i[2] & 0xFFFFF000) != (0xE59F0000 | b << 12)) continue;
        uint32_t users = 0;
        for (uint32_t u = l > 4104 ? l - 4104 : 0; u < l; u += 4)
            if ((m->at[u / 4] & 0x0FFF0000) == 0x059F0000 && u + 8 + (m->at[u / 4] & 0xFFF) == l) ++users;
        if (users != 1) continue;
        m->at[l / 4] = to - 0xFFC;
        ++n;
    }
    return n;
}

/* A vector table of the program's own: six times "ldr pc, [pc, #16]", two words, then the six addresses. */
static void table(const HbImage *m, const HbPlaces *to, HbFound *f)
{
    for (uint32_t w = 0; w + 64 <= m->bytes; w += 4) {
        const uint32_t *v = m->at + w / 4;
        uint32_t n = 0;
        while (n < 8 && (v[n] & 0xFFFFF000) == 0xE59FF000) ++n;
        if (n < 6) continue;
        const uint32_t from = n == 8 ? 6 : n - 1;       /* the interrupt is the seventh of eight, or the last of those there */
        const uint32_t at = w + from * 4 + 8 + (v[from] & 0xFFF);
        if (at + 4 > m->bytes) continue;
        f->table9 = m->base + at;
        f->irq9 = m->at[at / 4];
        m->at[at / 4] = to->vector9;
        /* sub lr, #8; ldr sp, =pointer; orr sp, #2; push {r12, lr}; push {control word, saved status}; unit off; call [pointer], which lies where that stack begins */
        static const uint32_t fault[13] = { 0xE24EE008, 0xE59FD000, 0xE38DD002, 0xE92D5000, 0xEE11CF10, 0xE14FE000, 0xE92D5000, 0xE3CCC001, 0xEE01CF10, 0xE3CDC003, 0xE59CC010, 0xE35C0000, 0x112FFF3C };
        for (uint32_t o = 0; o + 56 <= m->bytes; o += 4) {
            const uint32_t *i = m->at + o / 4, l = o + 12 + (i[1] & 0xFFF);
            uint32_t k = 0;
            while (k < 13 && (k == 1 ? i[1] & 0xFFFFF000 : i[k]) == fault[k]) ++k;
            if (k == 13 && !(l & 3) && l + 4 <= m->bytes && m->at[l / 4] == 0x02FFFD9C) { f->fault9 = 0x02FFFD9C; break; }
        }
        return;
    }
}

/* A program that makes its own vectors in its fast memory, at address 0, a branch each:
 * ldr r0, =code; sub r0, #0x18; sub r0, #8; mov r1, #0xEA000000; orr r1, r0, lsr #2; mov r0, #0x18; str r1, [r0]
 * Its protection map may forbid all reading there and of the hardware between two interrupts, so nothing can be fetched
 * from the vector itself. The first words behind the vectors are free in the fast memory's contents (looked at): there goes
 * a stub that saves the BIOS's six words, opens the map and goes on in the resident part, which puts the map back. */
static void ownCode(const HbImage *m, const HbPlaces *to, HbFound *f)
{
    static const uint32_t make[6] = { 0xE2400018, 0xE2400008, 0xE3A014EA, 0xE1811120, 0xE3A00018, 0xE5801000 };
    uint32_t stub = 0;
    for (uint32_t w = 4; w + 4 <= m->bytes && !stub; w += 4) {              /* "from here in the program, to behind the vectors" */
        const uint32_t from = m->at[w / 4 - 1] - m->base;
        if (m->at[w / 4] != 0x01000020 || (from & 3) || from >= m->bytes || m->bytes - from < 0x8000) continue;
        uint32_t n = 0;
        while (n < 8 && !m->at[from / 4 + n]) ++n;
        if (n == 8) stub = from;
    }
    if (!stub) return;
    for (uint32_t w = 0; w + 28 <= m->bytes; w += 4) {
        const uint32_t *i = m->at + w / 4, at = w + 8 + (i[0] & 0xFFF);
        uint32_t n = 0;
        if ((i[0] & 0xFFFFF000) != 0xE59F0000 || (at & 3) || at + 4 > m->bytes) continue;
        while (n < 6 && i[n + 1] == make[n]) ++n;
        if (n < 6 || (m->at[at / 4] & 0xFF000000) != 0x01000000) continue;
        f->code9 = m->base + at;
        f->irq9 = m->at[at / 4];
        m->at[at / 4] = 0x01000020;
        uint32_t *s = m->at + stub / 4;
        s[0] = 0xE92D500F;                              /* stmfd sp!, {r0-r3, r12, lr} */
        s[1] = 0xEE150F50;                              /* mrc p15, 0, r0, c5, c0, 2 */
        s[2] = 0xE3E01000;                              /* mvn r1, #0 */
        s[3] = 0xEE051F10;                              /* mcr p15, 0, r1, c5, c0, 0 */
        s[4] = 0xE51FF004;                              /* ldr pc, [pc, #-4] */
        s[5] = to->rights9;
        return;
    }
}

static uint32_t number(uint32_t i) { const uint32_t r = i >> 7 & 30, v = i & 0xFF; return r ? v >> r | v << (32 - r) : v; }

/* Such a program may keep the start of a large file in memory, in one area: "mov r2, #size; mov r1, #area; ldr r0, =file;
 * mov or ldr ..; bl read". Whether a place of the file is in memory it tells by the place's own address (0x08000000 on):
 * "cmp rN, #end", and for the code it runs from there, page by page, "ldr rN, =end - 0x1000; cmp rM, rN; ble". What is
 * not in memory comes through its card store. With the resident part in that area, the area ends below it: all of these
 * say so, or none. (Main memory once more at 0x0C000000.) */
static void area(const HbImage *m, const HbPlaces *to, HbFound *f)
{
    const uint32_t hold = to->end + 0x0A000000;
    for (uint32_t w = 0; w + 16 <= m->bytes; w += 4) {
        uint32_t *i = m->at + w / 4;
        if ((i[0] & 0xFFFFF000) != 0xE3A02000 || (i[1] & 0xFFFFF000) != 0xE3A01000 || (i[3] & 0xFF000000) != 0xEB000000) continue;
        const uint32_t size = number(i[0]), at = number(i[1]);
        if (at < 0x0C000000 || size < 0x400000 || at + size > 0x0D000000 || at >= hold || at + size <= hold) continue;
        const uint32_t end = 0x08000000 + size, low = (0x08000000 + hold - at) & 0xFFF00000;   /* (one instruction can name it) */
        uint32_t compared = 0, pages = 0;
        for (uint32_t c = 0; c + 4 <= m->bytes; c += 4) {
            uint32_t *x = m->at + c / 4;
            if ((x[0] & 0xFFF0F000) == 0xE3500000 && number(x[0]) == end) { x[0] = (x[0] & 0xFFFFF000) | 0x600 | low >> 20; ++compared; }
            const uint32_t l = c + 8 + (x[0] & 0xFFF);
            if ((x[0] & 0xFFFF0000) != 0xE59F0000 || c + 12 > m->bytes || (l & 3) || l + 4 > m->bytes || m->at[l / 4] != end - 0x1000) continue;
            if ((x[1] & 0xFFF0FFFF) != (0xE1500000 | (x[0] >> 12 & 15)) || (x[2] & 0xFF000000) != 0xDA000000) continue;
            m->at[l / 4] = low - 0x1000;
            ++pages;
        }
        if (compared && pages) {
            i[0] = (i[0] & 0xFFFFF000) | 0x600 | (low - 0x08000000) >> 20;
            f->area9 = at;
        }
        return;
    }
}

/* The library's message loop (fifo): after a message's handler it switches the interrupts on, looks whether another
 * message has come, and if not says that it is no longer busy. One that comes between the look and the word is put into the
 * inbox and stays there: the sender waits for ever. The hold makes every interrupt of the first processor a little later,
 * and the answer to an answer then comes just there (seen: "start the card" of a program's first card access).
 * movs rX, #1; str rX, [IME]; b look  ->  movs rX, #0: the look is made with interrupts off. Before the next handler, and
 * at the loop's end, the library sets them itself. look: ldr rA, =inbox; ldr rB, =0xFFFF; ldrh rA, [rA]; cmp rA, rB; bne */
static uint32_t mail(const HbImage *m)
{
    uint32_t n = 0;
    for (uint32_t o = 4; o + 2 <= m->bytes; o += 2) {
        const uint32_t set = half(m, o - 4), store = half(m, o - 2), go = half(m, o);
        if ((go & 0xF800) != 0xE000 || (store & 0xFFC0) != 0x6000 || (set & 0xF8FF) != 0x2001 || (set >> 8 & 7) != (store & 7)) continue;
        const uint32_t look = o + 4 + ((go & 0x7FF) << 1) - (go & 0x400 ? 0x1000 : 0);      /* (a place before the start becomes a large number) */
        if (look >= m->bytes || look + 10 > m->bytes) continue;
        const uint32_t a = half(m, look), b = half(m, look + 2), ra = a >> 8 & 7, rb = b >> 8 & 7, at = ((look + 6) & ~3u) + (b & 0xFF) * 4;
        if ((a & 0xF800) != 0x4800 || (b & 0xF800) != 0x4800 || half(m, look + 4) != (0x8800 | ra << 3 | ra) ||
            half(m, look + 6) != (0x4280 | rb << 3 | ra) || (half(m, look + 8) & 0xFF00) != 0xD100) continue;
        if (at + 4 > m->bytes || m->at[at / 4] != 0xFFFF) continue;
        m->at[(o - 4) / 4] &= ~(1u << ((o - 4) & 2 ? 16 : 0));
        ++n;
    }
    return n;
}

/* A program that knows 4 MB finds them again from 0x02400000 on, and uses that: the same memory with other cache rules, or
 * the address the other processor happens to use. With all of the memory open something else is there, but at 0x0C000000 the
 * memory comes again as well. So each such address that is loaded as a constant (ldr rX, [pc, ...] in ARM code; the words of
 * the protection map with it) points there. Not the page at the end, 0x027FF000: both processors have it at that address
 * (some make it with instructions), and the map's 0x0240002B is what keeps it out of the cache. */
static uint32_t mirrors(const HbImage *m)
{
    uint32_t n = 0;
    for (uint32_t o = 0; o + 4 <= m->bytes; o += 4) {
        const uint32_t i = m->at[o / 4];
        if ((i & 0x0F7F0000) != 0x051F0000 || i >> 28 == 15) continue;
        const uint32_t at = i & 0x00800000 ? o + 8 + (i & 0xFFF) : o + 8 - (i & 0xFFF);
        if ((at & 3) || at >= m->bytes || m->at[at / 4] < 0x02400000 || m->at[at / 4] >= 0x027FF000 || m->at[at / 4] == 0x0240002B) continue;
        m->at[at / 4] += 0x0C000000 - 0x02400000;
        ++n;
    }
    return n;
}
/* The same where the address is in the instruction itself: rsb, add, orr or mov with a number from 0x02400000 to 0x027BFFFF
 * (from 0x027C0000 on it is on its way to the page at the end). The new one takes two instructions: they stand aside, with
 * the way back. Not in what the start code copies elsewhere, which begins where the first ldr r1, = of the start code says:
 * such a branch would not go where it should. */
static uint32_t mirrorsAside(const HbImage *m, const HbPlaces *to)
{
    uint32_t n = 0, end = m->bytes;
    for (uint32_t o = 0; o < 0x200 && o + 4 <= m->bytes; o += 4) {
        const uint32_t i = m->at[o / 4], at = o + 8 + (i & 0xFFF);
        if ((i & 0xFFFFF000) != 0xE59F1000 || (at & 3) || at >= m->bytes) continue;
        const uint32_t from = m->at[at / 4] - m->base;
        if (from >= 0x400 && from < end) end = from;
    }
    for (uint32_t o = 0; o + 4 <= end && n < HB_SIDE; o += 4) {
        const uint32_t i = m->at[o / 4], op = i >> 21 & 15, turn = i >> 7 & 30, x = i & 0xFF;
        if ((i & 0x0E100000) != 0x02000000 || i >> 28 == 15 || (op != 3 && op != 4 && op != 12 && op != 13)) continue;
        const uint32_t v = turn ? x >> turn | x << (32 - turn) : x;
        if (v < 0x02400000 || v >= 0x027C0000) continue;
        const uint32_t rest = (v - 0x02400000) >> 16, rd = i >> 12 & 15, side = to->side9 + n * 12;    /* (v's last 16 bits are 0) */
        uint32_t *s = to->side + n * 3;
        if (v & 0xFFFF || rd == 15 || (op != 13 && (i >> 16 & 15) == 15)) continue;          /* (pc is another one there) */
        s[0] = 0xE2000000 | (i & 0x01FFF000) | 0x303;                                       /* the same with 0x0C000000 */
        s[1] = (op == 12 ? 0xE3800800 : 0xE2800800) | rd << 16 | rd << 12 | rest;           /* add (orr) rD, rD, #rest << 16 */
        s[2] = 0xEA000000 | (((m->base + o + 4) - (side + 8) - 8) >> 2 & 0xFFFFFF);         /* b back */
        m->at[o / 4] = (i & 0xF0000000) | 0x0A000000 | ((side - (m->base + o) - 8) >> 2 & 0xFFFFFF);
        ++n;
    }
    return n;
}

/* Such a program may make a protection map of its own later, in one piece of code: "ldr r0, =region N; mcr" for each of the
 * eight, then what may be cached and the rights. With its 4 MB of main memory in it the resident part's code would run
 * uncached, at every interrupt (seen: an emulator with one a display line lost a tenth of its speed). If its last region is
 * switched off, that one becomes the resident part's: code cached, data not. */
static uint32_t ownMap(const HbImage *m, const HbPlaces *to)
{
    uint32_t n = 0;
    for (uint32_t w = 0; w + 96 <= m->bytes; w += 4) {
        uint32_t *i = m->at + w / 4, *cached = 0, *rights = 0;
        const uint32_t at = w + 8 + (i[0] & 0xFFF);
        if ((i[0] & 0xFFFFF000) != 0xE59F0000 || i[1] != 0xEE060F17 || (at & 3) || at >= m->bytes || m->at[at / 4] & 1) continue;
        for (uint32_t k = 2; k < 22; ++k) {
            const uint32_t l = w + k * 4 + 8 + (i[k] & 0xFFF);
            if ((i[k] & 0xFFFFFF00) == 0xE3A00000 && i[k + 1] == 0xEE020F30) cached = i + k;            /* mov r0, #; mcr c2, c0, 1 */
            if ((i[k] & 0xFFFFF000) == 0xE59F0000 && i[k + 1] == 0xEE050F70 && !(l & 3) && l < m->bytes) rights = m->at + l / 4;     /* c5, c0, 3 */
        }
        if (!cached || !rights || *rights >> 28 != 3) continue;
        m->at[at / 4] = (to->end & 0xFFFE0000) | 0x21;                  /* 128 KB, which begin at a multiple of 128 KB only: all of ours is in these (main.brew.c) */
        *cached |= 0x80;
        ++n;
    }
    return n;
}

/* A program, or a part of one, that has interrupts off and waits for the picture by looking at the display's state: until the
 * blank is over, then until the next one. Nothing of it is ever interrupted, so a request is taken in the second loop. Only the
 * two loops together are known for this wait; the code may run elsewhere than it lies, so the way out is an address. */
static uint32_t waits(const HbImage *m, const HbPlaces *to)
{
    uint32_t n = 0;
    for (uint32_t o = 24; o + 12 <= m->bytes; o += 4) {
        uint32_t *w = m->at + o / 4;
        const uint32_t r = w[0] >> 12 & 15;
        if ((w[0] & 0xFFF00FFF) != 0xE1D000B4 || r > 12 || w[1] != (0xE3100001 | r << 16) || w[2] != 0x0AFFFFFC) continue;
        for (uint32_t b = 3; b <= 6; ++b) {                     /* (between them perhaps the address, in another register) */
            const uint32_t *v = w - b, q = v[0] >> 12 & 15;
            if ((v[0] & 0xFFF00FFF) != 0xE1D000B4 || v[1] != (0xE3100001 | q << 16) || v[2] != 0x1AFFFFFC) continue;
            w[0] = 0xE1A0000F | r << 12;                        /* mov rX, pc */
            w[1] = 0xE51FF004;                                  /* ldr pc, [pc, #-4] */
            w[2] = to->wait9 + r * 12;
            ++n;
            break;
        }
    }
    return n;
}

/* The newest library has a thread for the power chip. It asks the chip for its cause once when it starts, before any
 * interrupt: a tap made while the program was loading ends the program there. (Seen.) The hold takes the chip's interrupts and
 * asks the chip itself (homekeeper/source7), so that thread reads the chip's version and finds no cause:
 * movs r1, #0x10; movs r0, #0x4A; bl read; movs r4, r0; ldr r0, =lock; bl unlock; tst r4, r7 */
void hbPower(const HbImage *m, HbFound *f)
{
    for (uint32_t o = 0; o + 18 <= m->bytes; o += 2) {
        if (half(m, o) != 0x2110 || half(m, o + 2) != 0x204A || (half(m, o + 4) & 0xF800) != 0xF000 || half(m, o + 8) != 0x0004 ||
            (half(m, o + 10) & 0xFF00) != 0x4800 || (half(m, o + 12) & 0xF800) != 0xF000 || half(m, o + 16) != 0x423C) continue;
        m->at[o / 4] ^= 0x0010u << (o & 2 ? 16 : 0);                    /* movs r1, #0 */
        m->at[(o + 8) / 4] ^= (0x0004u ^ 0x2400u) << (o & 2 ? 16 : 0);  /* movs r4, #0 */
        ++f->power;
    }
}

/* The oldest library's programs, held or not: all of the memory is open, and what they take for their 4 MB coming again is not
 * there. (A program with the newer start code knows how much there is.) */
void hbMemory(const HbImage *arm9, const HbImage *arm7, const HbPlaces *to, HbFound *f)
{
    bool newer = f->end9;
    for (uint32_t w = 0; w + 8 <= arm9->bytes && w < 0x1000; w += 4) newer |= arm9->at[w / 4] == 0xE2488903;
    /* the oldest library knows 4 MB and stays in them: ldr r0, =0x0200002B; mcr p15, 0, r0, c6, c1, 0 (its main memory: 4 MB, now 16) */
    for (uint32_t w = 0; !newer && w + 8 <= arm9->bytes && w < 0x400; w += 4) {
        const uint32_t i = arm9->at[w / 4], at = w + 8 + (i & 0xFFF);
        if ((i & 0xFFFFF000) != 0xE59F0000 || arm9->at[w / 4 + 1] != 0xEE060F11 || at + 4 > arm9->bytes || arm9->at[at / 4] != 0x0200002B) continue;
        arm9->at[at / 4] = 0x0200002F;
        ++f->small9;
    }
    /* That library's memUncached: 4 MB on, the same memory comes again there, not cached. Not so when all of the memory is
     * open; it comes again at 0x0C000000, in the region of the cartridge, which that library has uncached:
     * add rD, rN, #0x400000 -> #0x0A000000 */
    for (uint32_t w = 0; f->small9 && w + 4 <= arm9->bytes; w += 4)
        if ((arm9->at[w / 4] & 0xFFF00FFF) == 0xE2800501) arm9->at[w / 4] = (arm9->at[w / 4] & 0xFFFFF000) | 0x40A;
    if (f->small9) f->again = mirrors(arm9) + mirrors(arm7);
    if (f->small9) f->map9 = ownMap(arm9, to);
    if (f->again) f->again += mirrorsAside(arm9, to);               /* (alone, such a word is rather a number in a table) */
}

/* An instruction's constant: eight bits, turned. Not every number is one. */
static bool constant(uint32_t v, uint32_t *bits)
{
    for (uint32_t r = 0; r < 32; r += 2) {
        const uint32_t b = r ? v << r | v >> (32 - r) : v;
        if (b < 0x100) { *bits = r << 7 | b; return true; }
    }
    return false;
}
/* BlocksDS from January 2027 on has its start routine in C. Once in it: sub rD, rN, #0xC000, from the end of memory. In DSi mode that is the end of all
 * 16 MB: down to the resident part's start instead. In DS mode the program ends far below that anyway. Where the routine is, one of two things says:
 * behind it stands the number its two processors meet by, "BlocksDS"; or, in the builds that do not have it, the routine itself chooses between the three
 * ends there are, right before the step: mov rX, #0x03000000; mov(ne) rX, #0x02800000; mov(eq) rX, #0x02400000. */
#define ROUTINE 0x400u
static bool chooses(const HbImage *m, uint32_t step)
{
    uint32_t ends = 0;
    for (uint32_t o = step > ROUTINE ? step - ROUTINE : 0; o < step; o += 4) {
        const uint32_t i = m->at[o / 4];
        if ((i & 0x0FFF0000) != 0x03A00000 || i >> 28 == 15) continue;
        const uint32_t v = number(i);
        ends |= v == 0x03000000 ? 1 : v == 0x02800000 ? 2 : v == 0x02400000 ? 4 : 0;
    }
    return ends == 7;
}
static void startInC(const HbImage *m, const HbPlaces *to, HbFound *f)
{
    uint32_t down, last = 0;
    const bool other = f->end9;                 /* it has one of the older routines: then such numbers are somebody else's */
    if (!constant(0x03000000 - to->end, &down)) return;
    for (uint32_t w = 0; w + 4 <= m->bytes; w += 4) {
        if ((m->at[w / 4] & 0xFFF00FFF) != 0xE2400903) continue;
        const uint32_t before = last;
        last = w + 4;
        bool its = false, two = before && w + 4 - before < ROUTINE;
        for (uint32_t o = w + 4; o < w + 4 + ROUTINE && o + 8 <= m->bytes && !two; o += 4) {
            two = (m->at[o / 4] & 0xFFF00FFF) == 0xE2400903;
            if (m->at[o / 4] == 0x6B734453 && m->at[o / 4 + 1] == 0x426C6F63) { its = true; break; }
        }
        if (two || (!its && (other || !chooses(m, w)))) continue;
        if (to->twl) m->at[w / 4] = (m->at[w / 4] & 0xFFFFF000) | down;
        ++f->end9;
    }
}

uint32_t hbPause(const HbImage *m)
{
    static const uint32_t tag[10] = { 0x454D4F48, 0x5541502D, 0x412D4553, 0x44454B53 };    /* "HOME-PAUSE-ASKED"; the rest is 0 */
    for (uint32_t w = -m->base & 31; w + 64 <= m->bytes; w += 32) {
        uint32_t n = 0;
        while (n < 10 && m->at[w / 4 + n] == tag[n]) ++n;
        if (n == 10) return m->base + w + 32;
    }
    return 0;
}

void hbPatch(const HbImage *arm9, const HbImage *arm7, const HbPlaces *to, HbFound *f)
{
    *f = (HbFound){0};
    f->vector9 = redirect(arm9, 0x0B003FFC, 0x02FF3FFC, to->handler9, &f->odd);
    if (!f->vector9) f->vector9 = redirect(arm9, 0x02FF7FFC, 0x02FF7FFC, to->handler9, &f->odd);   /* the newest BlocksDS: its fast memory begins at 0x02FF4000 */
    f->vector7 = redirect(arm7, 0x0380FFFC, 0x03FFFFFC, to->handler7, &f->odd);
    if (!f->vector7) f->vector7 = paged(arm7, to->handler7);
    if (!f->vector9) table(arm9, to, f);
    if (!f->vector9 && !f->table9) ownCode(arm9, to, f);
    if (f->code9) area(arm9, to, f);
    /* the first processor's start code: sub r8, r8, #0xC000; str r8, [r1] */
    for (uint32_t w = 0; w + 8 <= arm9->bytes && w < 0x1000; w += 4) {
        if (arm9->at[w / 4] != 0xE2488903) continue;
        arm9->at[w / 4] = 0xEB000000 | ((to->end9 - (arm9->base + w) - 8) >> 2 & 0xFFFFFF);     /* bl */
        ++f->end9;
    }
    /* the same of an older library (libnds up to 1.8): in DSi mode the end is a number: cmp r11, #1; ldreq r8, =end; subne r8, r8, #0xC000; str r8, [r1].
     * Nothing else may load that number. Its DS half goes through the resident part like the other one. */
    for (uint32_t w = 0; w + 16 <= arm9->bytes && w < 0x1000; w += 4) {
        uint32_t *i = arm9->at + w / 4, odd = 0;
        const uint32_t at = w + 12 + (i[1] & 0xFFF);
        if (i[0] != 0xE35B0001 || (i[1] & 0xFFFFF000) != 0x059F8000 || i[2] != 0x12488903 || i[3] != 0xE5818000) continue;
        if ((at & 3) || at + 4 > arm9->bytes || arm9->at[at / 4] <= to->end || arm9->at[at / 4] > 0x03000000 || loads(arm9, at, &odd) != 1) continue;
        arm9->at[at / 4] = to->end;
        i[2] = 0x1B000000 | ((to->end9 - (arm9->base + w + 8) - 8) >> 2 & 0xFFFFFF);           /* blne */
        ++f->end9;
    }
    startInC(arm9, to, f);
    hbMemory(arm9, arm7, to, f);
    f->mail = mail(arm9) + mail(arm7);
    f->waits = waits(arm9, to);
    /* the newest library: the second processor's start code tells the first one where memory ends. "MOD7" behind its first
     * instruction; cmp r4, #0; ldr r4, =end; bne */
    if (arm7->bytes > 0x200 && arm7->at[1] == 0x37444F4D) {
        for (uint32_t w = 8; w < 0x180; w += 4) {
            const uint32_t i = arm7->at[w / 4], at = w + 8 + (i & 0xFFF);
            if (arm7->at[w / 4 - 1] != 0xE3540000 || (i & 0xFFFFF000) != 0xE59F4000 || at + 4 > arm7->bytes) continue;
            if (arm7->at[at / 4] > to->end && arm7->at[at / 4] < 0x03000000) { arm7->at[at / 4] = to->end; ++f->end7; }
        }
    }
}

/* The number that "ldr rD, [pc, #n]" (the instruction's upper 20 bits: ldr) at byte w loads; 0: it is no such instruction. */
static uint32_t literal(const HbImage *m, uint32_t w, uint32_t ldr)
{
    const uint32_t i = m->at[w / 4], at = w + 8 + (i & 0xFFF);
    return i >> 12 == ldr && !(at & 3) && at + 4 <= m->bytes ? m->at[at / 4] : 0;
}
static uint32_t goes(const HbImage *m, uint32_t w)              /* where a branch (with or without the way back) at offset w goes, 0: it is none */
{
    const uint32_t i = m->at[w / 4];
    return (i & 0xFE000000) == 0xEA000000 ? m->base + w + 8 + ((uint32_t)((int32_t)(i << 8) >> 6)) : 0;
}
bool hbSave(const HbImage *arm9, uint32_t around9, BrewSave *s, uint32_t was[4])
{
    uint32_t loads = 0, writers = 0, swaps = 0, starts = 0, load = 0, swap = 0, start = 0, write = 0;
    *s = (BrewSave){0};
    for (uint32_t w = 0; w + 0x80 <= arm9->bytes; w += 4) {
        const uint32_t *i = &arm9->at[w / 4];
        /* Super Nintendo: push {r4, r5, lr}; ldr r4, =the table; ... ldr r2, [r4, #20]; mov r0, r5; ldr r1, [r4, #12]; add r2, r2, #1;
         * bl (reads the file); mov r0, #0 (the function that writes it has the same up to here, and ends at once) */
        if (i[0] == 0xE92D4030 && i[16] == 0xE5942014 && i[17] == 0xE1A00005 && i[18] == 0xE594100C && i[19] == 0xE2822001 && i[20] >> 24 == 0xEB && i[21] == 0xE3A00000) {
            s->kind = BSV_SNES;
            s->base = literal(arm9, w + 4, 0xE59F4);
            load = w;
            ++loads;
        }
        /* Mega Drive: push {r4-r10, lr}; mov r7, r1; mov r5, r2 */
        if (i[0] == 0xE92D47F0 && i[1] == 0xE1A07001 && i[2] == 0xE1A05002) { load = w; ++loads; }
        /* and the function that writes the file: ldr r7, =the settings' word; ...; ldrb r3, [r0, #0x264]; ldr r4, [r0, #0x248]; cmp r3, #0;
         * ldrne r2, [r0, #0x24C]; ldrne r3, =the window; ...; ldr r6, =the buffer; addne r6, r2, r3 */
        if (i[0] == 0xE5D03264 && i[1] == 0xE5904248 && i[2] == 0xE3530000 && i[3] == 0x1590224C && i[7] == 0x10826003 && w >= 20) {
            s->kind = BSV_MD;
            s->base = literal(arm9, w - 16, 0xE59F7);
            s->window = literal(arm9, w + 16, 0x159F3);
            s->buffer = literal(arm9, w + 24, 0xE59F6);
            write = w - 20;                                     /* push {r4-r7, lr} */
            if (!s->window || !s->buffer || arm9->at[write / 4] != 0xE92D40F0) s->base = 0;
            ++writers;
        }
        /* and the one that exchanges the two: ldr r3, =the settings' word; push {lr}; ldr r12, [r3]; ldr r2, [r12, #0x25C]; cmp r2, #0; popeq {pc};
         * ldrb r2, [r12, #0x264]. The second can stand elsewhere. */
        if (i[0] >> 12 == 0xE59F3 && i[1] == 0xE52DE004 && i[2] == 0xE593C000 && i[3] == 0xE59C225C && i[4] == 0xE3520000 && i[5] == 0x049DF004 && i[6] == 0xE5DC2264) {
            swap = w + 4;
            ++swaps;
        }
    }
    const bool md = s->kind == BSV_MD;
    s->kind = BSV_NONE;
    if (loads != 1 || !s->base || writers != md || swaps != md) return false;
    /* Where a game starts. Super Nintendo: the function called right before the load, wherever it is called (it empties the save memory). Mega Drive:
     * the one that has the load in it (it reads the game over the window). */
    for (uint32_t w = 4; w < arm9->bytes; w += 4) {
        if (goes(arm9, w) != arm9->base + load) continue;
        if (!md) {
            if (arm9->at[w / 4] >> 24 == 0xEB && arm9->at[w / 4 - 1] >> 24 == 0xEB) { start = goes(arm9, w - 4) - arm9->base; ++starts; }
        } else {
            uint32_t p = w;
            while (p > 4 && w - p < 0x400 && arm9->at[p / 4] >> 12 != 0xE92D4) p -= 4;
            start = p;
            ++starts;
        }
    }
    if (starts != 1 || start >= arm9->bytes || arm9->at[start / 4] >> 12 != 0xE92D4) return false;
    uint32_t calls = 0;
    for (uint32_t w = 0; w + 24 <= arm9->bytes; w += 4) {
        if (goes(arm9, w) != arm9->base + start) continue;
        ++calls;
        uint32_t n = 1;
        while (!md && n < 5 && goes(arm9, w + n * 4) != arm9->base + load) ++n;
        if (n == 5) return false;                               /* (nothing would say that its save memory is whole again) */
    }
    if (!calls) return false;
    s->kind = md ? BSV_MD : BSV_SNES;
    const uint32_t at[4] = { load, start, swap, write };
    for (uint32_t n = 0; n < (md ? 4u : 2u); ++n) {
        s->hook[n] = arm9->base + at[n];
        was[n] = arm9->at[at[n] / 4];
        arm9->at[at[n] / 4] = 0xEA000000 | ((around9 + n * BSV_AROUND * 4 - s->hook[n] - 8) >> 2 & 0xFFFFFF);
    }
    return true;
}

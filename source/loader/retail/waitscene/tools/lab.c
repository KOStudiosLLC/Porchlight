/* lab: the player off the console, on simulated video memory, with a loading played to it. lab <WaitBlock> <loading> <frames.rgb> [events.tsv]
 * The loading, a line each, times in pictures since the scene began:
 *   e T FRAMES AFTER            what it says then (expect)
 *   s T OUT LIVE IN - LEAP      Home gets ready: it says so at T; then OUT pictures in which nobody draws, LIVE in which Home does, IN again nobody; LEAP: what it says the leap may take
 *   x T                         the loading is over: cut
 * Writes both screens of every picture, 256 x 384 RGB, the hinge left out. OLD: the player of before. */
#define WAIT_HOST 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../waitscene.h"
WaitPlayer hostPlayer;
static uint8_t A[0x20000], B[0x20000], F[0x4000], HI[0xC000], pal[0x800], oam[0x800], io[0x2000];
uint8_t *hostAt(uint32_t a)
{
    if (a >= 0x04000000 && a < 0x04002000) return io + (a - 0x04000000);
    if (a >= 0x05000000 && a < 0x05000800) return pal + (a - 0x05000000);
    if (a >= 0x06000000 && a < 0x06020000) return A + (a - 0x06000000);
    if (a >= 0x06200000 && a < 0x0620C000) return HI + (a - 0x06200000);
    if (a >= 0x06400000 && a < 0x06404000) return F + (a - 0x06400000);
    if (a >= 0x06800000 && a < 0x06820000) return A + (a - 0x06800000);
    if (a >= 0x06820000 && a < 0x06840000) return B + (a - 0x06820000);
    if (a >= 0x06890000 && a < 0x06894000) return F + (a - 0x06890000);
    if (a >= 0x06898000 && a < 0x068A4000) return HI + (a - 0x06898000);
    if (a >= 0x07000000 && a < 0x07000800) return oam + (a - 0x07000000);
    fprintf(stderr, "address %08x\n", a); abort();
}
static int pictures; static FILE *events;
static void told(const char *what, int bead, int many);
#define TELL(what, bead, many) told(what, bead, many)
#ifdef OLD
static void standsNow(void); static void standsNot(void);
#endif
#ifndef OLD                              /* GROUND=rrggbb in the environment: that ground in place of the one it would choose */
#include "../paper.h"
static const uint8_t *groundOr(const uint8_t *ic, const Rgb *c, int n, uint32_t pick)
{
    static uint8_t own[3]; const char *const g = getenv("GROUND"); unsigned v;
    if (!g || sscanf(g, "%x", &v) != 1) return choosePaper(ic, c, n, pick);
    own[0] = v >> 16; own[1] = v >> 8; own[2] = v; return own;
}
#define choosePaper groundOr
#endif
#include "../source/wait.c"
#ifndef OLD
static void told(const char *what, int bead, int many)
{
    int x = 0, y = 0, i; const int one = !strcmp(what, "land");
    if (!events) return;
    for (i = bead; i < bead + (one ? 1 : many) && i < W.n; ++i) x += BOARD_X + (PEG[i] & 31) * PITCH + 2, y += BOARD_Y + (PEG[i] >> 5 & 31) * PITCH + 2;
    i -= bead; if (i < 1) i = 1;
    fprintf(events, "%d\t%s\t%d\t%d\t%d\t%d\n", pictures, what, x / i, y / i, many, W.next);
}
/* What the player does not say itself (P/lanes/OS/EVENTS.md): the heap, who gathers, who goes, the iron, the leap. */
#define REAL(n) ((n) * 16 / W.pace)      /* the scene's time in pictures */
static void watch(void)
{
    static int next, up, ironed, leapt, gone; int i, m = 0, x = 0;
    if (!events) return;
    for (i = W.called; i < W.n; ++i) if (W.t - (W.ground + WHEN(i)) == FALL && W.t < 90) ++m, x += X(i) + 4;
    if (m) fprintf(events, "%d\theap\t%d\t%d\t%d\t0\n", pictures, x / m, 180, m);
    if (W.next != next || W.gone > gone) { fprintf(events, "%d\t%s\t%d\t%d\t%d\t%d\n", pictures, W.gone ? "handful" : "gather", X(W.first) + 4, Y(W.first) + 4, W.due - W.first, W.next); next = W.next; gone = W.gone; }
    for (m = x = 0, i = up; i < W.up && i < W.n; ++i) ++m, x += X(i) + 4;
    if (m && !leapt && W.up <= W.n) fprintf(events, "%d\tgo\t%d\t%d\t%d\t%d\n", pictures, x / m, Y(W.up - 1) + 4, m, W.next);
    up = most(up, W.up);
    if (W.handAt) ironed = 1;                                  /* Home does it (standsNow) */
    if (W.melted && !ironed++) fprintf(events, "%d\tiron\t128\t96\t%d\t0\n", pictures, REAL(SHINE));
    if (W.leapAt >= 0 && !leapt++) { fprintf(events, "%d\tcrouch\t128\t96\t%d\t0\n", pictures, REAL(W.leapFor * 10 / LEAP)); fprintf(events, "%d\tleap\t128\t96\t%d\t0\n", pictures + REAL(W.leapFor * 10 / LEAP), REAL(W.leapFor) - REAL(W.leapFor * 10 / LEAP)); fprintf(events, "%d\tend\t128\t96\t0\t0\n", pictures + REAL(W.leapFor)); }
}
#endif
static int g16(const uint8_t *p, int i) { return p[i * 2] | p[i * 2 + 1] << 8; }
static int32_t g32(int a) { int32_t v; memcpy(&v, io + a, 4); return v; }
static uint32_t mix(uint32_t a, uint32_t b, int ea, int eb) { uint32_t o = 0; for (int s = 0; s < 15; s += 5) { int v = ((a >> s & 31) * ea + (b >> s & 31) * eb) >> 4; o |= (v > 31 ? 31 : v) << s; } return o; }
static void put(uint8_t *o, uint32_t c, int bright) { int f = bright >> 14, e = bright & 31; if (e > 16) e = 16; for (int i = 0; i < 3; ++i) { int v = c >> 5 * i & 31; v = v << 1 | (v >> 4); if (f == 1) v += (63 - v) * e / 16; if (f == 2) v -= v * e / 16; o[i] = v * 255 / 63; } }
static uint32_t top(int x, int y)
{
    const int blend = g16(io, 0x50 / 2), ev = g16(io, 0x52 / 2); uint32_t c[5]; int l[5], n = 0, semi = 0;
    for (int i = 0; i < 128 && !n; ++i) {
        const int a = g16(oam, i * 4), b = g16(oam, i * 4 + 1), t = g16(oam, i * 4 + 2); int oy = a & 255, ox = b & 511;
        if ((a & 0x300) == 0x200) continue;
        if (oy >= 192) oy -= 256;
        if (ox >= 256) ox -= 512;
        if (x < ox || x >= ox + 8 || y < oy || y >= oy + 8) continue;
        const int v = F[(t & 1023) * 32 + (y - oy) * 4 + (x - ox) / 2] >> ((x - ox) & 1) * 4 & 15;
        if (v) c[n] = g16(pal + 0x200, (t >> 12) * 16 + v), l[n++] = 16, semi = (a & 0xC00) == 0x400;
    }
    for (int k = 3; k >= 2; --k) {
        const int r = k == 3 ? 0x30 : 0x20; const int sx = (g32(r + 8) + (int16_t)g16(io, r / 2) * x) >> 8, sy = (g32(r + 12) + (int16_t)g16(io, r / 2 + 3) * y) >> 8;
        if (sx < 0 || sy < 0 || sx > 255 || sy > 255) continue;
        const int v = A[(k == 2 ? 0x10000 : 0) + sy * 256 + sx];
        if (v) c[n] = g16(pal, v), l[n++] = 1 << k;
    }
    { const int v0 = (y + (int16_t)g16(io, 0x12 / 2)) & 255, m = g16(A + 0xF000, v0 / 8 * 32 + x / 8), v = A[0xC000 + (m & 1023) * 32 + (v0 & 7) * 4 + (x & 7) / 2] >> (x & 1) * 4 & 15; if (v) c[n] = g16(pal, v), l[n++] = 1; }
    c[n] = g16(pal, 0); l[n++] = 32;
    if (n > 1 && (semi || ((blend & l[0]) && (blend >> 6 & 3) == 1)) && (blend >> 8 & l[1])) c[0] = mix(c[0], c[1], ev & 31, ev >> 8);
    return c[0] & 0x7FFF;
}
static FILE *out; static int ticks, plan[8];
static void show(const uint16_t *still)
{
    static uint8_t o[256 * 384 * 3]; int x, y;
    if (getenv("COUNT")) { ++pictures; return; }               /* only how long, for many loadings */
    for (y = 0; y < 192; ++y) for (x = 0; x < 256; ++x) {
        put(o + (y * 256 + x) * 3, still ? still[y * 256 + x] & 0x7FFF : top(x, y), g16(io, 0x6C / 2));
        put(o + ((y + 192) * 256 + x) * 3, g16(pal + 0x400, still ? 0 : HI[y * 256 + x]), g16(io, 0x106C / 2));
    }
    { static uint8_t was[sizeof o]; static int same; const int still = pictures && !memcmp(was, o, sizeof o);     /* how long nothing moves at all */
      if (still) ++same; else { if (same >= 7) fprintf(stderr, " still %d-%d (%d)", pictures - 1 - same, pictures - 1, same + 1); same = 0; memcpy(was, o, sizeof o); } }
    fwrite(o, sizeof o, 1, out); ++pictures;
}
static void tick(void) { ticks += 547; *(uint16_t *)(io + 0x10C) = ticks; }
static void standsNow(void)
{
    uint16_t *const b = (uint16_t *)B; int i, x, y; static uint16_t still[256 * 192];
    for (y = 0; y < 192; ++y) for (x = 0; x < 256; ++x) still[y * 256 + x] = top(x, y) | 0x8000;
    memcpy(b, still, sizeof still);
    fprintf(stderr, "stands at picture %d, %d of %d beads laid\n", pictures, W.landed, W.n);
#ifndef OLD
    handOver();
#endif
    for (i = 0; i < plan[1]; ++i) show(b);
    for (i = 0; i < plan[2]; ++i) {
#ifndef OLD
        if (i >= plan[2] - 29) ((Hand *)(B + (HAND_AT - 0x06820000)))->go = 1;            /* so long before its end Home knows it, as a rule */
        handStep(b, (Hand *)(B + (HAND_AT - 0x06820000)), (uint16_t *)(B + (HAND_AT + 0x1000 - 0x06820000)));
        { static int laid; const Hand *const h = (Hand *)(B + (HAND_AT - 0x06820000));
          if (i && h->landed > laid) { told("land", laid, h->landed - laid); }
          laid = h->landed;
          if (h->full == 0) told("full", W.last, W.n);
          if (h->melted == 1 && events) fprintf(events, "%d\tiron\t128\t96\t%d\t0\n", pictures, HAND_SHINE); }
#endif
        show(b);
    }
    for (i = 0; i < plan[3]; ++i) show(b);
    W.seen = ticks & 0xFFFF;                                   /* its own time stood still */
}
#ifdef OLD
static void standsNot(void) {}
#endif
int main(int argc, char **argv)
{
    WaitBlock b; static uint32_t scratch[WAIT_WORK / 4]; static struct { char k; int v[7]; } say[64]; int says = 0, t, i, over = 100000; char line[200];
    FILE *f = fopen(argv[1], "rb"), *l = fopen(argv[2], "r");
    out = fopen(argv[3], "wb"); if (argc > 4) events = fopen(argv[4], "w");
    if (!f || !l || !out || fread(&b, sizeof b, 1, f) != 1) return 1;
    while (fgets(line, sizeof line, l)) { int *v = say[says].v; if (sscanf(line, " %c %d %d %d %d %d %d", &say[says].k, v, v + 1, v + 2, v + 3, v + 4, v + 5) >= 2 && strchr("esx", say[says].k)) ++says; }
    *(uint16_t *)(io + 0x130) = 0x3FF;
#ifdef WAIT_DEEP
    if (getenv("DEEP")) b.version |= WAIT_DEEP;                /* a menu with a dark theme */
#endif
    if (!start(&b, scratch)) return 2;
#ifndef OLD
    if (argc > 5) { FILE *q = fopen(argv[5], "w"); int j = 0; for (i = 0; i < W.n; ++i) { while (j <= W.parts && W.run[j + 1].at <= i) ++j; fprintf(q, "%d %d %d %d %04x\n", PEG[i] & 31, PEG[i] >> 5 & 31, j, i, g16(pal, (PEG[i] >> 10) * 16 + 6)); } fclose(q); }
#endif
    if (events) fprintf(events, "t\tkind\tx\ty\tn\tpart\n");
    expect(300, 60);
    for (t = 0; t < 1000 && !hostPlayer.over && t < over; ++t) {
        for (i = 0; i < says; ++i) if (say[i].v[0] == t) {
            const int *v = say[i].v;
            if (say[i].k == 'e') expect(v[1], v[2]);
            if (say[i].k == 'x') over = t;
            if (say[i].k == 's') { memcpy(plan, v, sizeof plan); plan[5] = v[5]; expect(WAIT_STANDS | WAIT_NOW, v[5]); }
        }
        tick(); frame();
#ifndef OLD
        watch();
#endif
        show(0);
    }
    fprintf(stderr, "%d beads, %d pictures, laid at %d, leap at %d, over %d\n", W.n, pictures, W.laidAt, W.leapAt, hostPlayer.over);
#ifndef OLD
    fprintf(stderr, "%d swoops:", W.parts); for (i = 0; i < W.parts; ++i) fprintf(stderr, " %d", W.run[i + 1].at - W.run[i].at); fprintf(stderr, ", handful %d\n", W.n - W.last);
#endif
    return 0;
}

/* look: the player on this Mac, on simulated video memory. look <WaitBlock file> <frames.rgb> <goal in frames> [gap at,len] ...
 * [t,frames,after]: what the loading says at t.
 * Writes each frame of both screens (256 x 384 RGB), the hinge left out. */
#define WAIT_HOST 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../waitscene.h"
WaitPlayer hostPlayer;
static uint8_t A[0x20000], B[0x20000], F[0x4000], HI[0xC000], pal[0x800], oam[0x800], io[0x2000];
uint8_t *hostAt(uint32_t a)
{
    if (a >= 0x04000000 && a < 0x04002000) return io + (a - 0x04000000);
    if (a >= 0x05000000 && a < 0x05000800) return pal + (a - 0x05000000);
    if (a >= 0x06000000 && a < 0x06020000) return A + (a - 0x06000000);
    if (a >= 0x06200000 && a < 0x0620C000) return HI + (a - 0x06200000);
    if (a >= 0x06800000 && a < 0x06820000) return A + (a - 0x06800000);
    if (a >= 0x06820000 && a < 0x06840000) return B + (a - 0x06820000);
    if (a >= 0x06890000 && a < 0x06894000) return F + (a - 0x06890000);
    if (a >= 0x06898000 && a < 0x068A4000) return HI + (a - 0x06898000);
    if (a >= 0x07000000 && a < 0x07000800) return oam + (a - 0x07000000);
    fprintf(stderr, "address %08x\n", a); abort();
}
#include "../source/wait.c"
static int g16(const uint8_t *p, int i) { return p[i * 2] | p[i * 2 + 1] << 8; }
static int32_t g32(int a) { int32_t v; memcpy(&v, io + a, 4); return v; }
static uint32_t mix(uint32_t a, uint32_t b, int ea, int eb) { uint32_t o = 0; for (int s = 0; s < 15; s += 5) { int v = ((a >> s & 31) * ea + (b >> s & 31) * eb) >> 4; o |= (v > 31 ? 31 : v) << s; } return o; }
static void put(uint8_t *o, uint32_t c, int bright) { int f = bright >> 14, e = bright & 31; if (e > 16) e = 16; for (int i = 0; i < 3; ++i) { int v = c >> 5 * i & 31; v = v << 1 | (v >> 4); if (f == 1) v += (63 - v) * e / 16; if (f == 2) v -= v * e / 16; o[i] = v * 255 / 63; } }
static void draw(uint8_t *o)
{
    const int blend = g16(io, 0x50 / 2), ev = g16(io, 0x52 / 2);
    for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) {
        uint32_t c[5]; int l[5], n = 0, semi = 0;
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
        { const int m = g16(A + 0xF000, y / 8 * 32 + x / 8), v = A[0xC000 + (m & 1023) * 32 + (y & 7) * 4 + (x & 7) / 2] >> (x & 1) * 4 & 15; if (v) c[n] = g16(pal, v), l[n++] = 1; }
        c[n] = g16(pal, 0); l[n++] = 32;
        if (n > 1 && (semi || ((blend & l[0]) && (blend >> 6 & 3) == 1)) && (blend >> 8 & l[1])) c[0] = mix(c[0], c[1], ev & 31, ev >> 8);
        put(o + (y * 256 + x) * 3, c[0], g16(io, 0x6C / 2));
        put(o + ((y + 192) * 256 + x) * 3, g16(pal + 0x400, HI[y * 256 + x]), g16(io, 0x106C / 2));
    }
}
int main(int argc, char **argv)
{
    WaitBlock b; static uint32_t scratch[WAIT_WORK / 4]; static uint8_t o[256 * 384 * 3]; FILE *f = fopen(argv[1], "rb"), *w = fopen(argv[2], "wb"); int t, clock = 0, i, gapAt = -1, gap = 0, most = 0;
    if (!f || !w || fread(&b, sizeof b, 1, f) != 1) return 1;
    *(uint16_t *)(io + 0x130) = 0x3FF;
    if (b.sum != waitSum(&b, sizeof b - 4) || !start(&b, scratch)) return 2;
    expect(atoi(argv[3]), 0);
    if (argc > 4) sscanf(argv[4], "%d,%d", &gapAt, &gap);
    for (t = 0; t < 4000 && !hostPlayer.over; ++t) {
        for (i = 5; i < argc; ++i) { int a, g, h; if (sscanf(argv[i], "%d,%d,%d", &a, &g, &h) == 3 && a == t) expect(g, h); }
        clock += 547 * (t == gapAt ? gap : 1); *(uint16_t *)(io + 0x10C) = clock;
        frame(); draw(o); fwrite(o, sizeof o, 1, w);
        for (i = 0; i < 128 && (g16(oam, i * 4) & 0x300) != 0x200; ++i) { }
        if (i > most) most = i;
    }
    fprintf(stderr, "%d beads, over at %d, laid at %d, leap at %d, sprites %d\n", W.n, W.t, W.laidAt, W.leapAt, most);
    return 0;
}

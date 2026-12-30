#pragma once
/* The scene's paper: one of eight colours, by the game's icon. Here for the menu too, which has the screens in that colour
 * before the scene begins (WAIT_PAPER); include it behind waitscene.h. */
static int least(int a, int b) { return a < b ? a : b; }
static int most(int a, int b) { return a > b ? a : b; }
static uint32_t root(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    for (; b; b >>= 2) if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
    return r;
}
typedef struct { int r, g, b; } Rgb;
static const uint8_t papers[16][3] = {{255, 214, 92}, {255, 158, 150}, {150, 222, 190}, {146, 206, 250}, {200, 176, 250}, {255, 186, 120}, {250, 176, 214}, {190, 226, 120},
    {172, 112, 8}, {168, 52, 56}, {20, 112, 88}, {28, 94, 160}, {96, 66, 172}, {176, 86, 24}, {162, 52, 112}, {88, 124, 20}};       /* the same eight, deep (WAIT_DEEP) */
static Rgb rgbOf(uint32_t c) { Rgb o = {(c & 31) * 255 / 31, (c >> 5 & 31) * 255 / 31, (c >> 10 & 31) * 255 / 31}; return o; }
static uint32_t bgr(int r, int g, int b) { return (uint32_t)(least(most(r, 0), 255) >> 3 | least(most(g, 0), 255) >> 3 << 5 | least(most(b, 0), 255) >> 3 << 10); }
static int apart(Rgb a, const uint8_t *p) { const int r = a.r - p[0], g = a.g - p[1], b = a.b - p[2]; return least(root(r * r + g * g + b * b), 260); }

/* The icon as 32 x 32 colours; a full square gets the round corners a tile has. Returns how many beads it needs. */
static int readIcon(const WaitBlock *b, uint8_t *ic)
{
    int x, y, n = 0;
    for (y = 0; y < 32; ++y) for (x = 0; x < 32; ++x) {
        const int v = b->tiles[(y >> 3) * 128 + (x >> 3) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] >> (x & 1) * 4 & 15;
        ic[y * 32 + x] = least(x, 31 - x) + least(y, 31 - y) < 2 ? 0 : v;
        n += ic[y * 32 + x] != 0;
    }
    return n;
}
static int isRim(const uint8_t *ic, int x, int y, int corners)
{
    int a, b;
    for (b = -1; b <= 1; ++b) for (a = -1; a <= 1; ++a)
        if ((corners || !a != !b) && ((unsigned)(x + a) > 31u || (unsigned)(y + b) > 31u || !ic[(y + b) * 32 + x + a])) return 1;
    return 0;
}
/* The paper is one that stands off from the icon's rim and from its strong colours; of those that do, the game's own. */
static const uint8_t *choosePaper(const uint8_t *ic, const Rgb *c, int n, uint32_t pick)
{
    int rim[16] = {0}, all[16] = {0}, vivid[16] = {0}, rims = 0, take = most(n / 3, 1), x, y, i, k, best[8], top = 0, good = 0;
    const int third = take;
    for (y = 0; y < 32; ++y) for (x = 0; x < 32; ++x) { const int v = ic[y * 32 + x]; if (v) { ++all[v]; if (isRim(ic, x, y, 0)) { ++rim[v]; ++rims; } } }
    while (take > 0) {
        int h = -1, at = 0;
        for (i = 1; i < 16; ++i) if (all[i]) { const int s = most(most(c[i].r, c[i].g), c[i].b) - least(least(c[i].r, c[i].g), c[i].b); if (s > h) h = s, at = i; }
        vivid[at] = least(all[at], take); take -= vivid[at]; all[at] = 0;
    }
    for (k = 0; k < 8; ++k) {
        int f = 0, g = 0;
        for (i = 1; i < 16; ++i) if (rim[i] | vivid[i]) { const int d = apart(c[i], papers[k]); f += d * rim[i]; g += d * vivid[i]; }
        best[k] = f * 10 / most(rims, 1) + g * 6 / third;
        top = most(top, best[k]);
    }
    for (k = 0; k < 8; ++k) good += best[k] * 100 >= top * 94;
    pick %= good;
    for (k = 0; k < 7; ++k) if (best[k] * 100 >= top * 94 && !pick--) break;
    return papers[k];
}
/* A game keeps its hue in every theme: chosen among the pale ones, and the deep one of that. */
static const uint8_t *paperOf(const WaitBlock *b, const uint8_t *pale) { return b->version & WAIT_DEEP ? pale + sizeof papers / 2 : pale; }
/* What colour the upper and the lower screen have without anything on them; 0: such a game has no scene. */
static inline int waitPaper(const WaitBlock *b, uint16_t two[2])
{
    uint8_t ic[1024]; Rgb c[16]; const uint8_t *p; int i;
    const int n = readIcon(b, ic);
    if (n < 40) return 0;
    for (i = 0; i < 16; ++i) c[i] = rgbOf(b->palette[i]);
    p = paperOf(b, choosePaper(ic, c, n, waitSum(b->code, 8) >> 8));
    two[0] = bgr(p[0], p[1], p[2]);
    two[1] = bgr(p[0] * 237 / 255, p[1] * 237 / 255, p[2] * 237 / 255);
    return 1;
}

#pragma once
/* THE PARTS: in which groups the picture is laid. A swoop is one part of the icon: one colour that hangs together, a band of a
 * big area, all the little spots of one colour. The last handful is what makes a face of it: small spots that stand off from
 * what is around them, near the middle (eyes, a mouth, a light), or a piece that touches nothing, or else a corner. Runs once, in start(); how soon the next one goes is call's. */
#define PARTS 40
#define BIG   128                       /* beads in one swoop, at most; fewer in a small picture, so that there is always something under way */
#define SMALL 40                        /* a spot of fewer beads is no swoop of its own: all of them come in one wave */
#define SPOTS 80
#define SPOT_HAND 255
typedef struct { uint16_t n; uint8_t group, in; int16_t x, y; uint32_t off; } Spot;    /* beads; colour; the spot it lies in, or SPOT_HAND; middle, in eighths; how much it stands off */

static uint32_t unlike(Rgb a, Rgb b) { const int r = a.r - b.r, g = a.g - b.g, l = a.b - b.b; return (r * r * 3 + g * g * 5 + l * l * 2) >> 3; }
static void sorted(uint32_t *v, int n) { int i, k; for (i = 1; i < n; ++i) { const uint32_t a = v[i]; for (k = i; k && v[k - 1] > a; --k) v[k] = v[k - 1]; v[k] = a; } }
static void join(uint8_t *of, Spot *s, int from, int to) { int i; for (i = 0; i < 1024; ++i) if (of[i] == from) of[i] = to; s[to].n += s[from].n; s[from].n = 0; }

/* Colours that look alike count as one: the two nearest, by the middle of what they stand for by now, until six are left that differ. */
static void groups(const uint8_t *ic, const Rgb *c, uint8_t *g)
{
    int many[16] = {0}, left = 0, i, k; Rgb m[16];
    for (i = 0; i < 1024; ++i) ++many[ic[i]];
    for (i = 0; i < 16; ++i) { g[i] = i; m[i] = c[i]; left += i && many[i]; }
    for (;; --left) {
        uint32_t best = left > 6 ? 65000 : 2600; int a = 0, b = 0, all;
        for (i = 1; i < 16; ++i) for (k = i + 1; k < 16; ++k) if (many[i] && many[k]) { const uint32_t d = unlike(m[i], m[k]); if (d < best) best = d, a = i, b = k; }
        if (!a) return;
        all = many[a] + many[b];
        m[a].r = (m[a].r * many[a] + m[b].r * many[b]) / all; m[a].g = (m[a].g * many[a] + m[b].g * many[b]) / all; m[a].b = (m[a].b * many[a] + m[b].b * many[b]) / all;
        many[a] = all; many[b] = 0;
        for (i = 1; i < 16; ++i) if (g[i] == b) g[i] = a;
    }
}
/* What hangs together, corners too. Returns how many spots, from 1 on. */
static int spotsOf(const uint8_t *ic, const uint8_t *g, uint8_t *of, Spot *s, uint16_t *todo)
{
    int i, spots = 1;
    s[SPOTS - 1].n = 0;
    for (i = 0; i < 1024; ++i) of[i] = 0;
    for (i = 0; i < 1024; ++i) if (ic[i] && !of[i]) {
        const int me = least(spots, SPOTS - 1); int top = 0, n = 0, sx = 0, sy = 0;
        spots = least(spots + 1, SPOTS);
        todo[top++] = i; of[i] = me;
        while (top) {
            const int q = todo[--top], x = q & 31, y = q >> 5; int a, b;
            ++n; sx += x; sy += y;
            for (b = most(y - 1, 0); b <= least(y + 1, 31); ++b) for (a = most(x - 1, 0); a <= least(x + 1, 31); ++a) {
                const int w = b * 32 + a;
                if (ic[w] && !of[w] && g[ic[w]] == g[ic[i]]) { of[w] = me; todo[top++] = w; }
            }
        }
        s[me].n = me == SPOTS - 1 ? s[me].n + n : n; s[me].group = g[ic[i]]; s[me].in = 0; s[me].off = 0; s[me].x = sx * 8 / n; s[me].y = sy * 8 / n;
    }
    return spots;
}
static void standOff(const uint8_t *ic, const Rgb *c, const uint8_t *of, Spot *s, int k)
{
    static const int8_t way[4] = {-1, 1, -32, 32};
    uint8_t by[SPOTS] = {0}; int i, n, edges = 0, off = 0; const int dx = s[k].x - 124, dy = s[k].y - 124, rim = most(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy);
    for (i = 0; i < 1024; ++i) if (of[i] == k) for (n = 0; n < 4; ++n) {
        const int w = i + way[n];
        if ((unsigned)w > 1023u || !of[w] || of[w] == k) continue;
        off += root(unlike(c[ic[i]], c[ic[w]])); ++edges;
        if (++by[of[w]] > by[s[k].in]) s[k].in = of[w];
    }
    if (!edges && s[k].n >= 12) s[k].off = 1 + most(150 - rim, 0);
    if (edges && s[k].n > 1 && off / edges >= 88) s[k].off = off / edges * most(150 - rim, 0);          /* less than that is no feature, only a hole */
}
static void partsUp(const uint8_t *ic, const Rgb *c, uint32_t *work)            /* work: 5 KB */
{
    static const int8_t ways[8][2] = {{4, 0}, {-4, 0}, {0, -4}, {3, -3}, {-3, -3}, {4, -1}, {-4, -1}, {1, -4}};      /* which way a swoop runs over the picture */
    uint8_t *const of = (uint8_t *)work; Spot *const s = (Spot *)(work + 256); uint32_t *const key = work + 256 + 256;
    uint8_t g[16], row[SPOTS]; int i, k, n = 0, hand = 0, rows = 0, bits = 0, large = 0, open = 0, spots; const int big = least(most(W.n / 7, 26), BIG);
    groups(ic, c, g);
    spots = spotsOf(ic, g, of, s, (uint16_t *)key);
    s[0].n = s[0].in = 0; s[0].off = 0;
    for (k = 1; k < spots; ++k) if (s[k].n <= 45) standOff(ic, c, of, s, k);
    for (k = 1; k < spots; ++k) if (s[k].n >= 12 && s[k].off > s[hand].off) hand = k;       /* the last handful: one feature, in one piece */
    if (hand) s[hand].in = SPOT_HAND;
    else {                                                     /* nothing stands off: then the corner at the upper right closes the picture, its tip last */
        for (k = 62; hand < 26; --k) for (i = 0; i < 1024; ++i) if (of[i] && of[i] != SPOTS && (i & 31) - (i >> 5) + 31 == k) { --s[of[i]].n; of[i] = SPOTS; ++hand; }
        s[SPOTS].in = SPOT_HAND;
    }
    for (k = 1; k < spots; ++k) if (s[k].n && s[k].n < 12 && s[k].in != SPOT_HAND) {       /* what is small goes with what it lies in, or with its own colour */
        const int in = s[k].in;
        if (in && s[in].n >= 12 && s[in].in != SPOT_HAND) join(of, s, k, in);
        else {
            int to = 0; uint32_t best = 0;                     /* or with the nearest */
            for (i = 1; i < spots; ++i) if (i != k && s[i].n && s[i].in != SPOT_HAND && (s[i].n >= 12 || s[i].group == s[k].group)) {
                const int dx = s[i].x - s[k].x, dy = s[i].y - s[k].y; const uint32_t near = (s[i].group == s[k].group ? 1u << 20 : 0) + (1u << 19) - dx * dx - dy * dy;
                if (near > best) best = near, to = i;
            }
            if (to) join(of, s, k, to);
        }
    }
    for (k = 1; k < spots; ++k) if (s[k].n && s[k].in != SPOT_HAND) { if (s[k].n >= SMALL) { if (s[k].n > s[large].n) large = k; } else if (bits) join(of, s, k, bits); else bits = k; }
    for (k = 0; k < SPOTS; ++k) s[k].off = 0;                  /* a big one from the middle to begin with, all that is small in one wave, from the middle outwards, the biggest last: it grows to the end */
    for (i = 0; i < 1024; ++i) if (of[i]) { const int dx = (i & 31) * 2 - 31, dy = (i >> 5) * 2 - 31; s[of[i]].off += most(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy); }
    for (k = 1; k < spots; ++k) if (s[k].n && s[k].in != SPOT_HAND) { s[k].off = s[k].off * 8 / s[k].n + 2; if (k != large && k != bits && (!open || s[k].off < s[open].off)) open = k; }
    if (large && bits && s[bits].n < SMALL) join(of, s, bits, open ? open : large);                    /* too few for a wave */
    s[large].off = 65535; s[bits].off = 1; s[open].off = 0;
    for (k = 1; k < spots; ++k) if (s[k].n && s[k].in != SPOT_HAND) {
        for (i = rows++; i && s[row[i - 1]].off > s[k].off; --i) row[i] = row[i - 1];
        row[i] = k;
    }
    W.parts = 0;
    for (k = 0; k < rows; ++k) {
        const int one = row[k];
        const uint32_t r = dice(); const int8_t *const way = ways[r & 7]; const int bands = (s[one].n + big - 1) / big; int b, at = 0;
        for (b = 0, i = 0; b < bands; ++b) {
            const int want = s[one].n * (b + 1) / bands; int m = 0; Part *const p = &W.run[W.parts];
            for (; at < want && i < 1024; ++i) {
                const int x = i & 31, y = 31 - (i >> 5), w = y * 32 + x;
                if (of[w] == one) { key[m++] = (uint32_t)((x * way[0] + y * way[1] + 256) * 8 + upTo(24)) << 16 | ic[w] << 10 | w; ++at; }
            }
            sorted(key, m);
            if (W.parts < PARTS - 2) { p->at = n; p->side = (way[0] ? way[0] < 0 : r >> 8 & 1) ? 216 + (r >> 4 & 31) : 8 + (r >> 4 & 31); p->high = 36 + (r >> 9 & 63); ++W.parts; }
            { int q; for (q = 0; q < m; ++q) PEG[n++] = key[q]; }
        }
    }
    W.last = n;
    for (i = 0, k = 0; i < 1024; ++i) if (of[i] && s[of[i]].in == SPOT_HAND) key[k++] = (uint32_t)(of[i] == SPOTS ? (i & 31) - (i >> 5) + 31 : of[i] << 5 | (i & 31)) << 16 | ic[i] << 10 | i;
    sorted(key, k);                                            /* feature by feature */
    for (i = 0; i < k; ++i) PEG[n++] = key[i];
    W.run[W.parts].at = W.last; W.run[W.parts].side = 0; W.run[W.parts + 1].at = n;
}

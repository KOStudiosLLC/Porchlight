/* sv_photoobj.h - the photo of a game whose picture needs all of the blocks A-D, its sprites one of them. Part of sv_main.c, which includes it once,
 * after sv_photo3d.h and before hwPhotoShoot. Two ways:
 *
 * ROOM. The sprites that are on the screen are few, and one of the small blocks (F, G, E) is not needed by this very picture. Their tiles are copied
 * there, the sprite table names them there, and their own big block is free: one whole picture is captured into it, as of any other game. (With no
 * sprite on the screen at all nothing is copied: sprites are off for that picture.)
 *
 * PAIR. No small block is free: two pictures of the held game are put together. First the one without its sprites, captured into THEIR block
 * (hwVoteFirst; it waits in main memory). Then the sprites with the 3D layer, whose polygons may lie over them, captured into a block of the LAYERS,
 * which nothing reads meanwhile. Every sprite stands in the table twice for that, as itself and as a window of its own shape: outside those windows
 * there is nothing but the plain colour OBJ_NONE, and there the first picture is the right one; inside, the second is the game's, dot for dot,
 * see-through polygons over a sprite too. It is right while no layer lies over a sprite (hwPairPick). One picture more than ROOM; until it is there
 * the screen shows the game's without its sprites.
 *
 * Either way the photo then stands in a block the game's own picture cannot do without: S->photoNeeds, for the way back. */
enum { OBJ_ROOM = 1, OBJ_PAIR = 2, OBJ_EMPTY = 3, OBJ_BANDS = 5 };   /* EMPTY: a block of textures with nothing in it (hwTexLook); BANDS: sv_photoband.h */
#define OBJ_NO_SMALL 0xFFu
enum { OBJ_NO_BLOCK = 1, OBJ_STATE, OBJ_WINDOWS, OBJ_BITMAP, OBJ_LINES, OBJ_FULL, OBJ_UNDER, OBJ_MANY };   /* why not (record word 116, with 0x80) */
#define OBJ_NONE 0x362Fu
#define OBJ_ROOM_BYTES 0x4000u
/* all in the scroll reading's memory, whose turn comes later (hwDotsWay has its first 0x900 bytes) */
#define OBJ_ROWS (hwScratch + 0x1000u)                         /* (pair) the game's lists for the end of every line, with words of ours */
#define OBJ_KEEP (hwScratch + 0x6000u)                         /* what the small block had */
#define OBJ_GAME ((uint16_t *)(void *)(hwScratch + 0xA000u))   /* the game's sprite table */
#define OBJ_TABLE ((uint16_t *)(void *)(hwScratch + 0xA400u))  /* the one for the capture */
#define OBJ_MOVED ((uint32_t *)(void *)(hwScratch + 0xA800u))  /* two words an entry: tiles that have been copied already */
HSV_STATIC_ASSERT(sizeof(hwScratch) >= 0xAC00u, "the sprites' memory");
enum { SEEN_16 = 1, SEEN_256 = 2, SEEN_BITMAP = 4, SEEN_THROUGH = 8, SEEN_WINDOW = 16 };
static struct { uint8_t n, low, kinds, way, small, why; uint16_t backdrop; uint32_t bytes, from[HSV_REARM_MAX + 1]; uint8_t at[128]; } hwObj;   /* low: the greatest priority number, the furthest back */
static uint32_t hwObjSide(uint32_t a, uint32_t b, bool tall)   /* log2 of a sprite's width or height */
{
    static const uint8_t side[3][2] = { { 0x65, 0x43 }, { 0x65, 0x54 }, { 0x54, 0x33 } };   /* (as many as size 3..0: square; the long side; the short one) */
    const uint32_t shape = (a >> 14) & 3u, size = (b >> 14) & 3u, row = !shape ? 0u : (shape == 2u) == tall ? 1u : 2u;
    return (side[row][size < 2u] >> (4u * (size & 1u))) & 15u;
}
/* the sprites of the main engine that are on the screen; the game's table is kept in OBJ_GAME */
HW_ONCE static void hwObjSeen(uint32_t cnt)
{
    hsvCopyBlocks(OBJ_GAME, (const volatile void *)0x07000000u, 0x400u);
    hwObj.n = hwObj.low = hwObj.kinds = 0;
    for (unsigned i = 0; i < 128u; ++i) {
        const uint32_t a = OBJ_GAME[i * 4u], b = OBJ_GAME[i * 4u + 1u], c = OBJ_GAME[i * 4u + 2u], mode = (a >> 10) & 3u;
        if ((a & 0x0300u) == 0x0200u || (a >> 14) == 3u || (mode == 2u && !(cnt & 0x8000u))) continue;
        const uint32_t twice = (a & 0x0300u) == 0x0300u, w = 1u << (hwObjSide(a, b, false) + twice), h = 1u << (hwObjSide(a, b, true) + twice);
        const uint32_t y = a & 0xFFu, x = b & 0x1FFu;
        if ((y >= 192u && y + h <= 256u) || (x >= 256u && x + w <= 512u)) continue;
        hwObj.at[hwObj.n++] = (uint8_t)i;
        if (((c >> 10) & 3u) > hwObj.low) hwObj.low = (uint8_t)((c >> 10) & 3u);
        hwObj.kinds |= mode == 3u ? SEEN_BITMAP : (a & 0x2000u) ? SEEN_256 : SEEN_16;
        if (mode == 1u) hwObj.kinds |= SEEN_THROUGH;
        if (mode == 2u) hwObj.kinds |= SEEN_WINDOW;
    }
}
/* What the game's transfer k at the end of every line writes, of all that is another for the capture: 1 the display word or the sprite table, 2 the
 * outside window's, the blending or the backdrop word. (The second engine's: 0) */
static uint32_t hwObjLineBytes(const HsvHwWords *W, unsigned k) { return (uint32_t)REG16(W->rearm[k].cntHigh - 2u) * ((W->rearm[k].value & 0x400u) ? 4u : 2u); }
HW_SMALL static uint32_t hwObjLined(const HsvHwWords *W, unsigned k)
{
    static const struct { uint32_t at, bytes, what; } word[5] = { { 0x04000000u, 4u, 1u }, { 0x07000000u, 0x400u, 1u }, { 0x0400004Au, 2u, 2u }, { 0x04000050u, 2u, 2u }, { 0x05000000u, 2u, 2u } };
    const uint32_t to = REG32(W->rearm[k].cntHigh - 6u), n = hwObjLineBytes(W, k);
    uint32_t what = 0;
    for (unsigned i = 0; i < 5u && !W->rearm[k].engineB; ++i) if (to < word[i].at + word[i].bytes && to + n > word[i].at) what |= word[i].what;
    return what;
}
/* Does an enabled layer of the main engine's have extended palettes? (only with 256 colours; which slot: any) */
static bool hwObjLayersExt(const HsvHwWords *W)
{
    const uint32_t cnt = W->dispcnt[0];
    if (!(cnt & 0x40000000u)) return false;
    for (unsigned n = 0; n < 4u; ++n) {
        if (!(cnt & (0x100u << n)) || (n == 0u && (cnt & 8u))) continue;
        if ((W->bgcnt[0][n] & 0x80u) || (n >= 2u && (cnt & 7u) >= 3u)) return true;
    }
    return false;
}

/* ROOM: the sprites' big block, or -1. */
HW_ONCE static int hwRoomPick(const HsvHwWords *W)
{
    const uint32_t cnt = W->dispcnt[0];
    int x = -1, small = -1;
    hwObj.way = 0;
    hwObj.why = OBJ_STATE;
    if ((W->powcnt1 & 0x0203u) != 0x0203u || ((cnt >> 16) & 3u) != 1u || (cnt & 0x80u) || (W->dispcap & 0x80000000u) || !(cnt & 0x1000u)) return -1;
    hwObj.why = OBJ_NO_BLOCK;
    for (unsigned b = 0; b < 2u; ++b)                          /* (of two the one the sprites' memory begins with: the small one takes its place) */
        if ((W->vramcnt[b] & 0x83u) == 0x82u && (x < 0 || !(W->vramcnt[b] & 0x18u))) x = (int)b;
    if (x < 0) return -1;
    hwObjSeen(cnt);
    hwObj.why = OBJ_BITMAP;
    if (hwObj.kinds & SEEN_BITMAP) return -1;
    hwObj.why = OBJ_LINES;
    for (unsigned k = 0; k <= HSV_REARM_MAX && W->rearm[k].cntHigh; ++k) if (hwObjLined(W, k) & 1u) return -1;
    hwObj.small = OBJ_NO_SMALL;
    hwObj.bytes = 0;
    if (!hwObj.n) { hwObj.way = OBJ_ROOM; return x; }
    hwObj.why = OBJ_FULL;
    for (unsigned k = 0; k < 7u; ++k) {                        /* another block at the beginning of the sprites' memory */
        const uint8_t c = W->vramcnt[k];
        if ((int)k != x && k != 2u && k != 3u && (c & 0x80u) && (c & (k < 2u ? 3u : 7u)) == 2u && (k == 4u || !(c & 0x18u))) return -1;
    }
    for (unsigned i = 0; i < 3u && small < 0; ++i) {
        const unsigned k = i == 2u ? 4u : 5u + i;              /* F, G, E */
        const uint8_t c = W->vramcnt[k], mst = c & 7u;
        if (!(c & 0x80u) || !mst || (mst == 3u && (cnt & 0x108u) != 0x108u) || (mst == 4u && !hwObjLayersExt(W)) ||
            (mst == 5u && (!(cnt & 0x80000000u) || !(hwObj.kinds & SEEN_256)))) small = (int)k;
    }
    if (small < 0) return -1;
    /* do they fit? Every tile once */
    uint32_t used = 0, known = 0;
    for (unsigned i = 0; i < hwObj.n; ++i) {
        const uint16_t *o = OBJ_GAME + 4u * hwObj.at[i];
        const uint32_t unit = (o[0] & 0x2000u) ? 64u : 32u, bytes = unit << (hwObjSide(o[0], o[1], false) + hwObjSide(o[0], o[1], true) - 6u);
        const uint32_t from = (cnt & 0x10u) ? (o[2] & 1023u) * (32u << ((cnt >> 20) & 3u)) : (o[2] & (unit == 64u ? 1022u : 1023u)) * 32u;
        const uint32_t what = from | (uint32_t)(o[0] >> 14) << 20 | (uint32_t)(o[1] >> 14) << 22 | (unit >> 6) << 24;
        unsigned j = 0;
        while (j < known && OBJ_MOVED[2u * j] != what) ++j;
        if (j == known) {
            if (used + bytes > OBJ_ROOM_BYTES) return -1;
            OBJ_MOVED[2u * known] = what;
            OBJ_MOVED[2u * known++ + 1u] = used;
            used += bytes;
        }
    }
    hwObj.small = (uint8_t)small;
    hwObj.bytes = used;
    hwObj.way = OBJ_ROOM;
    return x;
}
/* the tiles into the small block; then, in a blank, the table and the words that find them there. The big block is still the sprites': it is taken next */
HW_SMALL static void hwRoomIn(volatile HsvPresentState *ps, const HsvHwWords *W)
{
    const uint32_t cnt = W->dispcnt[0];
    if (hwObj.small == OBJ_NO_SMALL) { REG32(HW_ENGINE(0)) = cnt & ~0x1000u; return; }
    const uint32_t small = 0x06800000u + hwBankAt[hwObj.small];
    REG8(0x04000200u + hwBank[hwObj.small].reg) = 0x80;
    if (hwObj.bytes) hsvCopyBlocks(OBJ_KEEP, (const volatile void *)small, hwObj.bytes);
    hsvCopyBlocks(OBJ_TABLE, OBJ_GAME, 0x400u);
    uint32_t done = 0;
    for (unsigned i = 0; i < hwObj.n; ++i) {
        uint16_t *o = OBJ_TABLE + 4u * hwObj.at[i];
        const uint32_t unit = (o[0] & 0x2000u) ? 64u : 32u, row = unit << (hwObjSide(o[0], o[1], false) - 3u), rows = 1u << (hwObjSide(o[0], o[1], true) - 3u);
        const uint32_t from = (cnt & 0x10u) ? (o[2] & 1023u) * (32u << ((cnt >> 20) & 3u)) : (o[2] & (unit == 64u ? 1022u : 1023u)) * 32u;
        const uint32_t what = from | (uint32_t)(o[0] >> 14) << 20 | (uint32_t)(o[1] >> 14) << 22 | (unit >> 6) << 24;
        unsigned j = 0;
        while (OBJ_MOVED[2u * j] != what) ++j;
        const uint32_t to = OBJ_MOVED[2u * j + 1u];
        if (j == done) {                                       /* (they come in the order they were counted in) */
            for (uint32_t r = 0; r < rows; ++r)
                hsvCopyBlocks((volatile void *)(small + to + r * row), (const volatile void *)(0x06400000u + from + r * ((cnt & 0x10u) ? row : 0x400u)), row);
            ++done;
        }
        o[2] = (uint16_t)((o[2] & 0xFC00u) | to >> 5);
    }
    hwPoll(ps);
    const uint32_t v = REG16(R_VCOUNT);
    if (v < 192u || v > 250u) hwBlank(ps);
    REG8(0x04000200u + hwBank[hwObj.small].reg) = 0x82;        /* the beginning of the sprites' memory (the big one goes in this same blank) */
    REG32(HW_ENGINE(0)) = (cnt & ~0x00300000u) | 0x10u;        /* one after the other, 32 bytes a number */
    hsvCopyBlocks((volatile void *)0x07000000u, OBJ_TABLE, 0x400u);
}

/* PAIR: returns the layers' block the photo will stand in, and *x the sprites'; -1: it cannot be right. (After hwRoomPick, which has looked at the sprites.) */
HW_ONCE static int hwPairPick(const HsvHwWords *W, unsigned q, unsigned *x)
{
    const uint32_t cnt = W->dispcnt[0];
    int p = -1, z = -1;
    if (hwObj.why == OBJ_STATE || hwObj.why == OBJ_NO_BLOCK || hwObj.why == OBJ_BITMAP) return -1;
    if (!hwVoteKeep(q)) return -1;
    hwObj.why = OBJ_WINDOWS;                                   /* the game's own windows: only such as let sprites, the 3D layer and their blending through everywhere */
    if (cnt & 0x8000u) return -1;
    if ((cnt & 0x6000u) && ((W->winout[0] & 0x31u) != 0x31u || ((cnt & 0x2000u) && (W->winin[0] & 0x31u) != 0x31u) || ((cnt & 0x4000u) && (W->winin[0] & 0x3100u) != 0x3100u))) return -1;
    hwObj.why = OBJ_LINES;
    uint32_t rows = 0;
    for (unsigned k = 0; k <= HSV_REARM_MAX && W->rearm[k].cntHigh; ++k) {
        const uint32_t what = hwObjLined(W, k);
        if (what & 1u) return -1;
        if (!what) continue;
        rows += 192u * hwObjLineBytes(W, k);                   /* upwards, out of the main memory, into the same words each time: anything else is no list for lines */
        if (rows > 0x5000u || (REG32(W->rearm[k].cntHigh - 10u) >> 24) != 2u || (W->rearm[k].value & 0x01E0u) != 0x0060u) return -1;
    }
    hwObj.why = OBJ_UNDER;
    for (unsigned n = 0; n < 4u; ++n)
        if ((cnt & (0x100u << n)) && !(n == 0u && (cnt & 8u)) && (W->bgcnt[0][n] & 3u) < hwObj.low) return -1;
    hwObj.why = OBJ_NO_BLOCK;
    for (unsigned b = 4; b-- > 0;) {
        const uint8_t c = W->vramcnt[b];
        if ((c & (b < 2u ? 0x83u : 0x87u)) == 0x81u && (p < 0 || p == (int)q)) p = (int)b;
        if (b < 2u && (c & 0x83u) == 0x82u && (z < 0 || z == (int)q)) z = (int)b;
    }
    if (p < 0 || z < 0) return -1;
    unsigned n = 0;                                            /* see-through ones are left out: solid they would be further from the game's picture than not at all */
    for (unsigned i = 0; i < hwObj.n; ++i) if (((OBJ_GAME[4u * hwObj.at[i]] >> 10) & 3u) != 1u) hwObj.at[n++] = hwObj.at[i];
    hwObj.n = (uint8_t)n;
    hwObj.why = OBJ_MANY;
    if (n > 64u) return -1;
    *x = (unsigned)z;
    hwObj.way = OBJ_PAIR;
    return p;
}
/* In a blank, block p plain and its capture asked for: the second picture. Its own rows go to `rb` and the first picture takes their place, both ahead
 * of the beam: the screen shows that, and the capture comes right behind. */
HW_SMALL static void hwPairSecond(const HsvHwWords *W, unsigned p, uint32_t keep, uint32_t rb)
{
    const uint32_t cnt = W->dispcnt[0], n = hwObj.n;
    for (unsigned i = 0; i < 128u; ++i) {
        uint16_t *o = OBJ_TABLE + 4u * i;
        o[0] = 0x0200u;
        o[1] = o[2] = 0;
        o[3] = OBJ_GAME[4u * i + 3u];                          /* (the turned ones' words lie between them) */
        if (i >= 2u * n) continue;
        const uint16_t *g = OBJ_GAME + 4u * hwObj.at[i < n ? i : i - n];
        o[0] = (uint16_t)(i < n ? g[0] : (g[0] & ~0x0C00u) | 0x0800u);
        o[1] = g[1];
        o[2] = g[2];
    }
    hsvCopyBlocks((volatile void *)0x07000000u, OBJ_TABLE, 0x400u);
    hwObj.backdrop = HW_PAL_A[0];
    HW_PAL_A[0] = OBJ_NONE;
    REG16(HW_ENGINE(0) + 0x4Au) = 0x3100u;                     /* outside nothing, in the sprites' windows the 3D layer, the sprites and the blending */
    REG16(HW_ENGINE(0) + 0x50u) = (uint16_t)(W->bldcnt[0] & ~0x2000u);
    uint8_t *rows = OBJ_ROWS;                                  /* what the game sends to those words at the end of every line: the same, but ours in ours */
    for (unsigned k = 0; k <= HSV_REARM_MAX && W->rearm[k].cntHigh; ++k) {
        hwObj.from[k] = 0;
        if (!hwObjLined(W, k)) continue;
        const uint32_t high = W->rearm[k].cntHigh, to = REG32(high - 6u), bytes = hwObjLineBytes(W, k);
        *(volatile uint16_t *)high = (uint16_t)(W->rearm[k].value & 0x7FFFu);
        hwObj.from[k] = REG32(high - 10u);
        hsvCopyBlocks(rows, (const volatile void *)hwObj.from[k], 192u * bytes);
        for (uint8_t *r = rows; r < rows + 192u * bytes; r += bytes) {
            if (0x0400004Au - to < bytes) *(uint16_t *)(void *)(r + (0x0400004Au - to)) = 0x3100u;
            if (0x04000050u - to < bytes) *(uint16_t *)(void *)(r + (0x04000050u - to)) &= (uint16_t)~0x2000u;
            if (0x05000000u - to < bytes) *(uint16_t *)(void *)(r + (0x05000000u - to)) = OBJ_NONE;
        }
        for (uint32_t a = (uint32_t)rows; a < (uint32_t)rows + 192u * bytes; a += 32u) hsvDcCleanLine((void *)a);
        REG32(high - 10u) = (uint32_t)rows;
        *(volatile uint16_t *)high = (uint16_t)W->rearm[k].value;
        rows += 192u * bytes;
    }
    REG32(HW_ENGINE(0)) = (cnt & 0xFFF000FFu) | ((cnt & 8u) ? cnt & 0x100u : 0u) | 0x9000u | (2u << 16) | (p << 18);
    hsvSaveCopyBlocks((volatile void *)(0x06800000u + hwBankAt[p]), (const volatile void *)keep, (volatile void *)rb, HGA_FRAME_BYTES);
}
/* The photo is taken and stands on the screen: the game's own again in everything that was another for it. */
HW_SMALL static void hwObjBack(const HsvHwWords *W)
{
    if (!hwObj.way) return;
    hsvCopyBlocks((volatile void *)0x07000000u, OBJ_GAME, 0x400u);
    if (hwObj.way == OBJ_PAIR) {
        for (unsigned k = 0; k <= HSV_REARM_MAX && W->rearm[k].cntHigh; ++k)
            if (hwObj.from[k]) { *(volatile uint16_t *)W->rearm[k].cntHigh = (uint16_t)(W->rearm[k].value & 0x7FFFu); REG32(W->rearm[k].cntHigh - 10u) = hwObj.from[k]; }
        HW_PAL_A[0] = hwObj.backdrop;
        REG16(HW_ENGINE(0) + 0x4Au) = W->winout[0];
        REG16(HW_ENGINE(0) + 0x50u) = W->bldcnt[0];
        return;
    }
    if (hwObj.small == OBJ_NO_SMALL) return;
    REG8(0x04000200u + hwBank[hwObj.small].reg) = 0x80;
    if (hwObj.bytes) hsvCopyBlocks((volatile void *)(0x06800000u + hwBankAt[hwObj.small]), OBJ_KEEP, hwObj.bytes);
    REG8(0x04000200u + hwBank[hwObj.small].reg) = W->vramcnt[hwObj.small];
}

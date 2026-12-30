/* sv_photo3d.h - the photo's dots, right behind the beam that captures them: the game's brightness worked in, every dot solid; and the photo of
 * a game whose 3D textures fill all of the blocks A-D. Part of sv_main.c, which includes it once, before hwPhotoShoot.
 *
 * With textures in all four, every block a photo could be captured into may be needed for the very picture.
 * The polygons stay in the 3D unit while the game is held, so the same picture is drawn again and again. It is captured twice: without block x
 * (into x), then without block p (into p) and with x as it was. A dot that needs x is wrong in the first, one that needs p in the second; if
 * the two pictures are the same dot for dot, neither block was needed, and the second is the photo. If they differ, it is taken in bands
 * (sv_photoband.h), and so it is at every later press in this game (hwVoteVain).
 * On the screen the game's picture goes on being drawn meanwhile: without a block it does not need it is the same picture.
 *
 * One picture more than any other photo: x has its own bytes back before the 3D unit begins with the next picture (HW_3D_LINE), because they
 * go back right behind the beam that captures.
 *
 * Which two: only such as have next to nothing in them, as far as 64 words of each tell (hwTexLook): a block that is needed is a picture without its
 * textures on the screen. Of several the ones in the upper slots: how little there is in them says nothing any more (64 needs the emptiest of its
 * four, in slot 1, and not the two above it). And a block with nothing but 0 in it is as good as a free one: what no block holds the 3D unit reads
 * as 0, so the picture without it is the game's, and one capture is enough. */
#define HW_3D_LINE 210u                                        /* (it begins with a picture at line 214) */
#define HW_DOTS 0x1000u                                        /* what hsvPhotoDots does at once: eight rows */
uint32_t hsvPhotoDots(volatile void *dots, const volatile void *same, uint32_t one, const void *way);
void hsvPhotoOver(volatile void *dots, const void *base, uint32_t none);   /* (sv_photoobj.s) */
uint32_t hsvAllZero(const volatile void *at, uint32_t bytes);              /* (there too) */

/* A game's brightness word that changes what is seen. */
static bool hwDims(uint32_t bright) { return (((bright >> 14) & 3u) == 1u || ((bright >> 14) & 3u) == 2u) && (bright & 31u); }
/* The tables hsvPhotoDots sends a dot through: red and green (1024 halfwords), blue and the top bit (64 words). They lie in the scroll reading's
 * memory, whose turn comes later. The screens change six bits a colour and a dot has the upper five of them. odd 0: the sixth is 0, as in every
 * colour of a layer or a sprite (only mixed ones can have it). odd 1: it may be either, as in a 3D picture; then the word works on the greater
 * of the two values, so that what comes out is never further off than one step of the six, as in a photo without such a word. */
static const void *hwDotsWay(uint32_t bright, uint32_t odd)
{
    uint16_t *way = (uint16_t *)(void *)hwScratch;
    uint32_t *blue = (uint32_t *)(void *)(hwScratch + 0x800u), f = hwDims(bright) ? bright & 31u : 0u;
    if (f > 16u) f = 16u;
    for (uint32_t i = 0; i < 32u; ++i) {
        const uint32_t c = 2u * i + odd, to = (((bright >> 14) & 3u) == 1u ? c + (((63u - c) * f) >> 4) : c - ((c * f + 15u) >> 4)) >> 1;
        blue[i] = blue[i + 32u] = 0x8000u | to << 10;
    }
    for (uint32_t i = 0; i < 1024u; ++i) way[i] = (uint16_t)((blue[i & 31u] & 0x7C00u) >> 10 | (blue[i >> 5] & 0x7C00u) >> 5);
    return way;
}
/* A brightness word worked into a painted picture, which nothing shows yet. */
static void hwPhotoBake(volatile HsvPresentState *ps, uint32_t rows, uint32_t bright)
{
    const void *way = hwDotsWay(bright, 0u);
    for (uint32_t o = 0; o < HGA_FRAME_BYTES; o += HW_DOTS) { hsvPhotoDots((volatile void *)(rows + o), NULL, 0u, way); hwPoll(ps); }
}

/* Where the first picture waits for the second: the guest's own photo pieces of its last visit, aside, which this photo's pieces will take the
 * place of (hwOutOnly). 0: they do not lie as they should. */
static uint32_t hwVoteKeep(unsigned q)
{
    const HomeGuestHeader *g = (const HomeGuestHeader *)HGA_GUEST_BASE;
    const uint32_t at = ((const HomeGuestKeep *)(HGA_GUEST_BASE + g->keep))->photo[0].pieces & 0x1FFFFu;
    return q < 4u && at + HGA_FRAME_BYTES <= 0x20000u && !(at & 0x3FFFu) ? HSV_HW_VIDEO + hwBankAt[q] + at : 0u;
}
/* A compressed texture has its dots in slot 0 or 2 and which colours they mean in slot 1: a dot of it needs both blocks, and could be wrong the
 * same way without the one and without the other. (No other kind of texture reads two slots for a dot.) */
static bool hwVotePair(uint32_t a, uint32_t b)
{
    a = (a >> 3) & 3u; b = (b >> 3) & 3u;
    return !((a == 1u && !(b & 1u)) || (b == 1u && !(a & 1u)));
}
static bool hwTexIn(const HsvHwWords *W, unsigned b) { return (W->vramcnt[b] & 0x87u) == 0x83u; }
/* How many of 64 words, spread over each block that holds textures, are not 0. Returns a block with nothing but 0 in it, not q if another will do; -1:
 * there is none. In a blank, before the 3D unit begins with the next picture; back in one that leaves time for a capture. */
HW_SMALL static int hwTexLook(volatile HsvPresentState *ps, const HsvHwWords *W, unsigned q, uint8_t *full)
{
    int zero = -1;
    unsigned many = 0;
    for (unsigned b = 0; b < 4u; ++b) { full[b] = 0xFFu; many += hwTexIn(W, b); }
    if (!many || (W->powcnt1 & 0x0203u) != 0x0203u || ((W->dispcnt[0] >> 16) & 3u) != 1u || (W->dispcnt[0] & 0x80u) || (W->dispcap & 0x80000000u)) return -1;
    hwRearmLive = hwInBlank = true;
    uint32_t v = REG16(R_VCOUNT);
    if (v < 192u || v > HW_3D_LINE - 5u) hwBlank(ps);
    for (unsigned b = 0; b < 4u; ++b) {
        if (!hwTexIn(W, b)) continue;
        const uint32_t live = 0x06800000u + hwBankAt[b];
        REG8(0x04000200u + hwBank[b].reg) = 0x80;
        full[b] = 0;
        for (uint32_t o = 0; o < 0x20000u; o += 0x804u) full[b] = (uint8_t)(full[b] + (REG32(live + o) != 0));
        REG8(0x04000200u + hwBank[b].reg) = W->vramcnt[b];
    }
    for (unsigned k = 1; k <= 4u && zero < 0; ++k) {
        const unsigned b = (q + k) & 3u;
        if (full[b]) continue;
        REG8(0x04000200u + hwBank[b].reg) = 0x80;
        if (hsvAllZero((const volatile void *)(0x06800000u + hwBankAt[b]), 0x20000u)) zero = (int)b;
        REG8(0x04000200u + hwBank[b].reg) = W->vramcnt[b];
    }
    v = REG16(R_VCOUNT);
    if (v < 192u || v > 250u) hwBlank(ps);
    return zero;
}
/* Two blocks of textures with next to nothing in them (full: hwTexLook): returns p, the photo's (never q, the block of the guest's pieces), and *x; -1: there are none. */
HW_SMALL static int hwVotePick(const HsvHwWords *W, unsigned q, unsigned *x, const uint8_t *full)
{
    int p = -1;
    unsigned most = 0;
    if (!hwVoteKeep(q)) return -1;
    for (unsigned b = 0; b < 4u; ++b)
        for (unsigned a = 0; a < 4u; ++a) {
            const unsigned words = (unsigned)full[a] + full[b];    /* (of the 128 looked at; 0xFF: no textures) */
            if (a == b || b == q || words > 8u || !hwVotePair(W->vramcnt[a], W->vramcnt[b])) continue;
            const unsigned rank = (((W->vramcnt[a] >> 3) & 3u) + ((W->vramcnt[b] >> 3) & 3u)) * 16u + 9u - words;
            if (rank <= most) continue;
            most = rank;
            p = (int)b;
            *x = a;
        }
    return p;
}
/* until the beam has left line y - 1 of the picture that is being captured (192: until its blank has begun); the look at the image goes on */
static void hwVoteBeam(volatile HsvPresentState *ps, uint32_t y)
{
    for (uint32_t v; (v = REG16(R_VCOUNT)) < y; hwPoll(ps)) if (y - v > 16u) guardLook();
    hwPoll(ps);
}
static void hwVoteTaken(void) { for (uint32_t n = 0; (REG32(R_DISPCAPCNT) & 0x80000000u) && n < 100000u; ++n) {} }
/* In a vertical blank: the picture that begins now, without x, into the keep. Back in the next blank, before the 3D unit begins, x as it was. */
HW_SMALL static void hwVoteFirst(volatile HsvPresentState *ps, const HsvHwWords *W, unsigned q, unsigned x)
{
    const uint32_t keep = hwVoteKeep(q), live = 0x06800000u + hwBankAt[x];
    REG8(0x04000200u + hwBank[x].reg) = 0x80;
    REG32(R_DISPCAPCNT) = 0x80300010u | (x << 16);
    hsvCopyBlocks((volatile void *)keep, (const volatile void *)live, HGA_FRAME_BYTES);     /* ahead of the beam */
    while (REG16(R_VCOUNT) >= 192u) hwPoll(ps);
    for (uint32_t y = 0; y < 192u; y += 8u) {                  /* and behind it */
        hwVoteBeam(ps, y < 184u ? y + 9u : 192u);
        if (y == 184u) hwVoteTaken();
        hsvSwapBlocks((volatile void *)(keep + y * 512u), (volatile void *)(live + y * 512u), 0x1000u);
    }
    REG8(0x04000200u + hwBank[x].reg) = W->vramcnt[x];
    const uint32_t v = REG16(R_VCOUNT);
    if (v < 192u || v > HW_3D_LINE) hwBlank(ps);               /* (too late for this one: the picture after it) */
}
/* The photo is being captured into the block at `live`, or the screen shows it from there: its dots, as they stand there when the beam has gone
 * on, so that no line is seen with the brightness in it twice.
 * keep: the picture they must be the same as, or 0; false: they are not, and the block has its own rows back from `rb`. Back in the blank after it.
 * none: a dot of this colour becomes the one of `keep` at its place instead (sv_photoobj.h), 0: no such colour. */
HW_SMALL static bool hwPhotoDots(volatile HsvPresentState *ps, uint32_t live, uint32_t keep, uint32_t rb, uint32_t none, uint32_t bright, uint32_t odd)
{
    const void *way = hwDotsWay(bright, odd);
    uint32_t dots = 0, y = 0;
    while (REG16(R_VCOUNT) >= 192u) hwPoll(ps);
    for (; y < 192u && dots != 1u; y += 8u) {
        hwVoteBeam(ps, y < 184u ? y + 9u : 192u);
        if (y == 184u) hwVoteTaken();
        if (none) hsvPhotoOver((volatile void *)(live + y * 512u), (const void *)(keep + y * 512u), none * 0x10001u);
        dots = hsvPhotoDots((volatile void *)(live + y * 512u), keep && !none ? (const volatile void *)(keep + y * 512u) : NULL, dots, way);
    }
    for (uint32_t r = 0; r < 192u && dots == 1u; r += 8u) {    /* behind the beam too: they are there again when the 3D unit begins with the next picture */
        if (r >= y) hwVoteBeam(ps, r < 184u ? r + 9u : 192u);
        if (r == 184u) hwVoteTaken();
        hsvCopyBlocks((volatile void *)(live + r * 512u), (const volatile void *)(rb + r * 512u), HW_DOTS);
    }
    const uint32_t v = REG16(R_VCOUNT);
    if (v < 192u || v > 250u) hwBlank(ps);
    return dots != 1u;
}

/* sv_photoband.h - the photo of a game whose picture needs all of the blocks A-D, taken through one of them that holds 3D textures, in bands from the
 * bottom of the screen up. Part of sv_main.c, which includes it once, after sv_photoobj.h and before hwPhotoShoot.
 *
 * The 3D unit draws ahead of the beam: up to 48 lines wait in a buffer of its own, and textures are read only while a line is drawn. So when the
 * beam is at line v, the lines above v + 48 have had theirs: the block can be the processor's from there on, and those lines are captured into it
 * while the screen shows them. The lines after them would be drawn without it. They are not seen: below the band the screen shows the block itself
 * (display mode 2), into which the rows that earlier bands have taken were copied ahead of the beam. Behind the beam the band goes into the keep and
 * the block's own rows come back, all of it before the 3D unit begins with the next picture. The first band is the lowest; the last one, at the top,
 * leaves the photo whole in the block and on the screen, as any other photo stands. One picture a band, five as a rule, and every one of them is on
 * the screen as the game's own.
 *
 * How far ahead: the 3D unit says how many lines it had ready at least in the last picture (hwBandRows). And every band proves itself: a row the
 * capture did not reach still has our mark, and the two rows below the band are captured a second time: they are what the band before had there, or
 * the 3D unit was not as far ahead as it said. Then everything goes back as it was and there is no photo. */
enum { BAND_LATE = 1, BAND_MARKED, BAND_DIFFERS };             /* why not (record word 116, bits 8-15, with 0x80 | OBJ_BANDS) */
#define R_3D_READY 0x04000320u                                 /* the least number of finished lines in the last picture, less 2: 0-46 */
#define BAND_MARK 0x1A2B4D5Eu                                  /* no captured dot: a solid one has its top bit */
#define BAND_LEAD 4u                                           /* the lines between the block's change and the band: its first own rows are out of the beam's way by then */
/* a band's height: its lines, two more, and two in which the screen may change over late, all had their textures BAND_LEAD lines before it; 0: too few */
static uint32_t hwBandRows(void)
{
    const uint32_t ready = (REG32(R_3D_READY) & 63u) + 2u, rows = (ready - 2u - 2u - BAND_LEAD) & ~7u;
    return ready < 24u ? 0u : rows > 40u ? 40u : rows;
}
/* The block, or -1: the one with the least in it (full: hwTexLook, which has seen to the state), q only if there is no other. */
HW_SMALL static int hwBandPick(const HsvHwWords *W, unsigned q, const uint8_t *full)
{
    int p = -1;
    if (!hwVoteKeep(q) || !hwBandRows()) return -1;
    for (unsigned k = 0; k <= HSV_REARM_MAX && W->rearm[k].cntHigh; ++k)   /* the game's transfer at the end of every line would change the screen back */
        if (!W->rearm[k].engineB && REG32(W->rearm[k].cntHigh - 6u) < 0x04000004u) return -1;
    for (unsigned b = 0; b < 4u; ++b)
        if (full[b] != 0xFFu && (p < 0 || p == (int)q || (b != q && full[b] < full[p]))) p = (int)b;
    return p;
}
/* lines since the blank began: 0-70 in it, and line y of the picture after it at y + 71 */
static uint32_t hwBandLine(void) { const uint32_t v = REG16(R_VCOUNT); return v >= 192u ? v - 192u : v + 71u; }
/* In a blank that leaves time for a capture. 0: the photo stands whole in block p, which is the processor's and on the screen; its own rows are in rb,
 * as after any other shot. BAND_*: none, everything of the game's is as it was. Back in a blank. */
HW_SMALL static uint32_t hwBandsTake(volatile HsvPresentState *ps, const HsvHwWords *W, unsigned p, uint32_t keep, uint32_t rb)
{
    volatile uint8_t *const block = &REG8(0x04000200u + hwBank[p].reg);
    const uint32_t live = 0x06800000u + hwBankAt[p], rows = hwBandRows();
    uint32_t done = 192u, late = 0, why = rows ? 0u : BAND_LATE;
    bool again = false;
    while (done && !why) {
        const uint32_t a = done > rows ? done - rows : 0u, change = a + 71u - BAND_LEAD, below = done + 71u + 1u, lead = (a - BAND_LEAD) * 512u;
        uint32_t t;
        if (a) {                                               /* the lead's lines are captured as well: their own rows out before the 3D unit begins */
            *block = 0x80;
            hsvCopyBlocks((volatile void *)(rb + lead), (const volatile void *)(live + lead), BAND_LEAD * 512u);
            *block = W->vramcnt[p];
        }
        REG32(HW_ENGINE(0)) = W->dispcnt[0];                   /* the game's own picture, captured where the block is the processor's */
        REG32(R_DISPCAPCNT) = 0x80300010u | (p << 16);
        for (; (t = hwBandLine()) < change; hwPoll(ps)) if (change - t > 16u) guardLook();
        if (t > change + 1u) {                                 /* never seen: its own rows would not be safe from the beam. The next picture */
            if (++late > 3u) why = BAND_LATE;
            hwBlank(ps);
            continue;
        }
        *block = 0x80;
        for (uint32_t y = a * 512u; y < done * 512u; y += 512u) {   /* ahead of the beam: the band's own rows out, */
            hsvCopyBlocks((volatile void *)(rb + y), (const volatile void *)(live + y), 512u);
            REG32(live + y) = BAND_MARK;
        }
        bool over = done == 192u;                              /* and what lies below it in, for the screen to change over to after two lines more */
        for (uint32_t y = done + 2u; y < 192u || !over;) {
            if (!over && (y >= 192u || hwBandLine() + 4u >= below)) {
                while (hwBandLine() < below) {}
                while (!(REG16(R_DISPSTAT) & 2u)) {}
                REG32(HW_ENGINE(0)) = (2u << 16) | (p << 18);
                over = true;
                continue;
            }
            const uint32_t n = 192u - y < 8u ? 192u - y : 8u;
            hsvCopyBlocks((volatile void *)(live + y * 512u), (const volatile void *)(keep + y * 512u), n * 512u);
            y += n;
        }
        for (uint32_t y = a; y < done; y += 8u) {              /* behind the beam: the band into the keep, its own rows back */
            hwVoteBeam(ps, y < 184u ? y + 9u : 192u);
            if (y == 184u) hwVoteTaken();
            for (uint32_t r = y * 512u; r < (y + 8u) * 512u; r += 512u) if (REG32(live + r) == BAND_MARK) why = BAND_MARKED;
            if (a) hsvSaveCopyBlocks((volatile void *)(live + y * 512u), (const volatile void *)(rb + y * 512u), (volatile void *)(keep + y * 512u), 0x1000u);
        }
        if (a) hsvCopyBlocks((volatile void *)(live + lead), (const volatile void *)(rb + lead), BAND_LEAD * 512u);
        if (done < 192u) {
            hwVoteBeam(ps, done + 3u);
            for (uint32_t r = done * 512u; r < (done + 2u) * 512u; r += 4u) if (REG32(live + r) != REG32(keep + r)) why = BAND_DIFFERS;
        }
        for (uint32_t y = done; y < 192u; y += 8u) {           /* the rest too; at the top's band the photo's once more, should the capture have gone on in them */
            hwVoteBeam(ps, y < 184u ? y + 9u : 192u);
            if (y == 184u) hwVoteTaken();
            hsvCopyBlocks((volatile void *)(live + y * 512u), (const volatile void *)((a ? rb : keep) + y * 512u), 0x1000u);
        }
        if (!a && why) {                                       /* (never seen: the bands before it were good) */
            REG32(HW_ENGINE(0)) = W->dispcnt[0];
            hsvCopyBlocks((volatile void *)live, (const volatile void *)rb, HGA_FRAME_BYTES);
        }
        if (a || why) {
            *block = W->vramcnt[p];
            const uint32_t v = REG16(R_VCOUNT);
            if (v < 192u || v > HW_3D_LINE) { REG32(HW_ENGINE(0)) = W->dispcnt[0]; hwBlank(ps); }   /* too late for the next picture's first lines: the one after it */
        }
        done = a;
        if (why == BAND_DIFFERS && !again) {                   /* what the game had already sent to the 3D unit has become the picture meanwhile: once more, from now on it stands */
            again = true;
            why = 0;
            done = 192u;
        }
    }
    return why;
}

#ifndef HOME_DISPLAY_OWNER_H
#define HOME_DISPLAY_OWNER_H

#include "home_display_plan.h"
#include <stdint.h>
#include <stdbool.h>
#include "home_diag.h"
#include <stddef.h>

/* MASTER_BRIGHT: mode 2 (brightness down) with factor 16 = fully black. */
#define HD_BLANK_BLACK ((uint16_t)((2u << 14) | 16u))

typedef struct {
    void *ctx;
    uint8_t  (*r8) (void *ctx, uint32_t addr);
    uint16_t (*r16)(void *ctx, uint32_t addr);
    uint32_t (*r32)(void *ctx, uint32_t addr);
    void     (*w8) (void *ctx, uint32_t addr, uint8_t value);
    void     (*w16)(void *ctx, uint32_t addr, uint16_t value);
    void     (*w32)(void *ctx, uint32_t addr, uint32_t value);
    void     (*copy_from)(void *ctx, void *dst, uintptr_t source, size_t bytes);
    void     (*copy_to)(void *ctx, uintptr_t dest, const void *src, size_t bytes);
    bool     (*wait_vblank)(void *ctx);
    void     (*before_reveal)(void *ctx); /* optional extension; both engines still dark */
    bool visible_resume; /* resident holds a sharp frame in D; game D was sub OBJ */
    void     (*after_restore)(void *ctx);
} HdIo;

typedef struct {
    bool active;
    hdp_plan_t plan;
    uint8_t *scratch;

    uint32_t dispcnt_main;
    uint32_t dispcnt_sub;
    uint16_t masterbright_main;
    uint16_t masterbright_sub;
    uint16_t blcntl_sub;
    uint16_t bldalpha_sub;
    uint16_t power;

    uint8_t bank_main;
    uint8_t bank_d;
    uint8_t bank_i;
} HdOwner;

/* The value that blanks the main engine for a copy window. Forced blank (bit 7)
 * only acts in graphics display mode (1): in VRAM display (2) and main memory
 * display (3) the LCD bypasses the 2D engine and the screen stays live, and
 * display off (0) is not a controlled black. So the blank always uses mode 1,
 * keeping every other bit of the game's value; master brightness then makes it
 * black. For the usual mode-1 game this is exactly `dispcnt | 0x80`, as before.
 * The game's own value is restored unchanged when Home leaves. */
static inline uint32_t hd_blank_main(uint32_t dispcnt) {
    return (dispcnt | (1u << 16) | 0x80u) & ~(1u << 17);   /* mode bits 16-17 = 01 */
}

static inline bool hd_enter(HdOwner *owner, const HdIo *io, void *scratch, size_t scratchBytes,
                            const uint16_t *mainFrame, const uint16_t *subFrame) {
    if (!owner || !io || !scratch || scratchBytes < 263168 || !mainFrame || !subFrame) return false;
    if (owner->active) return false;
    if (!io->r8 || !io->r16 || !io->r32 || !io->w8 || !io->w16 || !io->w32 ||
        !io->copy_from || !io->copy_to || !io->wait_vblank) return false;
    if (((uintptr_t)scratch % 4) != 0) return false;

    hdp_snapshot snap; /* Every field is read below; avoid a freestanding memset dependency. */
    for (int i = 0; i < 4; i++) snap.dma[i] = io->r32(io->ctx, 0x040000B8 + 12 * i);
    snap.capture = io->r32(io->ctx, 0x04000064);
    snap.power = io->r16(io->ctx, 0x04000304);
    snap.bank[0] = io->r8(io->ctx, 0x04000240);
    snap.bank[1] = io->r8(io->ctx, 0x04000241);
    snap.bank[2] = io->r8(io->ctx, 0x04000242);
    snap.bank[3] = io->r8(io->ctx, 0x04000243);
    snap.bank[4] = io->r8(io->ctx, 0x04000244);
    snap.bank[5] = io->r8(io->ctx, 0x04000245);
    snap.bank[6] = io->r8(io->ctx, 0x04000246);
    snap.bank[7] = io->r8(io->ctx, 0x04000248);
    snap.bank[8] = io->r8(io->ctx, 0x04000249);

    if (!hdp_plan(&snap, &owner->plan)) return false;

    int mainBank = owner->plan.mainBank;

    owner->dispcnt_main = io->r32(io->ctx, 0x04000000);
    owner->dispcnt_sub = io->r32(io->ctx, 0x04001000);
    owner->masterbright_main = io->r16(io->ctx, 0x0400006C);
    owner->masterbright_sub = io->r16(io->ctx, 0x0400106C);
    owner->blcntl_sub = io->r16(io->ctx, 0x04001050);
    owner->bldalpha_sub = io->r16(io->ctx, 0x04001052);
    owner->bank_main = snap.bank[mainBank];
    owner->bank_d = snap.bank[3];
    owner->bank_i = snap.bank[8];
    owner->power = snap.power;
    owner->scratch = (uint8_t *)scratch;

    if (!io->wait_vblank(io->ctx)) return false;

    /* Forced blank outputs WHITE on this hardware, and the save/restore copies
     * take longer than one VBlank, so the white is scanned out for most of a
     * frame: that is the reported flash. Master brightness is the last stage
     * before the LCD, so darkening both engines to the floor first makes the
     * same intentional blank black instead of white. The blank still covers
     * exactly the window in which VRAM contents are undefined; nothing is being
     * hidden and the window is not lengthened. */
    const unsigned hdiagEnterT0 = hdiagNow();
    io->w16(io->ctx, 0x0400006C, HD_BLANK_BLACK);
    io->w16(io->ctx, 0x0400106C, HD_BLANK_BLACK);

    io->w32(io->ctx, 0x04000000, hd_blank_main(owner->dispcnt_main));
    io->w32(io->ctx, 0x04001000, owner->dispcnt_sub | 0x80);

    io->w8(io->ctx, 0x04000240 + mainBank, 0x80);
    io->w8(io->ctx, 0x04000243, 0x80);

    /* Home writes only the visible 96 KiB. The copy adapters audit the
     * untouched 32 KiB tail and keep its hash in the unused scratch gap. */
    io->copy_from(io->ctx, owner->scratch, 0x06800000 + (uintptr_t)mainBank * 0x20000, 98304);
    io->copy_from(io->ctx, owner->scratch + 131072, 0x06860000, 98304);
    io->copy_from(io->ctx, owner->scratch + 262144, 0x07000400, 1024);
    hdiagDur(HDIAG_D_ENTER_BACKUP, hdiagEnterT0);   /* just the save of the game's VRAM and OAM */

    io->copy_to(io->ctx, 0x06800000 + (uintptr_t)mainBank * 0x20000, mainFrame, 98304);
    io->copy_to(io->ctx, 0x06860000, subFrame, 98304);

    io->copy_to(io->ctx, 0x07000400, owner->plan.oam, 1024);

    io->w8(io->ctx, 0x04000249, 0x00);
    io->w8(io->ctx, 0x04000243, 0x84);

    io->w16(io->ctx, 0x04001050, 0);
    io->w16(io->ctx, 0x04001052, 0);
    io->w16(io->ctx, 0x04000304, owner->power | 0x8000);
    io->w32(io->ctx, 0x04000000, (2 << 16) | (mainBank << 18));
    io->w32(io->ctx, 0x04001000, (1 << 16) | (1 << 12) | (1 << 5));

    if (io->before_reveal) io->before_reveal(io->ctx);

    /* Everything is in place; the screens are still dark. The copies run far
     * past VBlank, so lifting the darkening here would do it partway down a
     * frame and reveal only the scanlines below that point: the partial-reveal
     * frame. Wait for a fresh VBlank so the reveal lands between frames and the
     * first frame shown is whole. A timeout here must not undo the swap, so the
     * result is advisory. */
    (void)io->wait_vblank(io->ctx);
    io->w16(io->ctx, 0x0400006C, 0);
    io->w16(io->ctx, 0x0400106C, 0);

    hdiagDur(HDIAG_D_ENTER_TOTAL, hdiagEnterT0);
    owner->active = true;
    return true;
}

static inline bool hd_leave(HdOwner *owner, const HdIo *io) {
    if (!owner || !io) return false;
    if (!owner->active) return false;
    if (!io->r8 || !io->r16 || !io->r32 || !io->w8 || !io->w16 || !io->w32 ||
        !io->copy_from || !io->copy_to || !io->wait_vblank) return false;

    if (!io->wait_vblank(io->ctx)) return false;

    int mainBank = owner->plan.mainBank;

    if (!io->visible_resume) {
    io->w16(io->ctx, 0x0400006C, HD_BLANK_BLACK);
    io->w16(io->ctx, 0x0400106C, HD_BLANK_BLACK);

    /* The main engine has been in VRAM display mode (2) for the whole hold: the
     * LCD reads the borrowed bank directly and the 2D engine, and with it the
     * forced-blank bit, is bypassed. Setting bit 7 on the current value left the
     * top screen scanning that bank live while the restore copies rewrote it,
     * which is the corrupted-streak frame on Resume. Put both engines back into
     * the game's own display modes with forced blank set, so blanking takes
     * effect and master brightness darkens it, before any VRAM is touched. */
    io->w32(io->ctx, 0x04000000, hd_blank_main(owner->dispcnt_main));
    io->w32(io->ctx, 0x04001000, owner->dispcnt_sub | 0x80);
    }

    io->w8(io->ctx, 0x04000240 + mainBank, 0x80);
    io->w8(io->ctx, 0x04000243, 0x80);

    io->copy_to(io->ctx, 0x06800000 + (uintptr_t)mainBank * 0x20000, owner->scratch, 98304);
    if (io->visible_resume) {
        /* D was exclusively a sub-engine source in the paused game. Its sharp
         * capture remains visible until the main engine is fully restored. */
        (void)io->wait_vblank(io->ctx);
        io->w8(io->ctx, 0x04000240 + mainBank, owner->bank_main);
        io->w32(io->ctx, 0x04000000, owner->dispcnt_main);
        io->w16(io->ctx, 0x0400006C, owner->masterbright_main);
    }
    io->copy_to(io->ctx, 0x06860000, owner->scratch + 131072, 98304);
    io->copy_to(io->ctx, 0x07000400, owner->scratch + 262144, 1024);

    io->w8(io->ctx, 0x04000240 + mainBank, owner->bank_main);
    io->w8(io->ctx, 0x04000243, owner->bank_d);
    io->w8(io->ctx, 0x04000249, owner->bank_i);

    io->w16(io->ctx, 0x04001050, owner->blcntl_sub);
    io->w16(io->ctx, 0x04001052, owner->bldalpha_sub);
    io->w16(io->ctx, 0x04000304, owner->power);
    io->w32(io->ctx, 0x04000000, owner->dispcnt_main);
    if (!io->visible_resume) io->w32(io->ctx, 0x04001000, owner->dispcnt_sub);

    /* Same as hd_enter: every copy and every register is restored and the
     * screens are still dark, so hand the game back a whole frame rather than
     * revealing it from some scanline down. */
    (void)io->wait_vblank(io->ctx);
    if (io->after_restore) io->after_restore(io->ctx);
    if (io->visible_resume) io->w32(io->ctx, 0x04001000, owner->dispcnt_sub);
    io->w16(io->ctx, 0x0400006C, owner->masterbright_main);
    io->w16(io->ctx, 0x0400106C, owner->masterbright_sub);

    owner->active = false;
    return true;
}

#endif

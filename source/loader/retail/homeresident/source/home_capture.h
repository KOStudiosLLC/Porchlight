/* Capture engine A before Home takes ownership. Free/LCDC A..D is preferred.
 * If all banks are live, D may be used ONLY in sub-OBJ mode4: engine B is
 * darkened while D is saved, captured into, restored and read-back checked.
 * Main-engine banks are never taken. The original sub brightness is restored
 * before returning, including failed capture/restore paths. This fallback has
 * a visible lower-screen dark interval; it is not the final no-black design.
 */
#ifndef HOME_CAPTURE_H
#define HOME_CAPTURE_H

#include <stdint.h>
#include <stddef.h>

#define HC_FRAME_BYTES 98304u          /* 256 x 192 RGB555 */
#define HC_BANK_BYTES  98304u          /* what a capture writes; the rest of the bank is untouched */

typedef enum {
    HC_OK = 0,
    HC_DENY_CAPTURE_BUSY = 1,   /* DISPCAPCNT was already enabled */
    HC_DENY_NO_BANK      = 2,   /* no A..D bank provably out of the live frame */
    HC_DENY_DISPLAY_MODE = 3,   /* engine A is not in graphics display mode */
    HC_DENY_WRONG_SCREEN = 4,   /* engine A drives the bottom screen */
    HC_DENY_NOT_TAKEN    = 5,   /* the enable bit never self-cleared */
    HC_FAIL_RESTORE      = 6    /* the bank did not read back as it was saved */
} hc_result;

typedef struct {
    uint32_t identityLo, identityHi; /* the launch record's game identity */
    uint32_t checksum;               /* FNV-1a over the 96 KiB */
    uint8_t  bank;                   /* which bank received it */
    uint8_t  screen;                 /* 0 bottom, 1 top: POWCNT1 bit 15 at capture time */
    uint8_t  engine;                 /* always 0 (engine A): the capture unit is A's */
    uint8_t  result;                 /* hc_result */
} hc_descriptor;

/* Every hardware access goes through this so the oracle can model the banks,
 * the registers and the capture unit without the code knowing. */
typedef struct {
    void *ctx;
    uint8_t  (*r8) (void *ctx, uint32_t addr);
    uint16_t (*r16)(void *ctx, uint32_t addr);
    uint32_t (*r32)(void *ctx, uint32_t addr);
    void     (*w8) (void *ctx, uint32_t addr, uint8_t value);
    void     (*w32)(void *ctx, uint32_t addr, uint32_t value);
    void     (*copy_from)(void *ctx, void *dst, uint32_t src, uint32_t bytes); /* VRAM -> RAM */
    void     (*copy_to)(void *ctx, uint32_t dst, const void *src, uint32_t bytes);
    int      (*wait_frame)(void *ctx);   /* one VBlank edge; 0 on timeout */
    void     (*w16)(void *ctx, uint32_t addr, uint16_t value); /* optional: sub-OBJ fallback */
} hc_io;

/* dest   : where the captured 96 KiB lands (the payload's own BSS)
 * stage  : 96 KiB of scratch to hold the destination bank's own contents while
 *          the capture runs. The arena scratch at HOME_DISPLAY_SCRATCH_BASE is
 *          free at this point: hd_enter has not run yet and it is inside the
 *          span the guard scan already skips.
 * borrowBank : the bank hdp_plan will borrow, so this never picks it. Pass -1
 *          if it is unknown, which only makes the rule stricter.
 */
hc_result hc_capture(const hc_io *io, uint16_t *dest, uint8_t *stage,
                     int borrowBank, uint32_t identityLo, uint32_t identityHi,
                     hc_descriptor *out);

uint32_t hc_checksum(const void *p, uint32_t bytes);

/* True when a descriptor may be shown for the running session. */
int hc_descriptor_valid(const hc_descriptor *d, const uint16_t *frame,
                        uint32_t identityLo, uint32_t identityHi);

#endif

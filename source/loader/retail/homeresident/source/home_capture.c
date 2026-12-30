/* See home_capture.h. */
#include "home_capture.h"

#define HC_DISPCNT_MAIN 0x04000000u
#define HC_DISPCAPCNT   0x04000064u
#define HC_POWCNT1      0x04000304u
#define HC_VRAMCNT      0x04000240u
#define HC_LCDC_BASE    0x06800000u
#define HC_BANK_STRIDE  0x20000u

/* DISPCAPCNT, from the installed toolchain header (nds/arm9/video.h:693-719)
 * and confirmed against the in-tree screenshot path
 * (cardenginei/arm9_igm/source/inGameMenu.c:379). */
#define HC_DCAP_ENABLE        (1u << 31)
#define HC_DCAP_MODE_A        (0u << 29)
#define HC_DCAP_SRC_A_COMPOS  (0u << 24)
#define HC_DCAP_SIZE_256x192  (3u << 20)
#define HC_DCAP_OFFSET0       (0u << 18)
#define HC_DCAP_BANK(n)       (((uint32_t)(n) & 3u) << 16)
#define HC_DCAP_A(n)          ((uint32_t)(n) & 0x1Fu)

#if defined(__arm__) && !defined(HOME_THEMED_HOST_TEST)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
uint32_t hc_checksum(const void *p, uint32_t bytes) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    while (bytes--) h = (h ^ *b++) * 16777619u;
    return h;
}

int hc_descriptor_valid(const hc_descriptor *d, const uint16_t *frame,
                        uint32_t identityLo, uint32_t identityHi) {
    if (!d || !frame) return 0;
    if (d->result != HC_OK) return 0;
    if (d->identityLo != identityLo || d->identityHi != identityHi) return 0;
    return d->checksum == hc_checksum(frame, HC_FRAME_BYTES);
}

/* Free/LCDC banks do not feed the live picture. The narrow sub-OBJ fallback
 * below darkens only engine B; it cannot remove a source from engine A. */
static int hc_bank_free(uint8_t cnt) {
    if (!(cnt & 0x80u)) return 1;          /* disabled: not feeding anything */
    return (cnt & 0x07u) == 0u;            /* enabled, MST 0 = LCDC */
}

hc_result hc_capture(const hc_io *io, uint16_t *dest, uint8_t *stage,
                     int borrowBank, uint32_t identityLo, uint32_t identityHi,
                     hc_descriptor *out) {
    uint32_t idleCapture, dispcnt, addr;
    uint16_t power, subBright = 0;
    int subHidden = 0;
    hc_result rc = HC_OK;
    int bank = -1, i;
    uint8_t cnt[4], saveCnt;

    if (out) {
        out->identityLo = identityLo; out->identityHi = identityHi;
        out->checksum = 0; out->bank = 0xFF; out->screen = 0xFF;
        out->engine = 0; out->result = (uint8_t)HC_DENY_NO_BANK;
    }
    if (!io || !dest || !stage) return HC_DENY_NO_BANK;

    idleCapture = io->r32(io->ctx, HC_DISPCAPCNT);
    if (idleCapture & HC_DCAP_ENABLE) { if (out) out->result = HC_DENY_CAPTURE_BUSY; return HC_DENY_CAPTURE_BUSY; }

    /* Display mode 1 is graphics: the engine's composited output is what the
     * LCD is showing. In VRAM display (2) or main-memory display (3) the LCD
     * bypasses the engine, so a capture of source A would not be the picture on
     * the glass. Refuse rather than show the player a different frame. */
    dispcnt = io->r32(io->ctx, HC_DISPCNT_MAIN);
    if (((dispcnt >> 16) & 3u) != 1u) { if (out) out->result = HC_DENY_DISPLAY_MODE; return HC_DENY_DISPLAY_MODE; }

    /* POWCNT1 bit 15: 1 = engine A on the upper screen. Home forces it to 1, so
     * a game that had it clear would have its bottom-screen picture shown on the
     * top screen — a teleport across the hinge, which the study rules out
     * (TIMING §7). Refuse the picture; Home still opens. */
    power = io->r16(io->ctx, HC_POWCNT1);
    if (out) out->screen = (uint8_t)((power >> 15) & 1u);
    if (((power >> 15) & 1u) == 0u) { if (out) out->result = HC_DENY_WRONG_SCREEN; return HC_DENY_WRONG_SCREEN; }

    for (i = 0; i < 4; ++i) cnt[i] = io->r8(io->ctx, HC_VRAMCNT + (uint32_t)i);
    for (i = 0; i < 4; ++i) {          /* capture restores its bank before the display transaction */
        if (i == borrowBank) continue;
        if (hc_bank_free(cnt[i])) { bank = i; break; }
    }
    if (bank < 0 && cnt[3] == 0x84u && io->w16 && borrowBank != 3) {
        if (!io->wait_frame(io->ctx)) { if (out) out->result = HC_DENY_NOT_TAKEN; return HC_DENY_NOT_TAKEN; }
        bank = 3; subHidden = 1;
        subBright = io->r16(io->ctx, 0x0400106Cu);
        io->w16(io->ctx, 0x0400106Cu, 0x8010u);
    }
    if (bank < 0) { if (out) out->result = HC_DENY_NO_BANK; return HC_DENY_NO_BANK; }

    addr = HC_LCDC_BASE + (uint32_t)bank * HC_BANK_STRIDE;
    saveCnt = cnt[bank];

    /* Our temporary use is completely restored before the later display
     * transaction saves or remaps any bank, including D. */
    io->w8(io->ctx, HC_VRAMCNT + (uint32_t)bank, 0x80u);   /* LCDC, so it is addressable */
    io->copy_from(io->ctx, stage, addr, HC_BANK_BYTES);

    io->w32(io->ctx, HC_DISPCAPCNT,
            HC_DCAP_ENABLE | HC_DCAP_MODE_A | HC_DCAP_SRC_A_COMPOS |
            HC_DCAP_SIZE_256x192 | HC_DCAP_OFFSET0 | HC_DCAP_BANK(bank) | HC_DCAP_A(16));

    if (!io->wait_frame(io->ctx) || (io->r32(io->ctx, HC_DISPCAPCNT) & HC_DCAP_ENABLE))
        rc = HC_DENY_NOT_TAKEN;
    else
        io->copy_from(io->ctx, dest, addr, HC_FRAME_BYTES);
    io->w32(io->ctx, HC_DISPCAPCNT, idleCapture);

    io->copy_to(io->ctx, addr, stage, HC_BANK_BYTES);
    {   /* read-back verify while the bank is still LCDC-addressable */
        uint32_t bad = 0, off;
        uint8_t check[256] __attribute__((aligned(32)));            /* small: this runs on the resident stack */
        for (off = 0; off < HC_BANK_BYTES; off += sizeof check) {
            uint32_t j;
            io->copy_from(io->ctx, check, addr + off, (uint32_t)sizeof check);
            if (((uintptr_t)stage & 3u)==0) {
                const uint32_t *got=(const uint32_t *)check,*want=(const uint32_t *)(stage+off);
                for(j=0;j<sizeof check/4;++j)bad+=(got[j]!=want[j]);
            } else for(j=0;j<sizeof check;++j)bad+=(check[j]!=stage[off+j]);
        }
        if (bad) rc = HC_FAIL_RESTORE;
    }
    io->w8(io->ctx, HC_VRAMCNT + (uint32_t)bank, saveCnt);
    io->w32(io->ctx, HC_DISPCAPCNT, idleCapture);

    if (subHidden) {
        io->wait_frame(io->ctx); /* align when possible; restoration still happens on timeout */
        io->w16(io->ctx, 0x0400106Cu, subBright);
    }
    if (out) {
        out->bank = (uint8_t)bank;
        out->checksum = rc == HC_OK ? hc_checksum(dest, HC_FRAME_BYTES) : 0;
        out->result = (uint8_t)rc;
    }
    return rc;
}

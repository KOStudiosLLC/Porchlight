/* Host oracle for the one-frame capture.
 *
 * A bounded model of the four A..D VRAM banks, their VRAMCNT bytes, DISPCNT,
 * POWCNT1 and the capture unit. The capture unit behaves as gbatek describes:
 * it writes 256x192 15-bit pixels into the destination bank at the write
 * offset and self-clears bit 31 at the end of the frame.
 *
 * Every check is stated as what must be true, and every negative control is a
 * deliberately broken model that the code must refuse.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>

#include "home_capture.h"

#define BANKS 4
#define BANK_BYTES 131072u

typedef struct {
    uint8_t vram[BANKS][BANK_BYTES];
    uint8_t cnt[BANKS];
    uint32_t dispcapcnt, dispcnt;
    uint16_t power, subBright;
    int captureArmed;
    /* fault injection */
    int breakRestore;      /* corrupt one byte of every store to VRAM */
    int neverClear;        /* the enable bit never self-clears */
    int frameTimeout;      /* wait_frame fails */
} Model;

static Model m, before;
static uint16_t composited[256 * 192];

static uint8_t r8(void *c, uint32_t a) { (void)c;
    if (a >= 0x04000240u && a < 0x04000244u) return m.cnt[a - 0x04000240u];
    fprintf(stderr, "r8 of %08x\n", a); abort();
}
static uint16_t r16(void *c, uint32_t a) { (void)c;
    if (a == 0x04000304u) return m.power;
    if (a == 0x0400106Cu) return m.subBright;
    fprintf(stderr, "r16 of %08x\n", a); abort();
}
static uint32_t r32(void *c, uint32_t a) { (void)c;
    if (a == 0x04000064u) return m.dispcapcnt;
    if (a == 0x04000000u) return m.dispcnt;
    fprintf(stderr, "r32 of %08x\n", a); abort();
}
static void w16(void *c,uint32_t a,uint16_t v) { (void)c;assert(a==0x0400106Cu);m.subBright=v; }
static void w8(void *c, uint32_t a, uint8_t v) { (void)c;
    if (a==0x04000243u && m.cnt[3]==0x84u && v==0x80u) assert(m.subBright==0x8010u);
    if (a >= 0x04000240u && a < 0x04000244u) { m.cnt[a - 0x04000240u] = v; return; }
    fprintf(stderr, "w8 of %08x\n", a); abort();
}
static void w32(void *c, uint32_t a, uint32_t v) { (void)c;
    if (a == 0x04000064u) { m.dispcapcnt = v; m.captureArmed = (v >> 31) & 1; return; }
    fprintf(stderr, "w32 of %08x\n", a); abort();
}
static int bank_of(uint32_t a, uint32_t *off) {
    if (a < 0x06800000u || a >= 0x06800000u + BANKS * BANK_BYTES) return -1;
    a -= 0x06800000u;
    *off = a % BANK_BYTES;
    return (int)(a / BANK_BYTES);
}
/* LCDC addressing is only legal while the bank is mapped LCDC, exactly as the
 * supervisor's own model asserts (original_oracle_seed_env.c:158). */
static void copy_from(void *c, void *dst, uint32_t src, uint32_t n) { (void)c;
    uint32_t off; const int b = bank_of(src, &off);
    if (b < 0 || m.cnt[b] != 0x80u) { fprintf(stderr, "read %08x while bank %d is %02x\n", src, b, b < 0 ? 0 : m.cnt[b]); abort(); }
    memcpy(dst, m.vram[b] + off, n);
}
static void copy_to(void *c, uint32_t dst, const void *src, uint32_t n) { (void)c;
    uint32_t off; const int b = bank_of(dst, &off);
    if (b < 0 || m.cnt[b] != 0x80u) { fprintf(stderr, "write %08x while bank %d is %02x\n", dst, b, b < 0 ? 0 : m.cnt[b]); abort(); }
    memcpy(m.vram[b] + off, src, n);
    if (m.breakRestore && n >= 4096u) m.vram[b][off + 777u] ^= 0x5Au;   /* the injected fault */
}
static int wait_frame(void *c) { (void)c;
    if (m.frameTimeout) return 0;
    if (m.captureArmed && !m.neverClear) {
        const int b = (int)((m.dispcapcnt >> 16) & 3u);
        const uint32_t off = ((m.dispcapcnt >> 18) & 3u) * 0x8000u;
        memcpy(m.vram[b] + off, composited, sizeof composited);
        m.dispcapcnt &= ~(1u << 31);
        m.captureArmed = 0;
    }
    return 1;
}
static const hc_io IO = { NULL, r8, r16, r32, w8, w32, copy_from, copy_to, wait_frame, w16 };

static uint16_t dest[256 * 192];
static uint8_t stage[HC_BANK_BYTES];

static int failures;
static void ck(int cond, const char *what) {
    printf("  %-58s %s\n", what, cond ? "ok" : "FAIL");
    if (!cond) ++failures;
}

static void reset(void) {
    unsigned i, j;
    memset(&m, 0, sizeof m);
    for (i = 0; i < BANKS; ++i) {
        for (j = 0; j < BANK_BYTES; ++j) m.vram[i][j] = (uint8_t)(i * 37u + j * 101u + 7u);
        m.cnt[i] = (uint8_t)(0x81u + i);        /* enabled, MST 1..: live main BG */
    }
    m.dispcnt = (1u << 16) | 0x10000u * 0u | 0x1234u;  /* display mode 1 */
    m.dispcnt = (m.dispcnt & ~(3u << 16)) | (1u << 16);
    m.power = 0x820Fu;                          /* bit 15 set: engine A on top */
    m.cnt[3] = 0x81u; /* live main BG: no fallback */
    m.subBright = 0x4003u;
    m.dispcapcnt = 0;
    memset(dest, 0, sizeof dest);
    memset(stage, 0, sizeof stage);
}

static int hardware_unchanged(void) { return memcmp(m.vram, before.vram, sizeof m.vram) == 0 &&
    memcmp(m.cnt, before.cnt, sizeof m.cnt) == 0 && m.dispcapcnt == before.dispcapcnt &&
    m.dispcnt == before.dispcnt && m.power == before.power && m.subBright == before.subBright; }

int main(void) {
    unsigned i;
    hc_descriptor d;
    hc_result rc;

    for (i = 0; i < 256u * 192u; ++i) composited[i] = (uint16_t)(0x8000u | ((i * 2654435761u) >> 17));

    printf("S2 capture oracle\n\n");

    printf("1. the happy path: bank B free (disabled), A is the borrow bank\n");
    reset(); m.cnt[1] = 0x00; before = m;
    rc = hc_capture(&IO, dest, stage, 0, 0xAAAA1111u, 0xBBBB2222u, &d);
    ck(rc == HC_OK, "capture succeeds");
    ck(d.bank == 1, "it chose bank B, not the borrowed bank A");
    ck(!memcmp(dest, composited, sizeof composited), "the frame is the engine's composited output");
    ck(hardware_unchanged(), "every bank, every VRAMCNT, DISPCAPCNT: byte for byte as before");
    ck(d.screen == 1, "the descriptor records the physical screen from POWCNT1 bit 15");
    ck(hc_descriptor_valid(&d, dest, 0xAAAA1111u, 0xBBBB2222u), "the descriptor validates for this session");
    ck(!hc_descriptor_valid(&d, dest, 0xAAAA1112u, 0xBBBB2222u), "NEGATIVE: a different game's identity is refused");
    dest[999] ^= 1;
    ck(!hc_descriptor_valid(&d, dest, 0xAAAA1111u, 0xBBBB2222u), "NEGATIVE: one changed pixel fails the checksum");
    dest[999] ^= 1;

    printf("\n2. it never takes a bank that is feeding the frame\n");
    reset(); m.cnt[2] = 0x80; before = m;     /* only C is LCDC; A and B are live */
    rc = hc_capture(&IO, dest, stage, -1, 1, 2, &d);
    ck(rc == HC_OK && d.bank == 2, "it chose the only LCDC bank");
    reset(); before = m;                       /* A, B, C all live main BG */
    rc = hc_capture(&IO, dest, stage, -1, 1, 2, &d);
    ck(rc == HC_DENY_NO_BANK, "no free bank: the capture is denied");
    ck(hardware_unchanged(), "and nothing was touched, so Home still opens");

    reset();m.cnt[3]=0x84;before=m;
    rc=hc_capture(&IO,dest,stage,0,1,2,&d);
    ck(rc==HC_OK && d.bank==3,"sub-OBJ D captured while lower screen darkened");
    ck(!memcmp(dest,composited,sizeof composited),"top picture remains the same composition");
    ck(hardware_unchanged(),"all four banks and original sub brightness restored");
    reset();m.cnt[3]=0x84;m.neverClear=1;before=m;
    rc=hc_capture(&IO,dest,stage,0,1,2,&d);
    ck(rc==HC_DENY_NOT_TAKEN && hardware_unchanged(),"failed sub-OBJ capture restores bytes and brightness");
    reset();m.cnt[3]=0x84;m.neverClear=1;m.breakRestore=1;before=m;
    rc=hc_capture(&IO,dest,stage,0,1,2,&d);
    ck(rc==HC_FAIL_RESTORE,"read-back also detects damage after failed capture");
    ck(m.subBright==before.subBright && m.cnt[3]==before.cnt[3],"error path restores display controls");

    printf("\n3. the refusals the study did not cover\n");
    reset(); m.cnt[1] = 0; m.dispcnt = (m.dispcnt & ~(3u << 16)) | (2u << 16); before = m;
    rc = hc_capture(&IO, dest, stage, 0, 1, 2, &d);
    ck(rc == HC_DENY_DISPLAY_MODE, "VRAM display mode: refused, not captured as if it were the glass");
    ck(hardware_unchanged(), "and nothing was touched");
    reset(); m.cnt[1] = 0; m.power &= (uint16_t)~0x8000u; before = m;
    rc = hc_capture(&IO, dest, stage, 0, 1, 2, &d);
    ck(rc == HC_DENY_WRONG_SCREEN, "engine A on the bottom screen: refused rather than teleported");
    ck(hardware_unchanged(), "and nothing was touched");
    reset(); m.cnt[1] = 0; m.dispcapcnt = 0x80000000u; before = m;
    rc = hc_capture(&IO, dest, stage, 0, 1, 2, &d);
    ck(rc == HC_DENY_CAPTURE_BUSY, "a capture already running: refused");
    ck(hardware_unchanged(), "and nothing was touched");

    printf("\n4. the capture unit misbehaves\n");
    reset(); m.cnt[1] = 0; before = m; m.neverClear = 1;
    rc = hc_capture(&IO, dest, stage, 0, 1, 2, &d);
    m.neverClear = 0; m.dispcapcnt = before.dispcapcnt; m.captureArmed = 0;
    ck(rc == HC_DENY_NOT_TAKEN, "the enable bit never cleared: refused");
    ck(hardware_unchanged(), "and the bank and its VRAMCNT are back as they were");
    reset(); m.cnt[1] = 0; before = m; m.frameTimeout = 1;
    rc = hc_capture(&IO, dest, stage, 0, 1, 2, &d);
    m.frameTimeout = 0;
    ck(rc == HC_DENY_NOT_TAKEN, "the frame wait timed out: refused");
    ck(hardware_unchanged(), "and the bank and its VRAMCNT are back as they were");

    printf("\n5. NEGATIVE CONTROL: a restore that writes the wrong bytes\n");
    reset(); m.cnt[1] = 0; before = m; m.breakRestore = 1;
    rc = hc_capture(&IO, dest, stage, 0, 1, 2, &d);
    m.breakRestore = 0;
    ck(rc == HC_FAIL_RESTORE, "the read-back catches it and says so");
    ck(d.result == HC_FAIL_RESTORE, "and the descriptor refuses to present the frame");
    ck(!hardware_unchanged(), "the model really did leave the bank damaged (the control is real)");

    printf("\n%s (%d failure%s)\n", failures ? "SOME CHECKS FAILED" : "ALL CHECKS PASS",
           failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

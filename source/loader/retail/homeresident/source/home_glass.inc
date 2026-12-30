/* Under glass wiring. Included after the ordinary Home drawing helpers so
 * clipped bands use exactly the same carousel, labels, icons and palettes. */
#include "home_transition.h"
#include "home_capture.h"
#include "home_display_plan.h"
#include "home_display_probe.h"

static uint16_t glassSharp[TB_W * TB_H], glassTreated[TB_W * TB_H];
static tb_state glassMotion;
static tb_luts glassLuts;
static hc_descriptor glassCapture;
static int glassActive, glassPanel, glassIoFailed;
static uint32_t glassLiveSeq;

static uint8_t glassR8(void *c, uint32_t a) { (void)c; return *HT_PTR(volatile uint8_t, a); }
static uint16_t glassR16(void *c, uint32_t a) { (void)c; return *HT_PTR(volatile uint16_t, a); }
static uint32_t glassR32(void *c, uint32_t a) { (void)c; return *HT_PTR(volatile uint32_t, a); }
static void glassW16(void *c, uint32_t a, uint16_t v) { (void)c; *HT_PTR(volatile uint16_t, a) = v; }
static void glassW8(void *c, uint32_t a, uint8_t v) { (void)c; *HT_PTR(volatile uint8_t, a) = v; }
static int glassWaitFrame(void *c) {
    (void)c;
    if (glassIoFailed) return 0;
    unsigned budget = 1u << 22;
    while (*HT_PTR(volatile uint16_t, 0x04000006) >= 192u) if (!--budget) return 0;
    while (*HT_PTR(volatile uint16_t, 0x04000006) < 192u) if (!--budget) return 0;
    return 1;
}
static void glassW32(void *c, uint32_t a, uint32_t v) {
    /* Bank backup can run past VBlank. Arm only at a fresh VBlank, so the
     * following wait covers a complete captured frame, never a partial one. */
    if (a == 0x04000064u && (v & 0x80000000u) && !glassWaitFrame(c)) {
        glassIoFailed = 1; return;
    }
    *HT_PTR(volatile uint32_t, a) = v;
}
static void glassFrom(void *c, void *dst, uint32_t a, uint32_t bytes) {
    (void)c; uint16_t *d = dst; volatile const uint16_t *s = HT_PTR(volatile const uint16_t, a);
    for (uint32_t i = 0; i < bytes / 2; ++i) d[i] = s[i];
}
#ifndef HOME_THEMED_HOST_TEST
__attribute__((target("arm"), noinline))
#endif
static void glassTo(void *c, uint32_t a, const void *src, uint32_t bytes) {
    (void)c; const uint16_t *s = src; volatile uint16_t *d = HT_PTR(volatile uint16_t, a);
    for (uint32_t i = 0; i < bytes / 2; ++i) d[i] = s[i];
#ifndef HOME_THEMED_HOST_TEST
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
#endif
}
static const hc_io glassIo = {NULL, glassR8, glassR16, glassR32, glassW8, glassW32,
                              glassFrom, glassTo, glassWaitFrame, glassW16};

static void glassHomeBand(void *unused, int y0, int y1) {
    (void)unused;
    uint16_t *px = HT_PTR(uint16_t, T.ctx->bottom);
    hr_clip_rows(y0, y1);
    hr_fill_background(surface(px), &T.bgBottom, rect(0, y0, 256, y1 - y0));
    if (y0 < T.geom.titleboxTextY + LABEL_H && y1 > T.geom.titleboxTextY) drawLabel(px);
    if (y0 < T.rowY1 && y1 > T.rowY0) drawRow(px);
    hr_clip_rows(0, 192);
}
static uint16_t glassRgb(unsigned r, unsigned g, unsigned b) {
    return (uint16_t)(0x8000u | ((r * 31u + 127u) / 255u) |
          (((g * 31u + 127u) / 255u) << 5) | (((b * 31u + 127u) / 255u) << 10));
}
static void glassBegin(HomeThemedContext *ctx) {
    hdp_snapshot snap; hdp_plan_t plan;
    for (unsigned i = 0; i < 4; ++i) snap.dma[i] = glassR32(NULL, 0x040000B8u + 12u * i);
    snap.capture = glassR32(NULL, 0x04000064u); snap.power = glassR16(NULL, 0x04000304u);
    for (unsigned i = 0; i < 7; ++i) snap.bank[i] = glassR8(NULL, 0x04000240u + i);
    snap.bank[7] = glassR8(NULL, 0x04000248u); snap.bank[8] = glassR8(NULL, 0x04000249u);
    if (!hdp_plan(&snap, &plan) || !T.haveLaunch) { glassCapture.result = HC_DENY_NO_BANK; return; }
    glassIoFailed = 0;
    hc_result rc = hc_capture(&glassIo, glassSharp, HT_PTR(uint8_t, HOME_DISPLAY_SCRATCH_BASE),
                              plan.mainBank, T.launch->identityLo, T.launch->identityHi, &glassCapture);
    if (rc == HC_FAIL_RESTORE) { ctx->status = HOME_THEMED_BAD_CTX; setReason(ctx, "capture restore failed"); }
    if (rc != HC_OK) return; /* no borrowed-bank photograph: ordinary Home still works */
    memset(&glassMotion, 0, sizeof(glassMotion));
    glassMotion.sharp = glassSharp; glassMotion.treated = glassTreated;
    glassMotion.top = HT_PTR(uint16_t, ctx->top); glassMotion.bottom = HT_PTR(uint16_t, ctx->bottom);
    glassMotion.draw_home_band = glassHomeBand; glassMotion.lut = &glassLuts;
    /* The accepted packs are Cinnamoroll's pale carousel and Persona's red
     * carousel. Use their actual flat background pixel, and the chosen study
     * palette/tint for the corresponding treatment. No game artwork is added. */
    const uint16_t dim = le16(T.bgBottom.data + 40u * T.bgBottom.stride + 256u);
    const int persona = (dim & 31u) > 20u && ((dim >> 5) & 31u) < 12u;
    glassMotion.theme.dim = dim | 0x8000u;
    glassMotion.theme.key = persona ? glassRgb(236,12,16) : glassRgb(242,128,178);
    glassMotion.theme.edge = persona ? glassRgb(240,232,226) : glassRgb(255,255,255);
    tb_build_luts(&glassLuts, persona ? 255 : 176, persona ? 196 : 206, persona ? 116 : 255);
    tb_treat(&glassLuts, glassSharp, glassTreated);
    tb_begin_suspend(&glassMotion);
    glassMotion.prevKeys = ctx->keys; glassMotion.seq = ctx->publishCalls;
    glassActive = 1; glassPanel = 0; glassLiveSeq = 0;
    ctx->transitionBrightness = 0;
}
static void glassFrame(HomeThemedContext *ctx, uint32_t keys) {
    if (glassMotion.state == TB_STATE_LIVE) return;
    const uint32_t seq = (ctx->pendingTop || ctx->pendingBottom) ? glassMotion.seq : ctx->publishCalls;
    if (!tb_step(&glassMotion, keys, seq)) return;
    ctx->dirtyTop0 = (uint16_t)glassMotion.dirtyTop0;
    ctx->dirtyTop1 = (uint16_t)glassMotion.dirtyTop1;
    ctx->dirtyBottom0 = (uint16_t)glassMotion.dirtyBot0;
    ctx->dirtyBottom1 = (uint16_t)glassMotion.dirtyBot1;
    ctx->transitionBrightness = (uint16_t)glassMotion.brightMain |
                                ((uint32_t)(uint16_t)glassMotion.brightSub << 16);
    if (glassMotion.state == TB_STATE_LIVE) glassLiveSeq = ctx->publishCalls;
}

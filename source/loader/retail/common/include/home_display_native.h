#ifndef HOME_DISPLAY_NATIVE_H
#define HOME_DISPLAY_NATIVE_H
#include "home_display_owner.h"

/* Address substitution is only for the host access-width oracle. */
#ifndef HD_NATIVE_ADDRESS
#define HD_NATIVE_ADDRESS(a) ((uintptr_t)(a))
#endif
static uint8_t hdn_r8(void *ctx, uint32_t a) {
    (void)ctx; return *(volatile uint8_t *)HD_NATIVE_ADDRESS(a);
}
static uint16_t hdn_r16(void *ctx, uint32_t a) {
    (void)ctx; return *(volatile uint16_t *)HD_NATIVE_ADDRESS(a);
}
static uint32_t hdn_r32(void *ctx, uint32_t a) {
    (void)ctx; return *(volatile uint32_t *)HD_NATIVE_ADDRESS(a);
}
static void hdn_w8(void *ctx, uint32_t a, uint8_t v) {
    (void)ctx; *(volatile uint8_t *)HD_NATIVE_ADDRESS(a) = v;
}
static void hdn_w16(void *ctx, uint32_t a, uint16_t v) {
    (void)ctx; *(volatile uint16_t *)HD_NATIVE_ADDRESS(a) = v;
}
static void hdn_w32(void *ctx, uint32_t a, uint32_t v) {
    (void)ctx; *(volatile uint32_t *)HD_NATIVE_ADDRESS(a) = v;
}
/* HdOwner copies even, halfword-aligned spans; VRAM/OAM forbid byte stores. */
static void hdn_from(void *ctx, void *dst, uintptr_t src, size_t bytes) {
    (void)ctx; uint16_t *out = dst;
    volatile const uint16_t *in = (void *)HD_NATIVE_ADDRESS(src);
    for (size_t i = 0; i < bytes / 2; ++i) out[i] = in[i];
}
static void hdn_to(void *ctx, uintptr_t dst, const void *src, size_t bytes) {
    (void)ctx; const uint16_t *in = src;
    volatile uint16_t *out = (void *)HD_NATIVE_ADDRESS(dst);
    for (size_t i = 0; i < bytes / 2; ++i) out[i] = in[i];
}
static bool hdn_blank(void *ctx) {
    for (unsigned budget = 1u << 20; budget; --budget) {
        uint16_t line = hdn_r16(ctx, 0x04000006);
        if (line >= 192 && line < 210) return true;
    }
    return false; /* No interrupt-dependent wait inside the paused supervisor. */
}
static const HdIo hd_native_io = {
    NULL, hdn_r8, hdn_r16, hdn_r32, hdn_w8, hdn_w16, hdn_w32,
    hdn_from, hdn_to, hdn_blank, NULL, false, NULL
};
#endif

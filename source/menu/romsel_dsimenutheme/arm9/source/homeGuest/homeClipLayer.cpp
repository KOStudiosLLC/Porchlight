#include "homeClipLayer.h"
#ifdef HOME_GUEST_HW
#include "menuHome.h"
#include "../graphics/draw2d.h"
#include "../graphics/topSprites.h"
#include "common/tonccpy.h"
#include <calico/arm/common.h>

namespace {
constexpr int Rows = 128;                                    // as in the menu: every column, two rows of three, head down
constexpr uintptr_t Plain = 0x06898000;                      // block H as plain memory
constexpr u16 Mix = BLEND_ALPHA | BLEND_SRC_BG2 | BLEND_DST_SPRITE | BLEND_DST_BACKDROP;     // (the menu's stage is a layer, Home's is sprites)
constexpr u32 Layer = DISPLAY_BG2_ACTIVE | DISPLAY_WIN0_ON | DISPLAY_WIN1_ON;
constexpr int sourceOf(int r) { return (3 * r + 1) >> 1; }
u16 text[256];
bool up = false, clipColours = false;
}

bool homeClipLayerMay() { return homeMenuStayed() && d2StoreAsMenu(); }
const u16 *homeClipLayerText() { return clipColours ? text : nullptr; }

__attribute__((target("arm"), optimize("O2"))) bool homeClipLayerBuild(int page, const u16 *colours) {
    if (!homeMenuStayed() || up || !colours) return false;
    // A layer's colour 0 is a hole: its dots take the colour that is nearest to it.
    int best = 1 << 30; u32 twin = 1;
    for (int i = 1; i < 256; ++i) {
        const int r = (colours[i] & 31) - (colours[0] & 31), g = (colours[i] >> 5 & 31) - (colours[0] >> 5 & 31), b = (colours[i] >> 10 & 31) - (colours[0] >> 10 & 31);
        if (const int d = r * r * 3 + g * g * 6 + b * b; d < best) { best = d; twin = i; }
    }
    VRAM_H_CR = VRAM_ENABLE | VRAM_H_LCD;
    for (int r = 0; r < Rows; ++r) {
        u32 line[64] __attribute__((aligned(4)));
        topClipRow(page, sourceOf(r), line);
        for (u32 &w : line) if ((w - 0x01010101u) & ~w & 0x80808080u)
            for (int s = 0; s < 32; s += 8) if (!(w >> s & 255)) w |= twin << s;
        armCopyMem32(reinterpret_cast<void *>(Plain + (Rows - 1 - r) * 256), line, 256);
    }
    if (!clipColours) tonccpy(text, BG_PALETTE_SUB, sizeof(text));
    tonccpy(BG_PALETTE_SUB, colours, sizeof(text));
    clipColours = true;
    return true;
}

static void mixed(unsigned of32, u32 windows) {
    SUB_WIN_IN = 0x3F << 8 | (0x3F & ~(1 << 2)); SUB_WIN_OUT = 0x3F & ~(1 << 2);
    REG_BLDCNT_SUB = Mix;
    REG_BLDALPHA_SUB = (of32 + 1) / 2 | (16 - (of32 + 1) / 2) << 8;
    if (!up) {
        VRAM_H_CR = VRAM_ENABLE | VRAM_H_SUB_BG;
        REG_BG2CNT_SUB = BG_BMP_BASE(0) | BG_BMP8_256x256 | BG_PRIORITY(2);
        up = true;
    }
    REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~(7 | Layer)) | MODE_5_2D | DISPLAY_BG2_ACTIVE | windows;
}
// graphics/clipFade.cpp's show(), number for number (tools/host-tests/home_clip_layer_test.py).
void homeClipLayerShow(unsigned of32) {
    if (!homeMenuStayed() || !clipColours) return;
    const int scale = 3840 + int(of32) * 8;     // PreviewMotion::compose()'s: 93.75 % to the whole screen
    const int pa = 256 * 4096 / scale, pd = 170 * 4096 / scale, x = 128 * 256 - 128 * pa, y = 64 * 256 - 96 * pd;
    REG_BG2PA_SUB = pa; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0; REG_BG2PD_SUB = -pd;
    REG_BG2X_SUB = x;
    REG_BG2Y_SUB = Rows * 256 - 1 - y;
    const int left = x < 0 ? (-x + pa - 1) / pa : 0, top = y < 0 ? (-y + pd - 1) / pd : 0;
    SUB_WIN1_X0 = SUB_WIN0_X0 = left; SUB_WIN1_X1 = SUB_WIN0_X1 = 256 - left;
    SUB_WIN0_Y0 = 0; SUB_WIN0_Y1 = top;
    SUB_WIN1_Y0 = top; SUB_WIN1_Y1 = 192 - top;
    mixed(of32, left ? DISPLAY_WIN0_ON | DISPLAY_WIN1_ON : 0);
}
// And its showShrunk().
void homeClipLayerOnto(const ClipOnto::At &at, unsigned of32) {
    if (!homeMenuStayed() || !clipColours) return;
    REG_BG2PA_SUB = at.pa; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0; REG_BG2PD_SUB = -at.pd;
    REG_BG2X_SUB = at.x;
    REG_BG2Y_SUB = Rows * 256 - 1 - at.y;
    SUB_WIN1_X0 = SUB_WIN0_X0 = at.left; SUB_WIN1_X1 = SUB_WIN0_X1 = at.right < 256 ? at.right : 255;
    SUB_WIN0_Y0 = 0; SUB_WIN0_Y1 = at.top; SUB_WIN1_Y0 = at.top; SUB_WIN1_Y1 = at.bottom;
    mixed(of32, DISPLAY_WIN1_ON | (at.top ? DISPLAY_WIN0_ON : 0));
}

void homeClipLayerOff() {
    if (!clipColours) return;
    if (up) {
        REG_DISPCNT_SUB = (REG_DISPCNT_SUB & ~(7 | Layer)) | MODE_0_2D;
        REG_BLDCNT_SUB = 0;
        VRAM_H_CR = VRAM_ENABLE | VRAM_H_LCD;
        up = false;
    }
    tonccpy(BG_PALETTE_SUB, text, sizeof(text));
    clipColours = false;
}
#endif

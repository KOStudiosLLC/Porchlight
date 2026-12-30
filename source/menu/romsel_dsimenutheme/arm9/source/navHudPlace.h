#pragma once
// navHudPlace.h - where the HUD layer (navHudLayer.h) puts each piece: the OAM
// words for a lane's frame. Pure: no hardware, so the host tests place exactly
// as the menu does (tools/host-tests/hud_layer_test.py,
// volume_hud_erase_test.py).
//
// OAM attributes (GBATEK, "DS Video OBJs"): attr0 Y 0-7, disable 9 (no affine),
// mode 10-11 (3: bitmap), shape 14-15; attr1 X 0-8, size 14-15; attr2 tile 0-9
// in 128-byte units (SpriteMapping_Bmp_1D_128), priority 10-11, palette (or a
// bitmap's alpha) 12-15. The words are the ones libnds's oamSet() wrote for the
// same sprites before the layer, so the pictures on screen are unchanged.
#include <stdint.h>
#include "common/hudCore.h"
#include "common/hudPillPlace.h"   // the level pill's OAM words: the same ones Settings places with
#include "navSpriteBudget.h"

namespace HudPlace {
constexpr uint16_t Hidden = 1u << 9;
constexpr uint16_t ShapeWide = 1u << 14, ShapeTall = 2u << 14, Size64 = 3u << 14, ModeBitmap = 3u << 10;
constexpr int Unit = NAV_SPRITE_UNIT;

// A status piece over a preview (nothing uses it): two 64x32 16-colour sprites side by side (OAM 0-1;
// 2-3 stay hidden). Its picture holds the pill centred in their 128 px at rows
// 6-25, so the pair always sits at x 64, 6 rows above the pill's top edge
// (hudCore.h: body y = -26 + 32 x pose / 256; the pill is 20 rows, 124 px at most).
constexpr int StatusX = 64, StatusRow = 6, StatusSprites = 2, StatusSpriteBytes = 64 * 32 / 2;
constexpr int StatusPalette = NAV_SPRITE_STATUS_PALETTE;

struct Oam { uint16_t a0, a1, a2; };
constexpr Oam hidden() { return Oam{Hidden, 0, 0}; }

// The volume pill: one 32x64 16-bit bitmap (OAM 4) whose body starts 5 px in and
// 1 row down (hudCore.h: body x = -28 + 32 x pose / 256, y 77). The words are
// hudPillPlace.h's - the same ones the Settings app's adapter places with.
inline Oam volume(const HudLaneFrame &f, bool picture) {
    const HudPillPlace::Oam o = HudPillPlace::pill(f, picture, NAV_SPRITE_VOLUME_BYTE);
    return Oam{o.a0, o.a1, o.a2};
}

// `picture`: the client's first picture has reached bank I. Before that the
// sprite memory holds whatever the last program left there, so nothing shows.
inline void status(const HudLaneFrame &f, bool picture, Oam out[StatusSprites]) {
    for (int s = 0; s < StatusSprites; ++s) {
        if (f.pose <= 0 || !picture) { out[s] = hidden(); continue; }
        const int x = StatusX + f.dx + 64 * s, y = f.y - StatusRow;
        out[s].a0 = uint16_t((y & 0xFF) | ShapeWide);
        out[s].a1 = uint16_t((x & 0x1FF) | Size64);
        out[s].a2 = uint16_t((NAV_SPRITE_STATUS_BYTE + s * StatusSpriteBytes) / Unit | (StatusPalette << 12));
    }
}
static_assert(NAV_SPRITE_STATUS_BYTES == StatusSprites * StatusSpriteBytes, "the status piece fills its place in navSpriteBudget.h");
static_assert(NAV_SPRITE_STATUS_PALETTE >= 0, "the status piece has its own OBJ palette (HUD step 2)");
}  // namespace HudPlace

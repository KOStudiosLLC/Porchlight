/*
 * hudPillPlace.h - where the level pill goes: the OAM words for a level lane
 * frame (hudCore.h), one place for every program that shows it.
 *
 * The menu's navHudPlace.h::volume() is a one-line call into here; the Settings
 * app's HUD adapter (settings/arm9/source/settingsHud.cpp) calls it too, so the
 * pill sits at the same screen pixels and slides the same way everywhere
 * (DECISIONS row 118). Pure: no hardware, so the host tests
 * (settings_hud_test.py, volume_hud_erase_test.py) place exactly as the device
 * does.
 *
 * OAM attributes (GBATEK, "DS Video OBJs"): attr0 Y 0-7, disable 9 (no affine),
 * mode 10-11 (3: bitmap), shape 14-15; attr1 X 0-8, size 14-15; attr2 tile 0-9
 * in 128-byte units (SpriteMapping_Bmp_1D_128), priority 10-11, palette (or a
 * bitmap's alpha) 12-15. The words are the ones libnds's oamSet() wrote for the
 * menu's sprite before the HUD layer, so the pictures on screen are unchanged.
 *
 * The picture is a 32x64 16-bit bitmap inside a 64x64 sprite whose body starts
 * Col px in and Row row down (hudPillArt.h's body at (5,1)); the core's body
 * x is -28 + 32 x pose / 256, y 77 (hudCore.h HUD_LEVEL_*).
 */
#ifndef HUD_PILL_PLACE_H
#define HUD_PILL_PLACE_H

#include <cstdint>
#include "common/hudCore.h"

namespace HudPillPlace {

constexpr uint16_t Hidden = 1u << 9;
constexpr uint16_t ModeBitmap = 3u << 10, ShapeTall = 2u << 14, Size64 = 3u << 14;
constexpr int Col = 5, Row = 1, Alpha = 15;   // the body's offset inside the sprite
constexpr int Unit = 128;                     // SpriteMapping_Bmp_1D_128

struct Oam { uint16_t a0, a1, a2; };
constexpr Oam hidden() { return Oam{Hidden, 0, 0}; }

// `baseByte` is where the 64x64 sprite's memory starts inside the platform's
// sprite bank (the menu: NAV_SPRITE_VOLUME_BYTE; Settings: the same offset in
// its own bank, so the words come out word-identical). `picture`: the first
// picture has reached that memory - before it the bank holds whatever the last
// program left there, so nothing shows.
inline Oam pill(const HudLaneFrame &f, bool picture, int baseByte) {
    if (f.pose <= 0 || !picture) return hidden();
    const int x = f.x + f.dx - Col, y = f.y + f.dy - Row;
    return Oam{uint16_t((y & 0xFF) | ModeBitmap | ShapeTall), uint16_t((x & 0x1FF) | Size64),
               uint16_t(baseByte / Unit | (Alpha << 12))};
}

}  // namespace HudPillPlace

#endif /* HUD_PILL_PLACE_H */

#pragma once
#include "navSelectSheet.h"
#include <cstring>

// Pure description of the actual bottom OBJ writer. All 4bpp art is tiled,
// 1D 128-byte mapping. The two caps share one authored shape by H-flip.
namespace NavSelectSheet {
constexpr unsigned CapByte = 0, MiddleByte = 256, EndByte = 768, IconByte = 1280;
constexpr int IconRows = 5;   // the last line of six (Sort) has none
constexpr unsigned IconBytes = 512, EdgeByte = IconByte + IconRows * IconBytes;
constexpr unsigned TileBytes = EdgeByte + 128;
constexpr unsigned MaxSprites = 24;
struct Sprite { uint16_t a0 = 0x0200, a1 = 0, a2 = 0; };
struct IconBox { int left = 0, top = 0, right = 0, bottom = 0; };
// Copy complete packed pixel pairs from the theme's linear 4bpp image to
// OBJ tiles. The art is unchanged; no per-pixel decoding/re-encoding needed.
inline bool copyLinearIcon(const uint8_t *source, int width, int height, int tile, uint8_t *out) {
    if (!source || width < 32 || (width & 1) || height <= 0 || tile < 0) return false;
    const int columns = width / 32;
    const int left = (tile % columns) * 16, top = (tile / columns) * 32;
    for (int y=0; y<32; ++y) for (int x=0; x<4; ++x) {
        auto *dst = out + ((y/8)*4+x)*32 + (y&7)*4;
        if (top+y < height) std::memcpy(dst, source+(top+y)*(width/2)+left+x*4, 4);
        else std::memset(dst, 0, 4);
    }
    return true;
}
inline IconBox iconBounds(const uint8_t *tiles) {
    IconBox box{32,32,0,0};
    for (unsigned n=0; n<IconBytes; ++n) {
        const unsigned pair=tiles[n]; if (!pair) continue;
        const int x=int((n/32)%4)*8+int(n%4)*2, y=int(n/128)*8+int((n%32)/4);
        const int left=x+((pair&15)?0:1), right=x+((pair>>4)?2:1);
        box.left=std::min(box.left,left);box.right=std::max(box.right,right);
        box.top=std::min(box.top,y);box.bottom=std::max(box.bottom,y+1);
    }
    return box;
}
inline void pixel4(uint8_t *tiles, int width, int x, int y, uint8_t value) {
    const unsigned tile = (y / 8) * (width / 8) + x / 8;
    const unsigned at = tile * 32 + (y & 7) * 4 + (x & 7) / 2;
    const unsigned shift = (x & 1) * 4;
    tiles[at] = uint8_t((tiles[at] & ~(15 << shift)) | (value & 15) << shift);
}
inline void highlightTiles(Style style, int height, uint8_t *out) {
    for (unsigned i = 0; i < IconByte; ++i) out[i] = 0;
    for (int y = 0; y < PieceH; ++y) {
        for (int x = 0; x < CapW; ++x) pixel4(out + CapByte, CapW, x, y, pieceIndex(style, true, x, y, height));
        for (int x = 0; x < MidW; ++x) {
            pixel4(out + MiddleByte, MidW, x, y, pieceIndex(style, false, x, y, height));
            pixel4(out + EndByte, MidW, x, y, x < 24 ? pieceIndex(style, false, x, y, height) : 0);
        }
    }
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 32; ++x)
        pixel4(out + EdgeByte, 32, x, y, y == 0 ? PalKey : y == 1 ? PalGloss : PalClear);
}
inline int sprites(const Sheet &sheet, int presentedY, bool shown, bool rtl,
                   const IconBox *icons, Sprite *out, unsigned baseUnit, unsigned palette) {
    for (unsigned i = 0; i < MaxSprites; ++i) out[i] = Sprite{};
    int count = 0;
    auto add = [&](int x, int y, int width, int height, unsigned byte, unsigned pal, bool flip = false) {
        if (x <= -width || x >= 256 || y <= -height || y >= 192 || count >= int(MaxSprites)) return;
        const unsigned shape = width == height ? 0 : width > height ? 1 : 2;
        const unsigned size = height == 8 ? 1 : 2;
        out[count++] = {uint16_t((y & 255) | shape << 14), uint16_t((x & 511) | size << 14 | (flip ? 1 << 12 : 0)),
                        uint16_t((baseUnit + byte / 128) | (1 << 10) | (pal << 12))};
    };
    if (!shown) {
        // A sheet cannot be visible through the GL pipeline at +1. Its
        // leading edge answers on OBJ while that first panel frame travels.
        if (sheet.phase == Phase::Entering)
            for (int i = 0; i < 7; ++i)
                add(16 + 32 * i, sheet.from < 0 ? 0 : 190, 32, 8, EdgeByte, palette);
        return count;
    }
    // Lower OAM indices win within the same priority: intact icon art sits
    // in front of the moving ring, including while it crosses another row.
    if (sheet.L.icons && icons) for (int i = 0; i < sheet.rows && i < IconRows; ++i) {
        const auto &box = icons[i];
        if (box.right <= box.left || box.bottom <= box.top) continue;
        const int axisX2 = rtl ? 510 - sheet.L.iconCentre2 : sheet.L.iconCentre2;
        // Round only placement, once. Never change pixels inside an icon.
        const int x = (axisX2 - (box.left + box.right - 1)) / 2;
        const int top = presentedY + sheet.L.axis[i] - (box.top + box.bottom - 1) / 2 + sheet.iconLift(i);
        add(x, top, 32, 32, IconByte + i * IconBytes, palette + 1 + i);
    }
    // Whole-pixel travel; text remains on BG2 in front of the band at OBJ
    // priority 1. The row's y is independent from the GL panel's pipeline.
    const int reply = sheet.phase == Phase::Leaving ? 2 * sheet.from : sheet.press >= 2 ? 1 : 0;
    const int y = presentedY + sheet.highlightAxis() - sheet.L.up + reply;
    add(BandLeft, y, 16, 32, CapByte, palette);
    add(BandRight - 15, y, 16, 32, CapByte, palette, true);
    for (int i = 0; i < 5; ++i) add(BandLeft + 16 + 32 * i, y, 32, 32, MiddleByte, palette);
    add(BandLeft + 176, y, 32, 32, EndByte, palette);
    return count;
}
}

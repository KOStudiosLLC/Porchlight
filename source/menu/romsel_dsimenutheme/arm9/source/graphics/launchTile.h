#pragma once
// THE TILE OF THE GAME THAT STARTS, ON ITS WAY OUT OF THE ROW: three sprites of the first engine (the menu's sheet has their
// place, and cannot be open now), turned by the engine itself; its way is launchCardMotion.h's Fly. The menu and Home show the
// same: launchCard.cpp and homeGuest/homeTile.cpp each include this once.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "launchCardMotion.h"
#include "draw2d.h"
#include "../navSpriteBudget.h"
extern u16 *colorTable;
namespace LaunchTile {
using namespace LaunchCardMotion;
constexpr int Lines = 192, Between = 44;               // Between: dots of the gap between the screens
constexpr int LowAt = NAV_SPRITE_MAIN_SELECT_BYTE, LowOam = NAV_SPRITE_MAIN_SELECT_OAM, LowColours = NAV_SPRITE_MAIN_SELECT_PALETTE, LowTurn = 21;
static_assert(LowTurn * 4 >= LowOam && LowTurn * 4 + 8 <= LowOam + NAV_SPRITE_MAIN_SELECT_OAMS && NAV_SPRITE_MAIN_SELECT_BYTES >= 2048 + 512 + 1024);
constexpr u16 WallColour = RGB15(5, 5, 6);
inline u16 shown(u16 c) { return colorTable ? colorTable[c & 0x7FFF] | BIT(15) : c; }   // the menu's colour table; what is taken from the menu's picture has been through it
namespace {
struct { s16 x, y; int flip; glImage image; } piece[3];   // the tile, its icon, its frame, as the row drew them last
int iconAt[2];                                         // the icon's middle from the tile's
int tileAt[2];                                         // the tile's from where the movement has it
void tiled(vu16 *to, const u8 *dots, int wide, int high) {
    for (int y = 0; y < high; ++y) for (int x = 0; x < wide; x += 4, dots += 4)
        to[((y >> 3) * (wide >> 3) + (x >> 3)) * 16 + (y & 7) * 2 + (x >> 2 & 1)] = dots[0] | dots[1] << 4 | dots[2] << 8 | dots[3] << 12;
}
constexpr int TileRoom = 2 * 64 * 64;
bool tileMake(u8 *box, bool dark) {                    // box: TileRoom bytes to work in
    u8 *const cut = box + 64 * 64;
    u16 colours[16];
    vu16 *const low = reinterpret_cast<vu16 *>(reinterpret_cast<u8 *>(SPRITE_GFX) + LowAt);
    if (piece[0].image.width != 64 || piece[0].image.height != 64 || !d2PieceDots(&piece[0].image, 0, box, colours)) return false;
    int x0 = 64, x1 = -1, y0 = 64, y1 = -1;
    for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) if (box[y * 64 + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    const bool bare = x1 - x0 < 24 || y1 - y0 < 24;                                   // the theme has no tile: the card's own dark back
    if (bare) {
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) {
            const int dx = std::max(0, std::abs(2 * x - 63) - 40), dy = std::max(0, std::abs(2 * y - 63) - 42);
            cut[y * 64 + x] = dx * dx + dy * dy < 70 ? 1 : 0;
        }
        colours[1] = shown(WallColour + RGB15(2, 2, 2));
        tileAt[0] = piece[1].x + 16; tileAt[1] = piece[1].y + 16;
    } else {
        const int mx = (x0 + x1 + 1) / 2, my = (y0 + y1 + 1) / 2;
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) {
            const int i = x - 32 + mx, j = y - 32 + my;
            cut[y * 64 + x] = i >= 0 && i < 64 && j >= 0 && j < 64 ? box[j * 64 + i] : 0;
        }
        tileAt[0] = piece[0].x + mx; tileAt[1] = piece[0].y + my;
    }
    tiled(low, cut, 64, 64);
    for (int i = 0; i < 16; ++i) SPRITE_PALETTE[LowColours * 16 + i] = colours[i];
    const bool icon = piece[1].image.width == 32 && piece[1].image.height == 32 && d2PieceDots(&piece[1].image, piece[1].flip, box, colours);
    if (!icon) memset(box, 0, 32 * 32);
    tiled(low + 1024, box, 32, 32);
    for (int i = 0; icon && i < 16; ++i) SPRITE_PALETTE[(LowColours + 1) * 16 + i] = colours[i];
    iconAt[0] = piece[1].x + 16 - tileAt[0]; iconAt[1] = piece[1].y + 16 - tileAt[1];
    tileAt[0] -= 128; tileAt[1] -= Fly[0].y / 16 - Lines - Between;                   // from where the movement begins
    memset(box, 1, 32 * 64);
    tiled(low + 1024 + 256, box, 32, 64);
    const u16 wall = shown(dark ? WallColour + RGB15(5, 5, 5) : WallColour);
    SPRITE_PALETTE[(LowColours + 2) * 16 + 1] = wall;
    return true;
}
void turned(vu16 *oam, int group, int a, int b, int c, int d) { vu16 *const m = oam + group * 16; m[3] = a; m[7] = b; m[11] = c; m[15] = d; }
// A sprite of `w` x `h` dots about its middle, with room to be twice as large.
void middle(vu16 *o, int group, int x, int y, int w, int h, u16 shape, u16 size, u16 a2) {
    y -= h;
    // Its room is 128 lines of the 256 there are: what is above the screen would come in again below, and the other way round.
    // It goes, or comes, with the last 20 lines of the picture in it.
    if (y >= Lines || y + 2 * h <= 0 || (h == 64 && (y < -84 || y > 148))) { o[0] = ATTR0_DISABLED; return; }
    o[1] = ((x - w) & 0x1FF) | group << 9 | size; o[2] = a2; o[0] = (y & 0xFF) | ATTR0_ROTSCALE_DOUBLE | ATTR0_COLOR_16 | shape;
}
// Its side looks out from behind the edge that comes round.
void wallAt(vu16 *oam, int entry, int group, const Turn &f, int y, u16 a2) {
    const int thick = std::abs(f.wall);
    if (thick < 4) { oam[entry * 4] = ATTR0_DISABLED; return; }
    const int pa = 32 * 256 * 8 / (thick + 16), pd = 64 * 256 * 8 / (f.zoom - 16), way = f.wall < 0 ? -pa : pa, edge = 121 * f.zoom / 2048 * std::abs(f.turn) >> 10;
    turned(oam, group, way, way * f.lean >> 10, -(pd * f.lean >> 10), pd);
    middle(oam + entry * 4, group, 128 + f.x / 16 + (f.wall > 0 ? edge : -edge), y, 32, 64, ATTR0_TALL, ATTR1_SIZE_64, a2);
}
void lowOff() { for (int i = 0; i < 3; ++i) OAM[(LowOam + i) * 4] = ATTR0_DISABLED; }
void lowAt(int at) {
    const Turn &f = Fly[at - FlyFrom];
    const int still = FlyLow - at, all = FlyLow - FlyFrom;                             // a tile that lies elsewhere in this theme comes into the way
    const int y = (f.y + 8 >> 4) - Lines - Between + tileAt[1] * still / all, x = 128 - f.wall / 16 + tileAt[0] * still / all;
    if (f.turn < 0) {
        const int base = 256 * 410 / f.zoom, wide = std::max(12, std::abs(int(f.turn)));
        turned(OAM, LowTurn, base * 1024 / wide, base * f.lean / wide, -(base * f.lean >> 10), base);
        const int k = f.zoom * wide / 410, ix = iconAt[0] * k - (iconAt[1] * f.zoom / 410 * f.lean), iy = (iconAt[0] * k >> 10) * f.lean + iconAt[1] * f.zoom * 1024 / 410;
        middle(OAM + (LowOam + 1) * 4, LowTurn, x, y, 64, 64, ATTR0_SQUARE, ATTR1_SIZE_64, LowAt / 128 | ATTR2_PRIORITY(0) | ATTR2_PALETTE(LowColours));
        middle(OAM + LowOam * 4, LowTurn, x + (ix + 512 >> 10), y + (iy + 512 >> 10), 32, 32, ATTR0_SQUARE, ATTR1_SIZE_32, (LowAt + 2048) / 128 | ATTR2_PRIORITY(0) | ATTR2_PALETTE(LowColours + 1));
    } else OAM[LowOam * 4] = OAM[(LowOam + 1) * 4] = ATTR0_DISABLED;
    wallAt(OAM, LowOam + 2, LowTurn + 1, f, y, (LowAt + 2048 + 512) / 128 | ATTR2_PRIORITY(0) | ATTR2_PALETTE(LowColours + 2));
}
}
}

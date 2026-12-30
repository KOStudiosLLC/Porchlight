// THE WAY BACK INTO THE HELD GAME OUT OF HOME: the camera drives into the card that stands above, the wallpaper grows with it, and the page below falls. The same way
// as out of quick swap (quickSwapZoom.h). It cut the wallpaper off at once and drew the bare picture larger. With another game's card up there the held one's own comes
// out of the hinge, framed, and grows over everything.
// Nothing has been given up while it lasts: a second tap on POWER turns it round, and quick swap opens with this same picture large above.
#include <nds.h>
#if defined(HOME_GUEST_HW) && QUICK_SWAP
#include "homeGuestRuntime.h"
#include "graphics/memoryFirst.h"
#include "graphics/topSprites.h"
#include "homeWayBack.h"
#include <algorithm>
#include <memory>
#include <new>

extern "C" volatile u32 __hg_vblank_count;
void topMarksGone();

namespace {
#include "cameraInto.h"
struct Box { int a, b, top, bottom; };
struct Way { ZoomMap map; alignas(4) u16 line[256], page[256]; alignas(4) u8 around[256], aroundRow[192]; Box was = {256, 0, 192, 0}; };      // was: where the framed picture stood a refresh ago
constexpr int CardX = 64, CardY = 40, CardW = 128, CardH = 96;           // the card at rest (homeCard.h)
constexpr int BelowX = 80, BelowW = 96, BelowY = 200, BelowH = 72;      // the card under the hinge
constexpr int Rim = 4, Foot = 18;                                      // the white around its picture, and below it; it thins out on the way

void inFrame(Way &w, const Box &is, int y) {           // the white of a row, without the picture in it
    const ZoomMap &m = w.map;
    if (y < m.top || y >= m.bottom) std::fill(w.line + is.a, w.line + is.b, 0xFFFF);
    else { std::fill(w.line + is.a, w.line + std::max(is.a, m.left), 0xFFFF); std::fill(w.line + std::min(is.b, m.right), w.line + is.b, 0xFFFF); }
}
// One refresh: rows ahead of the beam, or behind it where the blank was over too soon.
// Never behind it a second time: with Home's own work in the blank after it, the beam was at the top again, the rest waited for it once more, and a refresh showed the card at two places.
u32 begun;
void waits(bool ahead, int y) { while (!ahead && __hg_vblank_count == begun && (REG_VCOUNT >= 192 || int(REG_VCOUNT) <= y)) {} }
bool isAhead() { begun = __hg_vblank_count; const int line = REG_VCOUNT; return line >= 192 && line < 258; }
// The framed picture in its place, x .. and y0 .., over a wallpaper that stands still. Only what it covers, or has just uncovered, is drawn: with the whole of it every time the beam cut through.
void framed(Way &w, const Box &is) {
    const ZoomMap &m = w.map; const Box was = w.was; w.was = is;
    const int from = std::min(is.a, was.a) & ~1, to = (std::max(is.b, was.b) + 1) & ~1, inFrom = (is.a + 1) & ~1, inTo = is.b & ~1; const bool ahead = isAhead();
    for (int y = std::min(is.top, was.top), end = std::max(is.bottom, was.bottom); y < end; ++y) {
        waits(ahead, y); const MemoryFirst first;
        if (y < is.top || y >= is.bottom) topHeldRow(w.line, y, from, to);
        else { topHeldRow(w.line, y, from, inFrom); topHeldRow(w.line, y, inTo, to); inFrame(w, is, y); if (y >= m.top && y < m.bottom) zoomPicture(w.line, hgKeepRows + m.row[y] * 256, m); }
        topShownRow(y, w.line, from, to);
    }
}
// THE PLACES ON THE WAY: the picture's middle and size, the white around it and below, of 256. onCard: it lies on Home's card; else it comes out of the hinge, and its white thins out.
void placeAt(bool onCard, int step, int *p) {
    const int f = zoomWay(step), left = 4096 - f, w = onCard ? CardW : BelowW, h = onCard ? CardH : BelowH; const auto part = [](int of) { return of >> 4; };      // (4096ths to 256ths)
    p[2] = part(w * 4096 + (256 - w) * f); p[3] = part(h * 4096 + (192 - h) * f);
    p[0] = part((onCard ? CardX : BelowX) * left) + p[2] / 2; p[1] = part((onCard ? CardY : BelowY) * left) + p[3] / 2;
    p[4] = onCard ? Rim * p[2] / w : part(Rim * left); p[5] = onCard ? Foot * p[2] / w : part(Foot * left);
}
Box boxAt(Way &w, const int *p) {
    const int width = (p[2] + 128) >> 8, high = (p[3] + 128) >> 8, x = (p[0] - p[2] / 2 + 128) >> 8, y = (p[1] - p[3] / 2 + 128) >> 8, rim = (p[4] + 255) >> 8, foot = (p[5] + 255) >> 8;
    cameraMaps(w.map, 0, x, width, y, high);
    return {std::max(0, x - rim), std::min(256, x + width + rim), std::max(0, y - rim), std::min(192, y + high + foot)};
}
void rises(Way &w, int f) {
    cameraMaps(w.map, f, BelowX, BelowW, BelowY, BelowH);
    const int left = f - 4096, x = -BelowX * left >> 12, width = BelowW + ((256 - BelowW) * f >> 12), y0 = -BelowY * left >> 12, high = BelowH + ((192 - BelowH) * f >> 12), rim = (-Rim * left + 4095) >> 12, foot = (-Foot * left + 4095) >> 12;
    framed(w, {std::max(0, x - rim), std::min(256, x + width + rim), std::max(0, y0 - rim), std::min(192, y0 + high + foot)});
}
void drives(Way &w, int f) {
    ZoomMap &m = w.map;
    cameraMaps(m, f, CardX, CardW, CardY, CardH); const bool ahead = isAhead();
    for (int y = 0, has = -1; y < 192; ++y) {
        waits(ahead, y); const bool in = y >= m.top && y < m.bottom; const int of = m.aroundRow[y];
        const MemoryFirst first;
        if (of != has && !(in && !m.left && m.right == 256)) { topHeldRow(w.page, of); has = of; }
        zoomRow(w.line, hgKeepRows + m.row[y] * 256, w.page, m, in);
        topShownRow(y, w.line);
    }
}
// THE SECOND TAP: the picture does not go back first, to come again. From wherever it is, and as fast as it is, it takes its large place in quick swap, framed, and the choice opens
// around it (quickSwapCard.h, risen). The camera leaves Home's wallpaper meanwhile: f, of 4096, where it still is; behind the picture lies the small one of Home's card, always covered.
void leaves(Way &w, const int *p, int f) {
    if (f) { cameraMaps(w.map, f, CardX, CardW, CardY, CardH); std::copy_n(w.map.around, 256, w.around); std::copy_n(w.map.aroundRow, 192, w.aroundRow); }
    const Box is = boxAt(w, p); ZoomMap &m = w.map; w.was = is;
    if (f) { std::copy_n(w.around, 256, m.around); std::copy_n(w.aroundRow, 192, m.aroundRow); }
    // Of the rows it goes through only what is seen beside the picture is read. With all of it a refresh was not enough: the beam was past the lower third before that was drawn.
    const int l0 = m.around[0] & ~1, l1 = is.a ? (m.around[is.a - 1] + 2) & ~1 : l0, r0 = is.b < 256 ? m.around[is.b] & ~1 : 256, r1 = is.b < 256 ? (m.around[255] + 2) & ~1 : 256;
    const bool ahead = isAhead();
    for (int y = 0, has = -1; y < 192; ++y) {
        waits(ahead, y); const bool beside = y >= is.top && y < is.bottom; const int of = m.aroundRow[y] | (beside ? 256 : 0); const MemoryFirst first;
        if (of != has) { if (beside) { topHeldRow(w.page, of & 255, l0, l1); topHeldRow(w.page, of & 255, r0, r1); } else topHeldRow(w.page, of); has = of; }
        zoomRow(w.line, hgKeepRows + m.row[y] * 256, w.page, m, y >= m.top && y < m.bottom);
        if (beside) inFrame(w, is, y);
        topShownRow(y, w.line);
    }
}
// THE PAGE BELOW falls with the camera. After a tap it stands for the first half of the way, and falls in the second: another tap may follow, and quick swap opens out of the row as it
// stands. (It fell at once, came up again at the second tap, and only then did the choice open.)
int below(bool tap, int step) { return 4096 - zoomWay(tap ? std::max(0, 2 * step - Zooms) : step); }
void takesPlace(Way &w, bool onCard, int step, u32 &seen) {
    int p[6], before[6], v[6]; placeAt(onCard, step, p); placeAt(onCard, std::max(0, step - 1), before); for (int i = 0; i < 6; ++i) v[i] = p[i] - before[i];
    for (bool rests = false, whole = onCard; !rests || step;) {
        step = std::max(0, step - 2); rests = true;
        for (int i = 0; i < 6; ++i) {
            const int d = WayBackLarge[i] * 256 - p[i]; v[i] += (d * 69 - v[i] * 205) / 256; p[i] += v[i];
            if (abs(d - v[i]) < 128 && abs(v[i]) < 128) p[i] = WayBackLarge[i] * 256, v[i] = 0; else rests = false;
        }
        hgHwStrokeLowerAt(below(true, step));
        if (__hg_vblank_count == seen) swiWaitForVBlank();
        seen = __hg_vblank_count;
        if (whole) leaves(w, p, zoomWay(step)); else framed(w, boxAt(w, p));
        whole = onCard && step;                         // (once more after the camera has left: the wallpaper as it is)
    }
}
}
bool homeWayStands;
void homeWayOver() { if (homeWayStands) { homeWayStands = false; topSpritesRelease(16); } }

WayBack homeWayBack(bool onCard, bool tap, const volatile bool &turns) {
    const std::unique_ptr<Way> w(new (std::nothrow) Way);
    if (!w) return WayBack::Short;
    topSpritesHold();                                   // Home's own picture lies in the held copy from here on, and is drawn there
    u32 seen = __hg_vblank_count;
    for (int step = 0;;) {
        if (turns) { takesPlace(*w, onCard, step, seen); homeWayStands = true; return WayBack::Turned; }
        ++step;
        hgHwStrokeLowerAt(below(tap, step));            // with the picture above, in the same blank
        if (__hg_vblank_count == seen) swiWaitForVBlank();
        seen = __hg_vblank_count;
        if (step == Zooms) { topSpritesPhoto(hgKeepRows); return WayBack::Whole; }      // the picture itself, dot for dot
        if (step == 1) topMarksGone();
        if (onCard) drives(*w, zoomWay(step)); else rises(*w, zoomWay(step));
    }
}
#endif

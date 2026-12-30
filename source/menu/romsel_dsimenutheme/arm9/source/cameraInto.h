// THE CAMERA'S ARITHMETIC. It drives into a card on the upper screen: the game's whole picture, less and less shrunk, and the page around the card grown by as much.
// Out of quick swap (quickSwapZoom.h) and out of Home (homeGuest/homeWayBack.cpp). To be included inside a namespace: it brings no headers.
#pragma once
#ifdef ARM9
#define CAMERA_ARM __attribute__((target("arm"), optimize("O2", "no-optimize-sibling-calls")))
#else
#define CAMERA_ARM
#endif
constexpr int Zooms = 14;
struct ZoomMap { alignas(4) u8 pick[512], around[256], row[192], aroundRow[192]; int left, right, top, bottom; };      // for each column and row on the screen: the two dots of the picture that make it, and the page's dot around it
int zoomWay(int step) { static constexpr u16 Way[Zooms + 1] = {0, 60, 227, 484, 812, 1194, 1612, 2048, 2484, 2902, 3284, 3612, 3869, 4036, 4096}; return Way[step]; }      // of 4096: from rest to rest
// f of 4096: 0 the card as it stands (its picture cardW x cardH dots at cardX, cardY), 4096 the picture on the whole screen.
CAMERA_ARM void cameraMaps(ZoomMap &m, int f, int cardX, int cardW, int cardY, int cardH) {
    // of: the picture's dots across; is: the card's; at: where that begins; till: the screen's
    const auto axis = [f](int of, int is, int at, int till, int &a, int &b, auto dot) {
        const s32 size = is * 256 + ((till - is) * 256 * f >> 12), from = at * 256 * (4096 - f) >> 12;
        const s32 step = s32((u32(of) << 23) / (u32(size) >> 1)), near_ = s32((u32(is) << 23) / (u32(size) >> 1));      // (256 << 24 is one too many)
        s32 p = s32(s64(128 - from) * step >> 8), q = (at << 16) + s32(s64(128 - from) * near_ >> 8);
        a = till; b = 0;
        for (int i = 0; i < till; ++i, p += step, q += near_) {
            const bool in = p >= 0 && p < of << 16; if (in) { a = std::min(a, i); b = i + 1; }
            const s32 quarter = step >> 2; dot(i, in ? std::max<s32>(0, p - quarter) >> 16 : 0, in ? std::min<s32>((of << 16) - 1, p + quarter) >> 16 : 0, std::max(0, std::min<int>(till - 1, q >> 16)));
        }
    };
    axis(256, cardW, cardX, 256, m.left, m.right, [&m](int i, int one, int two, int page) { u8 *const k = m.pick + (i & ~1) * 2 + (i & 1); k[0] = u8(one); k[2] = u8(two); m.around[i] = u8(page); });
    axis(192, cardH, cardY, 192, m.top, m.bottom, [&m](int i, int one, int two, int page) { m.row[i] = u8((one + two) >> 1); m.aroundRow[i] = u8(page); });
}
// One row. A loop over single dots took longer than a refresh for the whole screen, and the beam cut through the picture: so two dots go with every step, their places come four in a word,
// and the mean of two times two dots is made in one go.
typedef u32 __attribute__((may_alias)) Two;
#define ZOOM_IN CAMERA_ARM inline __attribute__((always_inline)) u32
ZOOM_IN dotAt(const u16 *row, u32 twice) { return *reinterpret_cast<const u16 *>(reinterpret_cast<const u8 *>(row) + twice); }
ZOOM_IN twoOf(const u16 *whole, u32 at, u32 byte, u32 half) {
    const u32 p = dotAt(whole, at << 1 & byte) | dotAt(whole, at >> 7 & byte) << 16, q = dotAt(whole, at >> 15 & byte) | dotAt(whole, at >> 23 & byte) << 16;
    return (p & q) + (((p ^ q) & half) >> 1);
}
#undef ZOOM_IN
CAMERA_ARM inline __attribute__((always_inline)) void zoomPicture(u16 *line, const u16 *whole, const ZoomMap &m) {      // the game's own part of it
    const int a = m.left, b = m.right;
    const auto one = [&](int x) { const u8 *const k = m.pick + (x & ~1) * 2 + (x & 1); const u32 p = whole[k[0]], q = whole[k[2]]; line[x] = u16(((p & 0x7BDE) + (q & 0x7BDE)) >> 1 | (p & q & 0x8421)); };
    if (a & 1) one(a);
    if (b & 1) one(b - 1);
    const Two *k = reinterpret_cast<const Two *>(m.pick) + ((a + 1) >> 1); Two *o = reinterpret_cast<Two *>(line) + ((a + 1) >> 1); const Two *const end = reinterpret_cast<const Two *>(line) + (b >> 1);
    constexpr u32 Byte = 0x1FE, Half = 0x7BDE7BDE;
    for (; end - o >= 4; o += 4, k += 4) { o[0] = twoOf(whole, k[0], Byte, Half); o[1] = twoOf(whole, k[1], Byte, Half); o[2] = twoOf(whole, k[2], Byte, Half); o[3] = twoOf(whole, k[3], Byte, Half); }
    while (o < end) *o++ = twoOf(whole, *k++, Byte, Half);
}
CAMERA_ARM void zoomRow(u16 *line, const u16 *whole, const u16 *page, const ZoomMap &m, bool in) {
    const auto around = [&](int from, int to) {
        const Two *k = reinterpret_cast<const Two *>(m.around + from); Two *o = reinterpret_cast<Two *>(line + from); const Two *const end = reinterpret_cast<const Two *>(line + to);
        while (o < end) { const u32 p = *k++; o[0] = dotAt(page, p << 1 & 0x1FE) | dotAt(page, p >> 7 & 0x1FE) << 16; o[1] = dotAt(page, p >> 15 & 0x1FE) | dotAt(page, p >> 23 & 0x1FE) << 16; o += 2; }
    };
    if (!in) { around(0, 256); return; }
    const int a = m.left, b = m.right; around(0, (a + 3) & ~3); around(b & ~3, 256);
    zoomPicture(line, whole, m);
}

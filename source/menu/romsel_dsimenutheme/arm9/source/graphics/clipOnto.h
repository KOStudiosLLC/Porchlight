#pragma once
// A CLIP THAT IS HELD GOES ONTO ITS BOX (Details): one motion of the whole picture, from the whole screen to where the front of the box lies, every refresh a
// step. The box is drawn under it meanwhile, where it will stand and with its own cover; then the clip goes over into that. The menu does it with a layer of the
// second engine (clipFade.cpp), Home with the processor, or after a Close with that layer: these are the numbers of all three.
#include <algorithm>
#include <cstdint>
namespace ClipOnto {
constexpr int Shrinks = 28, Melts = 11, Before = 12, Patience = 90;   // refreshes; Before: it is not to be seen through while it is still large; Patience: nobody said that the box is there
constexpr uint16_t Way[Shrinks + 1] = {0, 134, 448, 845, 1267, 1678, 2057, 2397, 2693, 2946, 3161, 3340, 3488, 3610, 3709, 3790, 3855, 3908, 3950, 3983, 4010, 4031, 4048, 4061, 4072, 4080, 4087, 4092, 4096};      // 1 - (1 + t)e^-t: off softly, and no end to be seen
constexpr int BoxX0 = 65, BoxX1 = 191, BoxY0 = 33, BoxY1 = 153;      // the front of a shut box in Details, as it comes to rest
// The part of the screen it has, how many of its dots (of 256 columns and 128 rows, 1/256) go to one of the screen's, and which one the screen's first dot would be.
struct At { int left, right, top, bottom, pa, pd, x, y; };
// So many refreshes after it set out: as much of the picture as fills the place it has by then, from the middle.
inline At at(int age) {
    const int p = Way[std::clamp(age, 0, Shrinks)], left = std::max(1, BoxX0 * p >> 12), right = 256 - ((256 - BoxX1) * p >> 12), top = BoxY0 * p >> 12, bottom = 192 - ((192 - BoxY1) * p >> 12);
    const int scale = std::max((right - left) * 16, (bottom - top) * 64 / 3), pa = 256 * 4096 / scale, pd = 170 * 4096 / scale;
    return {left, right, top, bottom, pa, pd, 128 * 256 - (left + right) * pa / 2, 64 * 256 - (top + bottom) * pd / 2};
}
inline unsigned melted(unsigned age) { return 32 - 32 * std::min<unsigned>(age, Melts) / Melts; }
// Its middle, `wide` of its columns, as the front of a box that has no cover: 128 x 128 dots of 15 bits. row(r): row r of its 128, two bytes a word.
template <class Row> inline void front(Row row, const uint16_t *colours, int wide, uint16_t *out) {
    for (int r = 0; r < 128; ++r) {
        const auto *const from = row(r);
        int x = ((256 - wide) / 2) * 128 + wide / 2;
        for (int i = 0; i < 128; ++i, x += wide) {
            const int at = x >> 7; const uint16_t p = from[at >> 1], q = at & 1 ? from[(at + 1) >> 1] : p, c = colours[at & 1 ? p >> 8 : p & 255], d = colours[at & 1 ? q & 255 : q >> 8];
            *out++ = 0x8000 | ((c & d) + (((c ^ d) & 0x7BDE) >> 1));
        }
    }
}
}

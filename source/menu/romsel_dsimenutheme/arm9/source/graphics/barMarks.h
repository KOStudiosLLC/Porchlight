#pragma once
// The page bar of one-screen mode has forty marks (a program, an empty place, a system setting), five dots apart and eight wide. Each used to be
// a sprite: with them the frame's corner and the word on the first tile found no place any more. Up to five of one kind are now one picture.
#include <cstdint>
#include <cstring>
namespace BarMarks {
constexpr int Places = 40, Most = 5, Apart = 5, Kinds = 3, Wide = 32, High = 128;   // the made picture: 32x8 for each kind and number, 16 colours

// marks: the theme's 8x32 picture. A later mark lies over the one before it, as when they were drawn one by one.
inline void make(uint8_t *out, const uint8_t *marks) {
    memset(out, 0, Wide * High / 2);
    for (int kind = 0; kind < Kinds; ++kind) for (int many = 1; many <= Most; ++many) for (int m = 0; m < many; ++m)
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
            const int dot = marks[((kind * 8 + y) * 8 + x) / 2] >> (x & 1) * 4 & 15, to = ((kind * Most + many - 1) * 8 + y) * Wide + m * Apart + x;
            if (dot) out[to / 2] = (out[to / 2] & (to & 1 ? 0x0F : 0xF0)) | dot << (to & 1) * 4;
        }
}

// kind(place) for every place, goes(place, kind, how many) for every sprite; most: 1 draws each mark by itself.
template <class Kind, class Goes> void draw(int most, Kind kind, Goes goes) {
    for (int i = 0, many; i < Places; i += many) {
        const int is = kind(i);
        for (many = 1; many < most && i + many < Places && kind(i + many) == is; ++many) {}
        goes(i, is, many);
    }
}
}

#pragma once
// Many a homemade icon was drawn for a white ground: a dark frame whose four corners are left white. On any other ground those few
// dots stick out, and the frame looks cut. Here they are found, to be left out: all four corners are white, each holds only a few
// dots of it, and what lies beside them is dark. A white ground that goes on into the picture is none of this.
#include <cstdint>
namespace IconCorners {
constexpr int Few = 15;   // dots of one corner at most: a round one five dots wide
// at(x, y): the dot's colour, bit 15 set, or 0: none there. out(x, y) for each dot of them. False: none of this, and nothing was called.
template <class At, class Out> inline bool each(const At &at, const Out &out) {
    const int white = at(0, 0); if (!(white & 0x8000) || (white & 31) < 29 || (white >> 5 & 31) < 29 || (white >> 10 & 31) < 29) return false;
    if (at(31, 0) != white || at(0, 31) != white || at(31, 31) != white) return false;
    uint8_t found[4][Few][2]; int count[4], beside = 0, dark = 0;
    for (int c = 0; c < 4; ++c) {
        int n = 1; found[c][0][0] = c & 1 ? 31 : 0; found[c][0][1] = c & 2 ? 31 : 0;
        for (int i = 0; i < n; ++i) for (int way = 0; way < 4; ++way) {
            const int x = found[c][i][0] + (way == 0) - (way == 1), y = found[c][i][1] + (way == 2) - (way == 3);
            if (unsigned(x) > 31 || unsigned(y) > 31) continue;
            if (const int v = at(x, y); v != white) { ++beside; dark += (v & 0x8000) && (v & 31) + 2 * (v >> 5 & 31) + (v >> 10 & 31) < 48; continue; }   // of 124
            bool known = false; for (int k = 0; k < n && !known; ++k) known = found[c][k][0] == x && found[c][k][1] == y;
            if (known) continue;
            if (n == Few) return false;
            found[c][n][0] = uint8_t(x); found[c][n++][1] = uint8_t(y);
        }
        count[c] = n;
    }
    if (dark * 2 < beside) return false;
    for (int c = 0; c < 4; ++c) for (int i = 0; i < count[c]; ++i) out(found[c][i][0], found[c][i][1]);
    return true;
}
inline bool clear(uint16_t *icon) {   // 32 x 32
    return each([icon](int x, int y) { return int(icon[y * 32 + x]); }, [icon](int x, int y) { icon[y * 32 + x] = 0; });
}
}

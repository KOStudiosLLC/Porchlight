#pragma once
// The moulded inside of a game case, read once a session from graphics/casetray.bin, and the game's own manual laid into
// its lid under the two clips.
#include "caseOpen.h"
namespace CaseInside {
constexpr int Face = 128 * 128, Strip = 16 * 128, ClipW = 32, ClipH = 20, ClipX = 2, ClipY[2] = {18, 93};
constexpr int ManualX = 12, ManualY = 7, ManualW = 104, ManualH = 114;
struct Art {   // as in the file
    uint16_t base[Face], lid[Face], spine[Strip], edge[Strip]; uint8_t under[ClipW * ClipH]; uint16_t clip[ClipW * ClipH];
};
static_assert(sizeof(Art) == 2 * 32768 + 2 * 4096 + 640 + 1280, "graphics/casetray.bin");
inline uint16_t shaded(uint16_t c, int k) { const uint32_t m = (((c | uint32_t(c) << 16) & 0x03E07C1F) * uint32_t(k) + 0x02004010u) >> 5 & 0x03E07C1F; return uint16_t(0x8000 | m | m >> 16); }
// `face`: the manual's front, 128 x 128. Rows [y0, y1) of ManualH, so that it can be laid in over a few pictures.
inline void layManual(Art &art, const uint16_t *face, int y0, int y1) {
    for (int y = y0; y < y1; ++y) {
        // each dot is the mean of what it covers, in 1/16 of a texel each way
        const int v0 = y * 128 * 16 / ManualH, v1 = (y + 1) * 128 * 16 / ManualH; uint16_t *const out = art.lid + (ManualY + y) * 128 + ManualX; uint32_t inverse[64] = {};   // of a dot's area, by its width: two of them a row
        for (int x = 0; x < ManualW; ++x) {
            const int u0 = x * 128 * 16 / ManualW, u1 = (x + 1) * 128 * 16 / ManualW; uint32_t r = 0, g = 0, b = 0, sum = 0;
            for (int v = v0 >> 4; v * 16 < v1; ++v) { const int h = std::min(v1, v * 16 + 16) - std::max(v0, v * 16);
                for (int u = u0 >> 4; u * 16 < u1; ++u) { const uint32_t w = uint32_t(h * (std::min(u1, u * 16 + 16) - std::max(u0, u * 16))); const uint16_t c = face[v * 128 + u]; r += (c & 31) * w; g += (c >> 5 & 31) * w; b += (c >> 10 & 31) * w; sum += w; } }
            // paper in a case is a little darker than the light; its folded back is at the right, its pages at the foot
            int k = 248; if (x == ManualW - 2) k = 205; else if (x == ManualW - 1) k = 159; else if (!x) k = 256;
            if (y == ManualH - 1) k = k * 184 >> 8; else if (!y) k = std::min(256, k * 261 >> 8);
            uint32_t &per = inverse[u1 - u0]; if (!per) per = uint32_t((uint64_t(1) << 32) / sum) + 1;
            auto one = [&](uint32_t c) { return std::min<int>(31, int((uint32_t(uint64_t(c * uint32_t(k) * 2) * per >> 32) + 256) >> 9)); };
            out[x] = CaseBody::rgb(one(r), one(g), one(b));
        }
        const int row = ManualY + y;
        for (int c = 0; c < 2; ++c) if (row >= ClipY[c] && row < ClipY[c] + ClipH) {
            const uint8_t *k = art.under + (row - ClipY[c]) * ClipW; const uint16_t *over = art.clip + (row - ClipY[c]) * ClipW; uint16_t *d = art.lid + row * 128 + ClipX;
            for (int x = ManualX - ClipX; x < ClipW; ++x) d[x] = uint16_t(shaded(d[x], k[x]) + (over[x] & 0x7FFF));   // under * k + clip: never past 31, both were cut from one picture
        }
    }
}
inline void smallCard(uint16_t (&out)[32 * 32], const uint16_t *label) {   // the card's face, 128 x 128, at the size it has in its bed
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) { int r = 8, g = 8, b = 8; for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { const uint16_t c = label[(y * 4 + j) * 128 + x * 4 + i]; r += c & 31; g += c >> 5 & 31; b += c >> 10 & 31; } out[y * 32 + x] = CaseBody::rgb(r >> 4, g >> 4, b >> 4); }
}
}

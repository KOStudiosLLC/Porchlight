#pragma once
#include "manualTiles.h"
#include "manualLeaf.h"
#include <algorithm>

// NAV_MANUAL_WHOLE_PAGE: integrate each display pixel's footprint in the
// prefiltered mip. Nearest sampling at e.g. 3/4 of a mip skipped every fourth
// row/column. Area weights retain that ink; an aligned native pixel is exact.
namespace ManualPageRaster {
struct Bounds { int left, right, top, bottom; };
inline Bounds bounds(const GameCover::View &v) {
    const auto floor16 = [](int n) { return n >= 0 ? n / 65536 : -((-n + 65535) / 65536); };
    const int left = v.rasterLeft(), top = v.rasterTop();
    // Area sampling includes partially covered edge pixels. The sheet-turn
    // rectangle must enclose those too, rather than round each edge inward.
    return {std::clamp(floor16(-left * v.scale), 0, 256),
            std::clamp(-floor16(-(v.width * 256 - left) * v.scale), 0, 256),
            std::clamp(floor16(-top * v.scale), 0, 192),
            std::clamp(-floor16(-(v.height * 256 - top) * v.scale), 0, 192)};
}
// Where paint() really lays the page, in 256ths of a dot: it begins and ends between two dots nearly always.
inline Bounds exact(const GameCover::View &v) {
    const int left = v.rasterLeft(), top = v.rasterTop();
    return {-left * v.scale / 256, (v.width * 256 - left) * v.scale / 256, -top * v.scale / 256, (v.height * 256 - top) * v.scale / 256};
}
struct Axis {
    int first = 0, count = 0;
    int weight[3]{};
};
inline Axis footprint(int a, int b, int source, int mip) {
    Axis out;
    a = std::clamp(a, 0, source * 256);
    b = std::clamp(b, 0, source * 256);
    // Rounded-up mip dimensions are not always source / 2^level. Map the
    // complete source rectangle to the complete mip, including its last edge.
    a = a * mip / source; b = b * mip / source;
    if (b <= a) return out;
    out.first = a / 256;
    out.count = (b - 1) / 256 - out.first + 1;
    int previous = 0;
    for (int i = 0; i < out.count; ++i) {
        const int end = std::min(b, (out.first + i + 1) * 256);
        const int cumulative = (end - a) * 256 / (b - a);
        out.weight[i] = cumulative - previous;
        previous = cumulative;
    }
    return out;
}
// Match gameCover.cpp's ARM raster: Thumb's small register set spills the
// weighted inner loop. This is cold reader code, not resident browse code.
#if defined(__arm__)
__attribute__((target("arm")))
#endif
inline void paint(const ManualTiles &tiles, const GameCover::View &v, uint16_t *out, const uint16_t *behind = nullptr, uint32_t light = 32) {   // behind: what the page lies before, light: how much of it is left (32: all)
    const int level = tiles.paintLevel();
    const int width = ManualTiles::dimension(tiles.width, level);
    const int height = ManualTiles::dimension(tiles.height, level);
    // Not on the stack: 5 KiB here left the main stack 428 bytes in the manual viewer (emulator, 16 Dec 2026),
    // and a main function 1.4 KiB deeper ran it over the interrupt table. Only the main loop paints.
    static Axis columns[256];
    const int left = v.rasterLeft(), top = v.rasterTop();
    for (int x = 0; x < 256; ++x)
        columns[x] = footprint(left + x * 65536 / v.scale,
                               left + (x + 1) * 65536 / v.scale, v.width, width);
    for (int y = 0; y < 192; ++y) {
        const Axis row = footprint(top + y * 65536 / v.scale,
                                   top + (y + 1) * 65536 / v.scale, v.height, height);
        const uint8_t *lines[3][16];
        for (int j = 0; j < row.count; ++j) for (int tile = 0; tile < (width + 63) / 64; ++tile)
            lines[j][tile] = tiles.row(level, row.first + j, tile);
        for (int x = 0; x < 256; ++x) {
            const Axis &col = columns[x];
            if (behind && (!row.count || !col.count)) { out[y * 256 + x] = light < 32 ? ManualLeaf::dim(behind[y * 256 + x], light) : behind[y * 256 + x]; continue; }
            unsigned r = 0, g = 0, b = 0;
            for (int j = 0; j < row.count; ++j) for (int i = 0; i < col.count; ++i) {
                const int sx = col.first + i;
                const uint8_t *line = lines[j][sx / 64];
                const unsigned p = line ? line[(sx % 64) * 2] | unsigned(line[(sx % 64) * 2 + 1]) << 8 : 0xffff;
                const unsigned w = col.weight[i] * row.weight[j];
                r += (p & 31) * w; g += ((p >> 5) & 31) * w; b += ((p >> 10) & 31) * w;
            }
            out[y * 256 + x] = !row.count || !col.count ? 0x8c63 :
                0x8000 | ((r + 32768) >> 16) | (((g + 32768) >> 16) << 5) | (((b + 32768) >> 16) << 10);
        }
    }
}
}

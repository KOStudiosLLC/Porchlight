// pageCompose.h - the lower screen as the main engine shows it, made by the processor from the same memory: 256 x 192 colours,
// row by row. Home keeps this picture of its first page, and the loader shows it at the next tap, long before Home itself can.
// Reads only: sprite memory, the two layers' tiles and maps, the base picture, and copies of the sprite table and of the
// colours, taken in one go (draw2d.cpp, d2PageBegin). C++ without the console's headers, so that the host test runs the same
// lines (tools/host-tests/page_compose_test.cpp).
#pragma once
#include <cstdint>
#include <cstring>

#if defined(__arm__) && !defined(PAGE_COMPOSE_HOST)
#define PAGE_ARM __attribute__((target("arm")))
#else
#define PAGE_ARM
#endif

namespace PageCompose {

// What stays as it is while the rows are made (the caller looks afterwards whether it did).
struct Source {
    const uint8_t *sprites;         // sprite memory from tile 0: block A, then block B
    const uint16_t *base;           // the base picture as plain rows of 256; then the table has no sprites for it. Null: it has
    const uint32_t *text;           // the text layer's tiles, 64 bytes each (256 colours); its map
    const uint16_t *textMap;
    const uint32_t *panel;          // the panel layer's tiles, 32 bytes each (16 colours); its map. Null: it is off
    const uint16_t *panelMap;
    int textDown, panelDown;        // how many lines each layer is scrolled
};
// Copies of one blank.
struct Colours {
    uint16_t layer[256];
    uint16_t sprite[256];           // 16 rows of 16
    uint16_t wide[16 * 256];        // the extended sprite colours
};
struct Piece {                      // a sprite that is seen, as it is painted
    int16_t x, y;
    uint8_t w, h, kind, flip, priority, row;
    uint32_t at;                    // its first byte in sprite memory
};
enum : uint8_t { Dots16, Dots256, Picture };
constexpr int MaxPieces = 128;
struct Pieces { int count; Piece list[MaxPieces]; };

// The sprite table -> what is painted, the hindmost first. False: a kind of sprite this does not paint (then there is no picture).
inline bool collect(const uint16_t *table, Pieces &out) {
    static const uint8_t Wide[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
    static const uint8_t High[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
    out.count = 0;
    for (int priority = 3; priority >= 0; --priority) for (int i = 127; i >= 0; --i) {
        const uint16_t a0 = table[i * 4], a1 = table[i * 4 + 1], a2 = table[i * 4 + 2];
        if ((a0 & 0x0300) == 0x0200) continue;                              // hidden
        if (((a2 >> 10) & 3) != priority) continue;
        const int shape = a0 >> 14, mode = (a0 >> 10) & 3;
        if (shape == 3) continue;
        Piece p;
        p.w = Wide[shape][a1 >> 14]; p.h = High[shape][a1 >> 14];
        const int twice = (a0 & 0x0300) == 0x0300 ? 2 : 1, wide = p.w * twice, high = p.h * twice;       // the place a zoomed one has
        p.x = a1 & 511; if (p.x >= 256) p.x -= 512;
        p.y = a0 & 255; if (p.y + high > 256) p.y -= 256;
        if (p.x + wide <= 0 || p.y + high <= 0 || p.y >= 192) continue;
        if ((a0 & 0x0100) || (a0 & 0x1000) || mode == 1 || mode == 2) return false;    // zoomed, mosaic, see-through, a window
        p.flip = (a1 >> 12) & 3; p.priority = priority; p.row = a2 >> 12;
        if (mode == 3) {
            if (p.row == 0) continue;                                       // a bitmap at blend 0 is not there
            if (p.row != 15 || priority != 3 || p.flip) return false;       // only the base picture, and only as it is
            p.kind = Picture; p.at = (a2 & 1023u) * 256;
        } else {
            p.kind = (a0 & 0x2000) ? Dots256 : Dots16; p.at = (a2 & 1023u) * 128;
        }
        out.list[out.count++] = p;
    }
    return true;
}

// One row of one sprite over what is there.
PAGE_ARM inline void spriteRow(const Source &s, const Colours &c, const Piece &p, int y, uint16_t *out) {
    int v = y - p.y;
    if (v < 0 || v >= p.h) return;
    if (p.kind == Picture) {
        const uint16_t *from = reinterpret_cast<const uint16_t *>(s.sprites + p.at) + v * p.w;
        for (int i = 0; i < p.w; ++i) {
            const uint16_t dot = from[i];
            const int x = p.x + i;
            if ((dot & 0x8000) && x >= 0 && x < 256) out[x] = dot;
        }
        return;
    }
    if (p.flip & 2) v = p.h - 1 - v;
    const int tiles = p.w >> 3, back = p.flip & 1;
    const bool wide = p.kind == Dots256;
    const uint16_t *const colour = wide ? c.wide + p.row * 256 : c.sprite + p.row * 16;
    const uint32_t *from = reinterpret_cast<const uint32_t *>(s.sprites + p.at + ((v >> 3) * tiles) * (wide ? 64 : 32) + (v & 7) * (wide ? 8 : 4));
    for (int t = 0; t < tiles; ++t, from += wide ? 16 : 8) {
        int x = p.x + (back ? p.w - 1 - t * 8 : t * 8);
        const int step = back ? -1 : 1;
        if (wide) for (int half = 0; half < 2; ++half) {
            uint32_t ink = from[half];
            for (int at = x + half * 4 * step; ink; ink >>= 8, at += step)
                if ((ink & 0xFF) && at >= 0 && at < 256) out[at] = colour[ink & 0xFF] | 0x8000;
        } else {
            uint32_t ink = from[0];
            for (; ink; ink >>= 4, x += step) if ((ink & 15) && x >= 0 && x < 256) out[x] = colour[ink & 15] | 0x8000;
        }
    }
}

// Row y of the screen: 256 colours, each with bit 15.
PAGE_ARM inline void row(const Source &s, const Colours &c, const Pieces &pieces, int y, uint16_t *out) {
    const uint16_t plain = c.layer[0] | 0x8000;
    const uint16_t *const base = s.base ? s.base + y * 256 : nullptr;
    for (int x = 0; x < 256; ++x) out[x] = base && (base[x] & 0x8000) ? base[x] : plain;
    int i = 0;
    for (int priority = 3; priority >= 0; --priority) {
        // A layer lies under the sprites of its own priority.
        if (priority == 1 && s.panel) {
            const int v = (y + s.panelDown) & 511;
            const uint16_t *const map = s.panelMap + (v >> 3) * 32;
            for (int t = 0; t < 32; ++t) {
                const uint16_t entry = map[t];
                uint32_t ink = s.panel[(entry & 1023) * 8 + (entry & 0x0800 ? 7 - (v & 7) : v & 7)];
                const uint16_t *const colour = c.layer + (entry >> 12) * 16;
                const int step = entry & 0x0400 ? -1 : 1;
                for (int x = t * 8 + (step < 0 ? 7 : 0); ink; ink >>= 4, x += step) if (ink & 15) out[x] = colour[ink & 15] | 0x8000;
            }
        }
        if (priority == 0) {
            const int v = (y + s.textDown) & 511;
            const uint16_t *const map = s.textMap + (v >> 3) * 32;
            for (int t = 0; t < 32; ++t) {
                const uint32_t *const tile = s.text + (map[t] & 1023) * 16 + (v & 7) * 2;
                for (int half = 0; half < 2; ++half) {
                    uint32_t ink = tile[half];
                    for (uint16_t *at = out + t * 8 + half * 4; ink; ink >>= 8, ++at) if (ink & 0xFF) *at = c.layer[ink & 0xFF] | 0x8000;
                }
            }
        }
        for (; i < pieces.count && pieces.list[i].priority == priority; ++i) spriteRow(s, c, pieces.list[i], y, out);
    }
}

// A number over the dots, in their order, by which two pictures are told apart.
PAGE_ARM inline uint32_t sum(const uint32_t *dots, int words, uint32_t from) {
    for (int i = 0; i < words; ++i) from = (from << 5 | from >> 27) * 5 + dots[i];
    return from;
}

} // namespace PageCompose

#pragma once
// A page of a manual, TWMT version 3, and the unpacker of its tiles. No memory of its own, no hardware (made by tools/manual-assets/pack.cpp, checked by tools/host-tests/manual_packed_test.py). THIS is where the format is written down.
// Four sizes of the page (0 as it is, 1 half, 2 a quarter, 3 an eighth), each in tiles of 64 x 64 dots, row by row. Sizes 3 and 2, in which a page is first seen, lie there as they are:
// unpacking them would take longer than reading them. Sizes 1 and 0 are packed, every tile by itself.
//   0 "TWMT"  4 version 3  5 page, its lowest 8 bits (the file's name has it whole)  6 flags  8 game code  12 width  14 height  16 length of the file  20 where the packed part begins  24 packed tiles  28 zeros up to 512
//     flags: bit 0, this page is our English version of a booklet in another language; nothing acts on it yet. The other bits 0; a reader does not refuse them.
// 512 the tiles of size 3, then those of size 2: 8,192 bytes each, a dot 16 bits, 0x8000 | blue << 10 | green << 5 | red
// The packed part:
//   0 how coarse each of the 64 frequencies is kept, in zigzag order: light and colour of size 1, light and colour of size 0
// 256 code lengths, 4 bits each: light's first values (16), light's rest (256), colour's first (16), colour's rest (256)
// 528 where each tile begins, from the start of the file, and the end of the last: u32, tiles + 1. Size 1, then size 0
// A tile has at most 4,096 bytes; one of no bytes is white. Its first bit says whether it has colour. Then blocks of 8 x 8: light, orange, green.
// (Version 1: everything as it is, sizes 0 to 3, from byte 32 on. Version 2 was a draft and is not read.)
#include <cstdint>
#include <cstring>
#if defined(__arm__)
#define PACK_ARM __attribute__((target("arm"), optimize("O2"), noinline))
#else
#define PACK_ARM
#endif
namespace ManualPack {
constexpr int MostPages = 500;                     // of a booklet on the card (Setup's manuals.py says the same): the reader keeps 20 bytes for each
constexpr int First = 512, Bits = 10, Tile = 64, Bytes = Tile * Tile * 2, Places = 528, Most = 4096, MostTiles = 256 + 64, MostPart = Places + (MostTiles + 1) * 4;
constexpr uint8_t Zig[64] = {0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
// 1, cos(k pi/16) sqrt 2 ...: the part of the turn back that is done with the coarseness, in 4096ths
constexpr int Aan[8] = {4096, 5681, 5352, 4816, 4096, 3218, 2217, 1130};
// One kind of values: codes of up to 8 bits at once, the few longer ones by their place in line. All four are 3 KB: they stay in the processor's cache, which is 4 KB.
struct Code { uint16_t quick[256]; uint16_t nine, ten, end; uint8_t longs[256]; };   // quick: the symbol << 4 | its length, 0: a longer one; from which 10 bits on the codes of 9 and of 10 bits begin, and where they end
struct Tables {                                                    // 4 KB, one for the page that is read
    int32_t coarse[2][2][64];                                      // in 4096ths of a dot's light, by place in the block
    Code code[4];
};
inline uint32_t u32(const uint8_t *p) { return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
inline int dimension(int n, int l) { return (n + (1 << l) - 1) >> l; }
inline int across(int n, int l) { return (dimension(n, l) + 63) / 64; }
inline int many(int w, int h, int l) { return across(w, l) * across(h, l); }
inline int tiles(int w, int h) { return many(w, h, 1) + many(w, h, 0); }                                             // the packed ones
inline uint32_t raw(int w, int h, int l, int x, int y) { return First + uint32_t((l == 2 ? many(w, h, 3) : 0) + y * across(w, l) + x) * Bytes; }      // where a tile of size 3 or 2 begins
inline uint32_t part(int w, int h) { return First + uint32_t(many(w, h, 3) + many(w, h, 2)) * Bytes; }                // where the packed part begins
inline int at(int w, int h, int l, int x, int y) { return (l ? 0 : many(w, h, 1)) + y * across(w, l) + x; }           // a packed tile's number
struct Light { uint8_t of[256]; constexpr Light() : of() { for (int i = 0; i < 256; ++i) of[i] = uint8_t(i < 32 ? i : i < 144 ? 31 : 0); } };      // a sum of lights >> 15, 8 bits of it: over is full, under is none
inline constexpr Light Lights;
// Out of the packed part's first Places bytes.
inline bool tables(Tables &t, const uint8_t *part) {
    for (int l = 0; l < 2; ++l) for (int c = 0; c < 2; ++c) for (int i = 0; i < 64; ++i) {
        const int p = Zig[i], q = part[((1 - l) * 2 + c) * 64 + i]; if (!q) return false;
        t.coarse[l][c][p] = int32_t((int64_t(q) * Aan[p >> 3] * Aan[p & 7] + 16384) >> 15);      // /8 of the two ways together: 4096 * 4096 -> 4096
    }
    const uint8_t *n = part + 256; std::memset(t.code, 0, sizeof(t.code));
    for (int k = 0; k < 4; ++k) {
        const int many = k & 1 ? 256 : 16; uint32_t next = 0; int longs = 0; Code &c = t.code[k];
        for (int len = 1; len <= Bits; ++len) {
            if (len == 9) c.nine = uint16_t(next); if (len == 10) c.ten = uint16_t(next);
            for (int s = 0; s < many; ++s) if ((n[s >> 1] >> (s & 1) * 4 & 15) == len) {
                const uint32_t step = 1u << (Bits - len); if (next + step > 1u << Bits) return false;
                if (len <= 8) for (uint32_t i = next >> 2; i < (next + step) >> 2; ++i) c.quick[i] = uint16_t(s << 4 | len); else c.longs[longs++] = uint8_t(s);
                next += step;
            }
        }
        c.end = uint16_t(next); n += many / 2;
    }
    return true;
}
// The next value of its kind: the symbol << 4 | its length; 0: there is none.
PACK_ARM inline uint32_t slow(const Code &c, uint32_t w) {
    const uint32_t v = w >> (32 - Bits); if (v < c.nine || v >= c.end) return 0;
    return v < c.ten ? uint32_t(c.longs[(v - c.nine) >> 1]) << 4 | 9 : uint32_t(c.longs[((c.ten - c.nine) >> 1) + v - c.ten]) << 4 | 10;
}
struct In { const uint8_t *p, *end; uint32_t w = 0; int n = 0; };
// Both ways of one block, in place; what is beyond `rows` rows is nought.
#if defined(__arm__)
__attribute__((target("arm"), always_inline)) inline int32_t times(int32_t a, int32_t c) { int32_t v; asm("smulwb %0, %1, %2" : "=r"(v) : "r"(a << 4), "r"(c)); return v; }
#else
inline int32_t times(int32_t a, int32_t c) { return int32_t((int64_t(int32_t(uint32_t(a) << 4)) * c) >> 16); }
#endif
PACK_ARM inline void back(int32_t *b, uint32_t columns) {
    const auto m = [](int32_t a, int32_t c) __attribute__((always_inline)) { return times(a, c); };
    const auto turn = [&](int32_t *q, int s) __attribute__((always_inline)) {
        const int32_t a = q[0] + q[4 * s], c = q[0] - q[4 * s], d = q[2 * s] + q[6 * s], e = m(q[2 * s] - q[6 * s], 5793) - d;
        const int32_t t0 = a + d, t3 = a - d, t1 = c + e, t2 = c - e;
        const int32_t z13 = q[5 * s] + q[3 * s], z10 = q[5 * s] - q[3 * s], z11 = q[s] + q[7 * s], z12 = q[s] - q[7 * s];
        const int32_t t7 = z11 + z13, z5 = m(z10 + z12, 7568), t6 = z5 - m(z10, 10703) - t7, t5 = m(z11 - z13, 5793) - t6, t4 = z5 - m(z12, 4433) - t5;
        q[0] = t0 + t7; q[7 * s] = t0 - t7; q[s] = t1 + t6; q[6 * s] = t1 - t6; q[2 * s] = t2 + t5; q[5 * s] = t2 - t5; q[3 * s] = t3 + t4; q[4 * s] = t3 - t4;
    };
    for (int x = 0; x < 8; ++x) if (columns >> x & 1) turn(b + x, 8); else { const int32_t v = b[x]; for (int y = 1; y < 8; ++y) b[y * 8 + x] = v; }
    if (!(columns >> 8)) { for (int y = 0; y < 8; ++y) { int32_t *const q = b + y * 8, v = q[0]; q[1] = v; q[2] = v; q[3] = v; q[4] = v; q[5] = v; q[6] = v; q[7] = v; } return; }      // nothing goes across: every row is one value
    for (int y = 0; y < 8; ++y) turn(b + y * 8, 1);
}
// A packed tile's bytes (of size mip, 1 or 0) into 64 x 64 dots of the screen's colours, as many rows of blocks at a time as there is time for:
//   Unpack u(bytes, how many); while (u.row < 8) if (!u.go(tables, mip, dots, 2)) -> the bytes are not a tile
// The bytes have to stay where they are until the last row.
struct Unpack {
 In in; int row = 0, planes = 0; int32_t first[3] = {};
 Unpack(const uint8_t *from, int bytes) : in{from, from + (bytes > 0 ? bytes : 0)} {}
 PACK_ARM bool go(const Tables &t, int mip, uint16_t *to, int rows) {
    const int last = row + rows < 8 ? row + rows : 8;
    if (!planes && in.p == in.end) { uint32_t *d = reinterpret_cast<uint32_t *>(to) + row * 256; for (int i = (last - row) * 256; i; --i) *d++ = 0xFFFFFFFFu; row = last; return true; }
    const auto fill = [&] { while (in.n <= 24) { in.w |= uint32_t(in.p < in.end ? *in.p : 0) << (24 - in.n); ++in.p; in.n += 8; } };
    const auto drop = [&](int n) { in.w <<= n; in.n -= n; };
    if (!planes) { fill(); planes = in.w >> 31 ? 3 : 1; drop(1); }
    int32_t block[3][64]; int level[3];              // level: a block of one light has only that
    level[1] = level[2] = 0; bool flat[3] = {true, true, true};
    for (int by = row * 8; by < last * 8; by += 8) for (int bx = 0; bx < 64; bx += 8) {
        for (int c = 0; c < planes; ++c) {
            const int32_t *const q = t.coarse[mip][c > 0]; const Code &dc = t.code[c ? 2 : 0], &ac = t.code[c ? 3 : 1];
            fill(); uint32_t e = dc.quick[in.w >> 24]; if (!e && !(e = slow(dc, in.w))) return false; drop(e & 15);
            if (const int s = int(e >> 4)) { fill(); if (s > 11) return false; const int32_t v = int32_t(in.w >> (32 - s)); first[c] += v >> (s - 1) ? v : v - (1 << s) + 1; drop(s); }
            uint32_t columns = 0; bool any = false; int32_t *const b = block[c];
            for (int i = 1; i < 64; ++i) {
                if (in.n < 21) fill();
                e = ac.quick[in.w >> 24]; if (!e && !(e = slow(ac, in.w))) return false; drop(e & 15); const int s = int(e >> 4) & 15, run = int(e >> 8);
                if (!s) { if (run != 15) break; i += 15; continue; }
                if ((i += run) > 63 || s > 11) return false;
                if (!any) { std::memset(b, 0, 256); any = true; }
                const int32_t v = int32_t(in.w >> (32 - s)); const int p = Zig[i]; b[p] = (v >> (s - 1) ? v : v - (1 << s) + 1) * q[p]; drop(s); if (p > 7) columns |= 1u << (p & 7); if (p & 7) columns |= 256;
            }
            flat[c] = !any; if (any) { b[0] = first[c] * q[0]; back(b, columns); } else level[c] = first[c] * q[0];
        }
        if (in.p - in.n / 8 > in.end) return false;
        uint16_t *d = to + by * 64 + bx; constexpr int32_t Half = 128 << 12; const uint8_t *const of = Lights.of;
        const auto five = [of](int32_t v) __attribute__((always_inline)) { return uint32_t(of[uint32_t(v) >> 15 & 255]); };
        if (flat[0] && flat[1] && flat[2]) {
            const int32_t l = level[0] + Half, o = level[1], g = level[2]; const uint32_t v = 0x8000 | five(l + o - g) | five(l + g) << 5 | five(l - o - g) << 10, w = v | v << 16;
            for (int y = 0; y < 8; ++y, d += 64) { uint32_t *const e = reinterpret_cast<uint32_t *>(d); e[0] = w; e[1] = w; e[2] = w; e[3] = w; }
        } else if (flat[1] && flat[2]) {                             // one colour, only its light changes: most blocks with letters
            const int32_t r = level[1] - level[2] + Half, g = level[2] + Half, u = Half - level[1] - level[2]; const int32_t *l = block[0];
            if (r == g && g == u) for (int y = 0; y < 8; ++y, d += 64) for (int x = 0; x < 8; ++x) d[x] = uint16_t(0x8000 | five(*l++ + Half) * 0x421);
            else for (int y = 0; y < 8; ++y, d += 64) for (int x = 0; x < 8; ++x) { const int32_t v = *l++; d[x] = uint16_t(0x8000 | five(v + r) | five(v + g) << 5 | five(v + u) << 10); }
        } else {
            for (int c = 0; c < 3; ++c) if (flat[c]) for (int i = 0; i < 64; ++i) block[c][i] = level[c];
            const int32_t *l = block[0], *o = block[1], *g = block[2];
            for (int y = 0; y < 8; ++y, d += 64) for (int x = 0; x < 8; ++x, ++l, ++o, ++g) { const int32_t v = *l + Half, a = v - *g; d[x] = uint16_t(0x8000 | five(a + *o) | five(v + *g) << 5 | five(a - *o) << 10); }
        }
    }
    row = last; return true;
 }
};
inline bool unpack(const Tables &t, int mip, const uint8_t *from, int bytes, uint16_t *to) { Unpack u(from, bytes); return bytes >= 0 && u.go(t, mip, to, 8); }
}

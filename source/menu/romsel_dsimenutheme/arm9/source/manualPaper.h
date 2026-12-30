#pragma once
#include "manualTiles.h"
#include "manualLeaf.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#if defined(__arm__)
#define PAPER_ARM __attribute__((target("arm"), optimize("O2"), noinline))
#else
#define PAPER_ARM
#endif
// The manual's page as it is read on the lower screen: larger than the screen, moved under it. It is kept in cells, one for each
// 64 x 64 tile of the file: as the tile is, or three quarters of it (48 x 48), so a page can be read at 3/8, 1/2, 3/4 and the whole
// of its stored size and every cell comes from one read. A cell that is not read yet is there all the same, soft, out of the picture
// of the page above. No hardware in here (tools/host-tests/manual_paper_test.cpp).
// Memory for cells: one piece, or as many as were to be had, each good for one tile of 8 KB or for two cells of 48 x 48.
struct ManualRoom {
    static constexpr int Piece = 2 * 48 * 48 * 2;
    uint16_t *const *piece = nullptr; int pieces = 0, bytes = 0;
    int many(int dots) const { return pieces * (bytes / (dots * 2)); }
    uint16_t *at(int i, int dots) const { const int per = bytes / (dots * 2); return piece[i / per] + i % per * dots; }
};
// Whose tiles they are when they are packed: the page's number and its size, and the reader's one unpacker.
struct ManualSource { ManualPacked *packed; int page, width, height; ManualPlace in; };
struct ManualPaper {
    static constexpr int Across = 256, Rows = 168;                 // what is seen of it
    static constexpr int Comfort = 384;                            // the width at which a column of a booklet's text fits and is easily read
    static constexpr uint32_t Least = 20 * 8192;                   // the most cells a view touches: 5 x 4 of 64 dots, or 7 x 5 of 48
    static constexpr int Most = 114;
    static inline const uint16_t *filter = nullptr;                // the colour filter's table, as in ManualTiles
    struct Size { uint8_t level = 1; bool less = true; };
    enum State : uint8_t { None, Soft, Sharp, Ready };              // Ready: read, but not shown yet, its soft one still is
    struct Cell { int16_t at = -1; State state = None; };
    struct Shown {                                                 // the page above: a 256 dots wide picture, and the dots of it that it touches
        const uint16_t *picture = nullptr; int left = 0, top = 0, width = 1, height = 1;
        int x = 0, y = 0, wide = width * 256, high = height * 256; // and exactly, in 256ths: how far behind left and top it begins, its size
    };

    ManualRoom room; int slots = 0, cell = 48, across = 0, down = 0, width = 0, height = 0; Size size;
    int16_t slotOf[256]; Cell cells[Most]; uint16_t *where[Most];
    int partAt = -1, partGot = 0;                                  // a cell of which only so many dots are read; they lie in `tile`
    uint32_t ready[8] = {}; bool fresh = false;                    // which cells are Ready; there are soft ones: the view gets clear in one go

    static int scaled(int n, Size s) { const int m = ManualTiles::dimension(n, s.level); return s.less ? std::max(1, m * 3 / 4) : m; }
    // The sizes a page can be read at, from the one it opens with.
    static int sizes(int pageWidth, Size *out) {
        static constexpr Size All[] = {{2, false}, {1, true}, {1, false}, {0, true}, {0, false}};
        int first = 0, n = 0;
        for (int i = 1; i < 5; ++i) if (std::abs(scaled(pageWidth, All[i]) - Comfort) < std::abs(scaled(pageWidth, All[first]) - Comfort)) first = i;
        for (int i = first; i < 5; ++i) out[n++] = All[i];
        return n;
    }
    void open(int pageWidth, int pageHeight, Size s) {
        size = s; cell = s.less ? 48 : 64; width = scaled(pageWidth, s); height = scaled(pageHeight, s);
        across = (ManualTiles::dimension(pageWidth, s.level) + 63) / 64; down = (ManualTiles::dimension(pageHeight, s.level) + 63) / 64;
        slots = std::min<int>(Most, room.many(cell * cell)); for (int i = 0; i < slots; ++i) where[i] = room.at(i, cell * cell);
        std::fill_n(slotOf, 256, int16_t(-1)); std::fill_n(cells, int(Most), Cell{}); std::fill_n(ready, 8, 0u); fresh = false; partAt = -1;
    }
    uint16_t *dots(int slot) const { return where[slot]; }
    struct Box { int x0, x1, y0, y1; bool has(int at, int across) const { const int x = at % across, y = at / across; return x >= x0 && x <= x1 && y >= y0 && y <= y1; } };
    Box box(int x, int y) const {
        const auto in = [&](int p, int n) { return std::clamp(p, 0, n - 1) / cell; };
        return {in(x, width), in(x + Across - 1, width), in(y, height), in(y + Rows - 1, height)};
    }
    int far(int at, int x, int y) const {                          // how far a cell is from the middle of the view
        const int dx = std::abs(at % across * cell + cell / 2 - x - Across / 2), dy = std::abs(at / across * cell + cell / 2 - y - Rows / 2);
        return std::max(dx, dy * 3 / 2);
    }
    // A slot for one more cell: a free one, or the farthest one that the view does not touch and that is farther than `than`. -1: none.
    // `keep`: what is Ready for the view stays as well (it is read once more otherwise).
    int find(int x, int y, int than, bool keep) const {
        const Box b = box(x, y); int best = -1, most = than;
        for (int i = 0; i < slots; ++i) {
            if (cells[i].at < 0) return i;
            if ((keep || cells[i].state != Ready) && b.has(cells[i].at, across)) continue;
            if (const int d = far(cells[i].at, x, y); d > most) { most = d; best = i; }
        }
        return best;
    }
    int take(int x, int y, int than, bool keep) {
        const int best = find(x, y, than, keep); if (best < 0 || cells[best].at < 0) return best;
        const int gone = cells[best].at; if (cells[best].state == Ready) ready[gone >> 5] &= ~(1u << (gone & 31)); else slotOf[gone] = -1;
        cells[best] = {}; return best;
    }
    int place(int at, int x, int y, int than) {
        const int slot = take(x, y, than, false); if (slot >= 0) { cells[slot] = {int16_t(at), None}; slotOf[at] = int16_t(slot); }
        return slot;
    }
    // Everything the view at (x, y) shows is there from here on.
    void lay(int x, int y, const Shown &shown) {
        const Box b = box(x, y);
        for (int cy = b.y0; cy <= b.y1; ++cy) for (int cx = b.x0; cx <= b.x1; ++cx) {
            const int at = cy * across + cx; if (slotOf[at] >= 0) { if (cells[slotOf[at]].state == Soft) fresh = true; continue; }
            if (const int slot = place(at, x, y, -1); slot >= 0) { soft(dots(slot), cx * cell, cy * cell, shown); cells[slot].state = Soft; fresh = true; }
        }
    }
    bool sharp(int x, int y) const {
        const Box b = box(x, y);
        for (int cy = b.y0; cy <= b.y1; ++cy) for (int cx = b.x0; cx <= b.x1; ++cx) if (const int s = slotOf[cy * across + cx]; s < 0 || cells[s].state != Sharp) return false;
        return true;
    }
    // What was read for a view takes the place of its soft cells. The vertical blank may come in the middle: every cell is whole before and after.
    bool swap() {
        bool any = false;
        for (int i = 0; i < slots; ++i) if (cells[i].state == Ready) {
            const int at = cells[i].at, soft = slotOf[at]; cells[i].state = Sharp; slotOf[at] = int16_t(i); if (soft >= 0) cells[soft] = {}; any = true;
        }
        std::fill_n(ready, 8, 0u); return any;
    }
    // One read of the page's file: what the view shows first, then what lies next to it while there is room. 1: a cell that is seen
    // got sharp, 2: another one is there, 3: a piece of one, nothing else to be seen yet, 0: nothing left to do, -1: the file cannot be
    // read. `sliding`: the page is drawn again in every refresh, so a soft cell is not written over where there is no room beside it:
    // that waits until the page lies still. `bite`: so many dots at most, for a page that moves: the rest of the cell comes with the
    // next reads. Its room is taken only once it is whole; until then `tile` is nobody else's (another page is another open()).
    // `offsets`: where each size begins in the file. `packed`: this page's sizes 1 and 0 are packed; a piece is then its bytes, or as many dots (whole blocks of 8 rows: a bite is a multiple of 512).
    int step(FILE *file, const uint32_t *offsets, uint16_t *tile, int x, int y, bool viewOnly = false, bool sliding = false, int bite = ManualTiles::TilePixels, const ManualSource *packed = nullptr) {
        const Box b = box(x, y); int next = -1, nearest = 1 << 30; bool seen = false;
        if (partAt >= 0 && (b.has(partAt, across) || !viewOnly)) { next = partAt; nearest = far(next, x, y); seen = b.has(next, across); }
        else for (int at = 0; at < across * down; ++at) {
            const int s = slotOf[at]; if ((s >= 0 && cells[s].state == Sharp) || ready[at >> 5] >> (at & 31) & 1) continue;
            const bool in = b.has(at, across); if (!in && (seen || viewOnly)) continue;
            const int d = far(at, x, y); if (in == seen && d >= nearest) continue;
            next = at; nearest = d; seen = in;
        }
        if (!seen && fresh) { fresh = false; if (swap()) return 1; }
        if (next < 0) { partAt = -1; partGot = 0; return 0; }   // the half cell left behind is forgotten: the next page is read through the same `tile`
        if (next != partAt) partAt = -1, partGot = 0;
        const bool waits = sliding && seen && fresh; const int than = seen ? -1 : nearest + cell;
        if ((waits && find(x, y, -1, true) < 0) || (slotOf[next] < 0 && find(x, y, than, false) < 0)) { partAt = -1; partGot = 0; return 0; }
        const bool unpacks = packed && size.level < 2; const int number = unpacks ? ManualPacked::number(packed->width, packed->height, size.level, next) : 0;
        if (unpacks) {
            ManualPacked &p = *packed->packed; if (partGot && (p.tile != number || p.page != packed->page || p.in.from != packed->in.from || p.at.row * 512 != partGot)) partGot = 0;      // another tile was unpacked in between, or this one for somebody else
            if (!partGot) {
                const int last = number - next % across + (seen ? std::min(b.x1, across - 1) : next % across); int got;
                do got = p.fetch(file, packed->page, packed->width, packed->height, number, last, packed->in); while (!got && bite == ManualTiles::TilePixels);
                if (got < 0) return -1; if (!got) { partAt = next; return 3; }
                p.begin(number);
            }
        }
        const int n = std::min(bite, int(ManualTiles::TilePixels) - partGot);
        const bool whole = n == int(ManualTiles::TilePixels), last = partGot + n == int(ManualTiles::TilePixels); int aside = -1, slot = -1;
        const auto put = [&] { aside = seen && fresh ? take(x, y, -1, true) : -1; slot = aside >= 0 ? aside : slotOf[next]; if (slot < 0) slot = place(next, x, y, than); };      // none to be had aside: where it is shown
        if (whole) put();                                          // in one read it goes where it belongs
        uint16_t *const to = whole && !size.less ? dots(slot) : tile + partGot;
        if (unpacks) { if (!packed->packed->rows(size.level, whole ? to : tile, n / 512)) return -1; }
        else if (fseek(file, long(offsets[size.level] + (uint32_t(next) * ManualTiles::TilePixels + partGot) * 2), SEEK_SET) || fread(to, 2, n, file) != size_t(n)) return -1;
        ManualTiles::seen(to, n, filter);
        if (!last) { partAt = next; partGot += n; return 3; }
        if (!whole) put();
        partAt = -1; partGot = 0;
        if (size.less) reduce(dots(slot), tile); else if (!whole) memcpy(dots(slot), tile, ManualTiles::TilePixels * 2);
        if (aside >= 0) { cells[slot] = {int16_t(next), Ready}; ready[next >> 5] |= 1u << (next & 31); } else cells[slot].state = Sharp;
        return seen ? 1 : 2;
    }

    // The three colours of a dot apart, with room between them to add up.
    static uint32_t apart(uint32_t c, uint32_t m) { return (c | c << 16) & m; }
    static uint16_t dot(uint32_t w) { return uint16_t(0x8000 | w | w >> 16); }
    // 64 x 64 to 48 x 48, each dot out of all that lies under it.
    PAPER_ARM static void reduce(uint16_t *to, const uint16_t *from) {
        const uint32_t m = ManualLeaf::lanes().odd, half = 8u | 8u << 10 | 8u << 21;
        for (int r = 0; r < 16; ++r, from += 256, to += 144) for (int c = 0; c < 16; ++c) {
            const uint16_t *q = from + c * 4; uint16_t *const d = to + c * 3; uint32_t h[4][3];
            for (int j = 0; j < 4; ++j, q += 64) {
                const uint32_t e = apart(q[0], m), f = apart(q[1], m), g = apart(q[2], m), i = apart(q[3], m);
                h[j][0] = e * 3 + f; h[j][1] = (f + g) * 2; h[j][2] = g + i * 3;
            }
            for (int i = 0; i < 3; ++i) {
                d[i] = dot((h[0][i] * 3 + h[1][i] + half) >> 4 & m); d[48 + i] = dot(((h[1][i] + h[2][i]) * 2 + half) >> 4 & m); d[96 + i] = dot((h[2][i] + h[3][i] * 3 + half) >> 4 & m);
            }
        }
    }
    // A cell out of the small picture, smooth: it stands for a moment only.
    PAPER_ARM void soft(uint16_t *to, int px, int py, const Shown &s) const {
        const uint32_t m = ManualLeaf::lanes().odd; const int du = s.wide * 256 / width, dv = s.high * 256 / height;     // 65536ths: over a page's width less than a dot is lost
        const int u0 = px * du + s.x * 256 + (du - 65536) / 2, v0 = py * dv + s.y * 256 + (dv - 65536) / 2;
        // Only dots that are the page's alone: the outermost ones are partly what it lies before.
        const int first = s.x > 0 ? 65536 : 0, head = s.y > 0 ? 65536 : 0, right = std::max(first, ((s.x + s.wide) / 256 - 1) * 65536), foot = std::max(head, ((s.y + s.high) / 256 - 1) * 65536);
        for (int y = 0; y < cell; ++y) {
            const int v = std::clamp(v0 + y * dv, head, foot), below = v < foot ? 256 : 0; const uint32_t fv = uint32_t(v & 65535) >> 13;
            const uint16_t *const a = s.picture + (s.top + (v >> 16)) * 256 + s.left, *const b = a + below; int u = u0;
            for (int x = 0; x < cell; ++x, u += du) {
                const int w = std::clamp(u, first, right), i = w >> 16, k = w < right ? i + 1 : i; const uint32_t fu = uint32_t(w & 65535) >> 13;
                const uint32_t p = (apart(a[i], m) * (8 - fu) + apart(a[k], m) * fu) >> 3 & m, q = (apart(b[i], m) * (8 - fu) + apart(b[k], m) * fu) >> 3 & m;
                *to++ = dot((p * (8 - fv) + q * fv) >> 3 & m);
            }
        }
    }
    // Copies n dots to video memory, whichever way the two lie to each other: eight words at a time, the odd ones singly. This is all of
    // the lower screen in the vertical blank while a page moves; four words read and written one by one took half of every refresh.
    PAPER_ARM static void run(uint16_t *to, const uint16_t *from, int n) {
        if (n > 0 && (uintptr_t(to) & 2)) { *to++ = *from++; --n; }
        uint32_t *d = reinterpret_cast<uint32_t *>(to);
        if (uintptr_t(from) & 2) {
            if (n >= 2) {
                const uint32_t *q = reinterpret_cast<const uint32_t *>(from - 1); uint32_t w = *q++;
#if defined(__arm__)
                if (int m = (n - 2) >> 4; m > 0) {               // the last word is never read past the last dot
                    n -= m * 16; from += m * 16;
                    asm volatile("1: ldmia %0!, {r4-r10, r12}\n mov r3, %3, lsr #16\n orr r3, r3, r4, lsl #16\n mov r4, r4, lsr #16\n orr r4, r4, r5, lsl #16\n"
                                 "mov r5, r5, lsr #16\n orr r5, r5, r6, lsl #16\n mov r6, r6, lsr #16\n orr r6, r6, r7, lsl #16\n mov r7, r7, lsr #16\n orr r7, r7, r8, lsl #16\n"
                                 "mov r8, r8, lsr #16\n orr r8, r8, r9, lsl #16\n mov r9, r9, lsr #16\n orr r9, r9, r10, lsl #16\n mov r10, r10, lsr #16\n orr r10, r10, r12, lsl #16\n"
                                 "mov %3, r12\n subs %2, %2, #1\n stmia %1!, {r3-r10}\n bne 1b"
                                 : "+r"(q), "+r"(d), "+r"(m), "+r"(w) : : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "cc", "memory");
                }
#endif
                for (; n >= 2; n -= 2, from += 2) { const uint32_t next = n == 2 ? from[1] : *q++; *d++ = w >> 16 | next << 16; w = next; }
            }
        } else {
            const uint32_t *q = reinterpret_cast<const uint32_t *>(from);
#if defined(__arm__)
            if (int m = n >> 4; m > 0) {
                n -= m * 16; from += m * 16;
                asm volatile("1: ldmia %0!, {r3-r10}\n subs %2, %2, #1\n stmia %1!, {r3-r10}\n bne 1b"
                             : "+r"(q), "+r"(d), "+r"(m) : : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "cc", "memory");
            }
#endif
            for (; n >= 2; n -= 2, from += 2) *d++ = *q++;
        }
        if (n > 0) *reinterpret_cast<uint16_t *>(d) = *from;
    }
    static inline void plain(uint16_t *to, uint16_t colour, int n) { while (n-- > 0) *to++ = colour; }
    // The columns [x0, x1) of the lower screen, of a view at (x, y): straight into its picture, twelve blocks of 64 x 64 dots, four in a row.
    // `light`: the light of each column, from x0 on (32: all; for the shade beside a leaf), or none. The rows [r0, r1).
    PAPER_ARM void show(uint16_t *blocks, int x, int y, int x0, int x1, uint16_t ground, const uint8_t *light = nullptr, int r0 = 0, int r1 = Rows) const {
        struct Piece { int16_t to, n, cx, ix; } piece[20]; int pieces = 0;
        for (int at = x0; at < x1;) {
            const int p = x + at; int n = std::min(x1 - at, 64 - (at & 63)), cx = -1, ix = 0;
            if (p < 0) n = std::min(n, -p); else if (p < width) { cx = p / cell; ix = p % cell; n = std::min({n, cell - ix, width - p}); }
            piece[pieces++] = {int16_t(at), int16_t(n), int16_t(cx), int16_t(ix)}; at += n;
        }
        for (int row = r0; row < r1; ++row) {
            const int p = y + row; const bool on = p >= 0 && p < height; const int cy = on ? p / cell : 0, iy = on ? p % cell : 0;
            uint16_t *const line = blocks + (row >> 6) * 4 * 4096 + (row & 63) * 64;
            for (int i = 0; i < pieces; ++i) {
                const Piece &q = piece[i]; uint16_t *const to = line + (q.to >> 6) * 4096 + (q.to & 63);
                const int slot = on && q.cx >= 0 ? slotOf[cy * across + q.cx] : -1;
                if (slot < 0) { plain(to, ground, q.n); continue; }
                const uint16_t *const from = dots(slot) + iy * cell + q.ix;
                if (light) for (int k = 0; k < q.n; ++k) to[k] = ManualLeaf::dim(from[k], light[q.to - x0 + k]);
                else run(to, from, q.n);
            }
        }
    }
    // Where to begin to read: where the lines begin. The left edge, unless the page is empty there.
    static int column(const Shown &s, int paperWidth) {
        const int see = std::min(s.width, Across * s.width / std::max(1, paperWidth)), most = s.width - see; if (most <= 0) return 0;
        static uint32_t sum[257]; sum[0] = 0;
        for (int x = 0; x < s.width; ++x) {
            uint32_t n = 0;
            if (x + 1 < s.width) for (int y = 6; y < s.height - 6; y += 2) {
                const uint32_t a = s.picture[(s.top + y) * 256 + s.left + x], b = s.picture[(s.top + y) * 256 + s.left + x + 1];
                n += uint32_t(std::min(12, std::abs(int(a >> 5 & 31) - int(b >> 5 & 31))));
            }
            sum[x + 1] = sum[x] + n;
        }
        int x = 0; while (x < s.width && sum[x] < (sum[s.width] + 49) / 50) ++x;          // the first fiftieth is dust, a frame, a page's edge
        x -= 7; return x < 6 ? 0 : std::min(x, most) * paperWidth / s.width;            // a little margin; and nearly at the edge is at the edge
    }
};

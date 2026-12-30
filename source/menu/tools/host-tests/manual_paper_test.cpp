// The manual's page on the lower screen: every dot of a view is the page's own dot, wherever the view stands and whichever way the
// memory lies; reading ahead never takes a cell away from the view; a soft cell is the picture above, enlarged.
#include "../../romsel_dsimenutheme/arm9/source/manualPaper.h"
#include "../../romsel_dsimenutheme/arm9/source/manualPageRaster.h"
#include <cmath>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>
using P = ManualPaper;
static uint16_t ink(int l, int x, int y) { return uint16_t(0x8000 | ((x * 7 + y * 3 + l * 5) & 31) | ((x / 3 + y * 11) & 31) << 5 | ((x * y / 7 + l) & 31) << 10); }
static FILE *page(int w, int h, uint32_t *offsets) {
    FILE *f = tmpfile(); assert(f); uint8_t head[32] = {}; fwrite(head, 1, 32, f);
    for (int l = 0; l < 4; ++l) {
        offsets[l] = uint32_t(ftell(f)); const int mw = ManualTiles::dimension(w, l), mh = ManualTiles::dimension(h, l);
        for (int ty = 0; ty < (mh + 63) / 64; ++ty) for (int tx = 0; tx < (mw + 63) / 64; ++tx) {
            uint16_t t[4096]; for (int i = 0; i < 4096; ++i) t[i] = ink(l, tx * 64 + i % 64, ty * 64 + i / 64); fwrite(t, 2, 4096, f);
        }
    }
    return f;
}
// how much is read at once: a whole cell, or a piece of one while the page moves; any mixture of the two
static unsigned dice = 11; static int bite() { dice = dice * 1103515245u + 12345u; return dice >> 20 & 1 ? 4096 : 1024; }
int main() {
    P::Size s[5];
    assert(P::sizes(1024, s) == 4 && s[0].level == 1 && s[0].less && s[1].level == 1 && !s[1].less && P::scaled(1024, s[0]) == 384 && P::scaled(1024, s[2]) == 768 && P::scaled(1024, s[3]) == 1024);
    assert(P::sizes(725, s) == 3 && P::scaled(725, s[0]) == 363 && !s[0].less);
    alignas(4) static uint16_t tile[4096]; std::vector<uint16_t> blocks(12 * 4096 + 64), picture(256 * 192, 0x8000);
    for (int i = 0; i < 256 * 192; ++i) picture[i] = ink(9, i % 256, i / 256);
    int views = 0;
    for (const auto &[w, h] : {std::pair<int, int>{1024, 1024}, {725, 800}, {300, 1024}}) {
        uint32_t offsets[4]; FILE *f = page(w, h, offsets); const int many = P::sizes(w, s);
        for (int k = 0; k < many; ++k) for (const uint32_t room : {P::Least, 294912u, 524288u}) {
            std::vector<uint16_t> memory(room / 2 + 8, 0xDEAD); P p; uint16_t *all = memory.data(); p.room = {&all, 1, int(room)};
            std::vector<std::vector<uint16_t>> bits; std::vector<uint16_t *> piece; if (room == P::Least) { for (int i = 0; i < 20; ++i) bits.emplace_back(ManualRoom::Piece / 2), piece.push_back(bits.back().data()); p.room = {piece.data(), 20, ManualRoom::Piece}; }      // the least there can be, in pieces
            p.open(w, h, s[k]);
            srand(5); int x = 0, y = 0;
            for (int round = 0; round < 40; ++round) {
                if (round % 5 == 0) { x = rand() % std::max(1, p.width - 255); y = rand() % std::max(1, p.height - 167); }
                else { x = std::clamp(x + rand() % 23 - 11, 0, std::max(0, p.width - 256)); y = std::clamp(y + rand() % 23 - 11, 0, std::max(0, p.height - 168)); }
                p.lay(x, y, {picture.data(), 32, 0, 192, 192});
                const auto b = p.box(x, y); for (int cy = b.y0; cy <= b.y1; ++cy) for (int cx = b.x0; cx <= b.x1; ++cx) assert(p.slotOf[cy * p.across + cx] >= 0);
                int got; while ((got = p.step(f, offsets, tile, x, y, round % 3 != 0, false, bite())) > 0) { for (int cy = b.y0; cy <= b.y1; ++cy) for (int cx = b.x0; cx <= b.x1; ++cx) assert(p.slotOf[cy * p.across + cx] >= 0); }
                assert(!got && p.sharp(x, y));
                std::fill(blocks.begin(), blocks.end(), 0x1234); const int x0 = rand() % 3 ? 0 : rand() % 200, x1 = rand() % 3 ? 256 : x0 + 1 + rand() % (256 - x0);
                p.show(blocks.data(), x, y, x0, x1, 0x9999); ++views;
                for (int r = 0; r < 192; ++r) for (int c = 0; c < 256; ++c) {
                    const uint16_t is = blocks[((r >> 6) * 4 + (c >> 6)) * 4096 + (r & 63) * 64 + (c & 63)]; uint16_t want = 0x1234;
                    if (r < 168 && c >= x0 && c < x1) {
                        const int px = x + c, py = y + r; want = 0x9999;
                        if (px < p.width && py < p.height) {
                            if (!s[k].less) want = ink(s[k].level, px, py);
                            else {
                                int sum[3] = {}; static const int W[3][4] = {{3, 1, 0, 0}, {0, 2, 2, 0}, {0, 0, 1, 3}};
                                for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { const int q = ink(s[k].level, px / 3 * 4 + i, py / 3 * 4 + j), g = W[px % 3][i] * W[py % 3][j]; for (int n = 0; n < 3; ++n) sum[n] += (q >> 5 * n & 31) * g; }
                                want = uint16_t(0x8000); for (int n = 0; n < 3; ++n) want |= (sum[n] + 8) / 16 << 5 * n;
                            }
                        }
                    }
                    if (is != want) { printf("page %d x %d size %d room %u view %d,%d: dot %d,%d is %04x, not %04x\n", w, h, k, room, x, y, c, r, is, want); return 1; }
                }
            }
            if (room >= uint32_t(p.across * p.down * p.cell * p.cell * 2)) for (int at = 0; at < p.across * p.down; ++at) { while (p.step(f, offsets, tile, x, y) > 0) {} assert(p.slotOf[at] >= 0 && p.cells[p.slotOf[at]].state == P::Sharp); }
        }
        fclose(f);
    }
    // a new page gets clear in one go: nothing of what is read is seen before all of the view is there, and it may be moved meanwhile, whatever room there is
    int inOneGo = 0, pieces = 0;
    {
        uint32_t offsets[4]; FILE *f = page(1024, 1024, offsets); P::sizes(1024, s); srand(7); std::vector<uint16_t> a(blocks.size()), b(blocks.size());
        std::vector<uint16_t> memory(524288 / 2 + 8), other(1024 * 1024); P p, q; uint16_t *all = memory.data(), *rest = other.data(); const P::Shown shown{picture.data(), 32, 0, 192, 192};
        const auto see = [&](P &w, std::vector<uint16_t> &to, int x, int y) { std::fill(to.begin(), to.end(), 0); w.show(to.data(), x, y, 0, 256, 0x9999); };
        const auto whole = [&](int x, int y) { const auto v = p.box(x, y); for (int cy = v.y0; cy <= v.y1; ++cy) for (int cx = v.x0; cx <= v.x1; ++cx) if (p.slotOf[cy * p.across + cx] < 0) return false; return true; };
        for (int round = 0; round < 60; ++round) {
            const int k = round % 3; const uint32_t room = round % 4 == 3 ? uint32_t(P::Least) + rand() % 90000 : 524288u;
            p.room = {&all, 1, int(room)}; p.open(1024, 1024, s[k]); q.room = {&rest, 1, int(other.size() * 2)}; q.open(1024, 1024, s[k]);
            for (int place = 0; place < 4; ++place) {                // as it is opened, and then somewhere else on it
                int x = rand() % std::max(1, p.width - 256), y = rand() % std::max(1, p.height - 190); p.lay(x, y, shown); assert(whole(x, y)); see(p, a, x, y);
                for (int moves = 0; moves < 3 && p.fresh; ++moves) {
                    for (int n = rand() % 9; n > 0 && p.fresh; --n) { const int got = p.step(f, offsets, tile, x, y, true, false, bite()); assert(got == 1 || got == 3 || !p.fresh); pieces += got == 3; if (room == 524288u && p.fresh) { see(p, b, x, y); assert(a == b); ++inOneGo; } }
                    y += 11; p.lay(x, y, shown); assert(whole(x, y)); see(p, a, x, y);
                }
                while (p.step(f, offsets, tile, x, y, true, false, bite()) > 0) { assert(whole(x, y)); if (room == 524288u && p.fresh) { see(p, b, x, y); assert(a == b); ++inOneGo; } }
                assert(p.sharp(x, y) && !p.fresh); q.lay(x, y, shown); while (q.step(f, offsets, tile, x, y, true) > 0) {} see(p, a, x, y); see(q, b, x, y); assert(a == b);
                for (int n = rand() % 60; n > 0 && p.step(f, offsets, tile, x, y, false, false, bite()) > 0; --n) {}
            }
            for (int i = 0; i < p.slots; ++i) assert(p.cells[i].at < 0 || p.slotOf[p.cells[i].at] == i);          // no place is lost
        }
        // From Home there is room for 35 cells, 11 beside a view: while the page slides as it opens nothing sharp is seen either, and
        // once it lies still what is left is read where it is shown, which is drawn once, at the end.
        int slid = 0, held = 0;
        for (int round = 0; round < 40; ++round) {
            const int k = round % 3; p.room = {&all, 1, int(P::Least)}; p.open(1024, 1024, s[k]); q.open(1024, 1024, s[k]);
            const int x = rand() % 2 ? 0 : rand() % std::max(1, p.width - 256), home = rand() % 40;
            for (int y = home + 22; y > home; y -= 1 + rand() % 3) {
                p.lay(x, y, shown); assert(whole(x, y)); std::vector<uint16_t> &before = a; see(p, before, x, y);
                for (int n = rand() % 6; n > 0; --n) { const int got = p.step(f, offsets, tile, x, y, true, true, bite()); assert(got >= 0); if (!got) ++held; if (!p.fresh) break; see(p, b, x, y); assert(before == b); ++slid; }
                if (!p.fresh) break;
            }
            p.lay(x, home, shown); while (p.step(f, offsets, tile, x, home, true) > 0) assert(whole(x, home));
            assert(p.sharp(x, home) && !p.fresh); q.lay(x, home, shown); while (q.step(f, offsets, tile, x, home, true) > 0) {} see(p, a, x, home); see(q, b, x, home); assert(a == b);
        }
        fclose(f); assert(inOneGo > 500 && slid > 300 && held > 50 && pieces > 100);
    }
    // Two pages are read through one `tile`: the open one slides (pieces) and rests, the next one is read ahead, the open one slides back.
    // Half a cell left from before must not be gone on with: its first part would be the other page's.
    {
        uint32_t op[4], oq[4]; FILE *fp = page(1024, 1024, op), *fq = page(1024, 1024, oq); static uint16_t own[4096]; const int many = P::sizes(1024, s); const P::Shown shown{picture.data(), 32, 0, 192, 192}; int rests = 0, halves = 0;
        std::vector<uint16_t> mp(294912 / 2), mq(294912 / 2), mr(524288 / 2), a(blocks.size()), b(blocks.size());
        for (int k = 0; k < many; ++k) for (int seed = 0; seed < 60; ++seed) {
            srand(seed); P p, q, r; uint16_t *ap = mp.data(), *aq = mq.data(), *ar = mr.data(); p.room = {&ap, 1, 294912}; q.room = {&aq, 1, 294912}; r.room = {&ar, 1, 524288}; p.open(1024, 1024, s[k]); q.open(1024, 1024, s[k]);
            int x = rand() % std::max(1, p.width - 255), y = rand() % std::max(1, p.height - 167), bx = 0, by = 0, half = 0;
            for (int turn = 0; turn < 12; ++turn) {
                const int dx = half ? -bx : (rand() % 3 - 1) * 6, dy = half ? -by : (rand() % 3 - 1) * 6, n = half ? 14 : 5 + rand() % 40; bx = dx; by = dy;
                for (int i = 0; i < n; ++i) { x = std::clamp(x + dx, 0, std::max(0, p.width - 256)); y = std::clamp(y + dy, 0, std::max(0, p.height - 168)); p.lay(x, y, shown); p.step(fp, op, tile, x, y, true, false, 1024); half = p.partAt >= 0; }
                halves += half; while (p.step(fp, op, tile, x, y, true) > 0) {}
                const int qx = rand() % std::max(1, q.width - 255), qy = rand() % std::max(1, q.height - 167); q.lay(qx, qy, shown); while (q.step(fq, oq, tile, qx, qy, true) > 0) {}
                r.open(1024, 1024, s[k]); r.lay(x, y, shown); while (r.step(fp, op, own, x, y, true) > 0) {}
                std::fill(a.begin(), a.end(), 0); std::fill(b.begin(), b.end(), 0); p.show(a.data(), x, y, 0, 256, 0x9999); r.show(b.data(), x, y, 0, 256, 0x9999); ++rests;
                if (a != b) { printf("two pages: size %d seed %d turn %d, view %d,%d has dots of the other page\n", k, seed, turn, x, y); return 1; }
            }
        }
        fclose(fp); fclose(fq); assert(rests > 2000 && halves > 200);
    }
    // soft: a plain picture gives a plain cell, a ramp stays a ramp and nothing from beside the page gets in
    {
        std::vector<uint16_t> memory(P::Least / 2), ramp(256 * 192, 0xFC1F); for (int y = 0; y < 192; ++y) for (int x = 0; x < 192; ++x) ramp[y * 256 + 32 + x] = uint16_t(0x8000 | (x / 6) * 0x421);
        P p; uint16_t *all = memory.data(); p.room = {&all, 1, int(P::Least)}; p.open(1024, 1024, {1, true}); p.lay(128, 216, {ramp.data(), 32, 0, 192, 192});
        std::fill(blocks.begin(), blocks.end(), 0); p.show(blocks.data(), 128, 216, 0, 256, 0);
        for (int r = 0; r < 168; ++r) for (int c = 0; c < 256; ++c) { const int v = blocks[((r >> 6) * 4 + (c >> 6)) * 4096 + (r & 63) * 64 + (c & 63)], g = v & 31; assert((v & 0x7FFF) == g * 0x421 && std::abs(g - (128 + c) / 12) <= 1); }
    }
    // where the print begins: a column on the right is found, a page full of print begins at its left edge, and lines are never begun in their
    // middle, however much more there is to see on the right (Mario Kart DS, page 32)
    {
        std::vector<uint16_t> a(256 * 192, 0xFFFF), b = a; for (int y = 10; y < 180; ++y) for (int x = 0; x < 192; ++x) { if (x > 70 && x < 186 && x & 1) a[y * 256 + 32 + x] = 0x8000; if (x > 6 && x < 186 && x & 1) b[y * 256 + 32 + x] = 0x8000; }
        const int at = P::column({a.data(), 32, 0, 192, 192}, 384); assert(at > 110 && at <= 128 + 14 && P::column({b.data(), 32, 0, 192, 192}, 384) == 0);
        for (int y = 10; y < 180; ++y) for (int x = 0; x < 192; ++x) b[y * 256 + 32 + x] = x > 24 && x < 186 && (x & 1) && (x > 90 || y & 2) ? 0x8000 : 0xFFFF;
        const int lines = P::column({b.data(), 32, 0, 192, 192}, 384); assert(lines > 20 && lines <= 48);
        std::fill(b.begin(), b.end(), 0xFFFF); assert(P::column({b.data(), 32, 0, 192, 192}, 384) == 0);
    }
    // The soft page lies where the sharp one will: an edge on the page, painted above as paint() lays it, is found again below in its place.
    // And what is beside the page does not get in.
    double worst = 0; int edges = 0; std::vector<uint16_t> memory(P::Least / 2 + 8);
    for (const auto &[w, h] : {std::pair{782, 1152}, {760, 1140}, {800, 1121}, {827, 1169}, {1024, 1024}, {613, 881}, {1153, 797}}) {
        GameCover::View v; v.reset(w, h); v.fit(); const auto b = ManualPageRaster::bounds(v), e = ManualPageRaster::exact(v);
        const double left = (0. - v.rasterLeft()) * v.scale / 65536, top = (0. - v.rasterTop()) * v.scale / 65536, wide = w * v.scale / 256., high = h * v.scale / 256.;
        assert(std::abs(e.left / 256. - left) < .01 && std::abs(e.top / 256. - top) < .01 && std::abs((e.right - e.left) / 256. - wide) < .02 && std::abs((e.bottom - e.top) / 256. - high) < .02);
        P::Size sizes[5]; const int many = P::sizes(w, sizes);
        for (int k = 0; k < many; ++k) for (const bool across : {true, false}) for (double at = .06; at < .95; at += .11) {
            const double from = across ? left : top, size = across ? wide : high; std::vector<uint16_t> pic(256 * 193, 0x801f);      // red: beside the page
            for (int y = b.top; y < b.bottom; ++y) for (int x = b.left; x < b.right; ++x) {
                const auto part = [](double lo, double hi, double n) { return std::max(0., std::min(hi, n + 1) - std::max(lo, n)); };
                const double in = part(left, left + wide, x) * part(top, top + high, y), n = across ? x : y, whole = part(from, from + size, n), lit = whole ? part(from, from + size * at, n) / whole : 0;
                const int l = int(31 * lit * in + .5), r = int(31 * lit * in + 31 * (1 - in) + .5); pic[y * 256 + x] = uint16_t(0x8000 | r | l << 5 | l << 10);
            }
            P p; uint16_t *all = memory.data(); p.room = {&all, 1, int(P::Least)}; p.open(w, h, sizes[k]);
            const P::Shown s{pic.data(), b.left, b.top, b.right - b.left, b.bottom - b.top, e.left - b.left * 256, e.top - b.top * 256, e.right - e.left, e.bottom - e.top};
            std::vector<uint16_t> to(p.cell * p.cell); const int length = across ? p.width : p.height, middle = (across ? p.height : p.width) / 2; double light = 0;
            for (int n = 0; n < length; n += p.cell) {
                p.soft(to.data(), across ? n : middle, across ? middle : n, s);
                for (int i = 0; i < p.cell && n + i < length; ++i) { const uint16_t d = to[across ? i : i * p.cell]; light += (d >> 5 & 31) / 31.; assert((d & 31) <= (d >> 5 & 31) + 1); }
            }
            const double off = light - length * at; worst = std::max(worst, std::abs(off)); ++edges;
            if (std::abs(off) > .8) { printf("page %d x %d size %d: an edge %s it at %.2f lies %.2f dots beside its place\n", w, h, k, across ? "across" : "down", at, off); return 1; }
        }
    }
    {   // through a colour filter: every dot once, however many pieces its cell came in
        std::vector<uint16_t> grey; for (int c = 0; c < 32768; ++c) { const int l = ((c & 31) * 5 + (c >> 5 & 31) * 9 + (c >> 10 & 31) * 2) / 16; grey.push_back(uint16_t(l | std::min(31, l + 1) << 5 | l << 10)); }
        uint32_t offsets[4]; FILE *f = page(1024, 1024, offsets); P::sizes(1024, s); P p; uint16_t *all = memory.data(); p.room = {&all, 1, int(P::Least)}; p.open(1024, 1024, s[1]);
        P::filter = grey.data(); p.lay(200, 300, {picture.data(), 32, 0, 192, 192}); int got; while ((got = p.step(f, offsets, tile, 200, 300, true, false, bite())) > 0) {} assert(!got && p.sharp(200, 300)); P::filter = nullptr;
        p.show(blocks.data(), 200, 300, 0, 256, 0x9999);
        for (int r = 0; r < 168; ++r) for (int c = 0; c < 256; ++c) if (const uint16_t is = blocks[((r >> 6) * 4 + (c >> 6)) * 4096 + (r & 63) * 64 + (c & 63)], want = uint16_t(grey[ink(1, 200 + c, 300 + r) & 0x7FFF] | 0x8000); is != want) {
            printf("through a filter: dot %d,%d is %04x, not %04x\n", c, r, is, want); return 1; }
        fclose(f);
    }
    printf("%d edges, soft where they will be sharp: at most %.2f dots beside\n", edges, worst);
    printf("PASS manual_paper: %d views dot for dot, three pages, every size, three amounts of room\n", views);
}

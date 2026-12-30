// Pages of version 3 through everything that reads one: every dot is what the packer's own way back gives. FILE.page FILE.0 .. FILE.3 (the four sizes, 24 bits) for each page.
// With "-in ALL" first: the pages lie in ALL, one large file, where FILE.at says, each with another one behind it.
#include "../../romsel_dsimenutheme/arm9/source/manualPaper.h"
#include "../../romsel_dsimenutheme/arm9/source/manualPageRaster.h"
#include <cassert>
#include <cstdlib>
#include <string>
#include <vector>
static bool poor = false; void *operator new[](size_t n, const std::nothrow_t &) noexcept { return poor ? nullptr : malloc(n); } void *operator new(size_t n, const std::nothrow_t &) noexcept { return poor ? nullptr : malloc(n); }
void *operator new[](size_t n) { return malloc(n); } void operator delete[](void *p) noexcept { free(p); } void *operator new(size_t n) { return malloc(n); } void operator delete(void *p) noexcept { free(p); } void operator delete(void *p, size_t) noexcept { free(p); }
static int any() { static uint32_t n = 4; n = n * 1103515245u + 12345u; return int(n >> 16 & 0x7fff); }      // rand() draws other numbers on every machine
struct Page { std::string name; int n, w, h; std::vector<uint16_t> size[4]; uint16_t at(int l, int x, int y) const { return size[l][size_t(y) * ManualTiles::dimension(w, l) + x]; } };
static const char *in = nullptr; static ManualPlace placeOf(const std::string &name) { ManualPlace a; if (in) { FILE *f = fopen((name + ".at").c_str(), "r"); assert(f && fscanf(f, "%u %u", &a.from, &a.bytes) == 2); fclose(f); } return a; }
static Page load(const char *name, int n) {
    Page p{name, n, 0, 0, {}}; FILE *f = fopen((p.name + ".page").c_str(), "rb"); assert(f); uint8_t h[32]; assert(fread(h, 1, 32, f) == 32); fclose(f); p.w = h[12] | h[13] << 8; p.h = h[14] | h[15] << 8;
    for (int l = 0; l < 4; ++l) { f = fopen((p.name + "." + char('0' + l)).c_str(), "rb"); assert(f); p.size[l].resize(size_t(ManualTiles::dimension(p.w, l)) * ManualTiles::dimension(p.h, l)); for (auto &d : p.size[l]) { uint8_t c[3]; assert(fread(c, 1, 3, f) == 3); d = uint16_t(0x8000 | c[0] >> 3 | c[1] >> 3 << 5 | c[2] >> 3 << 10); } fclose(f); }
    return p;
}
static void open(ManualTiles &t, const Page &p, uint8_t *room, uint32_t bytes, uint16_t *const *lent, int many, ManualPacked *packed) {
    const ManualPlace at = placeOf(p.name); FILE *f = fopen(in ? in : (p.name + ".page").c_str(), "rb"); uint8_t h[32]; assert(f && !fseek(f, at.from, SEEK_SET) && fread(h, 1, 32, f) == 32); const bool ok = t.open(f, h, "TEST", p.n, room, bytes, lent, many, packed, at); if (!ok) puts(t.error); assert(ok);
}
// Of two booklets in one file: a page of the same number and size as another is not taken for it; one that says it is shorter than its places is refused, and so is one that reaches past the file; room left behind a page is no fault.
static void apart(const Page &p, const char *twin) {
    const ManualPlace a = placeOf(p.name), b = placeOf(twin); FILE *f = fopen(in, "rb"); assert(f); ManualPacked u; static uint16_t x[4096], y[4096], z[4096]; const int first = ManualPacked::number(p.w, p.h, 0, 0) + 14;   // (stripes, whose colours differ)
    assert(u.whole(f, p.n, p.w, p.h, 0, first, first, x, a) && u.whole(f, p.n, p.w, p.h, 0, first, first, y, b) && u.whole(f, p.n, p.w, p.h, 0, first, first, z, a)); assert(memcmp(x, y, sizeof x) && !memcmp(x, z, sizeof x));
    const auto page = [&](const ManualPlace &at) { uint8_t h[32]; assert(!fseek(f, at.from, SEEK_SET) && fread(h, 1, 32, f) == 32); return ManualPack::u32(h + 16); }; const uint32_t length = page(a); assert(length < a.bytes);
    ManualPacked s; ManualPlace less = a; less.bytes = length - 100; assert(!s.whole(f, p.n, p.w, p.h, 0, first, first, z, less)); fclose(f);
    for (const ManualPlace wrong : {ManualPlace{a.from, length - 1}, ManualPlace{0xFFFFFF00u, a.bytes}, ManualPlace{a.from, 0}, ManualPlace{}}) {
        ManualTiles t; uint8_t h[32]; f = fopen(in, "rb"); assert(!fseek(f, a.from, SEEK_SET) && fread(h, 1, 32, f) == 32 && !t.open(f, h, "TEST", p.n, nullptr, 0, nullptr, 0, nullptr, wrong) && t.error);
    }
}
int main(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[1], "-in")) { in = argv[2]; argc -= 2; argv += 2; }
    std::vector<Page> pages; for (int i = 1; i < argc; ++i) pages.push_back(load(argv[i], i - 1)); assert(pages.size() > 1); long dots = 0; int views = 0; 
    for (const Page &p : pages) for (int memory = 0; memory < 3; ++memory) {           // the whole page in one room; the same without memory for the unpacker; only the coarser two, read ahead
        std::vector<uint64_t> room(ManualTiles::MaxPageBytes / 8); ManualTiles t; if (memory == 2) t.finest = 2; poor = memory == 1; open(t, p, reinterpret_cast<uint8_t *>(room.data()), ManualTiles::MaxPageBytes, nullptr, 0, nullptr); poor = false;
        assert(bool(t.packed) == !memory); while (t.step()) {} assert(!t.error); const int finest = memory ? 2 : 0; for (int l = 0; l < 4; ++l) assert(t.loaded[l] == (l >= finest)); if (!memory) assert(t.complete());
        GameCover::View v; v.reset(p.w, p.h); v.fit(); t.prepare(v); assert(t.enough() && t.level >= finest);
        for (int l = finest; l < 4; ++l) for (int y = 0; y < ManualTiles::dimension(p.h, l); ++y) for (int x = 0; x < ManualTiles::dimension(p.w, l); ++x, ++dots) assert(t.texel(l, x, y) == p.at(l, x, y));
        if (memory != 2) continue;
        std::vector<uint64_t> more(ManualTiles::MaxPageBytes / 8); ManualTiles u; open(u, p, reinterpret_cast<uint8_t *>(more.data()), ManualTiles::MaxPageBytes, nullptr, 0, nullptr); u.prepare(v); u.take(t); while (u.step()) {} assert(!u.error && u.complete());      // taken over, and the rest of it read
        for (int l = 0; l < 4; ++l) for (int y = 0; y < ManualTiles::dimension(p.h, l); ++y) for (int x = 0; x < ManualTiles::dimension(p.w, l); ++x) assert(u.texel(l, x, y) == p.at(l, x, y));
    }
    auto shared = std::make_unique<ManualPacked>();
    for (const Page &p : pages) for (int own = 0; own < 2; ++own) {      // tile by tile, near and far
        std::vector<std::vector<uint16_t>> bits(ManualTiles::Slots, std::vector<uint16_t>(4096)); uint16_t *tile[ManualTiles::Slots]; for (int i = 0; i < ManualTiles::Slots; ++i) tile[i] = bits[i].data();
        ManualTiles t; open(t, p, nullptr, 0, tile, ManualTiles::Slots, own ? nullptr : shared.get()); GameCover::View v; v.reset(p.w, p.h); v.fit();
        for (int k = 0; k < 30; ++k) {
            v.scale = std::min(256, v.fitScale() << any() % 4); v.x = (any() % p.w) * 256; v.y = (any() % p.h) * 256; v.clamp(); t.prepare(v); while (t.step()) {} assert(!t.error && t.complete()); ++views;
            for (int i = 0; i < t.needed; ++i) { const auto q = t.needs[i]; for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) { const int px = q.x * 64 + x, py = q.y * 64 + y; if (px < ManualTiles::dimension(p.w, q.level) && py < ManualTiles::dimension(p.h, q.level)) assert(t.texel(q.level, px, py) == p.at(q.level, px, py)), ++dots; } }
        }
    }
    for (const Page &p : pages) {                                 // a tile the page does not have is refused, and nobody reads on past its last one
        FILE *f = fopen((p.name + ".page").c_str(), "rb"); assert(f); const int all = ManualPack::tiles(p.w, p.h); int got;
        do got = shared->fetch(f, p.n, p.w, p.h, all - 1, all + 50); while (!got); assert(got == 1 && shared->end == all);
        for (int n : {-1, all, all + 7, 1 << 20}) { do got = shared->fetch(f, p.n, p.w, p.h, n, n); while (!got); assert(got == -1); } fclose(f);
    }
    int switched = 0, again = 0;
    // The page below, whole cells and pieces in any order, while the same unpacker is used for other tiles and other pages in between.
    std::vector<uint64_t> tile(4096 / 4), memory(ManualPaper::Least / 8 * 2); std::vector<uint16_t> picture(256 * 192, 0x8000);
    for (size_t i = 0; i < pages.size(); ++i) {
        const Page &p = pages[i], &o = pages[(i + 1) % pages.size()]; ManualPaper::Size s[5]; const int many = ManualPaper::sizes(p.w, s); std::vector<std::vector<uint16_t>> bits(20, std::vector<uint16_t>(4096)); uint16_t *lent[20]; for (int k = 0; k < 20; ++k) lent[k] = bits[k].data();
        ManualTiles t, u; open(t, p, nullptr, 0, lent, 20, shared.get()); open(u, o, nullptr, 0, lent, 20, shared.get()); const ManualSource from{shared.get(), p.n, p.w, p.h, t.in};
        for (int k = 0; k < many; ++k) {
            ManualPaper q; uint16_t *all = reinterpret_cast<uint16_t *>(memory.data()); q.room = {&all, 1, int(ManualPaper::Least * 2)}; q.open(p.w, p.h, s[k]);
            for (int round = 0; round < 12; ++round) {
                const int x = any() % std::max(1, q.width - 255), y = any() % std::max(1, q.height - 167); q.lay(x, y, {picture.data(), 32, 0, 192, 192}); int got, pieces = 0;
                while ((got = q.step(t.file, t.begins, reinterpret_cast<uint16_t *>(tile.data()), x, y, round % 3 != 0, false, any() % 3 ? 1024 : 4096, &from)) > 0) {
                    assert(++pieces < 9000); static uint16_t other[4096];
                    if (got == 3 && any() % 5 == 0 && shared->tile >= 0 && !t.raw(s[k].level)) {      // in the middle of a tile the tile of the same number of the other page: the piece must not go on with that one's
                        const int n = shared->tile, first = ManualPacked::number(o.w, o.h, 0, 0), all = first + (ManualTiles::dimension(o.w, 0) + 63) / 64 * ((ManualTiles::dimension(o.h, 0) + 63) / 64);
                        if (n < all) {                             // and to the same row: only the page tells them apart
                            const int rows = shared->at.row; int here; do here = shared->fetch(u.file, o.n, o.w, o.h, n, n, u.in); while (!here); assert(here == 1);
                            shared->begin(n); assert(shared->rows(n < first, other, rows)); assert(shared->tile == n && shared->at.row == rows); ++switched;
                        }
                    } else if (got == 3 && any() % 5 == 0 && shared->tile >= 0 && !t.raw(s[k].level)) {      // or the very same tile of this page, whole, for the picture above
                        const int n = shared->tile - ManualPacked::number(p.w, p.h, s[k].level, 0); if (n >= 0) { assert(t.unpack(s[k].level, n, false, other)); ++again; }
                    }
                    if (any() % 7 == 0) assert(u.unpack(any() % 2, any() % 4, any() % 2, other)); if (any() % 7 == 0) assert(t.unpack(1, any() % 4, false, other));
                }
                assert(!got && q.sharp(x, y)); ++views; const auto b = q.box(x, y);
                for (int cy = b.y0; cy <= b.y1; ++cy) for (int cx = b.x0; cx <= b.x1; ++cx) {
                    uint16_t whole[4096], want[4096]; const int l = s[k].level; assert(t.raw(l) || t.unpack(l, cy * q.across + cx, false, whole));
                    if (t.raw(l)) { assert(!fseek(t.file, t.begins[l] + (cy * q.across + cx) * 8192, SEEK_SET) && fread(whole, 2, 4096, t.file) == 4096); }
                    for (int j = 0; j < 4096; ++j) { const int px = cx * 64 + j % 64, py = cy * 64 + j / 64; if (px < ManualTiles::dimension(p.w, l) && py < ManualTiles::dimension(p.h, l)) assert(whole[j] == p.at(l, px, py)), ++dots; }
                    if (s[k].less) ManualPaper::reduce(want, whole); else memcpy(want, whole, sizeof want);
                    assert(!memcmp(q.dots(q.slotOf[cy * q.across + cx]), want, size_t(q.cell) * q.cell * 2));
                }
            }
        }
    }
    if (switched <= 100 || again <= 100) { printf("too few: %d switched, %d again\n", switched, again); return 2; }
    if (in) apart(pages[1], (std::string(in) + ".twin").c_str());
    {   // Under a colour filter every dot goes through it once, by every way: the whole page, single tiles, and the page below in one go and in pieces.
        std::vector<uint16_t> f(32768); for (int c = 0; c < 32768; ++c) f[c] = uint16_t((c * 5 + 77) & 0x7FFF); const Page &p = pages[0]; const auto through = [&](uint16_t d) { return uint16_t(f[d & 0x7FFF] | 0x8000); };
        std::vector<uint64_t> room(ManualTiles::MaxPageBytes / 8); ManualTiles t; t.filter = f.data(); open(t, p, reinterpret_cast<uint8_t *>(room.data()), ManualTiles::MaxPageBytes, nullptr, 0, nullptr); while (t.step()) {} assert(t.complete());
        for (int l = 0; l < 4; ++l) for (int y = 0; y < ManualTiles::dimension(p.h, l); ++y) for (int x = 0; x < ManualTiles::dimension(p.w, l); ++x, ++dots) assert(t.texel(l, x, y) == through(p.at(l, x, y)));
        std::vector<std::vector<uint16_t>> bits(ManualTiles::Slots, std::vector<uint16_t>(4096)); uint16_t *lent[ManualTiles::Slots]; for (int i = 0; i < ManualTiles::Slots; ++i) lent[i] = bits[i].data();
        ManualTiles u; u.filter = f.data(); open(u, p, nullptr, 0, lent, ManualTiles::Slots, shared.get()); GameCover::View v; v.reset(p.w, p.h); v.scale = 256; v.clamp(); u.prepare(v); while (u.step()) {} assert(u.complete());
        for (int i = 0; i < u.needed; ++i) { const auto q = u.needs[i]; for (int j = 0; j < 4096; ++j) { const int x = q.x * 64 + j % 64, y = q.y * 64 + j / 64; if (x < ManualTiles::dimension(p.w, q.level) && y < ManualTiles::dimension(p.h, q.level)) assert(u.texel(q.level, x, y) == through(p.at(q.level, x, y))), ++dots; } }
        ManualPaper::Size s[5]; ManualPaper::sizes(p.w, s); const ManualSource from{shared.get(), p.n, p.w, p.h, u.in}; ManualPaper::filter = f.data();
        for (int bite : {4096, 1024}) {
            ManualPaper q; uint16_t *all = reinterpret_cast<uint16_t *>(memory.data()); q.room = {&all, 1, int(ManualPaper::Least * 2)}; q.open(p.w, p.h, s[1]); q.lay(150, 90, {picture.data(), 32, 0, 192, 192}); int got;
            while ((got = q.step(u.file, u.begins, reinterpret_cast<uint16_t *>(tile.data()), 150, 90, true, false, bite, &from)) > 0) {} assert(!got && q.sharp(150, 90)); const auto b = q.box(150, 90);
            for (int cy = b.y0; cy <= b.y1; ++cy) for (int cx = b.x0; cx <= b.x1; ++cx) for (int j = 0; j < 4096; ++j) assert(q.dots(q.slotOf[cy * q.across + cx])[j] == through(p.at(s[1].level, cx * 64 + j % 64, cy * 64 + j / 64))), ++dots;
        }
        ManualPaper::filter = nullptr;
    }
    // Damaged files: refused, or at least nothing outside is touched.
    long refused = 0, tries = 0; const std::string bad = pages[0].name + ".bad";
    for (int k = 0; k < 400; ++k) {
        FILE *f = fopen((pages[0].name + ".page").c_str(), "rb"); std::vector<uint8_t> b(size_t(1) << 21); b.resize(fread(b.data(), 1, b.size(), f)); fclose(f); const uint32_t part = ManualPack::part(pages[0].w, pages[0].h);
        const int kind = k % 4; if (kind == 0) b.resize(any() % b.size()); else for (int j = 0; j < 4; ++j) b[kind == 1 ? 12 + any() % 16 : kind == 2 ? part + any() % 1812 : part + any() % (b.size() - part)] ^= uint8_t(1 << any() % 8);
        f = fopen(bad.c_str(), "wb"); fwrite(b.data(), 1, b.size(), f); fclose(f); f = fopen(bad.c_str(), "rb"); uint8_t h[32]; ++tries; if (fread(h, 1, 32, f) != 32) { fclose(f); ++refused; continue; }
        std::vector<uint64_t> room(ManualTiles::MaxPageBytes / 8); ManualTiles t; if (!t.open(f, h, "TEST", 0, reinterpret_cast<uint8_t *>(room.data()), ManualTiles::MaxPageBytes)) { ++refused; continue; } while (t.step()) {} refused += t.error != nullptr;
    }
    remove(bad.c_str()); printf("%zu pages, %d views, %ld dots as packed; %ld of %ld damaged files refused\n", pages.size(), views, dots, refused, tries); return 0;
}

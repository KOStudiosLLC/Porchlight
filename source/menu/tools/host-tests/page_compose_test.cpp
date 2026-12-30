// pageCompose.h against a second model of the same screen: for each dot, what the hardware's rules put in front, looked for from the front.
#define PAGE_COMPOSE_HOST 1
#include "pageCompose.h"
#include "homeGuestAbi.h"
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace PageCompose;
static uint32_t state = 1;
static uint32_t rnd() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
static uint32_t upTo(uint32_t n) { return rnd() % n; }

struct Scene {
    alignas(4) uint8_t sprites[0x44000];
    alignas(4) uint32_t text[1024 * 16], panel[1024 * 8];
    uint16_t base[256 * 192], textMap[64 * 32], panelMap[64 * 32], table[512];
    Colours c;
    int textDown, panelDown;
    bool panelOn, rows;
};
static const int Wide[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}}, High[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};

static void make(Scene &s) {
    for (auto &b: s.sprites) { const uint32_t r = rnd(); b = (r & 0x300) ? ((r & 0x400) ? r & 0xF0 : 0) : r; }
    for (auto &t: s.text) { const uint32_t r = rnd(); t = (r & 7) ? 0 : rnd() & 0xFF00FFFF; }
    for (auto &t: s.panel) { const uint32_t r = rnd(); t = (r & 3) ? 0 : rnd() & 0xF0FF0F0F; }
    for (auto &d: s.base) d = rnd();
    for (auto &m: s.textMap) m = upTo(1024);
    for (auto &m: s.panelMap) m = rnd();
    for (auto &v: s.c.layer) v = rnd() & 0x7FFF;
    for (auto &v: s.c.sprite) v = rnd() & 0x7FFF;
    for (auto &v: s.c.wide) v = rnd() & 0x7FFF;
    s.textDown = upTo(320); s.panelDown = upTo(320); s.panelOn = rnd() & 1; s.rows = rnd() & 1;
    for (int i = 0; i < 128; ++i) {
        uint16_t *const o = s.table + i * 4;
        const int shape = upTo(3);
        o[0] = shape << 14 | upTo(256) | (rnd() & 0x2000);
        o[1] = rnd() & 0xF1FF;
        o[2] = rnd();
        const int kind = upTo(8);
        if (!kind) o[0] |= 0x0200;                                              // hidden
        else if (kind == 1 && !s.rows) { o[0] = (o[0] & ~0x2000) | 0x0C00; o[1] &= ~0x3000; o[2] |= 0xFC00; }   // a picture
        else if (kind == 2) { o[0] = (o[0] & ~0x2000) | 0x0C00; o[2] &= 0x0FFF; }                             // one at blend 0
        o[3] = rnd();
    }
}
static bool spriteDot(const Scene &s, int i, int x, int y, uint16_t &dot) {
    const uint16_t *const o = s.table + i * 4;
    if ((o[0] & 0x300) == 0x200) return false;
    const int w = Wide[o[0] >> 14][o[1] >> 14], h = High[o[0] >> 14][o[1] >> 14];
    int u = (x - (o[1] & 511)) & 511, v = (y - (o[0] & 255)) & 255;
    if (u >= w || v >= h) return false;
    if ((o[0] >> 10 & 3) == 3) {
        if (!(o[2] >> 12)) return false;
        const uint8_t *at = s.sprites + (o[2] & 1023) * 256 + (v * w + u) * 2;
        dot = at[0] | at[1] << 8;
        return dot & 0x8000;
    }
    if (o[1] & 0x1000) u = w - 1 - u;
    if (o[1] & 0x2000) v = h - 1 - v;
    const int tile = (v / 8) * (w / 8) + u / 8, in = (v % 8) * 8 + u % 8;
    const uint8_t *const from = s.sprites + (o[2] & 1023) * 128;
    if (o[0] & 0x2000) {
        const int ink = from[tile * 64 + in];
        dot = s.c.wide[(o[2] >> 12) * 256 + ink] | 0x8000;
        return ink;
    }
    const int pair = from[tile * 32 + in / 2], ink = in & 1 ? pair >> 4 : pair & 15;
    dot = s.c.sprite[(o[2] >> 12) * 16 + ink] | 0x8000;
    return ink;
}
static uint16_t dotAt(const Scene &s, int x, int y) {
    uint16_t dot;
    for (int priority = 0; priority < 4; ++priority) {
        for (int i = 0; i < 128; ++i) if ((s.table[i * 4 + 2] >> 10 & 3) == priority && spriteDot(s, i, x, y, dot)) return dot;
        if (priority == 0) {
            const int v = (y + s.textDown) % 512, tile = s.textMap[v / 8 * 32 + x / 8];
            const int ink = reinterpret_cast<const uint8_t *>(s.text)[tile * 64 + v % 8 * 8 + x % 8];
            if (ink) return s.c.layer[ink] | 0x8000;
        }
        if (priority == 1 && s.panelOn) {
            const int v = (y + s.panelDown) % 512, entry = s.panelMap[v / 8 * 32 + x / 8];
            const int in = (entry & 0x800 ? 7 - v % 8 : v % 8) * 8 + (entry & 0x400 ? 7 - x % 8 : x % 8);
            const int pair = reinterpret_cast<const uint8_t *>(s.panel)[(entry & 1023) * 32 + in / 2], ink = in & 1 ? pair >> 4 : pair & 15;
            if (ink) return s.c.layer[(entry >> 12) * 16 + ink] | 0x8000;
        }
    }
    if (s.rows && (s.base[y * 256 + x] & 0x8000)) return s.base[y * 256 + x];
    return s.c.layer[0] | 0x8000;
}
static bool paints(const uint16_t a0, const uint16_t a1, const uint16_t a2) {
    static uint16_t table[512];
    static Pieces pieces;
    for (int i = 0; i < 128; ++i) table[i * 4] = 0x0200;
    table[80] = a0; table[81] = a1; table[82] = a2;
    return collect(table, pieces);
}
#define NEED(what) do { if (!(what)) { printf("not so: %s\n", #what); return 1; } } while (0)
int main() {
    auto s = std::make_unique<Scene>();
    auto pieces = std::make_unique<Pieces>();
    alignas(4) static uint16_t out[256 * 192];
    for (int n = 0; n < 40; ++n) {
        make(*s);
        const Source from = {s->sprites, s->rows ? s->base : nullptr, s->text, s->textMap, s->panelOn ? s->panel : nullptr, s->panelMap, s->textDown, s->panelDown};
        NEED(collect(s->table, *pieces));
        for (int y = 0; y < 192; ++y) {
            row(from, s->c, *pieces, y, out + y * 256);
            for (int x = 0; x < 256; ++x) if (out[y * 256 + x] != dotAt(*s, x, y)) {
                printf("picture %d, dot %d,%d: %04X, should be %04X\n", n, x, y, out[y * 256 + x], dotAt(*s, x, y));
                return 1;
            }
        }
    }
    // What it does not paint it says, if any of it is on the screen.
    NEED(paints(0x0010, 0x8010, 0x0000));
    NEED(!paints(0x0110, 0x8010, 0x0000) && !paints(0x0310, 0x8010, 0x0000) && !paints(0x1010, 0x8010, 0x0000));     // zoomed, mosaic
    NEED(!paints(0x0410, 0x8010, 0x0000) && !paints(0x0810, 0x8010, 0x0000));                                         // see-through, a window
    NEED(!paints(0x0C10, 0xC000, 0x7C00) && !paints(0x0C10, 0xC000, 0xF800) && !paints(0x0C10, 0xD000, 0xFC00) && paints(0x0C10, 0xC000, 0xFC00));
    NEED(paints(0x0110 | 200, 0x8010, 0) && paints(0x0110, 0x8110, 0) && paints(0x0210, 0x8010, 0));                   // out of sight
    NEED(!paints(0x0300 | 200, 0x8010, 0) && !paints(0x0310, 0x8000 | (512 - 40), 0) && paints(0x0110, 0x8000 | (512 - 40), 0));   // twice as big: a part is seen
    // The number tells pictures apart: a dot, two that change places, a row more.
    const uint32_t whole = sum(reinterpret_cast<uint32_t *>(out), 128 * 192, 0);
    for (int n = 0; n < 2000; ++n) {
        const int at = upTo(256 * 192), bit = 1 << upTo(16);
        out[at] ^= bit;
        NEED(sum(reinterpret_cast<uint32_t *>(out), 128 * 192, 0) != whole);
        out[at] ^= bit;
    }
    uint32_t parts = 0;
    for (int y = 0; y < 192; y += 16) parts = sum(reinterpret_cast<uint32_t *>(out + y * 256), 16 * 128, parts);
    NEED(parts == whole);
    // The loader's number for the menu's page (homeGuestAbi.h, the first visit), in its own pieces.
    uint32_t loaders = 0;
    for (int o = 0; o < 0x18000; o += 0x1000) loaders = hgaPageSum(reinterpret_cast<uint32_t *>(out) + o / 4, 0x400, loaders);
    NEED(loaders == whole);
    // Its bit 0 says what B does there and nothing about the picture; it is never 0.
    for (uint32_t s : {0u, 1u, 2u, 3u, whole}) for (uint32_t back : {0u, HGA_PAGE_BACK}) {
        const uint32_t n = hgaPageNumber(s, back);
        NEED(n && (n & HGA_PAGE_BACK) == back && hgaPageNumber(s, n) == n && (s < 2 || !((n ^ s) & ~HGA_PAGE_BACK)));
    }
    std::swap(out[4], out[6]);
    NEED(out[4] == out[6] || sum(reinterpret_cast<uint32_t *>(out), 128 * 192, 0) != whole);
    return 0;
}

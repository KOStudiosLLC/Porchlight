#pragma once
// What the folder is made of in this theme: its boards from the theme's own tile, its inside from its own picture, that picture on the front, the
// games' pictures on their labels. Made once when a folder is chosen, in small steps; nothing here runs while it moves.
#include "folderPopDraw.h"
#pragma GCC push_options
#pragma GCC optimize ("Os")   // seldom run: small, not fast
namespace FolderPop {
namespace {                                                          // one file has it, and nobody else
struct Rgb { float r, g, b; };
inline Rgb rgbOf(u16 c) { return {float(c & 31), float(c >> 5 & 31), float(c >> 10 & 31)}; }
inline Rgb mix(Rgb a, Rgb b, float t) { return {mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t)}; }
inline Rgb operator*(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }
inline float light(Rgb c) { return c.r * .30f + c.g * .59f + c.b * .11f; }
inline float hue(Rgb c) { return std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}); }
struct Look { Rgb face, lit, mid, dark, in, inLit, inDark; float night = 0, pastel = 0; };   // pastel: how pale the inside is
struct Tile { static constexpr int Most = 7; Rgb tone[Most]; int share[Most]; int tones = 0; };         // the colours the theme's tile is made of, the commonest first; shares of 256
#ifndef POP_TRY
#define POP_TRY 0
#endif
inline void inside(Look &m, Rgb c) { m.in = c * .97f; m.inLit = mix(c, {31, 31, 31}, .55f); m.inDark = c * .74f; }
inline Look lookOf(Rgb f, float ground) {                          // board of the tile's colour. Never so dark that light and shade stop showing on it; ground: how light the picture behind it is
    { const float g = light(f), d = hue(f), most = 14; if (d > most) { const float up = (d - most) * .22f; f = mix(Rgb{g + up, g + up, g + up}, f, most / d); } }   // the theme's hue, as paint on board and not as light
    { const float y = light(f); if (y < 8) f = {f.r + 8 - y, f.g + 8 - y, f.b + 8 - y}; const float top = std::max({f.r, f.g, f.b}); if (top > 28.6f) f = f * (28.6f / top); }
    const float t = clampf(light(f) / 29, 0, 1); Look m; m.face = f; m.mid = f * .88f; m.dark = f * mix(.62f, .69f, t); m.lit = mix(f, {31, 31, 31}, mix(.26f, .62f, t)); m.in = m.mid; m.inLit = m.lit; m.inDark = m.dark; m.night = (1 - smooth((t - .30f) / .40f)) * (1 - smooth((ground - 8) / 8)); return m; }
// A picture of 32 x 32 with an empty rim, from its tiles as every icon holds them.
constexpr int Grown = 66; inline u16 *grown = nullptr;           // working room, as `cells`: the picture that is being laid out, twice as large, with an empty rim
struct Icon { u16 dot[34 * 34]; bool there = false; static constexpr int Row = 34;
    // A picture that fills its square to the rim is stuck on, not printed: its corners are round.
    bool full() const { int n = 0; for (int k = 1; k < 33; ++k) n += (dot[Row + k] != 0) + (dot[32 * Row + k] != 0) + (dot[k * Row + 1] != 0) + (dot[k * Row + 32] != 0); return n >= 120; }
    void grow(bool round = false) const { memset(grown, 0, Grown * Grown * 2); if (there) for (int y = 1; y < 33; ++y) for (int x = 1; x < 33; ++x) { const u16 *const p = dot + y * Row + x; const u16 c = *p, u = p[-Row], d = p[Row], l = p[-1], r = p[1]; u16 *const q = grown + (2 * y - 1) * Grown + 2 * x - 1; const bool on = u != d && l != r; q[0] = on && l == u ? l : c; q[1] = on && u == r ? r : c; q[Grown] = on && l == d ? l : c; q[Grown + 1] = on && d == r ? r : c; }
        static constexpr u8 In[6] = {6, 4, 3, 2, 1, 1}; if (round) for (int k = 0; k < 6; ++k) for (int i = 0; i < In[k]; ++i) for (int c = 0; c < 4; ++c) grown[(c & 2 ? 64 - k : 1 + k) * Grown + (c & 1 ? 64 - i : 1 + i)] = 0; }
    void from(const u8 *tiles, const u16 *palette, bool flipX, bool flipY) { for (u16 &d : dot) d = 0; there = tiles && palette; if (!there) return; for (int y = 0; y < 32; ++y) { u16 *const to = dot + (flipY ? 32 - y : y + 1) * Row + (flipX ? 32 : 1); const u8 *t = tiles + (y >> 3) * 128 + (y & 7) * 4; for (int x = 0; x < 32; x += 2) { const int two = t[(x >> 3) * 32 + (x >> 1 & 3)], l = two & 15, r = two >> 4; const int at = flipX ? -x : x, by = flipX ? -1 : 1; if (l) to[at] = u16(palette[l] | 0x8000); if (r) to[at + by] = u16(palette[r] | 0x8000); } } }
    void from(const u16 *dots) { for (u16 &d : dot) d = 0; there = dots; if (dots) for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) dot[(y + 1) * Row + x + 1] = dots[y * 32 + x]; } };
// The strongest hue in a picture; false for a grey one.
inline bool ownHue(const u16 *icon, int dots, Rgb &c) {
    s32 bin[12] = {}, sum[12][3] = {}; for (int i = 0; i < dots; ++i) { const int k = icon[i]; if (!k) continue; const int r = k & 31, g = k >> 5 & 31, b = k >> 10 & 31, hi = std::max({r, g, b}), d = hi - std::min({r, g, b}); if (hi < 9 || d * 100 < hi * 38) continue;
        int h = (hi == r ? (g - b) * 16 / d : hi == g ? 32 + (b - r) * 16 / d : 64 + (r - g) * 16 / d); if (h < 0) h += 96; const int n = ((h + 4) >> 3) % 12, w = d * d * 16 / hi; bin[n] += w; sum[n][0] += r * w; sum[n][1] += g * w; sum[n][2] += b * w; }
    int n = 0; for (int i = 1; i < 12; ++i) if (bin[i] > bin[n]) n = i; if (bin[n] < 960) return false; const float k = 1.f / float(bin[n]); c = {sum[n][0] * k, sum[n][1] * k, sum[n][2] * k}; c = c * (27.5f / std::max({c.r, c.g, c.b})); return true; }
// The picture behind the folder, as some of its dots.
struct Ground { u16 dot[320]; int n = 0;
    void add(u16 c) { if (n < 320) dot[n++] = c; }
    Rgb mean() const { int r = 0, g = 0, b = 0; for (int i = 0; i < n; ++i) { r += dot[i] & 31; g += dot[i] >> 5 & 31; b += dot[i] >> 10 & 31; } const float k = 1.f / float(n ? n : 1); return n ? Rgb{r * k, g * k, b * k} : Rgb{28, 28, 28}; }
    float like(Rgb c) const { int k = 0; const int R = int(c.r + .5f), G = int(c.g + .5f), B = int(c.b + .5f); for (int i = 0; i < n; ++i) { const int r = (dot[i] & 31) - R, g = (dot[i] >> 5 & 31) - G, b = (dot[i] >> 10 & 31) - B; k += r * r + g * g + b * b < 40; } return n ? k / float(n) : 0; }   // how much of it looks like that
    float pale() const { int k = 0; for (int i = 0; i < n; ++i) { const int r = dot[i] & 31, g = dot[i] >> 5 & 31, b = dot[i] >> 10 & 31, hi = std::max({r, g, b}), lo = std::min({r, g, b}); k += lo > 19 && hi - lo < 10; } return n ? k / float(n) : 1; } };
// The colour a picture has along its outline.
inline bool rimOf(const Icon &icon, Rgb &c) { int n = 0, r = 0, g = 0, b = 0; for (int y = 1; y < 33; ++y) { const u16 *const p = icon.dot + y * Icon::Row; for (int x = 1; x < 33; ++x) if (p[x] && !(p[x - 1] && p[x + 1] && p[x - Icon::Row] && p[x + Icon::Row])) { r += p[x] & 31; g += p[x] >> 5 & 31; b += p[x] >> 10 & 31; ++n; } } if (n < 12) return false; const float k = 1.f / float(n); c = {r * k, g * k, b * k}; return true; }
inline Look lookFor(const Tile &tile, const Ground &ground, const Icon &icon, bool borrowed = false) {   // borrowed: it has no picture of its own, this one of its games' is stuck on it
    Rgb own{}, rim{}, board = tile.tones ? tile.tone[0] : Rgb{28, 28, 27}; const bool coloured = !borrowed && icon.there && ownHue(icon.dot, Icon::Row * Icon::Row, own); const float under = light(ground.mean());
    float strong = 1 - smooth((ground.pale() - .35f) / .5f);          // a pale theme keeps its folders pale
    if (ground.like(board) > .20f) for (int i = 1; i < tile.tones; ++i) { const Rgb o = tile.tone[i]; if (tile.share[i] >= 7 && std::fabs(light(o) - light(board)) + .5f * hue(o) > 14 && ground.like(o) < ground.like(board)) { board = o; strong = 1; break; } }   // the tile would be lost on it: its next colour, if it has a real one
    Look m = lookOf(board, under);
    if (!borrowed && icon.there && rimOf(icon, rim)) { const float gap = light(rim) - light(m.face), room = 5 - std::fabs(gap); if (room > 0 && hue(rim) < 7 && hue(m.face) < 7 && light(m.face) < 24) { const float night = m.night, by = gap >= 0 ? -room : room; m = lookOf({m.face.r + by, m.face.g + by, m.face.b + by}, under); m.night = night; } }   // grey on grey: a little further apart
    // White on white on white is no form: before a pale wallpaper a board that is as pale takes a breath of colour, from its picture, else from the wallpaper, unless the picture stands out by itself.
    { Rgb rim_{}, tone{}; const bool faint = borrowed || (icon.there && rimOf(icon, rim_) && light(rim_) > 23); if (faint && light(m.face) > 23 && under > 21) { if (!(icon.there && ownHue(icon.dot, Icon::Row * Icon::Row, tone))) { tone = ground.mean(); const float y = light(tone), d = std::max(hue(tone), 1.f), k = std::min(8.f, 12 / d); tone = {clampf(y + (tone.r - y) * k, 0, 31), clampf(y + (tone.g - y) * k, 0, 31), clampf(y + (tone.b - y) * k, 0, 31)}; }
        tone = tone * (31 / std::max({tone.r, tone.g, tone.b, 1.f})); Rgb c = mix(tone, {31, 31, 31}, .42f); { const float d = hue(c), y = light(c); if (d > 9) { const float k = 9 / d; c = {y + (c.r - y) * k, y + (c.g - y) * k, y + (c.b - y) * k}; } } const float y = light(c); if (y > 24.5f) c = c * (24.5f / y); else if (y < 21.5f) c = mix(c, {31, 31, 31}, (21.5f - y) / (31 - y)); const float night = m.night; m = lookOf(c, under); m.night = night; } }
    if (!coloured) return m;
    const float soft = mix(.50f, .20f, strong), most = mix(11, 18.5f, strong); Rgb c = mix(own, {31, 31, 31}, soft); { const float d = hue(c), y = light(c); if (d > most) { const float k = most / d; c = {y + (c.r - y) * k, y + (c.g - y) * k, y + (c.b - y) * k}; } const float b = light(c); if (b > 27) c = c * (27 / b); }   // as strong for every hue: it covers a large board
    if (m.night > 0) c = c * (1 - .22f * m.night);                   // on a dark theme the inside is a lit room, not a lamp
    inside(m, c); m.pastel = 1 - strong; return m; }
constexpr int Bright = 176;                                            // up to here light falls on the face; from here to the lit edge
inline constexpr u8 Bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
#ifndef POP_COPY
#define POP_COPY(to, from, bytes) memcpy(to, from, bytes)        // whole words, both aligned to 4
#endif
inline void makeBoard(Board &b, Rgb face, Rgb lit, Rgb mid, Rgb dark, float pastel = 0) {   // pastel: its shade gets deeper in colour instead of grey
    const float one = Face / std::max({face.r, face.g, face.b, 1.f});   // the places that make one tone
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) b.pattern[y][x] = u16(Bayer[y][x] * one / 16);
    auto low = [](Rgb c) { auto q = [](float v) { return u16(clampf(v, 0, 31)); }; return u16(0x8000 | q(c.r) | q(c.g) << 5 | q(c.b) << 10); };
    const float top = std::max({face.r, face.g, face.b, 1.f}); const Rgb own{face.r / top, face.g / top, face.b / top};
    auto shaded = [&](float k) { if (k >= 1 || pastel <= 0) return face * k; const float t = (1 - k) * pastel, deep = std::min(1.f, 1.9f * t), up = k * (1 + .62f * t); return Rgb{face.r * up * mix(1, own.r, deep), face.g * up * mix(1, own.g, deep), face.b * up * mix(1, own.b, deep)}; };
    // The ramp in straight pieces, whole numbers in between: it is made while something flies. (Every place by itself in floats took five times as long, and is the same but for a shade here and there.)
    auto at = [&](int p) { return p <= 0 ? Rgb{0, 0, 0} : p <= Bright ? shaded(float(p) / Face) : mix(face * (float(Bright) / Face), lit * 1.05f, float(p - Bright) / (Lit - Bright)); };
    for (int i = 0; i <= Under; ++i) b.ramp[i] = low(Rgb{0, 0, 0});
    constexpr int End = 256 + Over - 1; const int step = pastel > 0 ? 8 : Face; Rgb a = at(0);
    for (int p = 0; p < End;) { const int q = p < Face ? std::min(p + step, int(Face)) : p < Bright ? int(Bright) : End; const Rgb z = at(q); const float per = 65536.f / float(q - p); s32 r = s32(a.r * 65536) + 6, g = s32(a.g * 65536) + 6, l = s32(a.b * 65536) + 6; const s32 dr = s32((z.r - a.r) * per), dg = s32((z.g - a.g) * per), dl = s32((z.b - a.b) * per);
        auto q5 = [](s32 v) { return u32(v < 0 ? 0 : v >> 16 > 31 ? 31 : v >> 16); }; for (++p; p <= q; ++p) { r += dr; g += dg; l += dl; b.ramp[Under + p] = u16(0x8000 | q5(r) | q5(g) << 5 | q5(l) << 10); } p = q; a = z; }
    b.lit = pack(lit.r, lit.g, lit.b); b.mid = pack(mid.r, mid.g, mid.b); b.dark = pack(dark.r, dark.g, dark.b); }
// A few colours for many: the ones a picture is laid out in, and what the borders of its dots mix to. A picture's own colours are looked up as they are; what
// they mix to by a coarse grid over all colours, sixteen steps each way: whatever falls into one of its cells is one colour, and none is searched for twice.
constexpr int Cells = 4096; inline u8 *cells = nullptr;                // working room of whoever runs this, for as long as one picture is laid out
struct Colours { u16 *list; int most, count = 0; u16 asked[64]; u8 said[64];
    Colours(u16 *l, int m) : list(l), most(m) { for (u16 &a : asked) a = 0; memset(cells, 255, Cells); }
    int add(u16 c) { list[count] = c; return count++; }
    void first(const Icon &icon) {                               // a picture's own colours come before anything they mix to
        u32 last = 0; const int most16 = std::min(most, count + 24); for (u16 c : icon.dot) { if (!c || c == last) continue; last = c; int i = 0; while (i < count && list[i] != c) ++i; if (i == count && count < most16) add(c); } for (int i = count; i-- > 0;) cells[cell(list[i])] = u8(i); }
    static int cell(u32 c) { return int((c >> 1 & 15) | (c >> 2 & 0xF0) | (c >> 3 & 0xF00)); }
    POP_OWN int nearest(u32 c) const { const s32 R = c & 31, G = c >> 5 & 31, B = c >> 10 & 31; int best = 0; s32 far = 1 << 30; const u16 *const l = list; for (int i = 0; i < count; ++i) { const u32 o = l[i]; const s32 r = s32(o & 31) - R, g = s32(o >> 5 & 31) - G, b = s32(o >> 10 & 31) - B, d = r * r * 2 + g * g * 4 + b * b; if (d < far) { far = d; best = i; if (!d) break; } } return best; }
    int of(u16 c) { const int h = (c ^ c >> 5 ^ c >> 9) & 63; if (asked[h] == c) return said[h]; asked[h] = c; return said[h] = u8(nearest(c)); }
    int mixed(u16 c) { const int at = cell(c); if (cells[at] != 255) return cells[at]; if (count < most) return cells[at] = u8(add(c));   // all places taken: the cell next to it, then the nearest of all
        for (int by = 1; by < Cells; by <<= 4) { const int k = at / by & 15; if (k < 15 && cells[at + by] != 255) return cells[at] = cells[at + by]; if (k && cells[at - by] != 255) return cells[at] = cells[at - by]; } return cells[at] = u8(nearest(c)); } };
// Pixel art at any size: every dot of ours is the mean of just what it covers of the picture, which is twice as large by then (Icon::grow), so that a thin line is as strong everywhere and a slope is one.
struct Cut { u8 part[16][4]; s32 on; void set(float step) { on = s32(step * 131072 + .5f); const int o = on >> 8; for (int f = 0; f < 16; ++f) { const int a = f * 16 + 8, e = a + o; int done = 0, had = 0;   // part: how much of 8 a dot covers of the first four, that begins so many 16ths into one; step: dots of the picture for one
            for (int j = 0; j < 4; ++j) { done += std::max(0, std::min(e, (j + 1) * 256) - std::max(a, j * 256)); const int now = (done * 8 + o / 2) / o; part[f][j] = u8(now - had); had = now; } } }
    s32 begin(float middle) const { return s32((middle * 2 + 1) * 65536) - on / 2; } };              // of the dot whose middle lies there, in dots of the picture
// A row of n dots of it, the first one beginning at (x, y), each further one by (dx, dy), 65536ths of the grown picture's dots; laid out in `q` from place `base`. `under` where it is empty, or, with `leave`, nothing where it is wholly empty. only: what the card has there (FolderPopArt), greys: those colours.
POP_OWN inline void layRow(const Cut &across, const Cut &down, s32 x, s32 y, s32 dx, s32 dy, int n, u16 under, bool leave, Colours &q, int base, u8 *to, const u8 *only = nullptr, const u16 *greys = nullptr) {
    u32 last = 0; int said = 0; for (int i = 0; i < n; ++i, x += dx, y += dy) { const int own = only ? only[i] : 255; if (own < 64) { to[i] = u8(own); continue; }
        const int X = x >> 16, Y = y >> 16; const u8 *const w = across.part[x >> 12 & 15], *const h = down.part[y >> 12 & 15]; const bool out = X < -3 || Y < -3 || X > 65 || Y > 65, rim = X < 0 || Y < 0 || X > 62 || Y > 62;
        u32 sum = 0, blue = 0, one = 0; bool same = true, any = false; const u16 *r = grown + Y * Grown + X;
        if (!out) for (int j = 0; j < 4; ++j, r += Grown) if (h[j]) for (int k = 0; k < 4; ++k) if (w[k]) { u32 c = rim && (X + k < 0 || X + k > 65 || Y + j < 0 || Y + j > 65) ? 0 : r[k]; any |= c != 0; if (!c) c = under; same &= !one || c == one; one = c; const u32 m = u32(h[j] * w[k]); sum += (c & 31) * m | (c >> 5 & 31) * m << 16; blue += (c >> 10 & 31) * m; }
        if (!any) { if (leave) continue; one = under; same = true; } if (!same) one = 0x8000 | ((sum & 0xFFFF) + 32) >> 6 | ((sum >> 16) + 32) >> 6 << 5 | (blue + 32) >> 6 << 10;
        if (own != 255) { const u32 g = greys[own & 31], part = u32(own >> 5) - 1, m = (((one | one << 16) & 0x03E07C1F) * part + ((g | g << 16) & 0x03E07C1F) * (4 - part) + 0x00400802) >> 2 & 0x03E07C1F; one = 0x8000 | m | m >> 16; same = false; }
        if (one != last) { last = one; said = base + (same ? q.of(u16(one)) : q.mixed(u16(one))); } to[i] = u8(said); } }
// Its rows out of order, so that the places for mixed colours go to all of it alike and not to its upper end.
template <int N, class F> inline void rowsOf(F row) { static_assert(N % 17, "every row once"); for (int i = 0, j = 0; i < N; ++i) { row(j); j += 17; while (j >= N) j -= N; } }
constexpr float PictureSize = 30, PictureMiddle = -FrontHigh / 2 + .2f, LabelSize = 21.2f;
// What is stuck on the front: a picture that fills its square, or, for a folder without a picture of its own, the first picture found inside, once, on a white sheet.
constexpr float StuckSize = 24.6f, SheetRim = 1.7f;
inline void makeFront(Front &f, const Icon &icon, const Look &m, bool borrowed) {
    for (int y = 0; y < LeanHigh; ++y) memcpy(f.dots + y * 128, shades.front + y * LeanWide, LeanWide); f.light = -1; f.colours = 0; if (!icon.there) return;
    const bool square = borrowed || icon.full(); const float size = borrowed ? StuckSize : PictureSize, du = 2 * HalfWide / FrontAcross, dv = (FrontHigh + 1.2f) / FrontDown, one = 32 / size; Colours q{f.colour, 80}; u8 *const to = f.dots; const u16 board = pack(m.face.r, m.face.g, m.face.b), sheet = pack(30.7f, 30.6f, 30.2f);
    using namespace FolderPopArt; constexpr float Mid = -PictureMiddle; const float midU = FrontAcross / 2.f, midV = (FrontHigh - Mid) / dv, k = 1 / (1 - LeanU * LeanV), midX = LeanX + (midU - LeanU * midV) * k, midY = LeanY + (midV - LeanV * midU) * k;   // the middle of what is stuck on it, in dots of the tilted picture
    const int wide = int((size / 2 + (borrowed ? SheetRim : 0) + 1.31f) / du + 6), X = std::max(0, int(midX) - wide), W = std::min(LeanWide, int(midX) + wide) - X, high = int((size / 2 + (borrowed ? SheetRim : 0) + 1.31f) / dv + 5), Y = std::max(0, int(midY) - high), H = std::min(LeanHigh, int(midY) + high) - Y;
    const float x0 = X + .5f - midX, y0 = Y + .5f - midY, u0 = (x0 + LeanU * y0) * du, v0 = (y0 + LeanV * x0) * dv;   // the first dot's place from there, in the folder's own measure
    if (square) {                                                // a sheet with round corners, and a soft line round it that runs out into the board, longer below: it lies on it
        const float r = borrowed ? 3.6f : 2.8f, half = size / 2 + (borrowed ? SheetRim : 0); constexpr int Rings = 10; s32 up[Rings], down[Rings]; u8 dot[Rings]; int n = 0;   // rings from its edge: up to where, as a square, and with which colour
        auto ring = [&](float a, float b, Rgb c) { a = (r + a) * 256; b = (r + b) * 256; up[n] = s32(a * a); down[n] = s32(b * b); dot[n++] = u8(176 + q.add(pack(c.r, c.g, c.b))); };
        const Rgb line = m.face * .70f, white{30.7f, 30.6f, 30.2f}; if (borrowed) { ring(-.55f, -.55f, white); for (int i = 3; i-- > 0;) ring(-.185f * i, -.185f * i, mix(line, white, .25f + i * .25f)); } else ring(0, 0, line);
        for (int i = 1; i < 7; ++i) ring(.125f * i, .217f * i, mix(line, m.face, (i - 1) / 6.f));
        const int in = int((half - r) * 256), far = in + int((r + 1.31f) * 256); constexpr s32 One = 1 << 20; const s32 ux = s32(du * One), uy = s32(LeanU * du * One), vx = s32(LeanV * dv * One), vy = s32(dv * One);
        for (int y = 0; y < H; ++y) { s32 px = s32(u0 * One) + uy * y, py = s32(v0 * One) + vy * y; u8 *const row = to + (Y + y) * 128 + X; int k = n - 1;
            for (int x = 0; x < W; ++x, px += ux, py += vx) { const int ax = (std::abs(px) >> 12) - in, ay = (std::abs(py) >> 12) - in; if (ax + in >= far || ay + in >= far) continue; const s32 *const end = py > 0 ? down : up; const s32 d = (ax > 0 ? ax * ax : 0) + (ay > 0 ? ay * ay : 0); if (d >= end[n - 1]) continue; while (k > 0 && d < end[k - 1]) --k; while (d >= end[k]) ++k; row[x] = dot[k]; } } }
    q.first(icon); icon.grow(square && !borrowed); Cut across, down; across.set(du * one); down.set(dv * one);
    const u16 under = borrowed ? sheet : square ? pack(m.face.r * .8f, m.face.g * .8f, m.face.b * .8f) : board; const s32 ax = across.begin(u0 * one + 16), ay = down.begin(v0 * one + 16), uy = s32(LeanU * across.on), vx = s32(LeanV * down.on);
    for (int i = 0, j = 0; i < H; ++i) { layRow(across, down, ax + uy * j, ay + down.on * j, across.on, vx, W, under, true, q, 176, to + (Y + j) * 128 + X); j += 17; while (j >= H) j -= H; } f.colours = q.count; }
inline void makeCardBody(Cards &c) {                                // the back of a game, and the greys that they all share
    const float r = 74 * 31 / 255.f, g = 76 * 31 / 255.f, b = 84 * 31 / 255.f; for (int l = 0; l < Levels; ++l) { const float k = 1.12f - .045f * l; u16 *const p = c.pal[Held] + l * Tones; for (int i = 0; i < 24; ++i) { const float q = (.30f + .08f * i) * k; p[i] = pack(r * q, g * q + .3f, b * q); } for (int i = 0; i < 4; ++i) { const float q = k * (i == 0 ? .86f : i == 1 ? 1 : 1.05f); p[24 + i] = pack(26 * q, 21.6f * q, 11.2f * q); } for (int i = Greys; i < Tones; ++i) p[i] = p[12]; }
    for (int y = 0; y < CardDown; ++y) memcpy(c.dots[Held >> 1] + y * 128 + (Held & 1) * 64, shades.rear + y * CardAcross, CardAcross); }
inline void toneCard(Cards &c, int n, const u16 *list, int count) {   // its colours at every strength of light
    memcpy(c.pal[n], c.pal[Held], sizeof c.pal[n]); for (int l = 0; l < Levels; ++l) { const u32 k = u32(std::min(33 * 8, int((1.12f - .045f * l) * 1.03f * 256 + .5f))) >> 3; u16 *const p = c.pal[n] + l * Tones + Greys; for (int i = 0; i < count; ++i) { const u32 s = list[i]; if (k >= 32) { p[i] = u16(s); continue; } const u32 w = (((s | s << 16) & 0x03E07C1F) * k + 0x02004010u) >> 5 & 0x03E07C1F; p[i] = u16(0x8000 | w | w >> 16); } } }
inline void labelOn(Cards &c, int n, const Icon &icon, Colours &q) {   // place n: a white label with this picture
    const u16 white = pack(30.4f, 30.4f, 30.1f); q.add(white); q.first(icon); icon.grow(); u8 *const to = c.dots[n >> 1] + (n & 1) * 64;
    const float du = 2 * CardHalf / CardAcross, dv = CardHigh / CardDown, one = 32 / LabelSize; Cut across, down; across.set(du * one); down.set(dv * one); const s32 ax = across.begin((-CardHalf + .5f * du + LabelSize / 2) * one), ay = down.begin((.5f * dv - 2) * one);
    rowsOf<CardDown>([&](int y) { layRow(across, down, ax, ay + down.on * y, across.on, 0, CardAcross, white, false, q, Greys, to + y * 128, shades.card + y * CardAcross, c.pal[Held] + 3 * Tones); }); }
inline void makeCard(Cards &c, int n, const Icon &icon) {            // game n
    u16 list[Tones - Greys]; Colours q{list, Tones - Greys}; labelOn(c, n, icon, q); toneCard(c, n, list, q.count); c.folder[n] = c.alike = false; }
// `games` of them with one picture: the front has it already, so what looks out of the folder is plain, each in another tone of the folder's own colour. In the air they show it.
inline void makeAlike(Cards &c, int games, const Icon &icon, Rgb tone) {
    constexpr int Tints = 4, Edges = 3; u16 list[Tones - Greys]; Colours q{list, Tones - Greys}; for (int i = 0; i < Tints + Edges; ++i) q.add(0); labelOn(c, 1, icon, q);   // Edges: where the label's edge runs through a dot
    for (int y = 0; y < CardDown; ++y) { u8 tint[4]; for (int x = 0; x < 4; ++x) tint[x] = u8(Greys + std::min((y * 64 / CardDown * 16 + Bayer[y & 3][x] * 14) / 224, Tints - 1)); const u8 *const own = shades.card + y * CardAcross; for (int x = 0; x < CardAcross; ++x) c.dots[0][y * 128 + x] = own[x] == 255 ? tint[x & 3] : own[x] < 64 ? own[x] : u8(Greys + Tints + (own[x] >> 5) - 2); }
    static constexpr float Pale[2][3] = {{.52f, .30f, .68f}, {.34f, .20f, .46f}};
    for (int n = 0; n < games; ++n) { const Rgb a = mix(tone, {31, 31, 31}, Pale[light(tone) < 18][n % 3]), rim = rgbOf(c.pal[Held][3 * Tones + 5]); for (int i = 0; i < Tints; ++i) { const Rgb o = mix(a, {31, 31, 31}, .16f - .05f * i); list[i] = pack(o.r, o.g, o.b); } for (int i = 0; i < Edges; ++i) { const Rgb o = mix(rim, a, (i + 1) / 4.f); list[Tints + i] = pack(o.r, o.g, o.b); } toneCard(c, n, list, q.count); c.folder[n] = false; } c.alike = true; }
// A folder without a picture: two sheets stand well out of it (areas, no lines: a dot of the screen is nearly two of these). false: the board itself.
inline bool sheets(int x, float v, float front, int sheet, int shade, int &p) {
    constexpr float dv = CardHigh / 64; const bool rear = x >= 30;   // (x: of 64) const float top = front - dv * (rear ? 7.4f : 5.f); if (x < 5 || x > 58 || v < top || v >= front) return false;
    p = v > front - dv * 1.8f || (rear && x < 32 && v > front - dv * 5) ? shade : sheet; return true; }
// Entry n is a folder: the same board as the one it stands in, its inside in its own colour, its picture on the front.
inline void makeSmall(Cards &c, int n, const Icon &icon, const Look &m) {
    u8 *const to = c.dots[n >> 1] + (n & 1) * 64; u16 list[Tones - Greys]; Colours q{list, Tones - Greys}; q.first(icon); icon.grow(); const Rgb white{31, 31, 31};
    constexpr float dv = CardHigh / CardDown, du = 2 * CardHalf / CardAcross, Size = 17.5f; constexpr float Front = SmallTab + 3.6f;   // Front: the upper edge of its front board
    int face[8], in[6]; for (int i = 0; i < 8; ++i) { const Rgb o = m.face * (1.05f - .024f * i); face[i] = q.add(pack(o.r, o.g, o.b)); } for (int i = 0; i < 6; ++i) { const Rgb o = m.in * (.86f - .09f * i); in[i] = q.add(pack(o.r, o.g, o.b)); } const Rgb e = mix(m.face, white, .6f); const int lit = q.add(pack(e.r, e.g, e.b)), low = q.add(pack(m.dark.r, m.dark.g, m.dark.b));
    int sheet = 0, shade = 0; { sheet = q.add(pack(30.6f, 30.4f, 29.6f)); shade = q.add(pack(21, 21, 21.6f)); }
    for (int y = 0; y < CardDown; ++y) { const float v = (y + .5f) * dv; u8 *const row = to + y * 128;   // a row is one of four tones by turns, and what the sheets cover of it
        int tone[4]; for (int x = 0; x < 4; ++x) { const float b = Bayer[y & 3][x] / 16.f;
            tone[x] = v < Front ? in[std::clamp(int(v / Front * 5.4f + b - .4f), 0, 5)] : v < Front + dv * 1.1f ? lit : y > CardDown - 2 ? low : face[std::clamp(int((v - Front) / (CardHigh - Front) * 7 + b), 0, 7)]; }
        for (int x = 0; x < CardAcross; ++x) row[x] = u8(Greys + tone[x & 3]);
        if (v < Front) { constexpr int From[4] = {5, 30, 32, 59}; for (int k = 0; k < 3; ++k) { int p; if (sheets(From[k], v, Front, sheet, shade, p)) memset(row + From[k] * CardAcross / 64, Greys + p, size_t(From[k + 1] * CardAcross / 64 - From[k] * CardAcross / 64)); } } }
    if (icon.there) { constexpr int W = int(Size / du) + 3, H = int(Size / dv) + 3, X = (CardAcross - W) / 2, Y = int((Front + (CardHigh - Front - Size) / 2) / dv) - 1; static_assert(W <= CardAcross && Y >= 0 && Y + H <= CardDown, "the picture leaves the small front"); const float one = 32 / Size; const u16 board = pack(m.face.r, m.face.g, m.face.b);
        Cut across, down; across.set(du * one); down.set(dv * one); const s32 ax = across.begin(((X + .5f) * du - CardHalf + Size / 2) * one), ay = down.begin(-.5f * dv * one); rowsOf<H>([&](int j) { layRow(across, down, ax, ay + down.on * j, across.on, 0, W, board, true, q, Greys, to + (Y + j) * 128 + X); }); }
    toneCard(c, n, list, q.count); c.folder[n] = true; c.alike = false; c.rim[n][0] = pack(m.inDark.r, m.inDark.g, m.inDark.b); c.rim[n][1] = pack(m.inLit.r, m.inLit.g, m.inLit.b); c.rim[n][2] = pack(m.face.r, m.face.g, m.face.b); }
}
}
#pragma GCC pop_options

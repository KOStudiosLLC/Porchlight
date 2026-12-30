#pragma once
// The folder and its games as flat pieces, laid row by row straight onto the stage. Whole numbers throughout; each piece knows its two sides on
// every row, what stands in front is found first, and a dot that something hides is not drawn. A finished row goes over
// the theme's picture once, with the shadow (stageShadow.h) under it.
#include <cstring>
#include "folderPopArt.h"
#include "folderPopMotion.h"
#include "gameCaseRaster.h"
#include "stageCompose.h"
#include "stageShadow.h"
namespace FolderPop {
namespace {                                                          // one file has it, and nobody else
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int s32; typedef int16_t s16;
typedef u32 __attribute__((may_alias)) word;
static inline __attribute__((always_inline)) u32 turnedOver(u32 v) {      // ~v, worked out where it runs, so that the word itself is nowhere in the program
#ifdef __arm__
    asm("mvn %0, %0" : "+r"(v)); return v;
#else
    return ~v;
#endif
}
constexpr int Wide = GameCaseRaster::Width, Mid = GameCaseRaster::Height, Tall = Mid + 20, Pieces = 55, Corners = 20;   // down to the screen's last row: Mid rows of the stage, then the strip under it
#ifdef __arm__
#define POP_ARM __attribute__((target("arm")))
#else
#define POP_ARM
#endif
#ifndef POP_PART
#define POP_PART(n)                                                  // the measuring bench's marks
#endif
#ifndef POP_COUNT
#define POP_COUNT(spans, rows, wide)                                 // the same: how full the stores are
#endif
#define POP_OWN POP_ARM __attribute__((noinline))
#ifdef __arm__
#define POP_ROW POP_OWN __attribute__((section(".text.hot.folder")))  // what every row needs, side by side: together it has to fit the 8 KB instruction cache, with the shadow's own row. Scattered it costs 2 ms a picture
#define POP_OVER POP_OWN __attribute__((section(".text.hot.folder_over")))   // the same for a picture over the back that is kept: these lie side by side for themselves, and what they do not need lies elsewhere
#else
#define POP_ROW POP_OWN
#define POP_OVER POP_OWN
#endif
#define POP_BOTH inline __attribute__((always_inline))              // once in each of the two

// ---- colours. A board's material: its ramp from black over the face (160) to the lit edge (224), with room for its shade and for the screen's pattern.
constexpr int Face = 160, Lit = 224, Under = 150, Over = 80;
inline struct { const u8 *back, *front, *card, *rear, *soft; void all(const FolderPopArt::Shades &s) { back = s.back; front = s.front; card = s.card; rear = s.rear; soft = s.soft; } } shades{};   // unpacked by whoever runs this; front, card and rear only for as long as something is painted
struct Board { u16 ramp[Under + 256 + Over]; u16 pattern[4][4]; u16 lit, mid, dark; };
// The front with the folder's picture: 176 places of the ramp and 80 colours, in the four steps of a 2x2 pattern.
using FolderPopArt::FrontAcross, FolderPopArt::FrontDown, FolderPopArt::CardAcross, FolderPopArt::CardDown, FolderPopArt::LeanWide, FolderPopArt::LeanHigh; static_assert(LeanWide <= 128 && CardAcross <= 64);   // of 128 dots a row, and two cards share one
// Where the front's own dot (u, v) lies in its picture, which is made as tilted as the folder rests (FolderPopArt), in 65536ths; `at` 0: a way, not a place.
inline void leaned(s32 &u, s32 &v, int at) { using namespace FolderPopArt; constexpr float K = 65536 / (1 - LeanU * LeanV); constexpr s32 A = s32(K + .5f), B = s32(K * LeanU + .5f), C = s32(K * LeanV + .5f), X = s32(LeanX * 65536), Y = s32(LeanY * 65536);
    const s32 x = s32((int64_t(u) * A - int64_t(v) * B) >> 16), y = s32((int64_t(v) * A - int64_t(u) * C) >> 16); u = x + X * at; v = y + Y * at; }
struct Front { u8 dots[128 * LeanHigh]; u16 colour[80], pal[4][256]; int colours = 0, light = -1; };
constexpr float SmallTab = 3.4f;                                    // a folder in the folder: how far its tab stands up
constexpr int Levels = 16, Tones = 128, Greys = 28;                 // a card: greys and gold, then its label's own colours, at sixteen strengths of light
#ifndef POP_HELD
#define POP_HELD Most
#endif
constexpr int Held = POP_HELD;                                      // there are pictures for so many games
struct Cards { u8 dots[(Held + 2) / 2][128 * ((CardDown + 3) & ~3)]; u16 pal[Held + 1][Levels * Tones]; bool folder[Held], alike = false; u16 rim[Held][3]; };   // alike: several games with one picture: place 0 is plain, for the folder, place 1 has the picture, for the air; each has its own colours. Two side by side; the last place is the back that they all share. folder: a folder in the folder, its own shape; rim: its thickness, its lit edge, its outside
inline u16 pack(float r, float g, float b) { auto q = [](float v) { return u16(clampf(v + .5f, 0, 31)); }; return u16(0x8000 | q(r) | q(g) << 5 | q(b) << 10); }

struct alignas(4) Way { s16 x, y; };                                          // sixteenths of a dot
struct alignas(32) Piece { s32 u, v, ux, vx, uy, vy; const u8 *dots; const u16 *pal; const s16 *shade; const u16 (*pattern)[4]; Way *p; u16 plain; u8 kind, on, dark, n, top; };   // kind: 0 one colour, 1 a shadow lying on piece `on`, 2 a picture; p: its corners. What a row needs of it fills two lines of the cache
struct Span { u8 piece, a, e, how; u32 sides; };                    // dots [a, e] of a piece in one row; how: 16ths of the row it fills, or Dim
struct Plan { u8 o0, o1, spans; };                                  // a row: its widest whole stretch, how many spans
struct Bone { s32 m[9], o[3]; int cx, cy; };                       // a body on its way to the screen
struct Covered { s16 x[Tall][2]; bool valid = false; };
// The back board with its rim, its floor and the shadow that the whole folder throws, as one finished picture: none of it changes from one refresh to the next, and it was half of the work. Bit 15: a dot of its own; without it: how much the shadow takes there, of 32.
struct StandingBack { static constexpr int W = 136, H = 128, X = 28, Y = 22; alignas(4) u16 dot[H][W]; u8 from[H], own[H], end[H], to[H]; int foot, aRow; bool open; float yaw, tilt, roll; u32 of = 0, look, theme, serial, made = 0; };   // a row: its shadow, its own dots, its shadow; foot: the row that it is folded at; aRow: 256ths of a unit from row to row
struct Target { u16 *first, *second; const u16 *back0, *back1, *colours; const u16 *strip0, *strip1; Covered *covered; int stripRow = 256; StandingBack *keep = nullptr; u16 *line = nullptr; };   // the stage's corner, 256 dots a row; strip: what the rows under the stage hold without the folder

struct Tables { u16 inverse[257], nearer[512], fall[129];           // worked out once
    void learn() { for (int i = 0; i < 257; ++i) inverse[i] = i < 2 ? 65535 : 65536 / i; for (int i = 0; i < 512; ++i) nearer[i] = u16(16384 * Far / (Far + (i - 256) * .5f) + .5f); float e = 1; for (int i = 0; i < 129; ++i, e *= .93941306f) fall[i] = u16(e * 4096 + .5f); } };

// Nothing in it has to last from one picture to the next.
struct Drawer {
    Piece piece[Pieces]; Way corner[Pieces][Corners]; Span span[1408]; Plan plan[Tall]; static constexpr int Dim = 255; int count = 0;
    s16 inner[128], label[Most][64], air[Most][64]; int airs = 0, backs = 0, lift = 0, movedX = 0, movedY = 0; s32 squashed = 65536, deep = 0, dim_ = 0, lipQ = 0, till = Tall; bool keeps = false; const u8 *frontDots = nullptr; // till: the rows from here on are somebody else's just now
    // the outlines, row by row
    struct Sides { s16 l0, l1, r0, r1; };                          // where the left side enters and leaves the row, and the right side, in 64ths of a dot
    u32 pool[2304], *rows[Pieces], *spare; Sides wide[800]; int wides; u8 top[Pieces], end[Pieces], first[Pieces], last[Pieces]; int shield;
    struct Extent { s16 solid0, solid1; } extent[Tall];   // a row: where all is covered
    StageShadow::Shape shape;
    const u16 *inverse = nullptr, *nearer = nullptr, *fall = nullptr;
    int rowFirst = 0, rowEnd = 0, colFirst = 0, colEnd = 0;        // what has to be sent
    u32 seen = 0;                                                   // of the pieces as they lie: the same number, the same picture

    void with(const Tables &t) { inverse = t.inverse; nearer = t.nearer; fall = t.fall; }

#pragma GCC push_options
#pragma GCC optimize ("Os")   // seldom run: small, not fast
    // ---- from a body to the screen
    static Bone bone(const M &m, float dots, float cx, float cy) { Bone b; const float d = dots * 4096; const float q[9] = {m.x.x * d, m.y.x * d, m.z.x * d, m.x.y * d, m.y.y * d, m.z.y * d, m.x.z * 4096, m.y.z * 4096, m.z.z * 4096}; for (int i = 0; i < 9; ++i) b.m[i] = s32(q[i]); b.o[0] = s32(m.o.x * dots * 256); b.o[1] = s32(m.o.y * dots * 256); b.o[2] = s32(m.o.z * 64); b.cx = int(cx * 16); b.cy = int(cy * 16); return b; }
    POP_ARM Way way(const Bone &b, int x, int y, int z) const {   // x, y, z in 64ths of a unit
        const s32 X = ((b.m[0] * x + b.m[1] * y + b.m[2] * z) >> 10) + b.o[0], Y = ((b.m[3] * x + b.m[4] * y + b.m[5] * z) >> 10) + b.o[1]; s32 Z = ((b.m[6] * x + b.m[7] * y + b.m[8] * z) >> 12) + b.o[2] + 128 * 64;
        Z = Z < 0 ? 0 : Z > 254 * 64 ? 254 * 64 : Z; const u16 *t = nearer + (Z >> 5); const s32 k = t[0] - ((t[0] - t[1]) * (Z & 31) >> 5); return {s16(b.cx + ((X >> 2) * k >> 16)), s16(b.cy + ((Y >> 2) * k >> 16))}; }
    Piece &add(int kind) { const int at = count < Pieces ? count++ : Pieces - 1; Piece &p = piece[at]; p.p = corner[at]; p.kind = u8(kind); p.n = 0; p.on = 0; p.dark = 0; p.shade = nullptr; return p; }
    static void put(Piece &p, Way w) { if (p.n < Corners) p.p[p.n++] = w; }
    // A picture of w x h dots over the four corners a (its first dot), b (along its rows), c (down), d: laid straight, its middle right.
    static bool lay(Piece &p, Way a, Way b, Way c, Way d, int w, int h) {
        const int ax = (b.x - a.x) + (d.x - c.x), ay = (b.y - a.y) + (d.y - c.y), bx = (c.x - a.x) + (d.x - b.x), by = (c.y - a.y) + (d.y - b.y); const s32 area = ax * by - ay * bx; if (area > -2048 && area < 2048) return false;   // twice the edges; seen from the side: under two dots of it
        const float q = 65536.f * 32 / float(area), qw = q * w, qh = q * h; p.ux = s32(by * qw); p.uy = s32(-bx * qw); p.vx = s32(-ay * qh); p.vy = s32(ax * qh);
        const int mx = a.x + b.x + c.x + d.x, my = a.y + b.y + c.y + d.y;   // four times the middle: 64ths of a dot
        p.u = (w << 15) - s32((int64_t(p.ux) * (mx - 32) + int64_t(p.uy) * (my - 32)) >> 6); p.v = (h << 15) - s32((int64_t(p.vx) * (mx - 32) + int64_t(p.vy) * (my - 32)) >> 6); return true; }   // at the middle of the arena's first dot
    // The outline that a flat piece p (its corners in order) sweeps on its way to q: a board's or a card's thickness, seen from any side.
    POP_ARM void swept(Piece &to, const Way *p, const Way *q, int n) const {
        to.dark = 1; s32 dx = 0, dy = 0; for (int i = 0; i < n; ++i) { dx += q[i].x - p[i].x; dy += q[i].y - p[i].y; }
        s32 turn = 0; for (int i = 0; i < n; ++i) { const int j = i + 1 == n ? 0 : i + 1; turn += p[i].x * p[j].y - p[j].x * p[i].y; }
        auto far = [&](int i) { const int j = i + 1 == n ? 0 : i + 1; const s32 s = (p[j].x - p[i].x) * dy - (p[j].y - p[i].y) * dx; return turn > 0 ? s < 0 : s > 0; };
        const s32 long_ = (std::abs(dx) > std::abs(dy) ? std::abs(dx) : std::abs(dy)) / n, in = long_ <= 16 ? 256 : 4096 / long_;   // its near side: covered by the face itself, so a dot further in (the same edge laid twice was a dashed line)
        auto near = [&](int i) { return Way{s16(p[i].x + ((q[i].x - p[i].x) * in >> 8)), s16(p[i].y + ((q[i].y - p[i].y) * in >> 8))}; };
        bool was = far(n - 1); for (int i = 0; i < n; ++i) { const bool now = far(i); put(to, was ? q[i] : near(i)); if (now != was) put(to, now ? q[i] : near(i)); was = now; } }

    // ---- the pieces
    static constexpr int CreaseTone = 184 - 72, CreaseDark = 134 - 72;   // on the front's palettes, which begin at the ramp's place 72: 160 is the face itself, 224 the lit edge
    static constexpr int U(float v) { return int(v * 64 + (v < 0 ? -.5f : .5f)); }
    void strip(const Bone &b, u16 colour, int x0, int y0, int z0, int x1, int y1, int z1) { Piece &p = add(0); p.plain = colour; put(p, way(b, x0, y0, z0)); put(p, way(b, x1, y0, z0)); put(p, way(b, x1, y1, z1)); put(p, way(b, x0, y1, z1)); }
    void shadow(const Bone &b, int on, float x, float foot, float z, float roll, int dark) {   // of a card, lying in the plane z of the body b; foot: how high it stands
        const float s = sinD(roll), c = cosD(roll), hx = CardHalf / .80f, hy = CardHigh / 2 / .82f, my = -CardHigh / 2; Piece &p = add(1); p.dots = shades.soft; p.on = u8(on); p.dark = u8(dark); Way w[4];
        for (int i = 0; i < 4; ++i) { const float px = i & 1 ? hx : -hx, py = my + (i & 2 ? hy : -hy); w[i] = way(b, U(x + px * c - py * s), U(-foot + px * s + py * c), U(z)); }
        put(p, w[0]); put(p, w[1]); put(p, w[3]); put(p, w[2]); if (!lay(p, w[0], w[1], w[2], w[3], 32, 32)) --count; }
    static float lamb(V n, float amb, float k) { constexpr V light{.62109f, -.45079f, -.64112f}; return amb + k * std::max(0.f, dot(n, light)); }
    // A folder that stands in the folder: a small one, with its tab.
    void smallPieces(const Bone &b, V facing, const Cards &art, int i, const s16 *shade, bool lip) {
        static constexpr int CW = U(CardHalf), CH = U(CardHigh), CT = U(CardThick), S = CH - U(SmallTab); static const s16 Out[12][2] = {{-CW, -CH + U(1.5f)}, {-CW + U(1.5f), -CH}, {-CW + U(8.6f), -CH}, {-CW + U(11.4f), -S}, {CW - U(2), -S}, {CW - U(.6f), -S + U(.6f)}, {CW, -S + U(2)}, {CW, -U(1.4f)}, {CW - U(.4f), -U(.4f)}, {CW - U(1.4f), 0}, {-CW + U(1.4f), 0}, {-CW, -U(1.4f)}};
        Way f[12], r[12]; for (int k = 0; k < 12; ++k) { f[k] = way(b, Out[k][0], Out[k][1], -CT); r[k] = way(b, Out[k][0], Out[k][1], 0); }
        s32 area = 0; for (int k = 0; k < 12; ++k) { const int j = k == 11 ? 0 : k + 1; area += f[k].x * f[j].y - f[j].x * f[k].y; } const bool seen = area > 0;
        if (!lip) {   // in the air it turns every way: a board and its tab, each without a notch, or an outline that is followed row by row loses one of them
            static const s16 Body[9][2] = {{-CW, -S}, {CW - U(2), -S}, {CW - U(.6f), -S + U(.6f)}, {CW, -S + U(2)}, {CW, -U(1.4f)}, {CW - U(.4f), -U(.4f)}, {CW - U(1.4f), 0}, {-CW + U(1.4f), 0}, {-CW, -U(1.4f)}}, Tab[6][2] = {{-CW, -S + U(3)}, {-CW, -CH + U(1.5f)}, {-CW + U(1.5f), -CH}, {-CW + U(8.6f), -CH}, {-CW + U(11.4f), -S}, {-CW + U(11.4f), -S + U(3)}};
            const int side = seen ? -CT : 0; Way o[2][9], u[2][9]; const int n[2] = {9, 6}; for (int g = 0; g < 2; ++g) for (int k = 0; k < n[g]; ++k) { const s16 *const at = g ? Tab[k] : Body[k]; o[g][k] = way(b, at[0], at[1], side); u[g][k] = way(b, at[0], at[1], -CT - side); }
            const float l = lamb(seen ? facing : facing * -1, .78f, .36f); const u16 own = art.rim[i][2], edge = seen ? art.rim[i][0] : lit(own, l * .8f);
            for (int g = 0; g < 2; ++g) { Piece &p = add(0); p.plain = edge; swept(p, o[g], u[g], n[g]); }
            if (!seen) {   // from behind: the sheet's outside, a little darker toward the fold, and the crease of the big one
                for (int g = 0; g < 2; ++g) { Piece &p = add(0); p.plain = lit(own, l); for (int k = 0; k < n[g]; ++k) put(p, o[g][k]); }
                constexpr int In = U(.5f); strip(b, lit(own, l * .96f), -CW + In, -U(13.5f), 0, CW - In, -U(8), 0); strip(b, lit(own, l * .92f), -CW + In, -U(8), 0, CW - In, -U(3.6f), 0);
                strip(b, lit(own, l * .74f), -CW + In, -U(3.6f), 0, CW - In, -U(2.5f), 0); strip(b, lit(own, l * 1.07f), -CW + In, -U(2.5f), 0, CW - In, -U(1.6f), 0); return; }
            const s16 *const light = shade ? shade : evenly(l); for (int g = 0; g < 2; ++g) { Piece &p = add(2); if (!lay(p, way(b, -CW, -CH, -CT), way(b, CW, -CH, -CT), way(b, -CW, 0, -CT), way(b, CW, 0, -CT), CardAcross, CardDown)) { --count; return; }
                for (int k = 0; k < n[g]; ++k) put(p, o[g][k]); p.dots = art.dots[i >> 1] + (i & 1) * 64; p.pal = art.pal[i]; p.pattern = flat; p.on = 6; p.shade = light; }
            return; }
        { Piece &p = add(0); p.plain = art.rim[i][0]; swept(p, f, r, 12); } if (!seen) return;
        if (lip) { strip(b, art.rim[i][1], -CW + U(1.5f), -CH, -CT, -CW + U(8.6f), -CH, 0); strip(b, art.rim[i][1], -CW + U(11.4f), -S, -CT, CW - U(2), -S, 0); }
        Piece &p = add(2); if (!lay(p, way(b, -CW, -CH, -CT), way(b, CW, -CH, -CT), way(b, -CW, 0, -CT), way(b, CW, 0, -CT), CardAcross, CardDown)) { --count; return; }
        for (int k = 0; k < 12; ++k) put(p, f[k]); p.dots = art.dots[i >> 1] + (i & 1) * 64; p.pal = art.pal[i]; p.pattern = flat; p.on = 6; p.shade = shade ? shade : evenly(lamb(facing, .78f, .36f)); }
    static u16 lit(u16 c, float l) { return pack((c & 31) * l, (c >> 5 & 31) * l, (c >> 10 & 31) * l); }
    const s16 *evenly(float l) { s16 *s = air[airs < Most ? airs++ : Most - 1]; const int v = levelOf(l) * Tones; for (int k = 0; k < 64; ++k) s[k] = s16(v); return s; }
    void cardPieces(const Bone &b, V facing, const Cards &art, int i, const s16 *shade, bool lip) {
        if (art.folder[i]) { smallPieces(b, facing, art, i, shade, lip); return; }
        static constexpr int CW = U(CardHalf), CH = U(CardHigh), CT = U(CardThick), A = U(3), B = U(.88f), C = U(1.4f), D = U(.41f); static const s16 Out[12][2] = {{-CW, -CH + A}, {-CW + B, -CH + B}, {-CW + A, -CH}, {CW - A, -CH}, {CW - B, -CH + B}, {CW, -CH + A}, {CW, -C}, {CW - D, -D}, {CW - C, 0}, {-CW + C, 0}, {-CW + D, -D}, {-CW, -C}};
        Way f[12], r[12]; for (int k = 0; k < 12; ++k) { f[k] = way(b, Out[k][0], Out[k][1], -CT); r[k] = way(b, Out[k][0], Out[k][1], 0); }
        s32 area = 0; for (int k = 0; k < 12; ++k) { const int j = k == 11 ? 0 : k + 1; area += f[k].x * f[j].y - f[j].x * f[k].y; } const bool seen = area > 0;   // its label toward us
        const u16 *const pal = art.pal[seen ? i : Held]; { Piece &p = add(0); p.plain = art.pal[Held][2 * Tones + (seen ? 6 : 10)]; swept(p, f, r, 12); }
        if (seen && lip) strip(b, art.pal[Held][3 * Tones + 18], -CW + A, -CH, -CT, CW - A, -CH, 0);
        const int z = seen ? -CT : 0, x = seen ? CW : -CW; Piece &p = add(2); if (!lay(p, way(b, -x, -CH, z), way(b, x, -CH, z), way(b, -x, 0, z), way(b, x, 0, z), CardAcross, CardDown)) { --count; return; }
        for (int k = 0; k < 12; ++k) put(p, seen ? f[k] : r[k]); const int at = !seen ? Held : art.alike ? !lip : i; p.dots = art.dots[at >> 1] + (at & 1) * 64; p.pal = pal; p.pattern = flat; p.on = 6;
        p.shade = shade ? shade : evenly(lamb(seen ? facing : facing * -1, .78f, .36f)); }
    static int levelOf(float k) { return int(clampf((1.12f - k) * (1 / .045f) + .5f, 0, Levels - 1)); }
    static constexpr u16 flat[4][4] = {};
    static constexpr u16 four[4][4] = {{0, 512, 0, 512}, {768, 256, 768, 256}, {0, 512, 0, 512}, {768, 256, 768, 256}};

    void build(const Folder &f, const Board &face, const Board &in, Front &front, const Cards &cards, bool back = true) {   // back: false: it stands there already (StandingBack), its two faces are only what the games' shadows fall on
        count = airs = 0; movedX = f.kept.on ? f.movedX() : 0; movedY = f.kept.on ? f.movedY() : 0; squashed = s32(65536 / (1 - f.squash.x)); const float CX = CentreX + float(movedX), CY = CentreY + float(movedY); const M w = f.world(); const float size = f.big(), th = f.angle(), s = sinD(th), c = cosD(th), ajar = clampf(f.open.x, 0, 1); const M seenBy = Folder::turned(w); const Bone b = bone(seenBy, Dots * size, CX, CY); const V n = norm(w.z) * -1;
        static constexpr int HW = U(HalfWide), BH = U(BackHigh), TB = U(BackHigh + TabUp), TH = U(Thick), FH = U(FrontHigh);
        // the back board with its tab
        static const s16 Main[8][2] = {{-HW, 0}, {-HW, -BH + U(2)}, {-HW + U(2), -BH}, {HW - U(4.5f), -BH}, {HW - U(1.32f), -BH + U(1.32f)}, {HW, -BH + U(4.5f)}, {HW, 0}}, Tab[8][2] = {{-HW, -BH + U(5)}, {-HW, -TB + U(4.5f)}, {-HW + U(1.32f), -TB + U(1.32f)}, {-HW + U(4.5f), -TB}, {U(-11), -TB}, {U(-8.9f), -TB + U(.88f)}, {U(-5.2f), -BH}, {U(-5.2f), -BH + U(5)}};
        const float near = clampf(1 - th / 80, 0, 1), mouth = smooth((th - 10) / 26), lip = FrontHigh * c - 6; deep = s32(mouth * .16f * 4096); dim_ = s32(mouth * .50f * 4096); lipQ = s32(lip * 256);
        if (!back) { backs = 0; Piece &p = add(3); for (int i = 0; i < 7; ++i) put(p, way(b, Main[i][0], Main[i][1], 0)); Piece &q = add(3); for (int i = 0; i < 8; ++i) put(q, way(b, Tab[i][0], Tab[i][1], 0)); }
        else {
        Way a[8], z[8], ta[8], tz[8]; for (int i = 0; i < 7; ++i) { a[i] = way(b, Main[i][0], Main[i][1], 0); z[i] = way(b, Main[i][0], Main[i][1], TH); } for (int i = 0; i < 8; ++i) { ta[i] = way(b, Tab[i][0], Tab[i][1], 0); tz[i] = way(b, Tab[i][0], Tab[i][1], TH); }
        { const u16 side = w.x.z > 0 ? face.dark : face.lit; Piece &p = add(0); p.plain = side; swept(p, a, z, 7); Piece &q = add(0); q.plain = side; swept(q, ta, tz, 8); }   // the board's outside, as its front: it is one sheet
        strip(b, face.lit, -HW + U(3), -TB, 0, U(-11), -TB, TH); strip(b, face.lit, U(-4.8f), -BH, 0, HW - U(3), -BH, TH);
        // the narrow floor between the two, which holds them together: they are one sheet, folded twice
        { constexpr int Up = 0, Down = U(1.2f), Z0 = TH, Z1 = -U(Spine) - TH; const Way p4[4] = {way(b, -HW, Up, Z0), way(b, HW, Up, Z0), way(b, HW, Up, Z1), way(b, -HW, Up, Z1)}, q4[4] = {way(b, -HW, Down, Z0), way(b, HW, Down, Z0), way(b, HW, Down, Z1), way(b, -HW, Down, Z1)};
          Piece &p = add(0); p.plain = face.mid; swept(p, q4, p4, 4); strip(b, in.dark, -HW + U(.4f), 0, TH, HW - U(.4f), 0, -U(Spine)); }   // its inside is as dark as the back's foot, at rest too, and lies under the back's own edge
        const float l = lamb(n, .74f, .38f);
        { const int fold = int((.10f + .22f * near) * 4096), wideness = int(16 * 256 / (6 + 8 * near)), dim = dim_, L = int(l * 4096);
          for (int j = 0; j < 128; ++j) { const int h = (127 - j) * 129 + 64; int k = L; k = k * (4096 - (fold * fall[std::min(128, h * wideness >> 16)] >> 12)) >> 12; const int past = std::max(0, h - lipQ) * 372 >> 16; k = k * (4096 - deep - (dim * fall[std::min(128, past)] >> 12)) >> 12; inner[j] = s16(-(Face * (4096 - k) >> 12)); } }
        backs = count; { Piece &p = add(2); lay(p, way(b, -HW, -TB, 0), way(b, HW, -TB, 0), way(b, -HW, 0, 0), way(b, HW, 0, 0), 128, 128); p.dots = shades.back; p.pal = in.ramp + Under; p.shade = inner; p.pattern = in.pattern; Piece &q = add(2); { Way *const own = q.p; q = p; q.p = own; } for (int i = 0; i < 7; ++i) put(p, a[i]); for (int i = 0; i < 8; ++i) put(q, ta[i]); } }
        auto in_ = [&](const Card &k) { return (k.at == At::Pocket || k.at == At::Thrown) && !k.bare; };
        for (int i = 0; i < f.count; ++i) { const Card &k = f.card[i]; if (!in_(k)) continue; const float off = 1.2f + k.z0 + CardHigh / 2 * sinD(k.tip.x); shadow(b, backs, k.x.x - 1.5f - off * .45f, k.up.x, 0, k.roll.x, int(.36f * 64 / (1 + off / 22))); }
        auto fly = [&](bool over) { for (int d = Most - 1; d >= 0; --d) for (int i = 0; i < f.count; ++i) { const Card &k = f.card[i]; if (k.depth != d || !f.flying(k) || (k.f.s > 3) != over) continue; const M m = f.air(k); V n2 = norm(m.z) * -1; { const float cs = cosD(Pitch), sn = sinD(Pitch); n2 = {n2.x, n2.y * cs + n2.z * sn, n2.z * cs - n2.y * sn}; } cardPieces(bone(m, Dots, CentreX, CentreY), n2, cards, i, nullptr, false); } };
        fly(false);
        const int dark = int(mix(.26f, .55f, ajar) * 4096), pace = int(16 * 256 / (3 + 9 * ajar * .29f)); const float edge = FrontHigh * c - 4;
        for (int d = Most - 1; d >= 0; --d) for (int i = 0; i < f.count; ++i) { const Card &k = f.card[i]; if (k.depth != d || !in_(k)) continue; const M m = f.pocket(w, k); const V nk = norm(m.z) * -1; const int L = int(lamb(nk, .78f, .36f) * 4096), e = int((edge - k.up.x) * 256); s16 *const q = label[i];
            constexpr int Row = int(CardHigh * 256 / CardDown + .5f); for (int j = 0; j < CardDown; ++j) { const int h = (CardDown - 1 - j) * Row + Row / 2, past = std::max(0, h - e) * pace >> 16, v = L * (4096 - (dark * fall[std::min(128, past)] >> 12)) >> 12, at = (4588 - v + 92) / 184; q[j] = s16((at < 0 ? 0 : at >= Levels ? Levels - 1 : at) * Tones); }
            const Bone bk = bone(Folder::turned(m), Dots * size, CX, CY); cardPieces(bk, nk, cards, i, q, true); const int on = count - 1;
            for (int o = 0; o < f.count; ++o) { const Card &g = f.card[o]; if (g.depth >= d || !in_(g) || g.z0 <= k.z0 + 1) continue; shadow(bk, on, g.x.x - k.x.x - 1.8f, g.up.x - k.up.x - .8f, -CardThick, g.roll.x - k.roll.x, int(.34f * 64)); } }
        // the front board: it turns on the far edge of the narrow floor
        { static constexpr int A = U(5), B = U(1.46f), Low = U(1.2f), N = 8; static const s16 Out[N][2] = {{-HW, -FH + A}, {-HW + B, -FH + B}, {-HW + A, -FH}, {HW - A, -FH}, {HW - B, -FH + B}, {HW, -FH + A}, {HW, Low}, {-HW, Low}};   // round above, square where it is folded
          M m = seenBy; step(m, {0, 0, -Spine}); { const V y = m.y, z2 = m.z; m.y = y * c + z2 * s; m.z = z2 * c - y * s; } const Bone q = bone(m, Dots * size, CX, CY); Way o[N], i2[N]; for (int i = 0; i < N; ++i) { o[i] = way(q, Out[i][0], Out[i][1], -TH); i2[i] = way(q, Out[i][0], Out[i][1], 0); }
          { Piece &p = add(0); p.plain = w.x.z > 0 ? face.dark : face.lit; swept(p, o, i2, N); } strip(q, face.lit, -HW + U(4), -FH, -TH, HW - U(4), -FH, 0);
          lightFront(front, face, lamb(norm(w.y * s - w.z * c), .74f, .38f));
          Piece &p = add(2); lay(p, way(q, -HW, -FH, -TH), way(q, HW, -FH, -TH), way(q, -HW, Low, -TH), way(q, HW, Low, -TH), FrontAcross, FrontDown); leaned(p.u, p.v, 1); leaned(p.ux, p.vx, 0); leaned(p.uy, p.vy, 0); for (int i = 0; i < N; ++i) put(p, o[i]); p.dots = frontDots = front.dots; p.pal = front.pal[0]; p.pattern = four; p.on = 5;
          strip(q, front.pal[0][CreaseDark], -HW + U(.4f), -U(5.2f), -TH, HW - U(.4f), -U(4), -TH); strip(q, front.pal[0][CreaseTone], -HW + U(.4f), -U(4), -TH, HW - U(.4f), -U(2.9f), -TH); }   // the crease: a dark line, a light one under it
        fly(true);
        u32 h = 2166136261u; for (int i = 0; i < count; ++i) { const Piece &p = piece[i]; h = (h ^ u32(p.n | p.kind << 8 | p.plain << 12)) * 16777619u; for (int j = 0; j < p.n; ++j) h = (h ^ ((u32(p.p[j].x) & 0xFFFE) << 16 | (u32(p.p[j].y) & 0xFFFE))) * 16777619u; } h = (h ^ u32(front.light)) * 16777619u; seen = h ? h : 1;
    }
    static void lightFront(Front &f, const Board &m, float l) {    // the front's own palettes, when its light has changed
        const int want = int(l * 128 + .5f); if (f.light == want) return; f.light = want; const int off = -(Face * (128 - want) >> 7), by = m.pattern[1][0] + 1; const u32 k = u32(std::min(32, want * 33 >> 7));
        for (int t = 0; t < 4; ++t) { memcpy(f.pal[t], m.ramp + Under + 72 + off + (t * by >> 2), 176 * 2); for (int i = 0; i < f.colours; ++i) { const u32 c = f.colour[i], q = ((c | c << 16) & 0x03E07C1F) * k + (0x00200401u * u32(t * 8 + 4)) , r = (q >> 5) & 0x03E07C1F; f.pal[t][176 + i] = u16(0x8000 | r | r >> 16); } } }
    // ---- the outlines. A side is followed once a row; the share of a dot comes from where it enters and leaves the row.
#pragma GCC pop_options
    POP_OWN int behind(const Piece &r, int y0, int y1) const {       // the first row from which r lies wholly behind the front board (y1: nowhere)
        s32 a = r.p[0].x, b = a; for (int i = 1; i < r.n; ++i) { const s32 x = r.p[i].x; a = std::min(a, x); b = std::max(b, x); } a <<= 2; b <<= 2;
        auto hides = [&](int y) { if (y <= top[shield] || y >= end[shield] - 1) return false; const u32 q = rows[shield][y - top[shield]]; if (q >> 31) { const Sides &g = wide[q & 0xFFFF]; return g.l1 + 64 <= a && g.r0 - 64 >= b; } return int(q & 0x7FFF) <= a && int(q >> 15) - 128 >= b; };
        if (y1 - y0 < 2 || !hides(y1 - 1)) return y1; int no = y0 - 1, yes = y1 - 1; while (yes - no > 1) { const int m = (yes + no) >> 1; if (hides(m)) yes = m; else no = m; } return yes; }
    POP_OWN void outline(int k) {
        const Piece &r = piece[k]; int lo = 1 << 30, hi = -lo; for (int i = 0; i < r.n; ++i) { const int y = r.p[i].y; lo = std::min(lo, y); hi = std::max(hi, y); }
        int y0 = std::max(0, lo >> 4), y1 = std::min(Tall, (hi + 15) >> 4); top[k] = end[k] = 0; if (y1 <= y0) return; bool cut = false; if (shield >= 0 && k < shield) { const int y = behind(r, y0, y1); if (y < y1) { y1 = y; cut = true; } if (y1 <= y0) return; }
        if (spare + (y1 - y0) > pool + sizeof pool / 4) return;   // (never seen: more rows than any picture of it has)
        { const int e = std::min(hi, y1 << 4), a = std::max(lo, y0 << 4), one = y1 - y0 <= 1; first[k] = u8(one ? std::max(0, e - a) : ((y0 + 1) << 4) - a); last[k] = u8(cut ? 16 : one ? first[k] : e - ((y1 - 1) << 4)); }
        Sides near[Tall]; { word *q = (word *)near; for (int y = y0; y < y1; ++y) { *q++ = 0x80007FFF; *q++ = 0x80007FFF; } }   // on the stack: every piece starts it anew
        s32 turn = 0; for (int i = 0; i < r.n; ++i) { const int j = i + 1 == r.n ? 0 : i + 1; turn += (r.p[i].x * r.p[j].y - r.p[j].x * r.p[i].y) >> 4; }
        for (int i = 0; i < r.n; ++i) { const int j = i + 1 == r.n ? 0 : i + 1; int ax = r.p[i].x, ay = r.p[i].y, bx = r.p[j].x, by = r.p[j].y; if (ay == by) continue; const bool left = (ay > by) == (turn > 0); if (ay > by) { std::swap(ax, bx); std::swap(ay, by); }
            int f = ay >> 4, e = (by - 1) >> 4; if (e < y0 || f >= y1) continue; const int h = by - ay, g = h <= 256 ? ((bx - ax) * inverse[h]) >> 4 : ((bx - ax) << 12) / h, st = g << 4;   // g: 1/65536 dots a sixteenth of a row
            int x = ax << 12, n = x + g * (((f + 1) << 4) - ay); if (f < y0) { n += st * (y0 - f); x = n - st; f = y0; } const int to = std::min(e, y1 - 1); s16 *q = left ? &near[f - y0].l0 : &near[f - y0].r0; const int stop = bx << 12; auto c = [](s32 v) { v >>= 10; return v < -64 ? -64 : v > (Wide + 1) * 64 ? (Wide + 1) * 64 : v; }; s32 xc = c(x);
            for (int y = f; y <= to; ++y, q += 4) { if (y == e) n = stop; const s32 nc = c(n); if (xc < nc) { if (xc < q[0]) q[0] = s16(xc); if (nc > q[1]) q[1] = s16(nc); } else { if (nc < q[0]) q[0] = s16(nc); if (xc > q[1]) q[1] = s16(xc); } xc = nc; n += st; } }
        top[k] = u8(y0); end[k] = u8(y1); rows[k] = spare; const bool body = !r.kind && r.dark;
        for (int y = y0; y < y1; ++y) { const Sides &w = near[y - y0]; const s32 l0 = w.l0, r1 = w.r1, l1 = w.l1, r0 = w.r0;
            if ((l1 - l0 <= 64 && r1 - r0 <= 64) || wides >= int(sizeof wide / sizeof *wide)) *spare++ = u32(((l0 + l1) >> 1) + 64) | u32(((r0 + r1) >> 1) + 64) << 15; else { Sides &q = wide[wides]; q.l0 = s16(l0); q.l1 = s16(l1); q.r0 = s16(r0); q.r1 = s16(r1); *spare++ = 0x80000000u | u32(wides++); }
            if (!body) continue;                                     // the boards and the cards as a whole: what they cover wholly
            Extent &x = extent[y]; const int i = std::max(0, (l1 + 63) >> 6), o = std::min(Wide, r0 >> 6); if (i >= o) continue;
            if (x.solid0 >= x.solid1) { x.solid0 = s16(i); x.solid1 = s16(o); } else if (x.solid0 <= o && x.solid1 >= i) { if (i < x.solid0) x.solid0 = s16(i); if (o > x.solid1) x.solid1 = s16(o); } else if (o - i > x.solid1 - x.solid0) { x.solid0 = s16(i); x.solid1 = s16(o); } } }

    // ---- a row
    struct Side { s32 a, b, k; void set(const u16 *inverse, s32 l0, s32 l1) { a = l0 << 10; b = l1 << 10; const s32 w = b - a; if (w < 65536) { a = ((a + b) >> 1) - 32768; b = a + 65536; k = 8192; } else { const u32 q = u32(w) >> 12; k = q <= 256 ? inverse[q] * 2 : inverse[q >> 4] >> 3; } }
        int at(s32 X) const { return X <= a ? 0 : X >= b ? 32 : ((X - a) >> 8) * k >> 16; } };
    static inline u16 over(u16 s, u16 d, int a) { const u32 S = (s | u32(s) << 16) & 0x03E07C1F, D = (d | u32(d) << 16) & 0x03E07C1F, m = (D + ((S - D) * u32(a) >> 5)) & 0x03E07C1F; return u16(m | m >> 16 | 0x8000); }
    struct Pen { const u8 *dots; const u16 *p[4]; u32 uv, by; };     // a picture is read with one counter: across it in the high half, down it in the low half, seven bits of dot and nine of fraction each
    static inline u16 dotOf(const Pen &q, u32 uv, int x) { return q.p[x & 3][(q.dots + ((uv & 0xFE00) >> 2))[uv >> 25]]; }
    POP_ROW static void soft(u16 *d, u8 *c, int share, u16 s) { if (share <= 0) return; const int was = *c; if (was >= 31) *d = share > 31 ? s : over(s, *d, share); else if (share > was) { *d = s; *c = u8(share > 31 ? 31 : share); } }
    static inline __attribute__((always_inline)) void bare(u16 *d, int share, u16 s) { if (share > 0) *d = share > 31 ? s : over(s, *d, share); }   // the same onto what is finished already: nobody has to know what is covered
    template <bool Cov> POP_BOTH void slope_(const Pen &q, u32 uv, const Sides &w, int x, int e, int how, u16 *d, u8 *c) const {   // dots [x, e] where a flat side runs through the row (how: 32 the left one, 64 the right), or a row it only partly fills
        Side L, R; if (how & 32) L.set(inverse, w.l0, w.l1); if (how & 64) R.set(inverse, w.r0, w.r1); s32 X = (x << 16) + 32768; const int part = how & 31;
        if constexpr (!Cov) {                                    // from dot to dot it is one step, the same all along the row
            constexpr s32 Full = 32 << 16; s32 l = how & 32 ? ((X - L.a) >> 8) * L.k : Full, r = how & 64 ? ((X - R.a) >> 8) * R.k : 0; const s32 lk = how & 32 ? L.k << 8 : 0, rk = how & 64 ? R.k << 8 : 0;
            for (u16 *t = d + x; x <= e; ++x, ++t, uv += q.by, l += lk, r += rk) { s32 v = l < Full ? l : Full; if (r > 0) v -= r; if (v < 4096) continue; const int share = (v >> 16) * part >> 4; bare(t, share, dotOf(q, uv, x)); }
            return; }
        for (; x <= e; ++x, X += 65536, uv += q.by) { int v = how & 32 ? L.at(X) : 32; if (how & 64) v -= R.at(X); v = v * part >> 4; if (v > 0) { if constexpr (Cov) soft(d + x, c + x, v, dotOf(q, uv, x)); else bare(d + x, v, dotOf(q, uv, x)); } } }
    static inline void clear(u32 *p, int n) { for (; n > 0; --n) { *p++ = 0; asm volatile(""); } }   // (left to itself the compiler makes a call of it)
    static inline void fill(u8 *c, int a, int e) { while (a < e && (a & 3)) c[a++] = 31; for (; a + 4 <= e; a += 4) *(word *)(c + a) = 0x1F1F1F1F; while (a < e) c[a++] = 31; }
    s32 POP_OWN fit(s32 &z, s32 by, int n, s32 high) const { constexpr s32 Low = 16384; const s32 e = std::clamp(s32(u32(z) + u32(by) * u32(n)), Low, high); z = std::clamp(z, Low, high); return n ? ((e - z) >> 8) * inverse[n] >> 8 : 0; }
    static inline s32 along(s32 z, s32 by, int n) { return s32(u32(z) + u32(by) * u32(n)); }   // (on the way there it may run over: the sum is right again)
    inline s32 fitted(s32 &z, s32 by, int n, s32 high) const { constexpr s32 Low = 16384; const s32 e = along(z, by, n); return ((z - Low) | (e - Low) | (high - z) | (high - e)) >= 0 ? by : fit(z, by, n, high); }
    // One span. What lies outside [o0, o1), the row's widest whole stretch, still has to be marked as covered.
    POP_ROW void slopeOn(const Pen &q, u32 uv, const Sides &w, int x, int e, int how, u16 *d, u8 *c) const { slope_<true>(q, uv, w, x, e, how, d, c); }
    POP_OVER void slopeOver(const Pen &q, u32 uv, const Sides &w, int x, int e, int how, u16 *d) const { slope_<false>(q, uv, w, x, e, how, d, nullptr); }
    template <bool Cov> POP_BOTH void slope(const Pen &q, u32 uv, const Sides &w, int x, int e, int how, u16 *d, u8 *c) const { if constexpr (Cov) slopeOn(q, uv, w, x, e, how, d, c); else slopeOver(q, uv, w, x, e, how, d); }
    template <bool Cov> POP_BOTH void stretch_(const Span &sp, int y, const Plan &row, u16 *d, u8 *c) const {
        const Piece &p = piece[sp.piece]; const int a = sp.a, e = sp.e;
        if (!Cov && !p.kind && !(sp.sides >> 31) && sp.how == 16 && e - a < 16) {   // the rim of a game, a few dots of one colour: half of all spans are such
            const int l = int(sp.sides & 0x7FFF) - 64, r = int(sp.sides >> 15) - 64, i0 = (l + 63) >> 6, i1 = r >> 6; if (i0 < i1 && i0 <= e && i1 > a) { const u16 s = p.plain; int x = a; if (x < i0) { bare(d + x, 32 - ((l & 63) >> 1), s); x = i0; } const int to = std::min(e + 1, i1); for (; x < to; ++x) d[x] = s; if (x <= e) bare(d + x, (r & 63) >> 1, s); return; } }
        Sides w; if (sp.sides >> 31) w = wide[sp.sides & 0xFFFF]; else { w.l0 = w.l1 = s16(int(sp.sides & 0x7FFF) - 64); w.r0 = w.r1 = s16(int(sp.sides >> 15) - 64); }
        Pen q; q.uv = q.by = 0; if (p.kind) { const int n = e - a, r = y - p.top; s32 u = along(along(p.u, p.uy, r), p.ux, a), v = along(along(p.v, p.vy, r), p.vx, a); const s32 hu = (p.on == 6 ? CardAcross << 16 : p.on == 5 ? LeanWide << 16 : 128 << 16) - 8192, hv = (p.on == 6 ? CardDown << 16 : p.on == 5 ? LeanHigh << 16 : 128 << 16) - 8192; const s32 ux = fitted(u, p.ux, n, hu), vx = fitted(v, p.vx, n, hv);
            q.uv = (u32(u) << 9 & 0xFFFF0000) | u32(v) >> 7; q.by = (u32(ux) << 9 & 0xFFFF0000) + u32(vx >> 7); q.dots = p.dots; const u16 *const base = p.pal + (p.shade ? p.shade[u32(v + (vx * n >> 1)) >> 16 & 127] : 0), *const by = p.pattern[y & 3]; for (int i = 0; i < 4; ++i) q.p[i] = base + by[i]; }
        else { q.dots = Nothing; q.p[0] = q.p[1] = q.p[2] = q.p[3] = &p.plain; }
        const int i0 = w.l0 == w.l1 ? (w.l0 + 63) >> 6 : (w.l1 + 63) >> 6, i1 = w.r0 >> 6; int x = a; if (!(i0 < i1 && sp.how >= 16 && i0 <= e && i1 > a)) { slope<Cov>(q, q.uv, w, x, e, 96 | sp.how, d, c); return; }
        if (x < i0) { if (w.l0 == w.l1) { if constexpr (Cov) soft(d + x, c + x, 32 - ((w.l0 & 63) >> 1), dotOf(q, q.uv, x)); else bare(d + x, 32 - ((w.l0 & 63) >> 1), dotOf(q, q.uv, x)); } else slope<Cov>(q, q.uv, w, x, i0 - 1, 32 | 16, d, c); q.uv += q.by * u32(i0 - x); x = i0; }
        const int to = std::min(e + 1, i1); int m = to - x;
        if (m > 0) { if (Cov && (x < row.o0 || to > row.o1)) fill(c, x, to); u16 *t = d + x;
            if (!p.kind) { const u32 two = p.plain * 0x10001u; if ((uintptr_t)t & 2) { *t++ = p.plain; --m; } word *o = (word *)t; for (; m >= 8; m -= 8, o += 4) { o[0] = two; o[1] = two; o[2] = two; o[3] = two; } for (; m >= 2; m -= 2) *o++ = two; if (m > 0) *(u16 *)o = p.plain; }
            else { const u16 *const P0 = q.p[x & 3], *const P1 = q.p[(x + 1) & 3], *const P2 = q.p[(x + 2) & 3], *const P3 = q.p[(x + 3) & 3]; const u8 *const dots = q.dots; u32 uv = q.uv; const u32 by = q.by; int at = x;
                for (; m >= 4; m -= 4, t += 4, at += 4) { const int c0 = (dots + ((uv & 0xFE00) >> 2))[uv >> 25]; uv += by; const int c1 = (dots + ((uv & 0xFE00) >> 2))[uv >> 25]; uv += by; const u16 e0 = P0[c0], e1 = P1[c1]; const int c2 = (dots + ((uv & 0xFE00) >> 2))[uv >> 25]; uv += by; t[0] = e0; t[1] = e1; const int c3 = (dots + ((uv & 0xFE00) >> 2))[uv >> 25]; uv += by; const u16 e2 = P2[c2], e3 = P3[c3]; t[2] = e2; t[3] = e3; }
                for (; m > 0; --m, ++at) { *t++ = dotOf(q, uv, at); uv += by; } q.uv = uv; }
            x = to; }
        if (x <= e) { if (w.r0 == w.r1) { if constexpr (Cov) soft(d + x, c + x, (w.r0 & 63) >> 1, dotOf(q, q.uv, x)); else bare(d + x, (w.r0 & 63) >> 1, dotOf(q, q.uv, x)); } else slope<Cov>(q, q.uv, w, x, e, 64 | 16, d, c); } }
    POP_ROW void stretchOn(const Span &sp, int y, const Plan &row, u16 *d, u8 *c) const { stretch_<true>(sp, y, row, d, c); }
    POP_OVER void stretchOver(const Span &sp, int y, u16 *d) const { stretch_<false>(sp, y, Plan{}, d, nullptr); }
    static constexpr u8 Nothing[4] = {};
    // The shadow one card throws on what stands behind it: a soft mask, 32 x 32, laid over dots that are there already.
    POP_OVER void darken(const Span &sp, int y, u16 *d) const { const Piece &p = piece[sp.piece]; const int a = sp.a, e = sp.e, r = y - p.top; static const u32 By[4] = {0x0A020800, 0x060E040C, 0x09010B03, 0x050D070F}; const int n = e - a; s32 u = along(along(p.u, p.uy, r), p.ux, a), v = along(along(p.v, p.vy, r), p.vx, a); constexpr s32 High = (32 << 16) - 8192; const s32 ux = fitted(u, p.ux, n, High), vx = fitted(v, p.vx, n, High);
        u32 uv = (u32(u) << 11 & 0xFFFF0000) | u32(v) >> 5; const u32 by = (u32(ux) << 11 & 0xFFFF0000) + u32(vx >> 5), dark = p.dark; const u8 *const mask = p.dots; u32 B = By[y & 3]; if (a & 3) B = B >> ((a & 3) << 3) | B << (32 - ((a & 3) << 3));
        for (u16 *q = d + a, *const pe = d + e + 1; q != pe; ++q, uv += by, B = B >> 8 | B << 24) { const u32 s = (mask + ((uv & 0xF800) >> 6))[uv >> 27]; if (!s) continue; const u32 g = 32 - (((s * dark >> 3) + (B & 15)) >> 4); u32 D = *q; D = (D | D << 16) & 0x03E07C1F; D = (D * g >> 5) & 0x03E07C1F; *q = u16(D | D >> 16 | 0x8000); } }
    static inline __attribute__((always_inline)) void copy(word *to, const word *from, int pairs) {
#ifdef __arm__
        asm volatile("subs %2, %2, #4\n blo 2f\n1: ldmia %1!, {r3-r8, r12, lr}\n stmia %0!, {r3-r8, r12, lr}\n subs %2, %2, #4\n bhs 1b\n2: tst %2, #2\n ldmneia %1!, {r3-r6}\n stmneia %0!, {r3-r6}\n tst %2, #1\n ldmneia %1!, {r3-r4}\n stmneia %0!, {r3-r4}" : "+r"(to), "+r"(from), "+r"(pairs) : : "r3", "r4", "r5", "r6", "r7", "r8", "r12", "lr", "cc", "memory");
#else
        memcpy(to, from, size_t(pairs) * 8);
#endif
    }
    POP_OVER static void blocks(word *to, const word *from, int pairs) { copy(to, from, pairs); }   // (once, not at every place it is wanted)
    static inline u16 dim(u32 c, u32 s) { c = (c | c << 16) & 0x03E07C1F; c = (c * (32 - s) >> 5) & 0x03E07C1F; return u16(c | c >> 16 | 0x8000); }
    // A finished row over the theme's picture, words [x, e) of four dots: whole ones as blocks, bare ones as that picture, darker where the shadow falls, soft dots over it.
    POP_ROW static void finish(u16 *to, const u16 *from, const u16 *d, const u32 *cov, const u32 *sh, int x, int e) {
        while (x < e) { const u32 k = cov[x], g = sh[x]; word *const o = (word *)(to + 4 * x);
            if (k == 0x1F1F1F1F) { int z = x + 1; while (z < e && cov[z] == k) ++z; copy(o, (const word *)(d + 4 * x), z - x); x = z; continue; }
            const u16 *const b = from + 4 * x;
            if (!(k | g)) { int z = x + 1; while (z < e && !(cov[z] | sh[z])) ++z; copy(o, (const word *)b, z - x); x = z; continue; }
            if (!k) { o[0] = dim(b[0], g & 31) | u32(dim(b[1], g >> 8 & 31)) << 16; o[1] = dim(b[2], g >> 16 & 31) | u32(dim(b[3], g >> 24)) << 16; }
            else { u32 two = 0; const u16 *const q = d + 4 * x; u32 K = k, G = g; for (int t = 0; t < 4; ++t, K >>= 8, G >>= 8) { const int a = K & 31; u32 p; if (a == 31) p = q[t]; else { p = b[t]; if (G & 31) p = dim(p, G & 31); if (a) p = over(q[t], u16(p), a); } if (t & 1) o[t >> 1] = two | p << 16; else two = p; } }
            ++x; } }
    // A theme with its own colours: the row's covered dots in them.
    POP_OWN static void recolour(u16 *d, const u32 *cov, const u16 *colours, int x, int e) { for (; x < e; ++x) if (cov[x]) { u16 *const q = d + 4 * x; q[0] = StageCompose::mapped(q[0], colours); q[1] = StageCompose::mapped(q[1], colours); q[2] = StageCompose::mapped(q[2], colours); q[3] = StageCompose::mapped(q[3], colours); } }

    // ---- the picture: first what is seen of every piece in every row, from the front; then the rows, laid from the back
    POP_OWN void arrange(int lo, int hi) {
        struct Pending { u8 on; int a0, e0; Span *s; }; u8 list[Pieces]; Pending wait[8]; int many = 0, change = lo; Span *to = span; Span *const last_ = span + sizeof span / sizeof *span - 2 * Pieces;
        for (int y = lo; y < hi; ++y) { Span *const begin = to; int o0 = 0, o1 = 0, waits = 0;
            if (y >= change) { many = 0; change = Tall; for (int i = count - 1; i >= 0; --i) { const int a = top[i], e = end[i]; if (a >= e) continue; if (a > y) change = std::min(change, a); else if (y < e) { list[many++] = u8(i); change = std::min(change, e); } } }
            if (to < last_) for (int l = 0; l < many; ++l) { const int i = list[l], row = y - top[i]; const u32 q = rows[i][row]; int a, e, i0, i1; bool any;
                if (q >> 31) { const Sides &g = wide[q & 0xFFFF]; a = g.l0 >> 6; e = ((g.r1 + 63) >> 6) - 1; i0 = (g.l1 + 63) >> 6; i1 = g.r0 >> 6; any = g.l0 < g.r1; } else { const int ml = int(q & 0x7FFF) - 64, mr = int(q >> 15) - 64; a = ml >> 6; e = ((mr + 63) >> 6) - 1; i0 = (ml + 63) >> 6; i1 = mr >> 6; any = ml < mr; }
                if (a < 0) a = 0; if (e > Wide - 1) e = Wide - 1; if (i0 < 0) i0 = 0; if (i1 > Wide) i1 = Wide; const int part = !row ? first[i] : row == end[i] - top[i] - 1 ? last[i] : 16, kind = piece[i].kind; int b = 1, z = 0; any = any && a <= e;
                if (kind != 1) for (int k = 0; k < waits; ++k) if (wait[k].on == i || (wait[k].on == backs && i == backs + 1)) { wait[k].a0 = std::min(wait[k].a0, i0); wait[k].e0 = std::max(wait[k].e0, i1 - 1); }
                if (kind == 3) continue;                             // it lies there already, this only says where
                if (any && o1 > o0) { if (a >= o0 && a < o1) a = o1; if (e >= o0 && e < o1) e = o0 - 1; if (a < o0 && e >= o1) { b = o1; z = e; e = o0 - 1; } }
                if (any) { const u8 how = u8(kind == 1 ? Dim : part); Span *const s = to; if (a <= e) *to++ = {u8(i), u8(a), u8(e), how, q}; if (b <= z) *to++ = {u8(i), u8(b), u8(z), how, q}; if (kind == 1 && to > s) { if (waits < 8) { if (to - s < 2) *to++ = {u8(i), 1, 0, how, q}; wait[waits++] = {piece[i].on, Wide, -1, s}; } else to = s; } }
                if (kind == 1 || i1 <= i0 || part < 16) continue; if (o1 <= o0) { o0 = i0; o1 = i1; } else if (i0 <= o1 && i1 >= o0) { o0 = std::min(o0, i0); o1 = std::max(o1, i1); } else if (i1 - i0 > o1 - o0) { o0 = i0; o1 = i1; } }
            for (int k = 0; k < waits; ++k) for (int j = 0; j < 2; ++j) { Span &s = wait[k].s[j]; const int a = std::max<int>(s.a, wait[k].a0), e = std::min<int>(s.e, wait[k].e0); if (a <= e) { s.a = u8(a); s.e = u8(e); } else { s.a = 1; s.e = 0; } }   // a shadow lies only on what it falls on
            if (waits) { Span *keep = wait[0].s; for (const Span *s = keep; s < to; ++s) if (s->a <= s->e) *keep++ = *s; to = keep; }
            plan[y] = {u8(o0), u8(o1), u8(to - begin)}; }
        POP_COUNT(to - span, spare - pool, wides); }
    POP_OWN void outlines(int &lo, int &hi) {
        spare = pool; wides = 0; shield = -1; { word *q = (word *)extent; for (int y = 0; y < Tall; ++y) *q++ = Wide; } lo = Tall; hi = 0; int at = -1; for (int i = 0; i < count; ++i) if (piece[i].kind == 2 && piece[i].dots == frontDots) at = i;
        if (at >= 0) { outline(at); if (end[at] > top[at] && !keeps) shield = at; } for (int i = 0; i < count; ++i) { if (i != at) outline(i); if (top[i] < end[i]) { lo = std::min<int>(lo, top[i]); hi = std::max<int>(hi, end[i]); } piece[i].top = 0; } }
    POP_OWN void lay(const Target &t, int height, int lo, int hi) {
        POP_PART(4); lift = std::clamp((lo - 8) & ~3, 0, Tall - Mid);            // a folder on its way down is looked at that much lower: its shadow knows only so many rows
        shape.y0 = Mid; shape.y1 = 0; for (int y = 0; y < Mid; ++y) { const Extent &x = extent[y + lift]; shape.x0[y] = x.solid0; shape.x1[y] = x.solid1; if (x.solid0 < x.solid1) { shape.y0 = std::min(shape.y0, y); shape.y1 = y + 1; } }
        StageShadow::Falling<false> f; const bool falls = f.begin(shape, StageShadow::law(height, 4096, StageShadow::Behind)); const int s0 = falls ? f.top() + lift : 0, s1 = falls ? std::min(f.bottom(), Mid) + lift : 0;
        POP_PART(5); if (falls) rowsOf(t, lo, hi, s0, s1, &f); else rowsOf(t, lo, hi, 0, 0, nullptr); t.covered->valid = true; }
    POP_ROW void rowsOf(const Target &t, int lo, int hi, int s0, int s1, StageShadow::Falling<false> *f) {
        Covered &cov = *t.covered; const bool old = cov.valid; rowFirst = Tall; rowEnd = 0; colFirst = Wide; colEnd = 0; const Span *next = span;
        u32 line[Wide / 2], cw[Wide / 4 + 1], sh[Wide / 4]; clear(sh, Wide / 4); u16 *const d = (u16 *)line; u8 *const c = (u8 *)cw;
        for (int y = 0; y < till; ++y) {
            const bool dark = y >= s0 && y < s1 && f->open(y - lift, sh); int ua = dark ? shape.x0[y - lift] : Wide, ue = dark ? shape.x1[y - lift] : 0;
            const bool body = y >= lo && y < hi; const Span *const from = next; if (body) next += plan[y].spans; for (const Span *s = from; s < next; ++s) { if (s->a < ua) ua = s->a; if (s->e >= ue) ue = s->e + 1; }   // just what is laid: a label can stand a sixteenth of a dot over its card's edge
            s16 *const was = cov.x[y]; const int pa = old ? was[0] : 0, pe = old ? was[1] : Wide; was[0] = s16(ua); was[1] = s16(ua < ue ? ue : ua); if (pa < pe) { ua = std::min(ua, pa); ue = std::max(ue, pe); } if (ua >= ue) continue;
            ua >>= 2; ue = (ue + 3) >> 2; clear(cw + ua, ue - ua);
            if (body) { const Plan row = plan[y]; if (row.o0 < row.o1) fill(c, row.o0, row.o1); for (const Span *s = next; s-- != from;) { if (s->how == Dim) darken(*s, y, d); else stretchOn(*s, y, row, d, c); } }
            const u16 *const b0 = y < Mid ? t.back0 + y * 256 : t.strip0 + (y - Mid) * t.stripRow; if (t.colours && body) recolour(d, cw, t.colours, ua, ue); if (t.keep) keepRow(*t.keep, y, b0, d, c, sh, ua * 4, ue * 4); else finish(t.first + y * 256, b0, d, cw, sh, ua, ue); if (t.second) finish(t.second + y * 256, y < Mid ? t.back1 + y * 256 : t.strip1 + (y - Mid) * t.stripRow, d, cw, sh, ua, ue);   // the two pictures that the screen shows in turn
            if (dark) { const int a = shape.x0[y - lift] >> 2; clear(sh + a, ((shape.x1[y - lift] + 3) >> 2) - a); } if (y < rowFirst) rowFirst = y; rowEnd = y + 1; colFirst = std::min(colFirst, ua * 4); colEnd = std::max(colEnd, ue * 4); } }
    void draw(const Target &t, int height) { int lo, hi; POP_PART(3); outlines(lo, hi); POP_PART(6); arrange(lo, hi); lay(t, height, lo, hi); }
    // ---- the back as one finished picture, and everything else over it
    POP_OWN static void keepRow(StandingBack &k, int y, const u16 *b, const u16 *d, const u8 *c, const u32 *sh, int a, int e) {
        const int r = y - StandingBack::Y; if (r < 0 || r >= StandingBack::H) return; memset(k.dot[r], 0, sizeof k.dot[r]); a = std::max(a, int(StandingBack::X)); e = std::min(e, StandingBack::X + StandingBack::W); const u8 *const dark = (const u8 *)sh; u16 *const to = k.dot[r] - StandingBack::X; int l = e, m = a, o = e, p = a;
        for (int x = a; x < e; ++x) { const int v = c[x], g = dark[x] & 31; u16 q = u16(g); if (v >= 31) q = d[x]; else if (v) q = over(d[x], g ? dim(b[x], u32(g)) : b[x], v); to[x] = q; if (q) { l = std::min(l, x); m = x + 1; } if (q >> 15) { o = std::min(o, x); p = x + 1; } }
        if (l >= m) { k.from[r] = k.own[r] = k.end[r] = k.to[r] = 0; return; } if (o >= p) o = p = m; for (int x = o; x < p; ++x) if (!(to[x] >> 15)) to[x] = to[x] ? dim(b[x], to[x]) : u16(b[x] | 0x8000);
        k.from[r] = u8(l - StandingBack::X); k.own[r] = u8(o - StandingBack::X); k.end[r] = u8(p - StandingBack::X); k.to[r] = u8(m - StandingBack::X); }
    // Everything has been built, with its back: that is made now.
    POP_OWN void keep(StandingBack &k, const Target &t, int height, const Folder &f) {
        int lo, hi; keeps = true; outlines(lo, hi); keeps = false; const int all = count; count = backs + 2; arrange(lo, hi); count = all; for (int r = 0; r < StandingBack::H; ++r) k.from[r] = k.own[r] = k.end[r] = k.to[r] = 0;
        Covered none; for (int y = 0; y < Tall; ++y) none.x[y][0] = none.x[y][1] = Wide; none.valid = true; Target to = t; to.second = nullptr; to.covered = &none; to.keep = &k; lay(to, height, lo, hi);
        // What lies under its front now is seen when that opens. Below the fold the shadow goes on as in the row under it; beside the back, toward the light, there is next to none.
        int edge = 0, fold = 0; for (int r = 0; r < StandingBack::H; ++r) if (k.own[r] < k.end[r] && k.end[r] >= edge) { edge = k.end[r]; fold = r; }
        for (int r = StandingBack::H - 2; r >= 0; --r) { const bool own = k.own[r] < k.end[r]; u16 *const q = k.dot[r]; const u16 *const low = k.dot[r + 1]; const Extent &x = extent[r + StandingBack::Y];
            if (r < fold) { for (int i = k.end[r]; own && i < k.to[r]; ++i) q[i] = std::min<u16>(q[i], 1); continue; }
            const int l = std::max(own ? int(k.end[r]) : 0, x.solid0 - StandingBack::X), e = std::min(int(StandingBack::W), x.solid1 - StandingBack::X); if (l >= e) continue;
            for (int i = l; i < e; ++i) q[i] = low[i] >> 15 ? 0 : low[i]; const bool any = k.from[r] < k.to[r]; if (!own) k.from[r] = u8(any ? std::min<int>(k.from[r], l) : l); k.to[r] = u8(any ? std::max<int>(k.to[r], e) : e); if (!own) k.own[r] = k.end[r] = k.to[r]; }
        const Bone b = bone(Folder::turned(f.world()), Dots * f.big(), CentreX, CentreY); const Way foot = way(b, 0, 0, 0), high = way(b, 0, -U(BackHigh), 0); k.foot = (foot.y + 8) >> 4; k.aRow = int(BackHigh * 256 * 16) / std::max(16, foot.y - high.y); }
    struct Lies { const StandingBack *k; int x, foot; s32 squashed; int row(int y) const { const int r = k->foot - ((foot - y) * squashed >> 16) - StandingBack::Y; return r >= 0 && r < StandingBack::H && k->from[r] < k->to[r] ? r : -1; } };
    // Dots [a, e) of its row r onto the ground that lies in `to`; dark: how much of its inside the mouth takes, of 32.
    POP_OVER static void keptRow(const StandingBack &k, int r, int x0, u16 *to, int a, int e, int dark) {
        const u16 *const q = k.dot[r] - x0; const int o = std::max(a, x0 + k.own[r]), p = std::min(e, x0 + k.end[r]); int x = std::max(a, x0 + k.from[r]); const int z = std::min(e, x0 + k.to[r]);
        for (const int m = std::min(z, x0 + k.own[r]); x < m; ++x) if (q[x]) to[x] = dim(to[x], q[x]);
        if (o < p) { if (!dark) memcpy(to + o, q + o, size_t(p - o) * 2); else { int i = o; const u32 g = 32 - u32(dark); if (i & 1) { to[i] = dim(q[i], u32(dark)); ++i; }   // two at a time: red, blue and the other's green in one word
                constexpr u32 One = 0x03E07C1F; const u32 rest = turnedOver(0xFC1F07E0);   // (the other half, five bits down: written out, 0x03E0F81F would read as an address)
                for (; i + 2 <= p; i += 2) { const u32 v = q[i] | u32(q[i + 1]) << 16; *(word *)(to + i) = ((v & One) * g >> 5 & One) | ((v >> 5 & rest) * g & rest << 5) | 0x80008000u; } if (i < p) to[i] = dim(q[i], u32(dark)); } }
        for (x = std::max(x, x0 + k.end[r]); x < z; ++x) if (q[x]) to[x] = dim(to[x], q[x]); }
    int darkAt(const StandingBack &k, int r) const { if (k.open || !(deep | dim_)) return 0; const int h = (k.foot - StandingBack::Y - r) * k.aRow, past = std::max(0, h - lipQ) * 372 >> 16; const s32 v = 4096 - deep - (dim_ * fall[std::min(128, past)] >> 12); return std::clamp((4096 - v + 64) >> 7, 0, 31); }
    template <bool Cov> POP_BOTH void rowsOver_(const Target &t, const Lies &at, int lo, int hi) {   // Cov: a theme with its own colours
        static constexpr u32 Nil[Wide / 4] = {}; const StandingBack &k = *at.k; Covered &cov = *t.covered; const bool old = cov.valid; rowFirst = Tall; rowEnd = 0; colFirst = Wide; colEnd = 0; const Span *next = span; const int x0 = StandingBack::X + at.x;
        u32 line[Cov ? Wide / 2 : 1], cw[Cov ? Wide / 4 + 1 : 1]; u16 *const under = t.line, *const d = Cov ? (u16 *)line : under; [[maybe_unused]] u8 *const c = (u8 *)cw;   // straight onto what lies there: a theme with its own colours has them put on in between
        for (int y = 0; y < till; ++y) {
            const Span *const from = next; if (y >= lo && y < hi) next += plan[y].spans; int ua = Wide, ue = 0; for (const Span *s = from; s < next; ++s) { if (s->a < ua) ua = s->a; if (s->e >= ue) ue = s->e + 1; }
            const int r = at.row(y); if (r >= 0) { const int a = std::max(0, x0 + k.from[r]), e = std::min(Wide, x0 + k.to[r]); if (a < e) { ua = std::min(ua, a); ue = std::max(ue, e); Extent &x = extent[y]; const int i = std::max(0, x0 + k.own[r]), o = std::min(Wide, x0 + k.end[r]); if (i < o) { if (x.solid0 >= x.solid1) { x.solid0 = s16(i); x.solid1 = s16(o); } else if (x.solid0 <= o && x.solid1 >= i) { x.solid0 = s16(std::min<int>(x.solid0, i)); x.solid1 = s16(std::max<int>(x.solid1, o)); } } } }
            s16 *const was = cov.x[y]; const int pa = old ? was[0] : 0, pe = old ? was[1] : Wide; was[0] = s16(ua); was[1] = s16(ua < ue ? ue : ua); if (pa < pe) { ua = std::min(ua, pa); ue = std::max(ue, pe); } if (ua >= ue) continue;
            ua >>= 2; ue = (ue + 3) >> 2; if (y < rowFirst) rowFirst = y; rowEnd = y + 1; colFirst = std::min(colFirst, ua * 4); colEnd = std::max(colEnd, ue * 4);
            const u16 *const b0 = y < Mid ? t.back0 + y * 256 : t.strip0 + (y - Mid) * t.stripRow; int ha = ue, he = ue; Plan row{}; if (from < next) { row = plan[y]; if (row.o0 < row.o1) { ha = std::clamp((row.o0 + 3) >> 2, ua, ue); he = std::clamp(row.o1 >> 2, ha, ue); } }   // words [ha, he) lie wholly under what stands in front
            const int dark = r < 0 ? 0 : darkAt(k, r);
            const int oa = r < 0 ? 64 : (x0 + k.own[r] + 3) >> 2, oe = r < 0 ? 64 : (x0 + k.end[r]) >> 2;   // words [oa, oe) are all the back's own: no ground is seen there
            for (int half = 0; half < 2; ++half) { const int a = half ? he : ua, e = half ? ue : ha; if (a >= e) continue; const int m = std::clamp(oa, a, e), n = std::clamp(oe, m, e); if (a < m) blocks((word *)(under + 4 * a), (const word *)(b0 + 4 * a), m - a); if (n < e) blocks((word *)(under + 4 * n), (const word *)(b0 + 4 * n), e - n); if (r >= 0) keptRow(k, r, x0, under, a * 4, e * 4, dark); }
            u16 *const to = t.first + y * 256;
            if constexpr (Cov) { if (from < next) { clear(cw + ua, ue - ua); if (row.o0 < row.o1) fill(c, row.o0, row.o1); for (const Span *s = next; s-- != from;) { if (s->how == Dim) darken(*s, y, piece[s->piece].on == backs ? under : d); else stretchOn(*s, y, row, d, c); } recolour(d, cw, t.colours, ua, ue); finish(to, under, d, cw, Nil, ua, ue); continue; } }
            else for (const Span *s = next; s-- != from;) { if (s->how == Dim) darken(*s, y, d); else stretchOver(*s, y, d); }
            blocks((word *)(to + 4 * ua), (const word *)(under + 4 * ua), ue - ua); } }
    POP_ROW void rowsOn(const Target &t, const Lies &at, int lo, int hi) { rowsOver_<true>(t, at, lo, hi); }
    POP_OVER void rowsOver(const Target &t, const Lies &at, int lo, int hi) { rowsOver_<false>(t, at, lo, hi); }
    void drawOver(const Target &t, const StandingBack &k) { int lo, hi; outlines(lo, hi); arrange(lo, hi); lift = 0; const Lies at{&k, movedX, k.foot + movedY, squashed}; if (t.colours) rowsOn(t, at, lo, hi); else rowsOver(t, at, lo, hi); t.covered->valid = true; }
};
}
}

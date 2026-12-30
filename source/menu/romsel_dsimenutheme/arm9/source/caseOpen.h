#pragma once
// The case open. Three stiff pieces on two living hinges (lid, spine, base) as a real DS case has, each one convex and drawn
// back to front; the moulding inside is one baked picture a piece (caseInside.h). No depth plane.
#include "caseBody.h"
namespace CaseBody {
constexpr float Deg = float(M_PI) / 180;
struct Frame3 { V3 o, x, z; V3 operator()(V3 v) const { return V3{o.x, o.y + v.y, o.z} + x * v.x + z * v.z; } };
struct Panel { float x0, x1, zOut, zLip, rA, rB; };   // x0..x1 in its own frame; rA the corner radius at x0, rB at x1
inline int panelOutline(const Panel &p, float inset, P2 *o) {
    const float mx = (p.x0 + p.x1) / 2, hx = (p.x1 - p.x0) / 2; int k = 0; const float sx[4] = {1, 1, -1, -1}, sy[4] = {-1, 1, 1, -1};
    for (int c = 0; c < 4; ++c) { const float R = c < 2 ? p.rB : p.rA, r = std::max(.3f, R - inset), ox = mx + sx[c] * (hx - inset - r), oy = sy[c] * (57 - inset - r);
        for (int i = 0; i <= Arc; ++i) { const float a = (-90 + 90 * c + 90.f * i / Arc) * float(M_PI) / 180; o[k++] = {ox + r * cosine(a), oy + r * sine(a)}; } } return k; }
inline bool facing(P2 a, P2 b, P2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 0; }
inline void texture(uint16_t *s, const View &w, const Frame3 &f, const I2 *q, int n, V3 a, V3 du, V3 dv, const uint16_t *t, int tw, int th, bool film, const uint32_t *lanes = nullptr) {
    if (!t) { fill(s, q, n, lit(Shell, .7f * shaded)); return; }
    const V3 A = f(a), B = f(a + du), C = f(a + dv); dim = shaded; face(s, w, Surface{A, B + A * -1, C + A * -1, t, tw, th, lanes}, q, n, film); dim = 1; }
// One piece's corners, made once: the rim, the soft edge's inner line and what is painted inside and outside, 1/64 of a unit.
struct Cut { int16_t rx[Outline], ry[Outline], sx[Outline], sy[Outline], ix[Outline], iy[Outline], ox[Outline], oy[Outline]; float nx[Outline], ny[Outline]; Panel p; int zo, zb, zl;
    Cut(const Panel &q, float inside, float outside) : p(q) { P2 a[4][Outline]; const float in[4] = {0, .8f, inside, outside}; for (int k = 0; k < 4; ++k) panelOutline(q, in[k], a[k]); int16_t *X[4] = {rx, sx, ix, ox}, *Y[4] = {ry, sy, iy, oy}; for (int k = 0; k < 4; ++k) for (int i = 0; i < Outline; ++i) { X[k][i] = int16_t(a[k][i].x * 64); Y[k][i] = int16_t(a[k][i].y * 64); }
        for (int i = 0; i < Outline; ++i) { const int j = (i + 1) % Outline; const float ex = a[0][j].x - a[0][i].x, ey = a[0][j].y - a[0][i].y, el = std::max(.001f, sqrtf(ex * ex + ey * ey)); nx[i] = ey / el; ny[i] = -ex / el; }
        const float d = q.zOut > q.zLip ? 1.f : -1.f; zo = int(q.zOut * 64); zb = int((q.zOut - d * .9f) * 64); zl = int(q.zLip * 64); } };
// outer skin at zOut, open lip at zLip; `skin` paints what faces out, `in` what one sees from inside; both get the corners to paint in.
// Its body: the corners to paint in go into `on`; sees: its outer skin faces us. (Its three rings are off the stack again before it is painted, see around().)
__attribute__((noinline)) inline int pieceBody(uint16_t *s, Standing *m, const View &w, const Frame3 &f, const Cut &c, I2 *on, bool &sees) {
    const float d = c.p.zOut > c.p.zLip ? 1.f : -1.f; const V3 Rx = w.r(f.x), Ry{w.r.r[0].y, w.r.r[1].y, w.r.r[2].y}, out = w.r(f.z * d); Known *const k = knowing;
    if (!m) { sees = k->sees; memcpy(on, k->ring[3], sizeof k->ring[3]); return solid(s, m, k->ring[0], k->ring[1], k->ring[2], on, sees, c.nx, c.ny, Rx, Ry, sees ? out : out * -1.f, sees ? satin(out) * .62f : .38f, k->plain); }
    const Lens L(w, f.o, f.x, f.z); I2 near_[Outline], rim[Outline], far_[Outline];
    const int xa = int(c.p.x0 * 64), xb = int(c.p.x1 * 64), Y = 3648; const bool plain = turned(L.at(L.flat(xa, -Y), c.zo), L.at(L.flat(xb, -Y), c.zo), L.at(L.flat(xb, Y), c.zo)); sees = plain == ((d < 0) == (f.x.x * f.z.z - f.x.z * f.z.x > 0));   // plain: x runs clockwise as seen; a frame may be left-handed
    for (int i = 0; i < Outline; ++i) { const int o = plain ? i : Outline - 1 - i; const auto r = L.flat(c.rx[o], c.ry[o]);
        if (sees) { near_[i] = L.at(L.flat(c.sx[o], c.sy[o]), c.zo); rim[i] = L.at(r, c.zb); far_[i] = L.at(r, c.zl); on[i] = L.at(L.flat(c.ox[o], c.oy[o]), c.zo); }
        else { near_[i] = rim[i] = L.at(r, c.zl); far_[i] = L.at(r, c.zb); on[i] = L.at(L.flat(c.ix[o], c.iy[o]), int(c.p.zLip * 64)); } }
    { k->sees = sees; k->plain = plain; memcpy(k->ring[0], near_, sizeof near_); memcpy(k->ring[1], rim, sizeof rim); memcpy(k->ring[2], far_, sizeof far_); memcpy(k->ring[3], on, sizeof k->ring[3]); }
    return solid(s, m, near_, rim, far_, on, sees, c.nx, c.ny, Rx, Ry, sees ? out : out * -1.f, sees ? satin(out) * .62f : .38f, plain);
}
__attribute__((noinline)) inline void piece(uint16_t *s, Standing *m, const View &w, const Frame3 &f, const Cut &c, const Painter &skin, const Painter &in) {
    I2 on[Outline]; bool sees; const int ne = pieceBody(s, m, w, f, c, on, sees); paintedOn(on, ne, sees ? skin : in);
}
inline bool useVeil = true;   // off only to check that the picture is the same
// The corners between which a piece's face is painted, the one that looks at us.
__attribute__((noinline)) inline void faceOf(I2 *on, const View &w, const Frame3 &f, const Cut &c) {
    const Lens L(w, f.o, f.x, f.z); const float d = c.p.zOut > c.p.zLip ? 1.f : -1.f; const int xa = int(c.p.x0 * 64), xb = int(c.p.x1 * 64), Y = 3648;
    const bool plain = turned(L.at(L.flat(xa, -Y), c.zo), L.at(L.flat(xb, -Y), c.zo), L.at(L.flat(xb, Y), c.zo)), sees = plain == ((d < 0) == (f.x.x * f.z.z - f.x.z * f.z.x > 0));
    for (int i = 0; i < Outline; ++i) { const int o = plain ? i : Outline - 1 - i; on[i] = sees ? L.at(L.flat(c.ox[o], c.oy[o]), c.zo) : L.at(L.flat(c.ix[o], c.iy[o]), int(c.p.zLip * 64)); }
}
// Where the lid's painted face will lie: its plate, as the first pass found it. The pieces behind leave those dots out.
inline void veilOf(const Known &lid) { veiled = useVeil && lid.hole.y0 < lid.hole.y1; veil = &lid.hole; }
struct Inside { const uint16_t *base, *lidman, *spine, *card; const uint32_t *baseLanes = nullptr, *lidLanes = nullptr; };   // lidman: the lid as one looks into it, with the manual or without
inline Inside inside;
// The line round the chosen piece: the theme's accent (navSelectSheetView.cpp's rule), lifted towards white until the black tray carries it.
inline uint16_t lineColour = CaseBody::rgb(31, 15, 25);
// A colour stands out from the plastic by itself; a grey one only by being brighter than its highlights.
inline uint16_t lineOf(int r, int g, int b) { const int colour = std::max({r, g, b}) - std::min({r, g, b}), need = 19000 + std::max(0, 12 - colour) * 600; for (int k = 0; k < 32 && 299 * r + 587 * g + 114 * b < need; ++k) { r += (31 - r + 7) / 8; g += (31 - g + 7) / 8; b += (31 - b + 7) / 8; } return CaseBody::rgb(std::min(r, 31), std::min(g, 31), std::min(b, 31)); }
constexpr float Quiet = .1875f;   // how far the half that is not chosen steps into the shade: the choice never hangs on a colour alone
struct Spring { float x = 0, v = 0; void to(float t, float k, float c) { v += (t - x) * k - v * c; x += v; } };
struct OpenPose { float a; bool fast = false; CaseBody::Pose p; float raise[2] = {0, 0}, glow[2] = {0, 0}, quiet[2] = {0, 0}; };   // glow: the line round a piece (0: the manual, 1: the card); quiet: how far that choice puts the other half into the shade
inline float smooth(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); }
// The open case's pose from the closed one's, by the lid's angle: it turns square to the eye, tips a little further forward, steps back to fit, and rises while the lid is up.
inline void openFrom(OpenPose &o, const CaseBody::Pose &c) {
    const float u = o.a / 180, e = smooth(u * 1.15f), late = smooth((o.a - 80) / 100), y0 = c.yaw / Deg, to = roundf(y0 / 360) * 360; o.p = c; o.p.yaw = (y0 + (to - y0) * e) * Deg;
    o.p.tilt = c.tilt + ((-14 + 4.6f) * late + 2.6f * smooth(o.a / 60) * (1 - late)) * Deg; o.p.scale = c.scale * (1 - .18f * e); o.p.y = c.y + 2.5f * sine(u * float(M_PI));
}
struct OpenFrames { CaseBody::View w; CaseBody::Frame3 base, spine, lid; };
inline OpenFrames framesOf(const OpenPose &o) {
    const View w{rotation(o.p), o.p}; const float t = o.a * Deg, b = 90 * smooth((o.a - 40) / 140) * Deg; const float mid = 71 * smooth(o.a / 180);
    const Frame3 base{{mid, 0, 0}, {1, 0, 0}, {0, 0, 1}}; const V3 A{-64 + mid, 0, 6.2f}, S{-sine(b), 0, -cosine(b)}, B = A + S * 12.4f, L{cosine(t), 0, -sine(t)};
    const V3 Ln{-sine(t), 0, -cosine(t)};   // out of the lid's front cover
    const Frame3 spine{A, S, V3{-cosine(b), 0, sine(b)}}, lid{B + Ln * .8f, L, Ln};   // lid: x from the hinge, z out of its cover
    return {w, base, spine, lid};
}
// The card in its bed: its small shadow, its face, lifted a little and with the line round it when it is the one chosen.
constexpr int CardN = 10;
// The card's outline, 1/64 of a unit, G/1024 as large, moved by x, y and `wide` larger all round.
__attribute__((noinline)) inline void cardAt(I2 *to, const Lens &K, int G, int x0, int y0, int wide, int z) {
    static const int16_t c[CardN][2] = {{-1024, -1152}, {1024, -1152}, {1088, -1088}, {1088, 1088}, {1024, 1152}, {-896, 1152}, {-1024, 1088}, {-1088, 960}, {-1088, 768}, {-1088, -1088}};
    for (int i = 0; i < CardN; ++i) { const int x = c[i][0] * G >> 10, y = c[i][1] * G >> 10; to[i] = K.at(K.flat(x + x0 + (x > 0 ? wide : -wide), 1568 + y + y0 + (y > 0 ? wide : -wide)), z); }
}
__attribute__((noinline)) inline void cardShade(uint16_t *s, const Lens &K, int G, float r) {   // lifted, it is a little larger and its shadow falls further
    I2 sh[CardN]; cardAt(sh, K, G, int(-(.6f + r * .8f) * 64), int((.8f + r * 1.1f) * 64), 0, 0); fill(s, sh, CardN, rgb(2, 2, 3));
}
__attribute__((noinline)) inline void cardLine(uint16_t *s, const Lens &K, int G, int z, int wide) {
    I2 in[CardN], out[CardN]; cardAt(in, K, G, 0, 0, 64, z); cardAt(out, K, G, 0, 0, 64 + wide, z);
    for (int i = 0; i < CardN; ++i) { const int j = i + 1 == CardN ? 0 : i + 1; I2 e[4] = {in[i], out[i], out[j], in[j]}; if (!turned(e[0], e[1], e[2])) std::swap(e[1], e[3]); fill(s, e, 4, lineColour); }
}
inline void cardIn(uint16_t *s, const CaseBody::View &w, const CaseBody::Frame3 &base, const OpenPose &o) {
    if (!inside.card) return;
    const float r = o.raise[1], g = 1 + r * .05f; const int z = int(-r * 64), G = int(g * 1024), wide = o.glow[1] > .05f ? int(2.2f * 64 * o.glow[1]) : 0;
    const Lens K(w, base.o, base.x, base.z);
    cardShade(s, K, G, r);
    { I2 at[CardN]; cardAt(at, K, G, 0, 0, 0, z); texture(s, w, base, at, CardN, {-17 * g, 24.5f - 18 * g, -r}, {34 * g, 0, 0}, {0, 36 * g, 0}, inside.card, 32, 32, false); }
    if (wide) cardLine(s, K, G, z, wide);
}
// The line round the manual: six bars, so that it passes under the two clips.
inline void lineOnManual(uint16_t *s, const CaseBody::View &w, const CaseBody::Frame3 &lid, const OpenPose &o) {
    if (o.glow[0] <= .05f) return; const uint16_t pink = lineColour;
    const Lens K(w, lid.o, lid.x, lid.z); const float g = 2.3f * o.glow[0]; constexpr float e = 1, x0 = 12 - e, x1 = 116 + e, y1 = 51 + e; const float r[6][4] = {{x0 - g, -y1 - g, x1 + g, -y1}, {x0 - g, y1, x1 + g, y1 + g}, {x0 - g, -y1, x0, y1}, {x1, -y1, x1 + g, -41}, {x1, -22.6f, x1 + g, 25.6f}, {x1, 44, x1 + g, y1}};
    for (auto &b : r) { const int x0 = int(b[0] * 64), y0 = int(b[1] * 64), x1 = int(b[2] * 64), y1 = int(b[3] * 64); I2 q[4] = {K.at(K.flat(x0, y0), -448), K.at(K.flat(x1, y0), -448), K.at(K.flat(x1, y1), -448), K.at(K.flat(x0, y1), -448)}; if (!turned(q[0], q[1], q[2])) std::swap(q[1], q[3]); fill(s, q, 4, pink); }
}
struct OpenPlates { CaseBody::Hole base, lid; };
inline const Cut &baseCut() { static const Cut cut({-64, 64, 7, 0, 1.5f, 5}, .2f, 1.9f); return cut; }
inline const Cut &spineCut() { static const Cut cut({0, 12.4f, 1.f, -.8f, .6f, .6f}, .1f, .5f); return cut; }
inline const Cut &lidCut() { static const Cut cut({0, 128, 0, -7, 1.5f, 5}, .2f, 1.9f); return cut; }
inline void lidInside(uint16_t *s, const View &w, const Frame3 &lid, const I2 *on, const uint16_t *art) { texture(s, w, lid, on, Outline, {128, -57, -7}, {-128, 0, 0}, {0, 114, 0}, art, 128, 128, false, inside.lidLanes); }
inline void drawOpen(uint16_t *s, CaseBody::Standing *m, const OpenPose &o, const CaseBody::Art &art, OpenPlates *plates = nullptr) {   // twice for a picture: first where it will stand (m), then its dots (s), with what the first pass found
    knowing = known(0); edgesRoom = edgesMost - KnownWide;
    const OpenFrames f = framesOf(o); const View &w = f.w; const Frame3 &base = f.base, &spine = f.spine, &lid = f.lid;
    const Cut &cutBase = baseCut(), &cutSpine = spineCut(), &cutLid = lidCut(); constexpr float Y = 57;
    quick = o.fast; brightest = 1.05f; shaded = (.42f + .58f * smooth(o.a / 125)) * (1 - Quiet * o.quiet[0]);
    if (!m && o.a < 120) veilOf(*known(2));   // the lid hides much of the inside while it is still low
    if (plates) plateOf = &plates->base;
    piece(s, m, w, base, cutBase, [&](const I2 *) {}, [&](const I2 *on) { texture(s, w, base, on, Outline, {-64, -Y, 0}, {128, 0, 0}, {0, 2 * Y, 0}, inside.base, 128, 128, false, inside.baseLanes); cardIn(s, w, base, o); });
    shaded = .55f + .45f * smooth(o.a / 90); knowing = known(1);
    piece(s, m, w, spine, cutSpine, [&](const I2 *on) { texture(s, w, spine, on, Outline, {12.4f, -55.1f, 1}, {-12.4f, 0, 0}, {0, 110.2f, 0}, art.spine, 16, 128, true); }, [&](const I2 *on) { texture(s, w, spine, on, Outline, {12.4f, -Y, -.8f}, {-12.4f, 0, 0}, {0, 2 * Y, 0}, inside.spine, 16, 128, false); });
    shaded = 1 - Quiet * o.quiet[1]; veiled = false;
    if (plates) plateOf = &plates->lid;
    knowing = known(2);
    piece(s, m, w, lid, cutLid, [&](const I2 *on) { texture(s, w, lid, on, Outline, {1.4f, -55.6f, 0}, {125.2f, 0, 0}, {0, 111.2f, 0}, art.front, 128, 128, true, art.lanes); },
        [&](const I2 *on) { lidInside(s, w, lid, on, inside.lidman); lineOnManual(s, w, lid, o); });
    brightest = 9; quick = false; knowing = nullptr; edgesRoom = edgesMost;
}
// THE OPEN CASE AT REST IS DRAWN ONCE. After that a choice changes only three things: how dark each half is, the line, and the
// card's lift. So the picture without a choice is kept, and a half is laid down from it again, darker, with its line on top.
// Outside the two plates nothing changes: the rim, the spine, the shadow and the picture behind stay as they are.
// The tray is kept WITHOUT its card, which is laid on every time: so its empty bed is there when the card goes into the hand.
// Two dots at a time; `keep` of 32 (kept as sixteenths of a step, so that the grain can hide the steps).
CASE_BODY_ARM __attribute__((noinline)) inline void darker(uint16_t *d, const uint16_t *f, int n, uint32_t k0, uint32_t k1) {   // k0, k1: for the even and the odd dot, 32 is as it was
    const uint32_t M = 0x03E07C1F, N = 0x03E0F81F, half = 0x02004010, last = 0x02008010, solid = 0x80008000;
    if (uintptr_t(d) & 2) { const uint32_t c = *f++, x = (c | c << 16) & M; const uint32_t y = ((x * k1 + half) >> 5) & M; *d++ = uint16_t(y | y >> 16 | 0x8000); --n; }
    // both dots of a word share one strength; the next word has the other: a grain two dots wide is finer than the eye sees here
    uint32_t *w = (uint32_t *)d; const uint32_t *p = (const uint32_t *)f; uint32_t k = k0, other = k0 ^ k1;
    for (int c = n >> 1; c > 0; --c) { const uint32_t v = *p++; *w++ = (((v & M) * k + half) >> 5 & M) | (((v >> 5 & N) * k + last) & (N << 5)) | solid; k ^= other; }
    if (n & 1) { const uint32_t c = f[n - 1], x = (c | c << 16) & M; const uint32_t y = ((x * k + half) >> 5) & M; d[n - 1] = uint16_t(y | y >> 16 | 0x8000); }
}
struct OpenKept {
    static constexpr int W = 116, H = 110, SW = CaseBody::SW;   // one plate at its largest, zoom 1
    uint16_t px[2][W * H]; int16_t x0[2][CaseBody::SH], x1[2][CaseBody::SH]; int y0[2], y1[2], left[2]; int right[2], dark[2], line[2], lift, turn = 0; OpenFrames f; OpenPose at; bool valid = false;
    // `s` holds the open case without a choice and without its card, just drawn; `p`: where its plates lie. The card is still to be laid on (half 0).
    bool take(const uint16_t *s, const OpenPose &o, const OpenPlates &p) {
        valid = false; const CaseBody::Hole *h[2] = {&p.base, &p.lid};
        for (int k = 0; k < 2; ++k) { y0[k] = h[k]->y0; y1[k] = h[k]->y1; int l = SW, r = 0; for (int y = y0[k]; y < y1[k]; ++y) { x0[k][y] = h[k]->a[y]; x1[k][y] = h[k]->b[y]; if (x0[k][y] < x1[k][y]) { l = std::min<int>(l, x0[k][y]); r = std::max<int>(r, x1[k][y]); } } l &= ~1; left[k] = l; right[k] = r;
            if (r - l > W || y1[k] - y0[k] > H || y1[k] <= y0[k]) return false;
            for (int y = y0[k]; y < y1[k]; ++y) if (x0[k][y] < x1[k][y]) memcpy(px[k] + (y - y0[k]) * W + x0[k][y] - l, s + y * SW + x0[k][y], size_t(x1[k][y] - x0[k][y]) * 2); dark[k] = k - 1; line[k] = 0; }
        lift = 0; f = framesOf(o); at = o; return valid = true;
    }
    // One picture of the choice: the halves take turns, so a picture never pays for both; what stands as it should is left alone.
    // Says which half it laid down (0: the tray with the card, 1: the lid with the manual), or -1.
    int draw(uint16_t *s, const OpenPose &o) { for (int i = 0; i < 2; ++i) { turn ^= 1; if (half(s, o, turn)) return turn; } return -1; }
    bool changes(const OpenPose &o) const { for (int k = 0; k < 2; ++k) if (shade(o, k) != dark[k] || int(o.glow[1 - k] * 32 + .5f) != line[k] || (!k && int(o.raise[1] * 32 + .5f) != lift)) return true; return false; }   // draw() would lay one down
    void again() { dark[0] = dark[1] = -1; }   // something else stood on the plates: both halves are laid down whatever they were
    // Where the two clips lie on the screen (rows and columns, the ends not included).
    void clip(int i, int (&r)[4]) const { const CaseBody::Lens K(f.w, f.lid.o, f.lid.x, f.lid.z); const int y = i ? 93 : 18; const CaseBody::I2 a = K.at(K.flat(126 * 64, (y * 57 - 3648)), -448), b = K.at(K.flat(94 * 64, ((y + 20) * 57 - 3648)), -448);
        r[0] = std::min(a.y, b.y) >> 8; r[1] = (std::max(a.y, b.y) + 255) >> 8; r[2] = std::min(a.x, b.x) >> 8; r[3] = (std::max(a.x, b.x) + 255) >> 8; }
    static int shade(const OpenPose &o, int k) { return int(Quiet * 32 * 4 * o.quiet[k] + .5f); }
    bool half(uint16_t *s, const OpenPose &o, int k) {   // a half is dark when the other one is chosen
        const int want = shade(o, k), l = int(o.glow[1 - k] * 32 + .5f), up = k ? 0 : int(o.raise[1] * 32 + .5f);
        if (want == dark[k] && l == line[k] && (k || up == lift)) return false;
        dark[k] = want; line[k] = l; if (!k) lift = up; lay(s, o, k, true); return true;
    }
    void lay(uint16_t *s, const OpenPose &o, int k, bool piece) const {
        const uint32_t q = 128 - shade(o, k), a = q >> 2, b = q & 3;   // quarter steps: which dots of four take the lighter one
        for (int y = y0[k]; y < y1[k]; ++y) { const int l0 = x0[k][y], l1 = x1[k][y]; if (l0 >= l1) continue; static const uint8_t G[4][2] = {{0, 2}, {3, 1}, {2, 0}, {1, 3}}; const uint8_t *g = G[y & 3]; darker(s + y * SW + l0, px[k] + (y - y0[k]) * W + l0 - left[k], l1 - l0, a + (b > g[0]), a + (b > g[1])); }
        OpenPose p = at; p.glow[0] = o.glow[0]; p.glow[1] = o.glow[1]; p.raise[1] = o.raise[1];
        if (!piece) return;
        if (k) lineOnManual(s, f.w, f.lid, p); else { CaseBody::shaded = 1 - shade(o, 0) / 128.f; cardIn(s, f.w, f.base, p); CaseBody::shaded = 1; }
    }
    // Into `s`, which holds this case at rest: the same without piece `out` (0: the manual, 1: the card) and without a line. `was`: the stage,
    // where the case rests; it has the lid's rim, half dots that must not be mixed twice. `plain`: the lid without a manual.
    void without(uint16_t *s, const uint16_t *was, const OpenPose &o, int out, const uint16_t *plain) const {
        OpenPose b = o; b.glow[0] = b.glow[1] = b.raise[1] = 0; lay(s, b, 0, out != 1); if (out) { lay(s, b, 1, true); return; }
        I2 on[Outline]; faceOf(on, f.w, f.lid, lidCut()); veiled = false; hole->y0 = hole->y1 = 0; CaseBody::shaded = 1 - shade(o, 1) / 128.f; lidInside(s, f.w, f.lid, on, plain); CaseBody::shaded = 1;
        const int l = std::max(0, left[1] - 4), r = std::min(int(SW), right[1] + 4);
        for (int y = y0[1]; y < y1[1]; ++y) { const bool run = x0[1][y] < x1[1][y]; const int a = run ? x0[1][y] : r, c = run ? x1[1][y] : r; memcpy(s + y * SW + l, was + y * SW + l, size_t(a - l) * 2); memcpy(s + y * SW + c, was + y * SW + c, size_t(r - c) * 2); }
    }
};
}

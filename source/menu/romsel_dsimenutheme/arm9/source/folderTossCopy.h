#pragma once
// Finished pictures of folders ("stamps"), copied to any place, turn and size: for the way from one folder to the next, where several stand at once and
// none of them is painted anew. A stamp is 128 x 128 dots, one byte each: 0 nothing, 1 to 15 its shadow in sixteenths, from 16 on its own colours; it lies in
// blocks of 8 x 4 dots, a line of the cache each, so that a turned one costs hardly more than a straight one.
// Whole numbers throughout. (Taken over from the study, lanes/OM/folders/stampBlit.h, and proven there dot by dot: copy_test.cpp.)
#include <cstdint>
#include <cstring>
#ifndef STAMP_PART
#define STAMP_PART(n)
#endif
#ifndef STAMP_COPY
#define STAMP_COPY(to, from, bytes) memcpy(to, from, bytes)      // whole groups of 32 bytes, aligned like them or by 4
#endif
// STAMP_STRAIGHT(to, dots, y, a, e): dots a .. e of row y go onto the page (to) and onto the screen itself as well, in one go, while straight() says so; STAMP_BEHIND(y): until the beam has gone past the rows above y.
#ifdef STAMP_STRAIGHT
#define STAMP_LAY(y, a, from, bytes) laysRow(page, y, a, from, bytes)
#else
#define STAMP_LAY(y, a, from, bytes) STAMP_COPY(page + (y) * Wide + (a), from, bytes)
#define STAMP_BEHIND(y) ((void)0)
#endif
#include "nearLine.h"
namespace FolderToss {
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32;
#ifndef STAMP_LOW
#define STAMP_LOW 3                                              // so many more may lie under those that have a picture (folderToss.h, Rec::low)
#endif
#ifdef __arm__
#define STAMP_ARM __attribute__((target("arm"), noinline, optimize("O2")))
#else
#define STAMP_ARM
#endif
constexpr int Side = 128, Wide = 256, Tall = 172, Most = 3, Low = STAMP_LOW, Layers = Most + Low + 1;   // Most: finished pictures; the stage under the bar: rows 20 to 191
constexpr u32 OnesU = 0xF8600000u, OnesV = 0x079C0000u;               // a place: across in bits 18-20 and 23-26, down in 21-22 and 27-31, each over sixteen bits of parts of a dot (2-17). The other one's bits stand at one, so that a carry goes through them; what runs over falls off the top
#ifdef STAMP_STRAIGHT
inline bool &straight() { static bool on = false; return on; }
STAMP_ARM inline void laysRow(u16 *page, int y, int a, const u16 *from, size_t bytes) { if (straight()) STAMP_STRAIGHT(page + y * Wide + a, from, y, a, a + int(bytes / 2)); else STAMP_COPY(page + y * Wide + a, from, bytes); }
#endif
inline int at(int x, int y) { return (y >> 2) << 9 | (x >> 3) << 5 | (y & 3) << 3 | (x & 7); }
struct Ground { const u16 *stage, *strip; int mid; const u16 *row(int y) const { return y < mid ? stage + y * Wide : strip + (y - mid) * Wide; } };   // what stands there without them: the stage, and from row `mid` on the line below it
inline u32 acrossOf(s32 q) { const u32 i = u32(q) >> 16; return (i & 7) << 18 | (i >> 3 & 15) << 23 | (u32(q) & 0xFFFF) << 2; }
inline u32 downOf(s32 q) { const u32 i = u32(q) >> 16; return (i & 3) << 21 | (i >> 2 & 31) << 27 | (u32(q) & 0xFFFF) << 2; }
struct Box { int x0, y0, x1, y1; };                                   // of a stamp: the part that is used, and the part in it where every dot is its own (the front), one dot in from its edge: a turned one reaches that far beyond
struct Placed { const u8 *dots; const u16 *colours; s32 ux, vx, uy, vy, u0, v0; int top, end; s32 cx[3][4], cy[3][4]; int soft = 16; };   // Q16 of the stamp's dots for one dot right and one row down; the corners of the used part, the front and the back board in Q8 of the screen; soft: so many sixteenths of its shadow
// The middle of the stamp's folder (mx, my) comes to x, y (Q8); r, d: where its own axes go, Q12 (turn and size in one).
inline void place(Placed &p, const u8 *dots, const u16 *colours, int mx, int my, int x, int y, int rx, int ry, int dx, int dy, const Box &used, const Box &solid, const Box &rear) {
    p.dots = dots; p.colours = colours; const s32 det = (rx * dy - ry * dx) >> 12; auto over = [&](s32 v) { return s32(int64_t(v) * 65536 / det); };
    p.ux = over(dy); p.uy = over(-dx); p.vx = over(-ry); p.vy = over(rx);
    p.u0 = (mx << 16) - s32((int64_t(p.ux) * (x - 128) + int64_t(p.uy) * (y - 128)) >> 8); p.v0 = (my << 16) - s32((int64_t(p.vx) * (x - 128) + int64_t(p.vy) * (y - 128)) >> 8);
    s32 lo = 1 << 30, hi = -(1 << 30);
    for (int k = 0; k < 3; ++k) { const Box &b = k == 2 ? rear : k ? solid : used; const int bx[4] = {b.x0 - mx, b.x1 - mx, b.x1 - mx, b.x0 - mx}, by[4] = {b.y0 - my, b.y0 - my, b.y1 - my, b.y1 - my};
        for (int i = 0; i < 4; ++i) { p.cx[k][i] = x + ((bx[i] * rx + by[i] * dx) >> 4); p.cy[k][i] = y + ((bx[i] * ry + by[i] * dy) >> 4); if (!k) { lo = p.cy[0][i] < lo ? p.cy[0][i] : lo; hi = p.cy[0][i] > hi ? p.cy[0][i] : hi; } } }
    p.top = lo >> 8; p.end = (hi >> 8) + 1; if (p.top < 0) p.top = 0; if (p.end > Tall) p.end = Tall;
}
struct Edge { s32 x, by; int top, end; };                             // one side of a part on its way down
struct Sides { Edge e[4]; int n; };
__attribute__((noinline)) inline void learn(Sides &s, const s32 *cx, const s32 *cy) { s.n = 0;
    for (int i = 0; i < 4; ++i) { const int j = (i + 1) & 3, a = cy[i] < cy[j] ? i : j, b = a == i ? j : i; Edge &e = s.e[s.n]; e.top = (cy[a] + 127) >> 8; e.end = (cy[b] + 127) >> 8; if (e.top >= e.end) continue;
        e.by = s32((int64_t(cx[b] - cx[a]) << 16) / (cy[b] - cy[a])); e.x = (cx[a] << 8) + s32(int64_t(e.by) * ((e.top << 8) + 128 - cy[a]) >> 8); ++s.n; } }
enum { Group = 4 };                                              // so many rows are planned together
struct Span { short l, r; };
STAMP_ARM inline void spans(const Sides &s, int y, Span *to) {                  // the dots [l, r) in each of these rows, kept to the screen's width; nothing where l >= r
    s32 lo[Group], hi[Group]; for (int h = 0; h < Group; ++h) { lo[h] = 1 << 30; hi[h] = -(1 << 30); }
    for (int i = 0; i < s.n; ++i) { const Edge &q = s.e[i]; const int a = q.top > y ? q.top - y : 0, e = q.end - y < Group ? q.end - y : int(Group); if (a >= e) continue; s32 x = q.x + q.by * (y + a - q.top); for (int h = a; h < e; ++h, x += q.by) { if (x < lo[h]) lo[h] = x; if (x > hi[h]) hi[h] = x; } }
    for (int h = 0; h < Group; ++h) { if (hi[h] < lo[h]) { to[h] = {Wide, 0}; continue; } int l = (lo[h] + 32767) >> 16, r = (hi[h] + 32768) >> 16; if (l < 0) l = 0; if (r > Wide) r = Wide; to[h] = l < r ? Span{short(l), short(r)} : Span{Wide, 0}; } }
struct Skin { const u8 *dots; const u16 *colours; s32 ux, vx, uy, vy, u, v; u32 across, down; int soft; };   // Q16 as in Placed; u, v: of the screen's first dot; across, down: ux and vx as places
#define STAMP_NEXT const u32 c = dots[(u & v) >> 18]; u = (u + ux) | OnesU; v = (v + vx) | OnesV;
// Its own dot, or the ground c sixteenths darker: red, blue and green stand far enough apart in one word for one multiplication, 0x01002008 is half a step in each. Nothing: the ground stays.
#define STAMP_ONE(n) { STAMP_NEXT if (c > 15) to[n] = colours[c]; if (c - 1 < 15) { const u32 b = to[n], w = ((b | b << 16) & Apart) * (16 - (Faint ? c * soft >> 4 : c)) + Half >> 4 & Apart; to[n] = u16(w | w >> 16 | 0x8000); } }
#define STAMP_MIXED if constexpr (!Faint) for (; end - to >= 4; to += 4) { STAMP_ONE(0) STAMP_ONE(1) STAMP_ONE(2) STAMP_ONE(3) } for (; to < end; ++to) STAMP_ONE(0)      // (the seldom one is built small)
// One piece of one folder in row y, [l, e): from a to b every dot is its own, beside that there may be shadow or nothing.
template <bool Faint> STAMP_ARM void piece(u16 *line, const Skin &s, int l, int a, int b, int e, int y) {   // Faint: its shadow is not all there
    [[maybe_unused]] const u32 soft = u32(s.soft); const u8 *const dots = s.dots; const u16 *const colours = s.colours; const u32 ux = s.across, vx = s.down; constexpr u32 Apart = 0x03E07C1F, Half = 0x01002008; u32 u = acrossOf(s.u + s.uy * y + s.ux * l) | OnesU, v = downOf(s.v + s.vy * y + s.vx * l) | OnesV; u16 *to = line + l;
    { u16 *const end = line + a; STAMP_MIXED }
    { u16 *const end = line + b; for (; end - to >= 4; to += 4) { { STAMP_NEXT to[0] = colours[c]; } { STAMP_NEXT to[1] = colours[c]; } { STAMP_NEXT to[2] = colours[c]; } { STAMP_NEXT to[3] = colours[c]; } } for (; to < end; ++to) { STAMP_NEXT *to = colours[c]; } }
    { u16 *const end = line + e; STAMP_MIXED } }
// Between two folders in the air the ground stands bare: where it did in the last picture too, nothing is laid. gaps(): the last picture on this stage was compose()'s own, so that it is known where.
inline bool &gaps() { static bool known = false; return known; }
__attribute__((noinline)) inline Span hole(Span now, int a, int e, Span was) {   // now: a gap in this picture; the last one had something from a to e but for `was`. -> what is bare in both, in whole groups of 16 dots
    Span best{0, 0}; for (int k = 0; k < 3; ++k) { const bool none = a >= e; int l = k == 0 ? 0 : k == 1 ? e : was.l, r = k == 0 ? (none ? int(Wide) : a) : none ? 0 : k == 1 ? int(Wide) : was.r; l = ((l > now.l ? l : now.l) + 15) & ~15; r = (r < now.r ? r : now.r) & ~15; if (r - l > best.r - best.l) best = {short(l), short(r)}; } return best; }
__attribute__((noinline)) inline Span between(u32 in, const Span (*use)[Group]) {   // the widest gap between those that are in these four rows
    int l[Layers], r[Layers], n = 0; for (int i = 0; in >> i; ++i) if (in >> i & 1) { int x = Wide, z = 0; for (int h = 0; h < Group; ++h) { if (use[i][h].l < x) x = use[i][h].l; if (use[i][h].r > z) z = use[i][h].r; } int k = n++; for (; k && l[k - 1] > x; --k) { l[k] = l[k - 1]; r[k] = r[k - 1]; } l[k] = x; r[k] = z; }
    Span best{0, 0}; for (int k = 1, z = r[0]; k < n; ++k) { if (l[k] - z > best.r - best.l) best = {short(z), short(l[k])}; if (r[k] > z) z = r[k]; } return best; }
struct Dirty { int top = 0, end = 0, a = Wide, e = 0; };
typedef int16_t Row[2];                                        // what of a row is not the bare ground: from, to
// The stamps lie from the back to the front. rows: what the last picture touched, each row for itself: it is put right too, and what this one touches is noted. Nothing is laid that a front in front of it hides.
#ifdef __arm__
__attribute__((target("arm"), noinline, optimize("O2")))
#endif
inline Dirty compose(u16 *page, const Ground &ground, const Placed *p, int count, Row *rows, int left) {   // left: where the rows count from. -> what has to be sent
    // Four rows at a time: which parts of which folder are open there is found once for all four, and only the outermost dots are each row's own. A folder's piece in a row is one call, whatever is in it.
    // The tables of all the folders are not on the stack: it is the small memory near the processor, a folder's flight is also drawn from inside a carry, and with seven folders they ran over its end.
    // One set is enough, as with nearLine(): never two at once (navFolderPop.cpp: painting, Mine, settles). Each folder's part is written before it is read.
    // Several such groups are planned one after the other and then laid: a group's stamps fill the whole cache, and what is planned with would have to be fetched anew for each.
    struct Lay { short l, a, b, r, of; }; struct Plan { short y, a, e; Span bare; u8 open, lays; Span seen[Layers + 2]; Span use[Layers][Group]; };   // seen: what is still open in these rows, from the left; use: each folder's outermost dots
    constexpr int Plans = 5, Worst = Layers * (Layers + 2), Pool = Worst + 40;
    Dirty sent; sent.top = Tall; static Sides used[Layers], full[Layers]; static Skin skin[Layers]; static Plan plan[Plans]; static Lay pool[Pool]; u16 *const line = nearLine(); int plans = 0, laid = 0; Span own[Group]; static Span gap[Tall / Group]; const bool known = gaps(); gaps() = true;
    for (int i = 0; i < count; ++i) { const Placed &w = p[i]; learn(used[i], w.cx[0], w.cy[0]); learn(full[i], w.cx[1], w.cy[1]); skin[i] = {w.dots, w.colours, w.ux, w.vx, w.uy, w.vy, w.u0, w.v0, acrossOf(w.ux), downOf(w.vx), w.soft}; }
    for (int y = 0; y < Tall || plans; y += Group) {
        if (plans == Plans || laid > Pool - Worst || y >= Tall) { const Lay *lay = pool;
            for (int n = 0; n < plans; ++n) { const Plan &q = plan[n]; const int a = q.a, z = q.bare.r; const size_t bytes = size_t((z ? q.bare.l : q.e) - a) * 2, more = z ? size_t(q.e - z) * 2 : 0; STAMP_BEHIND(q.y + Group);   // (in two parts, round what stays bare)
                for (int h = 0; h < Group; ++h) { const int v = q.y + h; const u16 *const back = ground.row(v);
                    if (!q.lays) { STAMP_PART(1); if (bytes) STAMP_LAY(v, a, back + a, bytes); if (more) STAMP_LAY(v, z, back + z, more); STAMP_PART(5); continue; }
                    STAMP_PART(1); for (int s = 0; s < q.open; ++s) { const int l = q.seen[s].l & ~15, r = (q.seen[s].r + 15) & ~15; if (l < r) STAMP_COPY(line + l, back + l, size_t(r - l) * 2); }
                    STAMP_PART(2); for (int k = q.lays - 1; k >= 0; --k) { const Lay &d = lay[k]; const Span &m = q.use[d.of][h]; int l = d.l, r = d.r, f = d.a, t = d.b; if (m.l > l) { l = m.l; if (f < l) f = l; if (t < f) t = f; } if (m.r < r) { r = m.r; if (t > r) t = r; if (f > t) f = t; } if (l < r) (Low && skin[d.of].soft < 16 ? piece<true> : piece<false>)(line, skin[d.of], l, f, t, r, v); }
                    STAMP_PART(4); if (bytes) STAMP_LAY(v, a, line + a, bytes); if (more) STAMP_LAY(v, z, line + z, more); STAMP_PART(5); }
                lay += q.lays; }
            plans = laid = 0; if (y >= Tall) break; }
        int from[Group], to[Group], a = Wide, e = 0; u32 in = 0; for (int h = 0; h < Group; ++h) { from[h] = Wide; to[h] = 0; } Plan &q = plan[plans]; auto &use = q.use;
        for (int i = 0; i < count; ++i) { if (y + Group <= p[i].top || y >= p[i].end) continue; Span *const u = use[i]; spans(used[i], y, u);
            for (int h = 0; h < Group; ++h) { if (y + h < p[i].top || y + h >= p[i].end || u[h].l >= u[h].r) { u[h] = {Wide, 0}; continue; } in |= 1u << i; if (u[h].l < from[h]) from[h] = u[h].l; if (u[h].r > to[h]) to[h] = u[h].r; } }
        const Span apart = in & (in - 1) ? between(in, use) : Span{0, 0};
        int wasA = Wide, wasE = 0; for (int h = 0; h < Group; ++h) { Row &was = rows[y + h]; if (was[0] < was[1]) { if (was[0] + left < wasA) wasA = was[0] + left; if (was[1] + left > wasE) wasE = was[1] + left; } if (from[h] < to[h]) { if (from[h] < a) a = from[h]; if (to[h] > e) e = to[h]; was[0] = int16_t(from[h] - left); was[1] = int16_t(to[h] - left); } else was[0] = was[1] = int16_t(Wide); }
        if (wasA < wasE) { if (wasA < a) a = wasA; if (wasE > e) e = wasE; } const Span before = known ? gap[y / Group] : Span{0, 0}; gap[y / Group] = apart; q.bare = y + Group <= ground.mid ? hole(apart, wasA, wasE, before) : Span{0, 0}; if (q.bare.l >= q.bare.r) q.bare = {0, 0};      // (the line below may change under it)
        if (a >= e) continue;
        a = (a < 0 ? 0 : a) & ~15; e = ((e > Wide ? Wide : e) + 15) & ~15; if (sent.top == Tall) sent.top = y; sent.end = y + Group; if (a < sent.a) sent.a = a; if (e > sent.e) sent.e = e;
        int open = 1, lays = 0; Span *const seen = q.seen; Lay *const lay = pool + laid; seen[0] = {short(a), short(e)}; if (q.bare.r) { seen[0].r = q.bare.l; seen[1] = {q.bare.r, short(e)}; open = 2; }
        for (int i = count - 1; i >= 0; --i) { if (!(in >> i & 1)) continue; int l = 0, r = 0, x = Wide, z = 0; if (y >= p[i].top) { spans(full[i], y, own); l = own[0].l; r = own[0].r; for (int h = 1; h < Group; ++h) { if (own[h].l > l) l = own[h].l; if (own[h].r < r) r = own[h].r; } ++l; --r; } const bool solid = r - l >= 8; if (!solid) l = r = 0;
            for (int h = 0; h < Group; ++h) { const Span &u = use[i][h]; if (u.l >= u.r) continue; if (u.l < x) x = u.l; if (u.r > z) z = u.r; }
            for (int s = 0; s < open; ++s) { const Span &g = seen[s]; const int from = x > g.l ? x : g.l, to = z < g.r ? z : g.r; if (from >= to) continue; const int f = l < from ? from : l > to ? to : l, t = r < f ? f : r > to ? to : r; lay[lays++] = {short(from), short(f), short(t), short(to), short(i)}; }
            if (solid) { Span next[Layers + 2]; int n = 0; for (int s = 0; s < open; ++s) { const Span g = seen[s]; if (r <= g.l || l >= g.r) { next[n++] = g; continue; } if (g.l < l) next[n++] = {g.l, short(l)}; if (r < g.r) next[n++] = {short(r), g.r}; } open = n; for (int s = 0; s < n; ++s) seen[s] = next[s]; } }
        q.y = short(y); q.a = short(a); q.e = short(e); q.open = u8(open); q.lays = u8(lays); laid += lays; ++plans; }
    return sent; }
}

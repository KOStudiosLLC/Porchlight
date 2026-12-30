#pragma once
// THE TOSS, 25 December 2026: from one folder to the next. To the right the next one is flicked in from the right and lands on the one that lay there, which sinks away under it;
// to the left the top one goes out again the way it came, and the one before lies under it. Every folder on its way has its own state, so that a press the other way turns the same folder round in the air; nothing here depends on how the row was reached.
// In flight they are finished pictures (folderTossCopy.h), nothing is painted. The one that has landed is the real folder again (navFolderPop.cpp).
#include "folderPopPaint.h"
#include "folderTossArt.h"
#include "folderTossCopy.h"
namespace FolderPop {
namespace {
struct Stamp { u32 id = 0, look = 0, used = 0; u16 colours[256]; alignas(4) u8 dots[128 * FolderTossArt::Rows]; };   // look: changes with what the folder is painted from
// A folder's finished picture: the shut folder that all share, in this one's colours, and this one's front printed on it. like: one that is there already, else it is unpacked. table: the theme's own colours, if it has them
inline void printStamp(Stamp &s, const Stamp *like, Front &front, const Board &face, const Board &in, const u16 *table) {
    namespace Shut = FolderTossArt; if (like && like != &s) memcpy(s.dots, like->dots, sizeof s.dots); else if (!like) Shut::unpack(s.dots);
    Drawer::lightFront(front, face, Shut::Light / 128.f); auto one = [&](u32 p) -> u32 { return p == 1023 ? 0 : reinterpret_cast<const u16 *>(p >> 9 ? &in : &face)[p & 511]; };
    for (int i = 0; i < Shut::Colours; ++i) { const u32 p = Shut::Places[i], w = p >> 20, a = one(p & 1023), b = w ? one(p >> 10 & 1023) : 0; s.colours[16 + i] = u16(0x8000 | (((a & 0x7C1F) * (8 - w) + (b & 0x7C1F) * w + 0x1004) >> 3 & 0x7C1F) | (((a & 0x3E0) * (8 - w) + (b & 0x3E0) * w + 0x80) >> 3 & 0x3E0)); }
    memcpy(s.colours + 176, front.pal[1] + 176, 80 * 2); if (table) for (int i = 16; i < 256; ++i) s.colours[i] = StageCompose::mapped(s.colours[i], table);
    static constexpr u8 Step[4][4] = {{0, 2, 0, 2}, {3, 1, 3, 1}, {0, 2, 0, 2}, {3, 1, 3, 1}};
    for (int y = Shut::FrontTop; y < Shut::FrontEnd; ++y) { const int a = Shut::Row[y - Shut::FrontTop][0], e = Shut::Row[y - Shut::FrontTop][1]; s32 UX = Shut::UX * FrontAcross / 128, VX = Shut::VX * FrontDown / 96; leaned(UX, VX, 0); s32 u = (Shut::U + Shut::UX * a + Shut::UY * y) / 128 * FrontAcross, v = (Shut::V + Shut::VX * a + Shut::VY * y) / 96 * FrontDown; leaned(u, v, 1); /* its numbers are for a front of 128 x 96 */ const u8 *const step = Step[(y + Shut::StepY) & 3]; u8 *const row = s.dots + FolderToss::at(0, y);
        for (int x = a; x < e; ++x, u += UX, v += VX) { const int k = front.dots[(v >> 16) << 7 | u >> 16]; row[(x & ~7) << 2 | (x & 7)] = k >= 176 ? u8(k) : Shut::Shade[step[(x + Shut::StepX) & 3]][k]; } }
}

// The games as they looked out of the folder that stood there, read off the stage once: so many rows above its front's upper edge, whose slope they follow. Laid right over their folder and slid down along that edge, they sink into it.
struct Peep {
    static constexpr int Rows = 32, Most = 240, X0 = 14, X1 = 122, Fine = 176, Finder = 4096 + 512; static constexpr s32 Edge = 33 * 65536 + 32768, Slope = -2234;   // the edge: its row at the first column, and how much of a row it goes down with each
    alignas(4) u8 dots[128 * Rows]; u16 colours[Most]; int count = 0;
    static constexpr int row(int x, int r) { return (Edge + Slope * x + Slope / 2 + 32768 >> 16) - Rows + r; }
    // page: the stage with the real folder, whose middle is x, y dots from its place. finder: room for so many bytes, for as long as this takes. -> how many dots it has.
    // Row by row, every fourth first, so that the places for colours go to all of it alike; most dots are the folder's own or bare ground and are passed over at once. (It may fall into a press: column by column it took 9 ms, longer than half a refresh.)
    STAMP_ARM int read(u8 *finder, const u16 *page, const FolderToss::Ground &ground, const Stamp &s, int left, int x, int y) {
        int n = 0, all = 0; memset(dots, 0, sizeof dots); memset(finder, 0, Finder); const int dx = left + x - FolderTossArt::MiddleX, dy = y - FolderTossArt::MiddleY, from = std::max(int(X0), -dx), to = std::min(int(X1), 256 - dx);
        for (int turn = 0; turn < 4; ++turn) for (int r = turn; r < Rows; r += 4) { u8 *const out = dots + FolderToss::at(0, r); s32 e = Edge + Slope * from + Slope / 2 + 32768 + (r - Rows) * 65536;
            for (int u = from; u < to;) { const int v = e >> 16; int end = u; do { ++end; e += Slope; } while (end < to && e >> 16 == v); const int py = v + dy; if (v < 0 || py < 0 || py >= FolderToss::Tall) { u = end; continue; }
                const u16 *const seen = page + py * 256 + dx, *const bare = ground.row(py) + dx; const u8 *const own = s.dots + FolderToss::at(0, v);
                for (; u < end; ++u) { const int i = (u & ~7) << 2 | (u & 7); const u32 is = seen[u], d = own[i]; u32 was = d > 15 ? s.colours[d] : bare[u]; if (d && d < 16) { const u32 k = 16 - d; was = ((was & 0x7C1F) * k + 0x2008 >> 4 & 0x7C1F) | ((was & 0x3E0) * k + 0x100 >> 4 & 0x3E0); }
                    if (!((is ^ was) & 0x7FFF) || ((is & 31) - (was & 31) + 2 < 5 && (is >> 5 & 31) - (was >> 5 & 31) + 2 < 5 && (is >> 10 & 31) - (was >> 10 & 31) + 2 < 5)) continue;
                    u8 &at = finder[(is >> 1 & 15) | (is >> 2 & 0xF0) | (is >> 3 & 0xF00)];   // the last bit of each colour does not count; once there are many, the last two
                    if (!at) { u8 &near = finder[4096 | (is >> 2 & 7) | (is >> 4 & 0x38) | (is >> 6 & 0x1C0)]; if (near && (n >= Fine || n == Most)) at = near; else { if (n < Most) { colours[n++] = u16(is | 0x8000); } at = u8(15 + n); if (!near) near = at; } }
                    out[i] = at; ++all; } } }
        count = n; return all; }
    // Where they are when their folder is at p, so many rows sunk into it; its middle comes to x, y (Q8), r and d as for it.
    void place(FolderToss::Placed &q, const FolderToss::Placed &p, float sunk, int x, int y, int rx, int ry, int dx, int dy) const {
        q = p; q.dots = dots; q.colours = reinterpret_cast<const u16 *>(dots + sizeof dots) - 16; const s32 off = Edge - (Rows << 16) + s32(sunk * 65536); auto along = [](s32 v) { return s32(int64_t(v) * Slope >> 16); };
        q.vx -= along(p.ux); q.vy -= along(p.uy); q.v0 -= off + along(p.u0); s32 lo = 1 << 30, hi = -(1 << 30);
        for (int i = 0; i < 4; ++i) { const float u = i == 1 || i == 2 ? X1 - .1f : X0 + .1f, v = (i < 2 ? sunk + .1f : Rows - .1f) + (off - s32(sunk * 65536)) / 65536.f + Slope / 65536.f * u; const s32 bx = s32((u - FolderTossArt::MiddleX) * 256), by = s32((v - FolderTossArt::MiddleY) * 256);
            q.cx[0][i] = x + ((bx * rx + by * dx) >> 12); q.cy[0][i] = y + ((bx * ry + by * dy) >> 12); lo = std::min<s32>(lo, q.cy[0][i]); hi = std::max<s32>(hi, q.cy[0][i]); q.cx[1][i] = q.cx[2][i] = x; q.cy[1][i] = q.cy[2][i] = y; }
        q.top = std::max(0, int(lo >> 8)); q.end = std::min<int>(FolderToss::Tall, (hi >> 8) + 1); if (sunk > Rows - 1) q.top = q.end = 0; }
};

struct Toss {
    static constexpr int Most = FolderToss::Most, Low = FolderToss::Low; static constexpr float W = .27f, Z = .84f, Out = 1.16f, UpW = .30f, UpZ = .62f, Sunk = .12f, Land = .06f;   // Sunk: here the one below is all the way down
    // u: how far out it is, 0 it lies there, 1 it is out at the right, -1 at the left; out, way: it goes, and to which side; away: because a game stands there now; sunk: how far it has sunk under the one on top of it; ox, oy: what is left of where it was first seen
    // low: it lies under others, and its picture's place was needed: it keeps its own colours (tone) on the boards that all of them share, in whichever picture lies there now; its front is out of sight. shade: how much of its shadow is there
    struct Rec { u32 id = 0; u8 slot = 0, tone = 0; bool low = false, out = false, hit = false, away = false, shut = false; int8_t way = 1; float u = 0, v = 0, sunk = 0, sv = 0, slap = 0, beat = 0, ox = 0, oy = 0, games = 1, shade = 1; };   // games: how far its games look out; shut: it came in from the side, and they come up when it has landed
    struct Pose { float x, y, size, roll; };                   // dots from its place, times its size, degrees
    Rec rec[Most + Low]; int count = 0; u16 (*tones)[256] = nullptr;   // tones: room for the colours of the low ones
    bool on() const { return count > 0; }
    void clear() { count = 0; }
    int top() const { int k = count - 1; while (k >= 0 && (rec[k].out || rec[k].low)) --k; return k; }   // -1: none stays
    int below(int t) const { int k = t - 1; while (k >= 0 && (rec[k].out || rec[k].low)) --k; return k; }
    void begin(u32 id, int slot, float ox, float oy) { Rec r; r.id = id; r.slot = u8(slot); r.hit = true; r.ox = ox; r.oy = oy; rec[0] = r; count = 1; }
    bool left() const { for (int i = 0; i < count; ++i) if (!rec[i].away) return false; return true; }   // nothing of it stays: the stage is the game's as soon as on() says no
    bool uses(int slot) const { for (int i = 0; i < count; ++i) if (!rec[i].low && rec[i].slot == slot) return true; return false; }
    bool full() const { int n = 0; for (int i = 0; i < count; ++i) n += !rec[i].low; return n == Most; }   // every picture is in use
    int slotOf(u32 id) const { for (int i = 0; i < count; ++i) if (!rec[i].low && rec[i].id == id) return rec[i].slot; return -1; }
    void remove(int k) { for (--count; k < count; ++k) rec[k] = rec[k + 1]; }
    // There is no room for one more: the one that is seen least gives way, either nearly out at its side or nearly wholly under another.
    int spare() const { int at = 0; float least = 9; const int t = top(); for (int k = 0; k < count; ++k) { if (k == t || rec[k].low) continue; const float seen = rec[k].out ? 1 - std::fabs(rec[k].u) : 1 - rec[k].sunk; if (seen < least) { least = seen; at = k; } } return at; }
    void room() { if (full()) remove(spare()); }
    // All pictures are in use: whose place the next one gets. Who goes out at its side goes (turn()); who lies under another stays, as a low one, until nothing of it is in sight.
    int gives(const Stamp *stamps) {
        const int k = spare(), slot = rec[k].slot; if (!Low || !tones || rec[k].out) return slot;
        int used = 0, last = -1; for (int i = 0; i < count; ++i) if (rec[i].low) { used |= 1 << rec[i].tone; if (last < 0) last = i; } int at = 0; while (used >> at & 1) ++at;
        rec[k].low = true; if (at == Low) { at = rec[last].tone; rec[k].tone = u8(at); remove(last); } else rec[k].tone = u8(at);
        memcpy(tones[at], stamps[slot].colours, 512); const u16 plain = tones[at][FolderTossArt::Shade[0][88]]; for (int i = 176; i < 256; ++i) tones[at][i] = plain; return slot; }
    int over(int k) const { int on = -1; for (int j = k + 1; j < count; ++j) if (!rec[j].away && std::fabs(rec[j].u) < 1 && (on < 0 || std::fabs(rec[j].u) < std::fabs(rec[on].u))) on = j; return on; }   // what lies on it: the nearest one above it that still covers it
    void insert(int k, const Rec &r) { for (int i = count++; i > k; --i) rec[i] = rec[i - 1]; rec[k] = r; }
    // A game stands there now, way: 1 the row went to the right, -1 to the left. Nothing lies on a game's picture: all that is there goes out, as the row goes, through the middle if it has to.
    void leave(int way) { for (int k = 0; k < count; ++k) if (!rec[k].out) { rec[k].out = rec[k].away = true; rec[k].way = int8_t(-way); } }
    // The row has gone on to this one, way: 1 to the right, -1 to the left; by one or by many, it is one movement. slot: where its picture is; whoever had that place gives way.
    void turn(u32 now, int slot, int way) {
        for (int k = count - 1; k >= 0; --k) if (!rec[k].low && rec[k].slot == slot && rec[k].id != now) remove(k);
        for (int k = count - 1; k >= 0; --k) if (rec[k].out && rec[k].id == now && rec[k].u * rec[k].way < 1) { Rec r = rec[k]; r.out = r.away = r.low = false; r.slot = u8(slot); remove(k); rec[count++] = r; return; }   // it is still in the air on its way out: it turns round
        const int t = top(), b = t < 0 ? -1 : below(t); const bool under = b >= 0 && rec[b].id == now;
        if (t < 0) { drop(now); add(now, slot, way); return; }  // from a game: it comes from where it would have gone
        if (way < 0) {                                         // the top one goes out again, the way it came
            const bool open = !under && std::fabs(rec[t].u) > Land; rec[t].out = true; rec[t].way = 1;
            if (open) { drop(now); add(now, slot, -1); return; }   // it was not there yet and what is asked for does not lie under it (it came from a game a moment ago): that one comes from the left
            if (under) return;
            const u32 mine = rec[t].id; for (int k = count - 1; k >= 0; --k) if (rec[k].id != mine && (!rec[k].out || rec[k].id == now)) remove(k);
            Rec r; r.id = now; r.slot = u8(slot); r.hit = true; r.sunk = 1; room(); int at = 0; while (at < count && rec[at].id != mine) ++at; insert(at, r); return; }
        if (under && rec[b].sunk <= .9f) { rec[t].out = true; rec[t].way = rec[t].u < 0 ? -1 : 1; return; }   // what is asked for lies in sight under it
        drop(now); add(now, slot, 1);                          // (it lies out of sight at the bottom: the same folder is never there twice)
    }
    void drop(u32 id) { for (int k = count - 1; k >= 0; --k) if (rec[k].id == id && (!rec[k].out || rec[k].u * rec[k].way >= 1)) remove(k); }
    void add(u32 id, int slot, int from) { room(); Rec r; r.id = id; r.slot = u8(slot); r.u = from; r.hit = from < 0; r.shut = true; r.games = 0; insert(count, r); }
    void step() {
        for (int k = 0; k < count; ++k) { Rec &f = rec[k]; f.v = clampf(f.v + W * W * ((f.out ? f.way * Out : 0) - f.u) - 2 * Z * W * f.v, -.20f, .20f); f.u += f.v; f.ox *= .80f; f.oy *= .80f;
            if (f.slap > 0) { f.slap *= .788f; f.beat += 29.8f; if (f.slap < .004f) f.slap = 0; }
            if (f.out) f.hit = false; else if (!f.hit && std::fabs(f.u) < Sunk) { f.hit = true; f.slap = 1; f.beat = 0; } }
        for (int k = 0; k < count; ++k) { Rec &f = rec[k]; if (f.away) continue; const int up = over(k); const Rec *const on = up < 0 ? nullptr : &rec[up];
            if (Low) f.shade += clampf((on && !on->out ? clampf((std::fabs(on->u) - .05f) * 10, 0, 1) : 1) - f.shade, -.25f, .25f);   // whose own shadow falls where this one's does: they are not laid over one another
            const float e = on ? smooth((1 - std::fabs(on->u) - .35f) / (.65f - Sunk)) : 0; if (e >= f.sunk) { f.sunk = e; f.sv = 0; } else { f.sv += UpW * UpW * (e - f.sunk) - 2 * UpZ * UpW * f.sv; f.sunk += f.sv; if (e > 0) f.sunk = std::max(e, f.sunk); } }
        // Its games go in as the next one comes over it, and come out again if that turns back; when all of them go out for a game, they stay as they are.
        for (int k = 0; k < count; ++k) if (!rec[k].away && !rec[k].shut) { float u = 1; for (int j = k + 1; j < count; ++j) if (rec[j].u > 0 && !rec[j].away) u = std::min(u, rec[j].u); rec[k].games = 1 - std::min(1.f, (1 - u) * 1.7f); }
        for (int k = count - 1; k >= 0; --k) { const Rec &f = rec[k]; bool go = f.out && f.u * f.way >= 1.03f; if (!go && k != top()) for (int j = k + 1; j < count; ++j) go |= !rec[j].out && std::fabs(rec[j].u) < .015f && std::fabs(rec[j].v) < .02f && (!Low || rec[k].shade <= 0 || rec[k].out); if (go) remove(k); }   // gone: out at its side, or wholly under one that lies there
    }
    bool landed() const { if (top() < 0) return false; const Rec &t = rec[top()]; return std::fabs(t.u) < .1f && t.sunk < .12f; }
    bool alone() const { if (!count || rec[count - 1].out) return false; const int t = count - 1; if (std::fabs(rec[t].u) > .05f || rec[t].sunk > .05f) return false; for (int k = 0; k < t; ++k) if (rec[k].sunk < .98f) return false; return true; }   // nothing else can be seen: from here on it is the real folder
    bool settled() const { if (!alone()) return false; const Rec &t = rec[count - 1]; return std::fabs(t.u) < .012f && t.sunk < .02f && t.slap < .17f && std::fabs(t.ox) < 1 && std::fabs(t.oy) < 1; }   // ... and it lies as the real one stands, to the dot
    bool quiet() const { if (count != 1) return false; const Rec &t = rec[count - 1]; return count == 1 && std::fabs(t.u) < .004f && std::fabs(t.v) < .003f && std::fabs(t.sunk) < .004f && t.slap == 0 && std::fabs(t.ox) < .2f && std::fabs(t.oy) < .2f; }
    static float power(const float *t, float q) { const float at = clampf(q, 0, 1.0499f) * 20; const int i = int(at); return mix(t[i], t[i + 1], at - i); }
    Pose pose(const Rec &f) const {
        static constexpr float P12[22] = {0, .02746f, .06310f, .10263f, .14496f, .18946f, .23580f, .28373f, .33302f, .38362f, .43528f, .48803f, .54170f, .59628f, .65178f, .70804f, .76509f, .82281f, .88123f, .94031f, 1, 1.0603f};   // to the power of 1.2, every twentieth
        static constexpr float P11[22] = {0, .03706f, .07943f, .12407f, .17030f, .21764f, .26596f, .31512f, .36501f, .41548f, .46652f, .51810f, .57013f, .62260f, .67547f, .72872f, .78234f, .83629f, .89056f, .94514f, 1, 1.05514f};
        const float q = clampf(std::fabs(f.u), 0, 1.0499f), fly = sinD(std::min(1.f, q) * 180), slap = f.slap > 0 ? f.slap * sinD(f.beat) : 0, e = f.sunk, side = f.u < 0 ? -1 : 1;
        return {side * 212 * power(P12, q) - 5 * e + f.ox, -17 * fly * (1 - .3f * q) + 26 * q * q + 2.6f * slap + 5 * e + f.oy, (1 + .13f * fly - .035f * slap) * (1 - .20f * e), side * 52 * power(P11, q) + 1.6f * slap - 4 * e}; }
    float peeps(u32 id) const { int k = 0; while (k < count && rec[k].id != id) ++k; return k == count ? -1 : rec[k].games; }
    // The same in the pile: one that is wholly down goes the last dots with the one that lands on it, once that is on its way down too: then nothing of it looks out any more.
    Pose lies(int k) const {
        const Pose o = pose(rec[k]); const int j = Low ? over(k) : -1; if (j < 0 || rec[k].out || rec[j].out) return o;
        const float t = smooth((.05f - std::fabs(rec[j].u)) / .035f) * rec[j].sunk * rec[k].sunk; if (t <= 0) return o; Rec r = rec[j]; r.sunk = 1; const Pose p = pose(r); return {mix(o.x, p.x, t), mix(o.y, p.y, t), mix(o.size, p.size, t), mix(o.roll, p.roll, t)}; }
    // All of them on the stage. down: they sink off it together, so many dots. peep: the games of the folder `whose`, right over it
    FolderToss::Dirty draw(u16 *page, const FolderToss::Ground &ground, const Stamp *stamps, float down, FolderToss::Row *rows, int left, const Peep *peep = nullptr, u32 whose = 0) const {
        namespace Shut = FolderTossArt; static FolderToss::Placed p[FolderToss::Layers] = {}; int n = 0; static constexpr FolderToss::Box Whole{Shut::Used[0], Shut::Used[1], Shut::Used[2], Shut::Used[3]}, Solid{Shut::Front[0], Shut::Front[1], Shut::Front[2], Shut::Front[3]}, Back{Shut::Rear[0], Shut::Rear[1], Shut::Rear[2], Shut::Rear[3]};
        static constexpr FolderToss::Box Bare{13, 1, 124, 107};      // its boards alone: one whose shadow is gone has nothing beside them (a sixth of its picture)
        for (int k = 0; k < count; ++k) { const Pose o = lies(k); const float x = 32 + CentreX + o.x, y = CentreY + o.y + down; if (x < -75 || x > 331 || y > 240) continue;
            const float c = cosD(o.roll) * o.size * 4096, s = sinD(o.roll) * o.size * 4096; const Stamp &t = stamps[rec[k].slot]; p[n].soft = int(rec[k].shade * 16 + .5f); FolderToss::place(p[n], t.dots, rec[k].low ? tones[rec[k].tone] : t.colours, Shut::MiddleX, Shut::MiddleY, int(x * 256), int(y * 256), int(c), int(s), -int(s), int(c), p[n].soft ? Whole : Bare, Solid, Back); ++n;
            if (peep && rec[k].id == whose) if (const float out = peeps(whose); out > 0) { peep->place(p[n], p[n - 1], (1 - out) * Peep::Rows, int(x * 256), int(y * 256), int(c), int(s), -int(s), int(c)); if (p[n].top < p[n].end) ++n; } }
        return FolderToss::compose(page, ground, p, n, rows, left); }
};
}
}

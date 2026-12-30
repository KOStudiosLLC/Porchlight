#pragma once
// The real cover comes over the plain paper of a box that stands: a new picture in every refresh. Drawn anew for each stage of
// its way, the box takes five or six refreshes for one. So it is drawn once, finished and unseen, and from both pictures of it only
// the strip is laid that the cover's front has reached since the last refresh. The front is the one that runs over the art itself
// (casePlain.h): a box that is taken into the hand in the middle of it goes on from there. No platform in it.
#include "casePlain.h"
namespace CaseSweep {
constexpr int Rows = 192;
struct Line { int16_t x0, x1; int32_t first, by; uint32_t at; };   // a row of the box: its dots, where its first dot lies on the way (quarter dots of the cover, Q8), what each dot adds, where the row begins in the two pictures
struct Way { Line line[Rows]; int y0 = 0, y1 = 0; uint32_t dots = 0; };
struct Sent { int y0 = Rows, y1 = -1, x0 = 4096, x1 = 0; };       // rows y0..y1, columns x0..x1-1
// The box covers x0[y]..x1[y]-1 in the rows y0..y1-1; its cover lies on it from a[y] to b[y] in the rows top..bottom-1. The box leans: its first and
// last rows show a short piece of the cover only, so its sides are the lines through two rows that have all of it.
inline bool lay(Way &w, const int16_t *x0, const int16_t *x1, int y0, int y1, const int16_t *a, const int16_t *b, int top, int bottom) {
    const int tall = bottom - top; if (tall < 16) return false;
    const int p = top + tall / 4, q = bottom - 1 - tall / 4; if (b[p] - a[p] < 8 || b[q] - a[q] < 8) return false;
    w.y0 = y0; w.y1 = y1; w.dots = 0;
    for (int y = y0; y < y1; ++y) {
        const int l = a[p] * 256 + (a[q] - a[p]) * 256 * (y - p) / (q - p), r = b[p] * 256 + (b[q] - b[p]) * 256 * (y - p) / (q - p); if (r - l < 8 * 256) return false;
        Line &o = w.line[y]; o.x0 = x0[y]; o.x1 = std::max(x0[y], x1[y]); o.at = w.dots; w.dots += uint32_t(o.x1 - o.x0);
        o.by = (CasePlain::Side * 4 * 256 * 256 - 1) / (r - l); o.first = int32_t(int64_t(o.x0 * 256 - l) * o.by / 256) - CasePlain::Lean * (y - top) * CasePlain::Side * 256 / tall;
    }
    return true;
}
// From step `from` to step `to` of CasePlain::Runs. first, second: the screen's dot 0 of row 0; no second field: null. white: what its light is on this screen.
__attribute__((target("arm"), optimize("O2"))) inline Sent step(const Way &w, uint16_t *first, uint16_t *second, int stride, const uint16_t *was, const uint16_t *is, int from, int to, uint16_t white) {
    using namespace CasePlain; Sent s; const int done = (front(from) - Band) * 256, reach = (front(to) + (to == Runs ? Side : 0)) * 256;   // (at the end past the box's rim too, which lies outside the cover)
    for (int y = w.y0; y < w.y1; ++y) {
        const Line &o = w.line[y]; const int wide = o.x1 - o.x0;
        const auto past = [&](int e) { const int n = e - int(o.first); return n <= 0 ? 0 : std::min(wide, int((n + o.by - 1) / o.by)); };   // dots of the row that lie before it
        const int a = from ? past(done) : 0, b = past(reach); if (a >= b) continue;
        uint16_t *d = first + y * stride + o.x0; const uint16_t *p = was + o.at, *q = is + o.at; int e = reach - o.first - a * o.by, l = wide, r = 0;
        for (int i = a; i < b; ++i, e -= o.by) { if (p[i] == q[i]) continue; d[i] = over(p[i], q[i], e >> 8, white); if (l == wide) l = i; r = i + 1; }
        if (l >= r) continue;
        if (second) memcpy(second + y * stride + o.x0 + l, d + l, size_t(r - l) * 2);
        s.y0 = std::min(s.y0, y); s.y1 = y; s.x0 = std::min(s.x0, o.x0 + l); s.x1 = std::max(s.x1, o.x0 + r);
    }
    return s;
}
}

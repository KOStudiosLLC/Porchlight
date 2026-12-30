#pragma once
// THE LID'S PICTURES, DRAWN BEFORE THEY ARE SHOWN. One takes about 31 ms to draw and a refresh is 16.7, so drawn as they come at most every
// second refresh has a new one. But while the case rests the way its lid will go is known: a thread below the menu's own draws
// the pictures in the time that is left, packed into a ring; once the lid moves, each refresh only lays the next one down (about
// 2 ms), and the thread goes on in what is left of it. Without the ring the case is drawn as it always was.
//   Way      where the case is at each refresh from the press on: the same steps as the menu's (gameCase.cpp, gameCaseTick)
//   Codes    how a picture is packed: frequent colours have short codes, of 1 to 8 bits; what is bare backdrop at a row's ends is left out
//   Ring     the pictures, one after the other. Each stands for itself: one that comes too late is passed over
//   Painter  what the thread owns. The drawing works in fixed places (caseBody.h, stageUnder.h); when the menu itself draws while a
//            picture is half done, Aside puts what is in them away and back again.
#include <cstddef>
#include "caseStage.h"
#include "stageRuns.h"
#include "caseMove.h"
#include "gameCaseInterior.h"
namespace CaseAhead {
constexpr int Screen = CaseStage::Screen, Rows = CaseStage::Rows;

struct Way {
    GameCaseInterior::Motion in; CaseMove::Body body; bool automatic = false, faces = false; int n = 0;
    void tick() {
        const bool pressed = in.lid.press; in.away = body.away(); in.lid.waits = false; in.tick();
        body.feel(in.lid, pressed); body.tick({}, automatic, in.active(), faces, false); ++n;
    }
    // Is there more of it to come? Open, until it stands quite still after the lid has bounced; shut, until nothing of the inside is seen.
    bool goes(bool opens) const { return opens ? in.quiet < 1 : in.hinge > 0 && in.hinge < 4096; }
    CaseBody::OpenPose pose() const { return body.opened(body.pose({}), in.hinge == 4096 ? 180.f : in.lid.a, fabsf(in.lid.w) > 3 && in.hinge && in.hinge < 4096, automatic, in.quiet); }
};

// A picture's own code. The 63 most frequent colours have one, and `Else`, which the colour itself follows in 15 bits. Counted in every eighth
// row, that finds them nearly as well as counting all. About 15 KB a picture, half of what a byte a dot takes.
struct Codes {
    static constexpr int Most = 64, Long = 8, Slots = 1024; static constexpr uint32_t Else = 0;   // colours have bit 15 set: 0 is none
    uint32_t slot[Slots];                                         // counting: colour << 16 | how often
    static constexpr int Known = Slots / 4; uint32_t known[Known];      // packing: colour << 16 | length << 8 | code; small, so that it stays in the cache
    uint16_t colour[Most]; uint8_t many[Long + 1]; int n = 0; uint32_t elseCode = 0;   // the most frequent first; how many have 1, 2 .. 8 bits
    uint32_t others = 0, all = 0;
    static uint32_t place(uint32_t c) { return c * 0x9E3779B1u >> 22; }   // 0 .. Slots - 1
    void begin() { memset(slot, 0, sizeof slot); others = all = 0; }
    CASE_BODY_ARM __attribute__((noinline)) void count(const uint16_t *d, int k) {
        for (all += uint32_t(k); k > 0; --k) { const uint32_t c = *d++ | 0x8000u; uint32_t at = place(c); int tries = 6;
            while (slot[at] && slot[at] >> 16 != c && --tries) at = (at + 1) & (Slots - 1);
            if (!tries) ++others; else slot[at] = c << 16 | ((slot[at] & 0xFFFF) + 1); }   // (a picture has 38912 dots)
    }
    CASE_BODY_ARM __attribute__((noinline)) void make() {
        uint32_t best[Most]; int k = 0; uint32_t rest = others;   // how often << 16 | colour, the greatest first
        for (uint32_t s : slot) if (s) { const uint32_t v = s << 16 | s >> 16; int i; if (k < Most - 1) i = k++; else { if (v <= best[k - 1]) { rest += v >> 16; continue; } rest += best[k - 1] >> 16; i = k - 1; } for (; i && best[i - 1] < v; --i) best[i] = best[i - 1]; best[i] = v; }
        { const uint32_t v = std::min<uint32_t>(0xFFFF, std::max(rest, all / 200 + 1)) << 16 | Else; int i = k++; for (; i && best[i - 1] < v; --i) best[i] = best[i - 1]; best[i] = v; }
        n = k; for (int i = 0; i < n; ++i) colour[i] = uint16_t(best[i]);
        // Huffman's lengths in place, the rarest first (Moffat and Katajainen), then none longer than 8.
        uint32_t w[Most]; for (int i = 0; i < n; ++i) w[i] = best[n - 1 - i] >> 16;
        for (int i = 0; i <= Long; ++i) many[i] = 0;
        if (n == 1) many[1] = 1;
        else {
            w[0] += w[1]; int root = 0, leaf = 2;
            for (int next = 1; next < n - 1; ++next) { if (leaf >= n || w[root] < w[leaf]) { w[next] = w[root]; w[root++] = uint32_t(next); } else w[next] = w[leaf++]; if (leaf >= n || (root < next && w[root] < w[leaf])) { w[next] += w[root]; w[root++] = uint32_t(next); } else w[next] += w[leaf++]; }
            w[n - 2] = 0; for (int i = n - 3; i >= 0; --i) w[i] = w[w[i]] + 1;
            int left = 1, used = 0, next = n - 1; uint32_t depth = 0; root = n - 2;
            while (left > 0) { while (root >= 0 && w[root] == depth) { ++used; --root; } while (left > used) { w[next--] = depth; --left; } left = 2 * used; ++depth; used = 0; }
            for (int i = 0; i < n; ++i) ++many[std::min<uint32_t>(w[i], Long)];
            uint32_t sum = 0; for (int i = 1; i <= Long; ++i) sum += uint32_t(many[i]) << (Long - i);
            for (; sum > 1u << Long; --sum) { --many[Long]; for (int i = Long - 1; i; --i) if (many[i]) { --many[i]; many[i + 1] = uint8_t(many[i + 1] + 2); break; } }
        }
        memset(known, 0, sizeof known); uint32_t code = 0; int i = 0;
        for (int l = 1; l <= Long; ++l, code <<= 1) for (int q = many[l]; q > 0; --q, ++i, ++code) { const uint32_t c = colour[i], v = uint32_t(l) << 8 | code; if (c == Else) { elseCode = v; continue; } uint32_t at = place(c) >> 2; while (known[at]) at = (at + 1) & (Known - 1); known[at] = c << 16 | v; }
    }
    // A row's dots; says where it ends.
    CASE_BODY_ARM __attribute__((noinline)) uint16_t *pack(uint16_t *to, const uint16_t *d, int k) const {
        uint32_t bits = 0, was = ~0u, q = 0, l = 0; int have = -16; const uint32_t *const s = known;   // was: the dot before, if it has a code; have: bits there, less 16
        const auto put = [&](uint32_t code, uint32_t n) __attribute__((always_inline)) { bits = bits << n | code; have += int(n); if (have >= 0) { *to++ = uint16_t(bits >> have); have -= 16; } };
        for (const uint16_t *const e = d + k; d < e;) {
#ifdef __arm__
            // As below, as long as every dot has a code and stands in its first place; the dot at which it ends is looked at below.
            { uint32_t c, x, v; const uint32_t times = 0x9E3779B1u;
              asm volatile(".syntax unified\n"
                "1: ldrh %[c], [%[d]], #2\n cmp %[c], %[was]\n bne 3f\n"
                "2: orr %[bits], %[q], %[bits], lsl %[l]\n adds %[have], %[have], %[l]\n lsrpl %[x], %[bits], %[have]\n subpl %[have], %[have], #16\n strhpl %[x], [%[to]], #2\n cmp %[d], %[e]\n blo 1b\n b 5f\n"
                "3: orr %[x], %[c], #0x8000\n mul %[v], %[times], %[x]\n mov %[v], %[v], lsr #24\n ldr %[v], [%[s], %[v], lsl #2]\n cmp %[x], %[v], lsr #16\n bne 4f\n"
                " mov %[was], %[c]\n and %[q], %[v], #0xFF\n mov %[l], %[v], lsr #8\n and %[l], %[l], #0xFF\n"
                " orr %[bits], %[q], %[bits], lsl %[l]\n adds %[have], %[have], %[l]\n lsrpl %[x], %[bits], %[have]\n subpl %[have], %[have], #16\n strhpl %[x], [%[to]], #2\n cmp %[d], %[e]\n blo 1b\n b 5f\n"
                "4: sub %[d], %[d], #2\n5:\n"
                : [d] "+r"(d), [was] "+r"(was), [q] "+r"(q), [l] "+r"(l), [bits] "+r"(bits), [have] "+r"(have), [to] "+r"(to), [c] "=&r"(c), [x] "=&r"(x), [v] "=&r"(v) : [e] "r"(e), [s] "r"(s), [times] "r"(times) : "cc", "memory");
              if (d == e) break; }
#endif
            const uint32_t c = *d++;
            if (__builtin_expect(c != was, 0)) {
                const uint32_t key = c | 0x8000u; uint32_t at = place(key) >> 2, v; while ((v = s[at]) && v >> 16 != key) at = (at + 1) & (Known - 1);
                if (!v) { put(elseCode & 0xFF, elseCode >> 8); put(c & 0x7FFF, 15); was = ~0u; continue; }
                was = c; q = v & 0xFF; l = v >> 8 & 0xFF;
            }
            put(q, l);
        }
        if (have > -16) *to++ = uint16_t(bits << -have); return to;
    }
    // Back again. `t`: what the next 8 bits say, colour << 16 | length.
    CASE_BODY_ARM __attribute__((noinline)) static void table(uint32_t *t, const uint8_t *many, const uint16_t *colour) {
        for (int l = 1; l <= Long; ++l) for (int q = many[l - 1]; q > 0; --q) { const uint32_t v = uint32_t(*colour++) << 16 | uint32_t(l); for (int i = 1 << (Long - l); i > 0; --i) *t++ = v; } }
    CASE_BODY_ARM __attribute__((noinline)) static const uint16_t *unpack(uint32_t *w, const uint16_t *p, int k, const uint32_t *t) {   // k: even
        uint32_t bits = uint32_t(p[0]) << 16 | p[1], have = 32; p += 2; const auto more = [&] { if (have < 16) { bits |= uint32_t(*p++) << (16 - have); have += 16; } };
        while (k > 0) {
#ifdef __arm__
            // Two dots a turn, as long as neither is one of the others. `spare`: bits there beyond 16, in its lowest byte; a shift by a register takes only that.
            { uint32_t spare = have - 16, a, b, x, y; const uint32_t high = 0xFFFF0000u;
              asm volatile(".syntax unified\n1:\n"
                " mov r12, %[bits], lsr #24\n ldr %[a], [%[t], r12, lsl #2]\n subs %[k], %[k], #2\n blt 5f\n mov %[x], %[bits], lsl %[a]\n mov r12, %[x], lsr #24\n ldr r12, [%[t], r12, lsl #2]\n sub lr, %[spare], %[a]\n ands %[b], %[a], r12\n bpl 3f\n"
                " sub %[spare], lr, r12\n and %[b], r12, %[high]\n mov %[y], %[x], lsl r12\n movs lr, %[spare], lsl #24\n orr %[b], %[b], %[a], lsr #16\n ldrhmi r12, [%[p]], #2\n rsbmi lr, %[spare], #0\n str %[b], [%[w]], #4\n addmi %[spare], %[spare], #16\n orrmi %[y], %[y], r12, lsl lr\n"
                " mov r12, %[y], lsr #24\n ldr %[a], [%[t], r12, lsl #2]\n subs %[k], %[k], #2\n blt 6f\n mov %[x], %[y], lsl %[a]\n mov r12, %[x], lsr #24\n ldr r12, [%[t], r12, lsl #2]\n sub lr, %[spare], %[a]\n ands %[b], %[a], r12\n bpl 4f\n"
                " sub %[spare], lr, r12\n and %[b], r12, %[high]\n mov %[bits], %[x], lsl r12\n movs lr, %[spare], lsl #24\n orr %[b], %[b], %[a], lsr #16\n ldrhmi r12, [%[p]], #2\n rsbmi lr, %[spare], #0\n str %[b], [%[w]], #4\n addmi %[spare], %[spare], #16\n orrmi %[bits], %[bits], r12, lsl lr\n"
                " b 1b\n6: mov %[bits], %[y]\n5: add %[k], %[k], #2\n b 7f\n4: mov %[bits], %[y]\n3: add %[k], %[k], #2\n7:\n"
                : [bits] "+r"(bits), [spare] "+r"(spare), [p] "+r"(p), [w] "+r"(w), [k] "+r"(k), [a] "=&r"(a), [b] "=&r"(b), [x] "=&r"(x), [y] "=&r"(y) : [t] "r"(t), [high] "r"(high) : "r12", "lr", "cc", "memory");
              have = (spare & 0xFF) + 16; if (k <= 0) break; }
#endif
            uint32_t two = 0; for (int i = 0; i < 2; ++i) { const uint32_t q = t[bits >> 24]; bits <<= q & 0xFF; have -= q & 0xFF; more(); uint32_t c = q >> 16; if (!c) { c = bits >> 17 | 0x8000u; bits <<= 15; have -= 15; more(); } two |= c << i * 16; } *w++ = two; k -= 2;
        }
        return p - (have >> 4);
    }
};

struct Ring {
    static constexpr uint8_t Turn = 255;                          // in place of a picture's or a row's first byte: on at the ring's start
    uint8_t *mem = nullptr; uint32_t size = 0; volatile uint32_t made = 0, taken = 0;   // bytes, and never back to 0: how much is whole; how much was shown
    void begin(void *m, uint32_t bytes) { mem = static_cast<uint8_t *>(m); size = (bytes - 4) & ~3u; made = taken = 0; }   // (a row is read up to 4 bytes beyond its end)
    // A picture: which one, how many colours, its length / 2; how many have 1 .. 8 bits; the colours. Then the rows, whole words each: first column / 2, dots / 2, the codes.
    struct Head { uint8_t is, colours; uint16_t half; uint8_t many[Codes::Long]; uint16_t colour[Codes::Most]; uint32_t bytes() const { return (offsetof(Head, colour) + colours * 2u + 3) & ~3u; } };
    static constexpr int RowMost = 4 + Screen * (Codes::Long + 15) / 8;
};

// What the drawing works in. Small: whose drawing it is, and how wide the body lies in each row, which the menu reads long after its
// picture; large: only what is under way, worth nothing between two pictures.
struct Aside {
    struct Small { CaseBody::Rows *rows; CaseBody::Hole *hole; const CaseBody::Hole *veil; bool veiled, quick; float dim, lightGoes, shaded, brightest; CaseBody::SoftDot *edges; int edgesMost, edgesRoom, top, bottom, paperCount;
        CaseBody::Hole *plateOf; CaseBody::Known *knowing; void (*below)(); const volatile bool *given; CaseBody::Inside inside; CaseStage::To *now; const CaseBody::Hole *paper[2]; int16_t span0[Rows], span1[Rows];
        void take() { using namespace CaseBody; rows = CaseBody::rows; hole = CaseBody::hole; veil = CaseBody::veil; veiled = CaseBody::veiled; quick = CaseBody::quick; dim = CaseBody::dim; lightGoes = CaseBody::lightGoes; shaded = CaseBody::shaded; brightest = CaseBody::brightest;
            edges = CaseBody::edges; edgesMost = CaseBody::edgesMost; edgesRoom = CaseBody::edgesRoom; top = CaseBody::top; bottom = CaseBody::bottom; plateOf = CaseBody::plateOf; knowing = CaseBody::knowing; below = CaseBody::below; given = CaseBody::given; inside = CaseBody::inside;
            now = CaseStage::now; paperCount = CaseStage::paperCount; paper[0] = CaseStage::paper[0]; paper[1] = CaseStage::paper[1]; memcpy(span0, CaseStage::span0, sizeof span0); memcpy(span1, CaseStage::span1, sizeof span1); }
        void give() const { CaseBody::rows = rows; CaseBody::hole = hole; CaseBody::veil = veil; CaseBody::veiled = veiled; CaseBody::quick = quick; CaseBody::dim = dim; CaseBody::lightGoes = lightGoes; CaseBody::shaded = shaded; CaseBody::brightest = brightest;
            CaseBody::edges = edges; CaseBody::edgesMost = edgesMost; CaseBody::edgesRoom = edgesRoom; CaseBody::top = top; CaseBody::bottom = bottom; CaseBody::plateOf = plateOf; CaseBody::knowing = knowing; CaseBody::below = below; CaseBody::given = given; CaseBody::inside = inside;
            CaseStage::now = now; CaseStage::paperCount = paperCount; CaseStage::paper[0] = paper[0]; CaseStage::paper[1] = paper[1]; memcpy(CaseStage::span0, span0, sizeof span0); memcpy(CaseStage::span1, span1, sizeof span1); } };
    Small menu, painter;
    struct Large { CaseBody::Rows rows; CaseBody::Hole hole; uint32_t shares[256]; uint8_t shines[256]; CaseBody::Standing standing; StageShadow::Shape shapes[CaseBody::Standing::Max]; StageUnder::Net net; StageShadow::Curve curve; } large;
    template <class F> void each(F &&f) { f(&large.rows, &CaseBody::ownRows, sizeof large.rows); f(&large.hole, &CaseBody::ownHole, sizeof large.hole); f(large.shares, CaseBody::shares, sizeof large.shares); f(large.shines, CaseBody::shines, sizeof large.shines);
        f(&large.standing, &CaseStage::standing, sizeof large.standing); f(large.shapes, CaseStage::shapes, sizeof large.shapes); f(&large.net, &StageUnder::net, sizeof large.net); f(&large.curve, &StageShadow::curves[0], sizeof large.curve); }
    volatile bool half = false;                                   // the painter is in the middle of a picture
    // The painter's thread, round a picture.
    void begins(CaseBody::SoftDot *own, int most, const volatile bool *stop) { menu.take(); half = true; CaseBody::edges = own; CaseBody::edgesMost = most; CaseBody::rows = &CaseBody::ownRows; CaseBody::hole = &CaseBody::ownHole; CaseBody::lightGoes = 0; CaseBody::dim = 1; CaseBody::plateOf = nullptr; CaseBody::below = nullptr; CaseBody::given = stop; }
    void ends() { menu.give(); half = false; }
    // The menu, before and after it draws. It must not wait for anything in between: the painter would go on in the menu's places.
    bool away() { if (!half) return false; painter.take(); each([](void *mine, void *places, size_t n) { memcpy(mine, places, n); }); menu.give(); StageShadow::curves[0].known = false; return true; }
    void back() { menu.take(); each([](void *mine, void *places, size_t n) { memcpy(places, mine, n); }); painter.give(); }
};

struct Painter {
    static constexpr int Edges = 1100 + CaseBody::KnownWide;      // a piece of the open case has at most some 800 soft dots
    static constexpr uint32_t Strength = uint32_t(StageUnder::Kept::Room), Canvas = uint32_t(Screen) * Rows * 2, Least = 48 * 1024;   // Least: three pictures
    static constexpr int Late = 1, Slow = 8;
    Ring ring; Aside aside; Way way, way0; CaseBody::Art art; CaseBody::Inside inside; const uint16_t *back = nullptr; uint16_t *canvas = nullptr; uint32_t *strength = nullptr; CaseBody::SoftDot *edges = nullptr;
    StageUnder::Kept kept; StageCompose::Covered covered; int16_t left[Rows], right[Rows], x0[Rows], x1[Rows]; Codes codes; uint32_t table[1 << Codes::Long]; alignas(4) uint8_t line[Ring::RowMost];
    volatile int wanted = 0, drawn = 0; volatile bool stop = false, done = false, full = false; bool opens = false;   // refreshes of the way: which is on show, how far the ring goes; done: the way is drawn to its end; full: the ring is
    CaseBody::Pose last; float lastLid = -1, lastQuiet = 0;
    int shown = 0; int16_t now0[Rows], now1[Rows];                // the menu's: the picture on the stage and how wide it lies there
    // `cov`: what stands on the stage at rest, in the arena's columns; null for the way open: nobody knows yet how the shut case will
    // stand when the press comes: show() is told.
    void begin(const Way &w, const uint16_t *backdrop, const StageCompose::Covered *cov) {
        opens = !cov; full = false; lastLid = -9;
        way = w; way.n = 0; way0 = way; back = backdrop; memcpy(canvas, back, Canvas); kept.valid = false; kept.strength = strength; wanted = drawn = shown = 0; stop = done = false;
        for (int y = 0; y < Rows; ++y) { covered.x0[y] = int16_t(StageShadow::Width); covered.x1[y] = 0; const bool any = cov && cov->x0[y] < cov->x1[y]; now0[y] = int16_t(any ? std::max(0, cov->x0[y] + CaseStage::Column) & ~1 : Screen); now1[y] = int16_t(any ? std::min(Screen, (cov->x1[y] + CaseStage::Column + 1) & ~1) : 0); }
        CaseBody::baseCut(); CaseBody::spineCut(); CaseBody::lidCut();   // made here: the first who asks makes them, and that must not be both
    }
    void picture(const CaseBody::OpenPose &o) {
        aside.begins(edges, Edges, &stop); CaseBody::inside = inside;
        CaseStage::To to{canvas + CaseStage::Column, nullptr, back + CaseStage::Column, nullptr, covered, kept, StageShadow::law(StageShadow::heightOf(int(o.p.scale * 4096), 4096, int(-o.p.y * 256), GameCaseRaster::RestLift), 4096, StageShadow::Behind), left, right};
        CaseStage::open(to, o, art); CaseStage::widen(to); aside.ends();
    }
    // The thread. rest(waits): sleeps while waits() says so; the menu wakes it after show() and when it sets `stop`.
    template <class Rest> void paint(Rest &&rest) {
        uint32_t at = ring.made, packed = 0; const auto room = [&](uint32_t bytes) { rest([&] { return full = !stop && at + bytes - ring.taken > ring.size; }); return !stop; };
        const auto contiguous = [&](uint32_t bytes) { const uint32_t left = ring.size - at % ring.size; if (left >= bytes) return room(bytes); if (!room(left + bytes)) return false; ring.mem[at % ring.size] = uint8_t(Ring::Turn); at += left; return true; };
        while (!stop) {
            // What is over already is not drawn any more, nor what will be before it is ready. In the slow first refreshes every second
            // one has a picture: there the lid goes 3 or 4 degrees a refresh, and where it is fast none may be missing.
            const auto skips = [&] { return (opens && way.n <= CaseMove::Body::Soon) || (wanted ? way.n <= wanted + Late : !opens && ring.size < 400 * 1024 && way.n < Slow && (way.n & 1)); };
            // And where it hardly moves any more, nothing on it by a quarter of a dot, the picture before is still the right one.
            const auto same = [&] { const CaseBody::Pose p = way.body.pose({}); return fabsf(p.yaw - last.yaw) * 64 + fabsf(p.tilt - last.tilt) * 57 + fabsf(p.roll - last.roll) * 64 + fabsf(p.y - last.y) + fabsf(way.in.lid.a - lastLid) * 2.2f + fabsf(way.in.quiet - lastQuiet) * 4 < .25f; };
            do way.tick(); while (way.goes(opens) && (skips() || same())); last = way.body.pose({}); lastLid = way.in.lid.a; lastQuiet = way.in.quiet;
            if (!way.goes(opens)) break;
            picture(way.pose()); if (stop) return;
            // How far it differs from the backdrop in each row; the code, from every eighth of them, for this picture and the next; and all of them packed.
            const bool counts = !(packed++ & 1); if (counts) codes.begin();
            for (int y = 0; y < Rows; ++y) {
                int a = std::max(0, covered.x0[y] + CaseStage::Column) & ~1, b = std::min(Screen, (covered.x1[y] + CaseStage::Column + 1) & ~1); const auto two = [&](const uint16_t *from, int x) { return *reinterpret_cast<const StageRuns::Word *>(from + y * Screen + x); };
                if (covered.x0[y] >= covered.x1[y]) a = b = 0;
                const auto eight = [&](int x) { return ((two(canvas, x) ^ two(back, x)) | (two(canvas, x + 2) ^ two(back, x + 2)) | (two(canvas, x + 4) ^ two(back, x + 4)) | (two(canvas, x + 6) ^ two(back, x + 6))) == 0; };
                while (a + 8 <= b && eight(a)) a += 8;
                while (a < b && two(canvas, a) == two(back, a)) a += 2;
                while (b - 8 >= a && eight(b - 8)) b -= 8;
                while (a < b && two(canvas, b - 2) == two(back, b - 2)) b -= 2;
                x0[y] = int16_t(a); x1[y] = int16_t(b); if (counts && (y & 7) == 4 && a < b) codes.count(canvas + y * Screen + a, b - a);
            }
            if (counts) codes.make();
            if (!contiguous(sizeof(Ring::Head))) return;
            const uint32_t at0 = at; auto *const head = reinterpret_cast<Ring::Head *>(ring.mem + at % ring.size); head->is = uint8_t(way.n); head->colours = uint8_t(codes.n); memcpy(head->many, codes.many + 1, sizeof head->many); memcpy(head->colour, codes.colour, size_t(codes.n) * 2); at += head->bytes();
            for (int y = 0; y < Rows; ++y) {
                const int k = x1[y] - x0[y]; line[0] = uint8_t(x0[y] / 2); line[1] = uint8_t(k / 2); const uint32_t bytes = (uint32_t(reinterpret_cast<uint8_t *>(codes.pack(reinterpret_cast<uint16_t *>(line + 2), canvas + y * Screen + x0[y], k)) - line) + 3) & ~3u;
                if (!contiguous(bytes)) return; StageRuns::copy(reinterpret_cast<StageRuns::Word *>(ring.mem + at % ring.size), reinterpret_cast<const StageRuns::Word *>(line), int(bytes >> 2)); at += bytes;
            }
            head->half = uint16_t((at - at0) / 2);
            ring.made = at; drawn = way.n;
        }
        done = true;
    }
    // The menu, at refresh n of the way: lays down what is there up to n. `stage`: column 0 of the case's first row. False: nothing new. wrote: rows and columns, the last row included.
    // `from`: up to that refresh the box still came to rest in the hand, those pictures are passed over; `on`: what stands on the stage where no picture of this way was laid yet.
    bool show(int n, int from, const StageCompose::Covered &on, uint16_t *stage, int (&wrote)[4]) {
        wanted = n; uint32_t at = ring.taken, to = 0; const uint32_t end = ring.made, size = ring.size; const Ring::Head *head = nullptr;
        // The last one that is due. What came too late, or was over before the box came to rest, is passed over.
        while (at != end) {
            uint32_t next = at, o = next % size; if (ring.mem[o] == Ring::Turn) next += size - o, o = 0;
            const auto *const h = reinterpret_cast<const Ring::Head *>(ring.mem + o); if (h->is > n) break;
            at = next + h->half * 2u; if (h->is > from) head = h, to = o;
        }
        if (head) {
            const bool first = opens && !shown; shown = head->is; Codes::table(table, head->many, head->colour); to += head->bytes();
            for (int y = 0; y < Rows; ++y) {
                if (to == size || ring.mem[to] == Ring::Turn) to = 0;
                const uint8_t *const p = ring.mem + to; const int l = p[0] * 2, k = p[1] * 2; uint16_t *const line = stage + y * Screen; const uint16_t *codes = reinterpret_cast<const uint16_t *>(p + 2);
                const int a = first ? std::max(0, on.x0[y] + CaseStage::Column) & ~1 : now0[y], b = first ? std::min(Screen, (on.x1[y] + CaseStage::Column + 1) & ~1) : now1[y];
                const auto lies = [&](int x0, int x1) { wrote[0] = std::min(wrote[0], y); wrote[1] = std::max(wrote[1], y); wrote[2] = std::min(wrote[2], x0); wrote[3] = std::max(wrote[3], x1); };
                const auto bare = [&](int x0, int x1) { if (x0 < x1) { StageRuns::copy(reinterpret_cast<StageRuns::Word *>(line + x0), reinterpret_cast<const StageRuns::Word *>(back + y * Screen + x0), (x1 - x0) >> 1); lies(x0, x1); } };
                if (k) {   // by way of a line on the stack: so it goes out eight words a write
                    bare(a, std::min(b, l)); alignas(4) uint32_t dots[Screen / 2]; codes = Codes::unpack(dots, codes, k, table); StageRuns::copy(reinterpret_cast<StageRuns::Word *>(line + l), reinterpret_cast<const StageRuns::Word *>(dots), k >> 1); lies(l, l + k); bare(std::max(a, l + k), b);
                } else bare(a, b);
                to = uint32_t(reinterpret_cast<const uint8_t *>(codes) - ring.mem + 3) & ~3u; now0[y] = int16_t(k ? l : Screen); now1[y] = int16_t(k ? l + k : 0);
            }
        }
        ring.taken = at; return head != nullptr;
    }
    // Nothing lies ready any more though the way goes on: drawn at once it gets on faster than from what this thread is left.
    bool behind(int n) const { return ring.taken == ring.made && !done && n > shown + 1; }
    // Afterwards the case is drawn as always: what the last picture covers on the stage, for whoever clears it.
    void leaves(StageCompose::Covered &cov) const { for (int y = 0; y < Rows; ++y) { cov.x0[y] = int16_t(now0[y] < now1[y] ? now0[y] - CaseStage::Column : StageShadow::Width); cov.x1[y] = int16_t(now0[y] < now1[y] ? now1[y] - CaseStage::Column : 0); } }
};
}

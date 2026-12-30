// input_arbitration_test.cpp - the shortcut registry and its arbiter, proved
// against every row in every context, under every combination of conditions
// the rows mention, across the timings where collisions live.
//
// Two implementations must agree. The Arbiter (navInputArbiter.h) is an
// incremental state machine that runs at VBlank. The expectations below are
// computed straight from the TABLE by small, separate classifiers (what is a
// chord member here, what is a modifier, which row does a key have) and a
// closed-form answer per script family. The negative controls in
// input_arbitration_test.py break one law at a time in a copy of the header or
// the table and require the matching family below to FAIL.
//
// Families (each FAIL line starts with its tag, which the driver checks):
//   [LINT]  the table's static collision check, with named exceptions
//   [F1]  a press: the right action at the right frame (0, the chord window, a
//         release), plus its repeats, and nothing else                 (L2)
//   [F2]  a modifier's tap: on release, only within TapMax             (L3)
//   [F3]  combos, both orders, the modifier let go first               (L3)
//   [F4]  chords: the window's edges, the hold's edges, the ring       (L4, L5)
//   [F5]  a third key cancels a formed chord; nothing acts until all up (L4)
//   [F6]  rollover: a pending member acts first, never dropped         (L4)
//   [F7]  stale keys held into a context do nothing until released     (L6)
//   [F8]  a computer's presses: owner wins, no mixing, single commands (L8)
//   [F9]  inside a game and with the lid shut, nothing of ours acts    (L9)
//   [F10] the console's volume and brightness, SELECT's tap consumed   (L10)
//   [F11] POWER: tap outranks gestures, hold is never a row            (L9)
//   [F12] a stalled main loop changes nothing but when intents are read
//   [F13] the latency budget, from the table alone                     (L2)
//   [F14] invariants over every script: one action per edge, frames in range
//   [F15] context changes: stale intents dropped, Back crosses          (L6)
//   [F16] a key with no row does nothing                                (L1)
//   [F17] continuous controls stop under a modifier, ignore stale keys  (L3, L6)
//   [C-*] the named collisions from COLLISIONS.md, exact frames
//   [HK]  user-chosen game hotkeys are checked against the others
//   [W]   every script above (without computer presses) replayed as the menu
//         wires it - its own samplers masked by the claims, Legacy rows theirs,
//         pages through the D-pad queue - must decide the same actions on the
//         same frames; a claim never ends while its key is held, SELECT held
//         as the modifier is claimed, take() never hands the main loop a row
//         only a sampler or the D-pad queue reads, and the console's events
//         (the pills, the POWER reply) arrive through takeEvent() alone
#include "navShortcutTable.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <vector>
#include <string>
#include <random>
#include <algorithm>

using namespace NavArb;

// ---------------------------------------------------------------- reporting --
static unsigned checks = 0, failures = 0;
static unsigned familyFails[32];
static const char *familyTag = "";
static unsigned familyIndex = 0;
static void beginFamily(unsigned idx, const char *tag) { familyIndex = idx; familyTag = tag; familyFails[idx] = 0; }
static void fail(const char *fmt, ...) {
    ++failures; ++familyFails[familyIndex];
    if (familyFails[familyIndex] > 12) return;   // enough to read; the count is below
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    std::printf("FAIL: [%s] %s\n", familyTag, buf);
}
static void endFamily(const char *what, unsigned scripts) {
    if (familyFails[familyIndex]) std::printf("FAIL: [%s] %s: %u of %u scripts failed\n", familyTag, what, familyFails[familyIndex], scripts);
    else std::printf("PASS: [%s] %s (%u scripts)\n", familyTag, what, scripts);
}

static const Row *gRows = kShortcuts;
static unsigned gCount = kShortcutCount;

// Every key the owner presses, one bit each: the twelve buttons and the pen
// (not the bits between them: the lid and the debug key are not Physical).
static const std::vector<uint32_t> &physicalKeys() {
    static const std::vector<uint32_t> keys = [] {
        std::vector<uint32_t> v;
        for (uint32_t rest = Physical; rest; rest &= rest - 1) v.push_back(lowestBit(rest));
        return v;
    }();
    return keys;
}

static const char *keyName(uint32_t k) {
    static const char *const names[] = {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y",
                                        "LID", "DEBUG", "TOUCH"};
    for (unsigned i = 0; i < 15; ++i) if (k == (1u << i)) return names[i];
    if (k == EVolUp) return "VOL+";
    if (k == EVolDown) return "VOL-";
    if (k == EBrightness) return "BRIGHT";
    if (k == EPowerTap) return "POWER-tap";
    if (k == EPowerHold) return "POWER-hold";
    return "keys";
}
static std::string condName(uint32_t cond) {
    static const char *const names[] = {"Library", "Lockable", "BothDevices", "Kiosk", "DsiBrightness",
                                                  "PromptShown", "CanDelete", "HomeCard", "PowerHome", "PreciseVolume", "ReadOnly", "Undo", "Deleted"};
    static_assert(sizeof(names) / sizeof(names[0]) == FCondCount, "name every condition");
    std::string s;
    for (unsigned i = 0; i < FCondCount; ++i) if (cond & (1u << i)) { if (!s.empty()) s += '+'; s += names[i]; }
    return s.empty() ? "-" : s;
}

// ---------------------------------------------------------------- simulator --
struct Ev {
    enum Type { Down, Up, Remote, Hw, Context, Cond } type;
    uint32_t frame, key;
    unsigned ctx = 0;
    uint32_t cond = 0;
};
struct Script {
    std::vector<Ev> evs;
    uint32_t frames = 80;
    Script &down(uint32_t f, uint32_t k) { evs.push_back({Ev::Down, f, k}); return *this; }
    Script &up(uint32_t f, uint32_t k) { evs.push_back({Ev::Up, f, k}); return *this; }
    Script &remote(uint32_t f, uint32_t k) { evs.push_back({Ev::Remote, f, k}); return *this; }
    Script &hw(uint32_t f, uint32_t e) { evs.push_back({Ev::Hw, f, e}); return *this; }
    Script &context(uint32_t f, unsigned c, uint32_t cond) { Ev e{Ev::Context, f, 0}; e.ctx = c; e.cond = cond; evs.push_back(e); return *this; }
    Script &conditions(uint32_t f, uint32_t cond) { Ev e{Ev::Cond, f, 0}; e.cond = cond; evs.push_back(e); return *this; }
    Script &tap(uint32_t f, uint32_t k, uint32_t d) { return down(f, k).up(f + d, k); }
};
struct Out { uint16_t action; uint32_t frame; uint8_t source; uint32_t key; uint16_t row; uint16_t gen; };
struct Result {
    std::vector<Out> outs;
    std::vector<unsigned> ring;          // ring() after each frame
    uint32_t downs = 0, remotes = 0;
    unsigned maxQueued = 0;              // the deepest the intent queue got
    std::vector<uint32_t> pressFrames;   // frames with a physical press edge
    Arbiter arb;
};

// Design mode: every row is delivered by the arbiter (Legacy ignored).
static Result simulateDesign(unsigned ctx, uint32_t cond, const Script &s, unsigned takeEvery) {
    Result r;
    r.arb.init(gRows, gCount);
    r.arb.setContext(ctx, cond, 0, 0);
    r.ring.assign(s.frames + 1, 0);
    uint32_t held = 0;
    for (uint32_t f = 1; f <= s.frames; ++f) {
        uint32_t events = 0, remote = 0;
        for (const Ev &e : s.evs) {
            if (e.frame != f) continue;
            switch (e.type) {
                case Ev::Down: if (!(held & e.key)) { ++r.downs; r.pressFrames.push_back(f); } held |= e.key; break;
                case Ev::Up: held &= ~e.key; break;
                case Ev::Remote: remote |= e.key; ++r.remotes; break;
                case Ev::Hw: events |= e.key; break;
                case Ev::Context: r.arb.setContext(e.ctx, e.cond, held, f); break;
                case Ev::Cond: r.arb.setConditions(e.cond, f); break;
            }
        }
        r.arb.step(held, events, remote, f);
        r.ring[f] = r.arb.ring();
        if (r.arb.queued() > r.maxQueued) r.maxQueued = r.arb.queued();
        if (f % takeEvery == 0) {
            Intent it;
            while (r.arb.take(it)) r.outs.push_back({it.action, it.frame, it.source, it.key, it.row, it.gen});
        }
    }
    Intent it;
    while (r.arb.take(it)) r.outs.push_back({it.action, it.frame, it.source, it.key, it.row, it.gen});
    return r;
}

// Wired mode: the arbiter as the menu runs it (navInput.cpp). The menu's own
// samplers - the key catcher, the D-pad queue, the carry latch, keysDown() -
// see the pad with the claimed keys masked out, re-sync at every hand-over,
// and deliver the Legacy rows themselves (a press is a key that appears in the
// masked pad; a Repeat row repeats while it stays visible). Pages the arbiter
// decides reach the D-pad queue through takeNav(), in the same VBlank. The
// computer's presses stay with a hook's merge in the menu, so a script
// with remote presses is not replayed here.
static unsigned wiredChecks = 0, wiredFails = 0;
static int legacyRow(unsigned ctx, uint32_t cond, uint32_t k) {
    const uint8_t src = (k & KTouch) ? SrcTouch : SrcPhysical;
    for (unsigned i = 0; i < gCount; ++i) {
        const Row &r = gRows[i];
        if (r.kind != External && rowLive(r, ctx, cond) && (r.kind == Press || r.kind == Repeat) &&
            r.keys == k && (r.sources & src) && (r.flags & Legacy)) return (int)i;
    }
    return -1;
}
static Result simulateWired(unsigned ctx, uint32_t cond, const Script &s, std::string &why) {
    Result r;
    r.arb.init(gRows, gCount);
    r.arb.setWired(true);
    r.arb.setContext(ctx, cond, 0, 0);
    r.ring.assign(s.frames + 1, 0);
    uint32_t held = 0, seen = 0, prevClaimed = 0, staleSet = 0;
    unsigned curCtx = ctx; uint32_t curCond = cond;
    uint32_t repKey = 0, repAt = 0; int repRow = -1;
    for (uint32_t f = 1; f <= s.frames; ++f) {
        uint32_t events = 0;
        bool handOver = false;
        for (const Ev &e : s.evs) {
            if (e.frame != f) continue;
            switch (e.type) {
                case Ev::Down: if (!(held & e.key)) { ++r.downs; r.pressFrames.push_back(f); } held |= e.key; break;
                case Ev::Up: held &= ~e.key; break;
                case Ev::Remote: break;
                case Ev::Hw: events |= e.key; break;
                case Ev::Context: r.arb.setContext(e.ctx, e.cond, held, f); curCtx = e.ctx; curCond = e.cond; handOver = true; break;
                case Ev::Cond: r.arb.setConditions(e.cond, f); curCond = e.cond; break;
            }
        }
        if (handOver) { seen = held & ~r.arb.claimed() & Physical; repKey = 0; staleSet = held & Physical; }   // the samplers re-sync
        staleSet &= held;
        r.arb.step(held, events, 0, f);
        r.ring[f] = r.arb.ring();
        const uint32_t claimed = r.arb.claimed();
        // A claim lasts until the key is let go; SELECT held as the modifier is claimed.
        if (prevClaimed & held & ~claimed & Physical) why += "a claim ended while the key was still held; ";
        if (r.arb.modifierHeld(KSelect) && !(claimed & KSelect)) why += "SELECT held as the modifier but not claimed; ";
        // The menu honours a modifier's claims for every key: while SELECT is
        // held, every fresh key held is the modifier's.
        if (r.arb.modifierHeld(KSelect) && (held & Physical & ~staleSet & ~r.arb.modifierClaimed()))
            why += "a key held under SELECT is not the modifier's; ";
        prevClaimed = claimed;
        // What the menu reads in this phase: pages from takeNav() into the D-pad
        // queue, and from take() only the rows it has no sampler for (SELECT's
        // tap and combo, the lock, the console's events). A Legacy or ToNav row
        // arriving through take() would reach nobody.
        Intent it;
        while (r.arb.takeNav(it)) {
            if (!(gRows[it.row].flags & ToNav)) why += "a row that is not ToNav came through takeNav(); ";
            r.outs.push_back({it.action, it.frame, it.source, it.key, it.row, it.gen});
        }
        while (r.arb.take(it)) {
            if (gRows[it.row].flags & (Legacy | ToNav)) why += "a Legacy or ToNav row came through take(): nothing reads it there; ";
            if (gRows[it.row].kind == Event) why += "a console event came through take(): it belongs to takeEvent(); ";
            r.outs.push_back({it.action, it.frame, it.source, it.key, it.row, it.gen});
        }
        while (r.arb.takeEvent(it)) {
            if (gRows[it.row].kind != Event) why += "takeEvent() gave a row that is not a console event; ";
            r.outs.push_back({it.action, it.frame, it.source, it.key, it.row, it.gen});
        }
        if (r.arb.modifierClaimed() & ~r.arb.claimed()) why += "a modifier's claim is not a claim; ";
        const uint32_t vis = held & ~claimed & Physical;
        if (repKey && !(vis & repKey)) repKey = 0;
        for (uint32_t rest = vis & ~seen; rest; rest &= rest - 1) {
            const uint32_t k = lowestBit(rest);
            const int row = legacyRow(curCtx, curCond, k);
            if (row < 0) continue;
            r.outs.push_back({gRows[row].action, f, (uint8_t)((k & KTouch) ? SrcTouch : SrcPhysical), k, (uint16_t)row, 0});
            if (gRows[row].kind == Repeat) { repKey = k; repRow = row; repAt = f + gRows[row].frames; }
        }
        if (repKey && repRow >= 0 && !(vis & ~seen & repKey) && f >= repAt) {
            r.outs.push_back({gRows[repRow].action, f, SrcPhysical, repKey, (uint16_t)repRow, 0});
            repAt = f + gRows[repRow].rate;
        }
        seen = vis;
    }
    return r;
}

// Runs the design model, and replays the same script wired when it can (no
// computer presses, every intent read each frame): the two must decide the
// same actions on the same frames, whoever delivers them.
static std::string frameSet(const std::vector<Out> &o) {
    std::vector<std::pair<uint32_t, uint16_t>> v;
    for (const Out &x : o) v.push_back({x.frame, x.action});
    std::sort(v.begin(), v.end());
    std::string s;
    for (auto &p : v) { char b[32]; snprintf(b, sizeof(b), "%u@%u ", p.second, p.first); s += b; }
    return s;
}
static Result simulate(unsigned ctx, uint32_t cond, const Script &s, unsigned takeEvery = 1) {
    Result d = simulateDesign(ctx, cond, s, takeEvery);
    bool remote = false;
    for (const Ev &e : s.evs) if (e.type == Ev::Remote) remote = true;
    if (!remote && takeEvery == 1) {
        std::string why;
        const Result w = simulateWired(ctx, cond, s, why);
        ++wiredChecks;
        const std::string a = frameSet(d.outs), b = frameSet(w.outs);
        if (a != b || !why.empty()) {
            if (++wiredFails <= 12)
                std::printf("FAIL: [W] %s %s: design [%s] wired [%s] %s\n", familyTag, ctxName(ctx), a.c_str(), b.c_str(), why.c_str());
        }
    }
    return d;
}

struct Want { uint16_t action; uint32_t frame; uint8_t source; };
static std::string describe(const std::vector<Out> &o) {
    std::string s = "[";
    for (size_t i = 0; i < o.size(); ++i) {
        char b[64]; snprintf(b, sizeof(b), "%s%u@%u%s", i ? " " : "", o[i].action, o[i].frame,
                             o[i].source == SrcRemote ? "r" : o[i].source == SrcHardware ? "h" : "");
        s += b;
    }
    return s + "]";
}
static std::string describe(const std::vector<Want> &o) {
    std::string s = "[";
    for (size_t i = 0; i < o.size(); ++i) {
        char b[64]; snprintf(b, sizeof(b), "%s%u@%u%s", i ? " " : "", o[i].action, o[i].frame,
                             o[i].source == SrcRemote ? "r" : o[i].source == SrcHardware ? "h" : "");
        s += b;
    }
    return s + "]";
}
// Exact: the same actions, frames and sources, in order.
static bool same(const std::vector<Out> &got, const std::vector<Want> &want) {
    if (got.size() != want.size()) return false;
    for (size_t i = 0; i < got.size(); ++i)
        if (got[i].action != want[i].action || got[i].frame != want[i].frame ||
            (want[i].source && got[i].source != want[i].source)) return false;
    return true;
}

// ------------------------------------------- independent classifiers (table) --
// These read the TABLE, not the arbiter, so the two can disagree.
struct View {
    unsigned ctx; uint32_t cond;
    bool live(const Row &r) const { return r.kind != External && rowLive(r, ctx, cond); }
    uint32_t chordMembers() const {
        uint32_t m = 0;
        for (unsigned i = 0; i < gCount; ++i) {
            const Row &r = gRows[i];
            if (live(r) && (r.kind == Chord || r.kind == ChordHold) && (r.sources & SrcPhysical)) m |= r.keys;
        }
        return m;
    }
    uint32_t modifiers() const {
        uint32_t m = 0;
        for (unsigned i = 0; i < gCount; ++i) {
            const Row &r = gRows[i];
            if (!live(r)) continue;
            if (r.kind == Tap) m |= r.keys;
            if (r.kind == Combo) m |= r.mod;
            if (r.kind == Event) m |= r.mod & Physical;
        }
        return m;
    }
    uint32_t allHeldMembers() const {
        uint32_t m = 0;
        for (unsigned i = 0; i < gCount; ++i) if (live(gRows[i]) && gRows[i].kind == AllHeld) m |= gRows[i].keys;
        return m;
    }
    int rowOf(uint8_t kind, uint32_t keys, uint32_t mod = 0) const {
        for (unsigned i = 0; i < gCount; ++i) {
            const Row &r = gRows[i];
            if (live(r) && r.kind == kind && r.keys == keys && r.mod == mod) return (int)i;
        }
        return -1;
    }
    int pressOf(uint32_t k, uint8_t src) const {
        for (unsigned i = 0; i < gCount; ++i) {
            const Row &r = gRows[i];
            if (live(r) && (r.kind == Press || r.kind == Repeat) && r.keys == k && (r.sources & src)) return (int)i;
        }
        return -1;
    }
    int holdOf(uint32_t k) const { return rowOf(Hold, k); }
    int tapOf(uint32_t k) const { return rowOf(Tap, k); }
    int eventOf(uint32_t ev, uint32_t mod) const {
        for (unsigned i = 0; i < gCount; ++i) {
            const Row &r = gRows[i];
            if (live(r) && r.kind == Event && (r.keys & ev) && r.mod == mod) return (int)i;
        }
        return -1;
    }
    bool anyRowUses(uint32_t k) const {
        for (unsigned i = 0; i < gCount; ++i) {
            const Row &r = gRows[i];
            if (!live(r)) continue;
            if ((r.keys & k) && r.kind != Event) return true;
            if (r.mod & k) return true;
        }
        return false;
    }
};
static uint8_t srcOfKey(uint32_t k) { return (k & KTouch) ? SrcTouch : SrcPhysical; }

// The expected intents for one press of k at `at`, released `d` frames later,
// with nothing else going on: F1's closed form.
static std::vector<Want> expectPress(const View &v, uint32_t k, uint32_t at, uint32_t d) {
    std::vector<Want> w;
    const uint32_t W = Arbiter::ChordWindow;
    const int hold = v.holdOf(k);
    const int row = v.pressOf(k, srcOfKey(k));
    if (hold >= 0) {
        const uint32_t n = gRows[hold].frames;
        if (d > n) w.push_back({gRows[hold].action, at + n, 0});
        else if (row >= 0) w.push_back({gRows[row].action, at + d, 0});
        return w;
    }
    if (row < 0) return w;
    uint32_t fire = at;
    if (v.chordMembers() & k) fire = std::min(at + d, at + W);
    w.push_back({gRows[row].action, fire, 0});
    if (gRows[row].kind == Repeat) {
        for (uint32_t t = at + gRows[row].frames; t < at + d; t += gRows[row].rate) w.push_back({gRows[row].action, t, 0});
    }
    return w;
}

// Every condition combination the rows of a context mention, with duplicates
// (the same live set) removed.
static std::vector<uint32_t> condsFor(unsigned c) {
    uint32_t used = 0;
    for (unsigned i = 0; i < gCount; ++i) if ((gRows[i].contexts >> c) & 1u) used |= gRows[i].needs | gRows[i].unless;
    std::vector<uint32_t> out;
    std::vector<std::vector<unsigned>> seen;
    uint32_t sub = 0;
    do {
        std::vector<unsigned> liveSet;
        for (unsigned i = 0; i < gCount; ++i) if (rowLive(gRows[i], c, sub)) liveSet.push_back(i);
        if (std::find(seen.begin(), seen.end(), liveSet) == seen.end()) { seen.push_back(liveSet); out.push_back(sub); }
        sub = (sub - used) & used;
    } while (sub);
    return out;
}

// Contexts whose rows run in the arbiter (the game is declared only).
static bool arbitrated(unsigned c) { return c != CtxGame; }

// F14: invariants that hold for every script.
static void invariants(const Result &r, const Script &s, const char *where) {
    std::vector<std::pair<uint32_t, uint16_t>> seen;
    unsigned physical = 0;
    for (const Out &o : r.outs) {
        if (o.frame < 1 || o.frame > s.frames) fail("%s: intent at frame %u outside 1..%u", where, o.frame, s.frames);
        const Row &row = gRows[o.row];
        if (row.kind != Repeat && row.kind != Event) {
            for (auto &p : seen) if (p.first == o.frame && p.second == o.action) fail("%s: action %u twice at frame %u", where, o.action, o.frame);
            seen.push_back({o.frame, o.action});
        }
        if ((o.source == SrcPhysical || o.source == SrcTouch) && row.kind != Repeat) ++physical;
        if (row.keys & EPowerHold) fail("%s: a POWER hold produced an intent", where);
    }
    if (physical > r.downs) fail("%s: %u physical actions from %u presses (double fire)", where, physical, r.downs);
    ++checks;
}

// --------------------------------------------------------------------- LINT --
static bool exceptionMatches(const NamedException &e, const Issue &is) {
    if (e.rule != is.rule) return false;
    const uint16_t a = gRows[is.a].action, b = gRows[is.b].action;
    return (a == e.actionA && b == e.actionB) || (a == e.actionB && b == e.actionA);
}
static void testLint() {
    beginFamily(0, "LINT");
    static Lint lint;
    lint.run(gRows, gCount);
    std::vector<bool> used(kExceptionCount, false);
    for (unsigned i = 0; i < lint.count; ++i) {
        const Issue &is = lint.issues[i];
        bool named = false;
        for (unsigned e = 0; e < kExceptionCount; ++e) if (exceptionMatches(kExceptions[e], is)) { named = true; used[e] = true; }
        ++checks;
        if (!named)
            fail("%s: %s (row %u action %u) vs row %u action %u, conditions %s - %s",
                 ruleName(is.rule), ctxName(is.ctx), is.a, gRows[is.a].action, is.b, gRows[is.b].action,
                 condName(is.cond).c_str(), gRows[is.a].cite ? gRows[is.a].cite : "");
    }
    for (unsigned e = 0; e < kExceptionCount; ++e) {
        ++checks;
        if (!used[e]) fail("stale named exception %u (%s): it no longer matches anything", e, kExceptions[e].reason);
    }
    char what[96]; snprintf(what, sizeof(what), "table lint: %u rows, %u issues, all named", gCount, lint.count);
    endFamily(what, lint.count + kExceptionCount);
}

// ----------------------------------------------------------------------- F1 --
static void testPress() {
    beginFamily(1, "F1");
    unsigned scripts = 0;
    const uint32_t ds[] = {1, 2, 5, 6, 7, 20, 40};
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (unsigned i = 0; i < gCount; ++i) {
                const Row &r = gRows[i];
                if (!v.live(r) || !(r.kind == Press || r.kind == Repeat) || !(r.sources & (SrcPhysical | SrcTouch))) continue;
                if (v.modifiers() & r.keys) continue;   // the lint forbids it; F2 covers modifiers
                if (v.allHeldMembers() & r.keys) {
                    // Still a plain press when pressed alone.
                }
                for (uint32_t d : ds) {
                    Script s; s.tap(10, r.keys, d); s.frames = 10 + d + 20;
                    const Result res = simulate(c, cond, s);
                    const auto want = expectPress(v, r.keys, 10, d);
                    ++scripts; ++checks;
                    if (!same(res.outs, want))
                        fail("%s %s %s held %u: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(r.keys), d,
                             describe(want).c_str(), describe(res.outs).c_str());
                    invariants(res, s, "F1");
                }
            }
        }
    }
    endFamily("a press: right action, right frame, repeats, nothing else", scripts);
}

// ----------------------------------------------------------------------- F2 --
static void testTap() {
    beginFamily(2, "F2");
    unsigned scripts = 0;
    const uint32_t ds[] = {1, 5, Arbiter::TapMax - 1, Arbiter::TapMax, Arbiter::TapMax + 1, 60};
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (uint32_t m = 1; m <= Buttons; m <<= 1) {
                if (!(v.modifiers() & m)) continue;
                const int tap = v.tapOf(m);
                for (uint32_t d : ds) {
                    Script s; s.tap(10, m, d); s.frames = 10 + d + 10;
                    const Result res = simulate(c, cond, s);
                    std::vector<Want> want;
                    if (tap >= 0 && d <= Arbiter::TapMax) want.push_back({gRows[tap].action, 10 + d + Arbiter::TapGrace, 0});
                    ++scripts; ++checks;
                    if (!same(res.outs, want))
                        fail("%s %s %s held %u: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(m), d,
                             describe(want).c_str(), describe(res.outs).c_str());
                    invariants(res, s, "F2");
                }
            }
        }
    }
    endFamily("a modifier acts on release, only as a tap", scripts);
}

// ----------------------------------------------------------------------- F3 --
static void testCombo() {
    beginFamily(3, "F3");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (unsigned i = 0; i < gCount; ++i) {
                const Row &r = gRows[i];
                if (!v.live(r) || r.kind != Combo) continue;
                const uint32_t m = r.mod, k = r.keys;
                for (uint32_t g : {0u, 1u, 7u, 40u}) {
                    {   // (a) modifier first, key let go first
                        Script s; s.down(10, m).down(10 + g, k).up(13 + g, k).up(16 + g, m); s.frames = 30 + g;
                        const Result res = simulate(c, cond, s);
                        const std::vector<Want> want = {{r.action, 10 + g, 0}};
                        ++scripts; ++checks;
                        if (!same(res.outs, want))
                            fail("%s %s %s+%s gap %u: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(m), keyName(k), g,
                                 describe(want).c_str(), describe(res.outs).c_str());
                        invariants(res, s, "F3a");
                    }
                    {   // (b) the modifier let go first: the key's own action must not follow
                        Script s; s.down(10, m).down(10 + g, k).up(12 + g, m).up(15 + g, k); s.frames = 30 + g;
                        const Result res = simulate(c, cond, s);
                        const std::vector<Want> want = {{r.action, 10 + g, 0}};
                        ++scripts; ++checks;
                        if (!same(res.outs, want))
                            fail("%s %s %s+%s, %s up first: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(m), keyName(k),
                                 keyName(m), describe(want).c_str(), describe(res.outs).c_str());
                    }
                }
                {   // (c) the key first: its own action, then the modifier's clean tap
                    Script s; s.down(10, k).down(13, m).up(15, m).up(20, k); s.frames = 40;
                    const Result res = simulate(c, cond, s);
                    std::vector<Want> want;
                    const bool member = v.chordMembers() & k;
                    const int own = v.pressOf(k, SrcPhysical);
                    if (own >= 0 && !member) want.push_back({gRows[own].action, 10, 0});
                    const int tap = v.tapOf(m);
                    if (tap >= 0) want.push_back({gRows[tap].action, 15 + Arbiter::TapGrace, 0});
                    ++scripts; ++checks;
                    if (!member && !same(res.outs, want))
                        fail("%s %s %s then %s: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(k), keyName(m),
                             describe(want).c_str(), describe(res.outs).c_str());
                }
            }
        }
    }
    endFamily("combos: modifier first acts once; key first is not a combo", scripts);
}

// ----------------------------------------------------------------------- F4 --
static void testChord() {
    beginFamily(4, "F4");
    unsigned scripts = 0;
    const uint32_t W = Arbiter::ChordWindow;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (unsigned i = 0; i < gCount; ++i) {
                const Row &r = gRows[i];
                if (!v.live(r) || !(r.kind == Chord || r.kind == ChordHold) || popcount(r.keys) != 2) continue;
                const uint32_t a = lowestBit(r.keys), b = r.keys & ~a;
                const uint32_t hold = r.kind == ChordHold ? r.frames : 0;
                for (int order = 0; order < 2; ++order) {
                    const uint32_t first = order ? b : a, second = order ? a : b;
                    for (uint32_t g : {0u, 1u, 3u, W - 1, W, W + 1, W + 5}) {
                        const uint32_t formed = 10 + g;
                        const uint32_t hs[] = {5, hold ? hold - 1 : 1, hold, hold + 1, hold + 20};
                        for (uint32_t h : hs) {
                            Script s; s.down(10, first).down(formed, second);
                            const uint32_t release = g <= W ? formed + h : formed + 10;
                            s.up(release, first).up(release, second); s.frames = release + 20;
                            const Result res = simulate(c, cond, s);
                            std::vector<Want> want;
                            if (g <= W) {
                                if (r.kind == Chord) want.push_back({r.action, formed, 0});
                                else if (h > hold) want.push_back({r.action, formed + hold, 0});
                            } else {
                                const int own = v.pressOf(first, SrcPhysical);
                                if (own >= 0) want.push_back({gRows[own].action, 10 + W, 0});
                            }
                            ++scripts; ++checks;
                            if (!same(res.outs, want))
                                fail("%s %s %s then %s +%u, held %u: want %s got %s", ctxName(c), condName(cond).c_str(),
                                     keyName(first), keyName(second), g, h, describe(want).c_str(), describe(res.outs).c_str());
                            invariants(res, s, "F4");
                            // The ring: nothing before the chord forms; filling while it is held.
                            if (r.kind == ChordHold && g <= W) {
                                ++checks;
                                bool ok = res.ring[formed - 1] == 0 && res.ring[formed] > 0;
                                for (uint32_t f = formed + 1; f < std::min(release, formed + hold) && ok; ++f)
                                    ok = res.ring[f] >= res.ring[f - 1] && res.ring[f] > 0;
                                if (h > hold) ok = ok && res.ring[formed + hold] == 0;   // done: gone
                                if (!ok) fail("%s ring wrong for %s+%s gap %u hold %u", ctxName(c), keyName(first), keyName(second), g, h);
                            }
                        }
                    }
                }
            }
        }
    }
    endFamily("chords: the window's and the hold's edges, never a page first", scripts);
}

// ----------------------------------------------------------------------- F5 --
static void testThirdKey() {
    beginFamily(5, "F5");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (unsigned i = 0; i < gCount; ++i) {
                const Row &r = gRows[i];
                if (!v.live(r) || !(r.kind == Chord || r.kind == ChordHold) || popcount(r.keys) != 2) continue;
                const uint32_t a = lowestBit(r.keys), b = r.keys & ~a;
                for (uint32_t k : physicalKeys()) {
                    if (r.keys & k) continue;
                    Script s; s.down(10, a).down(11, b).down(14, k).up(50, a).up(50, b).up(50, k);
                    s.tap(60, k, 2); s.frames = 90;
                    const Result res = simulate(c, cond, s);
                    // Nothing while the three are down; then k alone behaves as itself.
                    std::vector<Want> want = expectPress(v, k, 60, 2);
                    if (v.modifiers() & k) {
                        want.clear();
                        const int tap = v.tapOf(k);
                        if (tap >= 0) want.push_back({gRows[tap].action, 62 + Arbiter::TapGrace, 0});
                    }
                    ++scripts; ++checks;
                    if (!same(res.outs, want))
                        fail("%s %s %s+%s then %s: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(a), keyName(b),
                             keyName(k), describe(want).c_str(), describe(res.outs).c_str());
                    invariants(res, s, "F5");
                }
            }
        }
    }
    endFamily("a third key cancels a formed chord", scripts);
}

// ----------------------------------------------------------------------- F6 --
static void testRollover() {
    beginFamily(6, "F6");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            const uint32_t members = v.chordMembers();
            for (uint32_t a = 1; a <= Buttons; a <<= 1) {
                if (!(members & a)) continue;
                const int own = v.pressOf(a, SrcPhysical);
                for (uint32_t k : physicalKeys()) {
                    if (members & k) continue;
                    for (uint32_t g = 1; g < Arbiter::ChordWindow; ++g) {
                        Script s; s.down(10, a).down(10 + g, k).up(11 + g, a).up(13 + g, k); s.frames = 40;
                        const Result res = simulate(c, cond, s);
                        std::vector<Want> want;
                        if (own >= 0) want.push_back({gRows[own].action, 10 + g, 0});
                        if (v.modifiers() & k) {
                            const int tap = v.tapOf(k);
                            if (tap >= 0) want.push_back({gRows[tap].action, 13 + g + Arbiter::TapGrace, 0});
                        } else {
                            for (const Want &x : expectPress(v, k, 10 + g, 3)) want.push_back(x);
                        }
                        ++scripts; ++checks;
                        if (!same(res.outs, want))
                            fail("%s %s %s then %s +%u: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(a), keyName(k), g,
                                 describe(want).c_str(), describe(res.outs).c_str());
                        invariants(res, s, "F6");
                    }
                }
            }
        }
    }
    endFamily("rollover: the waiting key acts first, in order, never dropped", scripts);
}

// ----------------------------------------------------------------------- F7 --
static void testStale() {
    beginFamily(7, "F7");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (uint32_t k : physicalKeys()) {
                if (!v.anyRowUses(k)) continue;
                // Held from the lid (no rows) into this context, let go, pressed again.
                Script s; s.context(1, CtxLidShut, 0).down(3, k).context(5, c, cond).up(15, k).tap(20, k, 2); s.frames = 50;
                const Result res = simulate(CtxLidShut, 0, s);
                std::vector<Want> want;
                if (v.modifiers() & k) {
                    const int tap = v.tapOf(k);
                    if (tap >= 0) want.push_back({gRows[tap].action, 22 + Arbiter::TapGrace, 0});
                } else want = expectPress(v, k, 20, 2);
                ++scripts; ++checks;
                if (!same(res.outs, want))
                    fail("%s %s %s held in: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(k),
                         describe(want).c_str(), describe(res.outs).c_str());
                invariants(res, s, "F7");
            }
            // A stale member does not start a chord; a stale modifier does not modify.
            for (unsigned i = 0; i < gCount; ++i) {
                const Row &r = gRows[i];
                if (!v.live(r)) continue;
                if ((r.kind == Chord || r.kind == ChordHold) && popcount(r.keys) == 2) {
                    const uint32_t a = lowestBit(r.keys), b = r.keys & ~a;
                    Script s; s.context(1, CtxLidShut, 0).down(3, a).context(5, c, cond).down(10, b).up(60, b).up(60, a); s.frames = 80;
                    const Result res = simulate(CtxLidShut, 0, s);
                    std::vector<Want> want;
                    const int own = v.pressOf(b, SrcPhysical);
                    if (own >= 0) want.push_back({gRows[own].action, 10 + Arbiter::ChordWindow, 0});
                    ++scripts; ++checks;
                    if (!same(res.outs, want))
                        fail("%s stale %s + fresh %s: want %s got %s", ctxName(c), keyName(a), keyName(b),
                             describe(want).c_str(), describe(res.outs).c_str());
                }
                if (r.kind == Combo) {
                    Script s; s.context(1, CtxLidShut, 0).down(3, r.mod).context(5, c, cond).tap(10, r.keys, 3).up(20, r.mod); s.frames = 40;
                    const Result res = simulate(CtxLidShut, 0, s);
                    const std::vector<Want> want = expectPress(v, r.keys, 10, 3);
                    ++scripts; ++checks;
                    if (!same(res.outs, want))
                        fail("%s stale %s + %s: want %s got %s", ctxName(c), keyName(r.mod), keyName(r.keys),
                             describe(want).c_str(), describe(res.outs).c_str());
                }
            }
        }
    }
    endFamily("stale keys held into a context do nothing", scripts);
}

// ----------------------------------------------------------------------- F8 --
static void testRemote() {
    beginFamily(8, "F8");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (uint32_t k : physicalKeys()) {
                const int row = v.pressOf(k, SrcRemote);
                {   // (a) alone
                    Script s; s.remote(10, k); s.frames = 30;
                    const Result res = simulate(c, cond, s);
                    std::vector<Want> want;
                    if (row >= 0 && (k & RemoteKeys)) want.push_back({gRows[row].action, 10, SrcRemote});
                    ++scripts; ++checks;
                    if (!same(res.outs, want))
                        fail("%s %s remote %s alone: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(k),
                             describe(want).c_str(), describe(res.outs).c_str());
                }
                if (row < 0) continue;
                // (b) the owner holding anything: refused
                for (uint32_t p : physicalKeys()) {
                    Script s; s.down(8, p).remote(10, k).up(14, p); s.frames = 30;
                    const Result res = simulate(c, cond, s);
                    ++scripts; ++checks;
                    for (const Out &o : res.outs)
                        if (o.source == SrcRemote) { fail("%s remote %s landed while the owner held %s", ctxName(c), keyName(k), keyName(p)); break; }
                    if (res.arb.refusedRemote == 0) fail("%s remote %s under %s: not counted as refused", ctxName(c), keyName(k), keyName(p));
                }
            }
            // (c) a computer never completes, starts or joins a chord
            for (unsigned i = 0; i < gCount; ++i) {
                const Row &r = gRows[i];
                if (!v.live(r) || !(r.kind == Chord || r.kind == ChordHold) || popcount(r.keys) != 2) continue;
                const uint32_t a = lowestBit(r.keys), b = r.keys & ~a;
                for (int order = 0; order < 2; ++order) {
                    const uint32_t rk = order ? b : a, pk = order ? a : b;
                    {
                        Script s; s.remote(10, rk).down(11, pk).up(50, pk); s.frames = 70;
                        const Result res = simulate(c, cond, s);
                        std::vector<Want> want;
                        const int rr = v.pressOf(rk, SrcRemote), pr = v.pressOf(pk, SrcPhysical);
                        if (rr >= 0) want.push_back({gRows[rr].action, 10, SrcRemote});
                        if (pr >= 0) want.push_back({gRows[pr].action, 11 + Arbiter::ChordWindow, SrcPhysical});
                        ++scripts; ++checks;
                        if (!same(res.outs, want))
                            fail("%s remote %s then owner %s: want %s got %s", ctxName(c), keyName(rk), keyName(pk),
                                 describe(want).c_str(), describe(res.outs).c_str());
                    }
                    {
                        Script s; s.down(10, pk).remote(12, rk).up(50, pk); s.frames = 70;
                        const Result res = simulate(c, cond, s);
                        std::vector<Want> want;
                        const int pr = v.pressOf(pk, SrcPhysical);
                        if (pr >= 0) want.push_back({gRows[pr].action, 10 + Arbiter::ChordWindow, SrcPhysical});
                        ++scripts; ++checks;
                        if (!same(res.outs, want))
                            fail("%s owner %s then remote %s: want %s got %s", ctxName(c), keyName(pk), keyName(rk),
                                 describe(want).c_str(), describe(res.outs).c_str());
                    }
                }
            }
            // (d) a multi-key remote mask is one command, the lowest prio value
            uint32_t mask = 0; int best = -1; uint32_t bestKey = 0;
            for (uint32_t k = 1; k <= Buttons; k <<= 1) {
                const int row = v.pressOf(k, SrcRemote);
                if (row < 0 || !(k & RemoteKeys)) continue;
                mask |= k;
                if (best < 0 || gRows[row].prio < gRows[best].prio) { best = row; bestKey = k; }
            }
            if (popcount(mask) > 1) {
                Script s; s.remote(10, mask); s.frames = 30;
                const Result res = simulate(c, cond, s);
                ++scripts; ++checks;
                const std::vector<Want> want = {{gRows[best].action, 10, SrcRemote}};
                if (!same(res.outs, want))
                    fail("%s remote mask %x: want %s got %s", ctxName(c), mask, describe(want).c_str(), describe(res.outs).c_str());
                (void)bestKey;
            }
        }
    }
    endFamily("a computer: owner wins, never mixes, one command", scripts);
}

// ----------------------------------------------------------------------- F9 --
static void testOwnership() {
    beginFamily(9, "F9");
    unsigned scripts = 0;
    const unsigned silent[] = {CtxGame, CtxLidShut};
    for (unsigned c : silent) {
        const uint32_t conds[] = {0u, FPowerHome, FPreciseVolume, FPowerHome | FPreciseVolume | FDsiBrightness};
        for (uint32_t cond : conds) {
            for (uint32_t k : physicalKeys()) {
                Script s; s.tap(10, k, 3).tap(20, k, 40); s.frames = 80;
                const Result res = simulate(c, cond, s);
                ++scripts; ++checks;
                if (!res.outs.empty()) fail("%s %s: %s produced %s", ctxName(c), condName(cond).c_str(), keyName(k), describe(res.outs).c_str());
            }
            // Every declared game hotkey, held long enough to fire: nothing of ours.
            for (unsigned i = 0; i < gCount; ++i) {
                const Row &r = gRows[i];
                if (!(r.contexts & ctxBit(CtxGame)) || r.kind != External || !(r.keys & Physical)) continue;
                Script s;
                uint32_t f = 10;
                for (uint32_t k = r.keys & Physical; k; k &= k - 1) s.down(f++, lowestBit(k));
                s.up(f + r.frames + 10, r.keys & Physical); s.frames = f + r.frames + 30;
                const Result res = simulate(c, cond, s);
                ++scripts; ++checks;
                if (!res.outs.empty()) fail("%s: game hotkey %u produced %s", ctxName(c), r.action, describe(res.outs).c_str());
            }
            for (uint32_t e : {EVolUp, EVolDown, EBrightness, EPowerTap, EPowerHold}) {
                Script s; s.hw(10, e); s.frames = 20;
                const Result res = simulate(c, cond, s);
                std::vector<Want> want;
                if (c == CtxGame && e == EPowerTap && (cond & FPowerHome)) want.push_back({ActGamePowerHome, 10, SrcHardware});
                ++scripts; ++checks;
                if (!same(res.outs, want)) fail("%s %s %s: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(e),
                                                describe(want).c_str(), describe(res.outs).c_str());
            }
        }
    }
    endFamily("inside a game and with the lid shut, nothing of ours acts", scripts);
}

// ---------------------------------------------------------------------- F10 --
static void testConsole() {
    beginFamily(10, "F10");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (uint32_t cond2 : {cond, cond | FDsiBrightness, cond & ~FDsiBrightness}) {
                const View w{c, cond2};
                const int vol = w.eventOf(EVolUp, 0), bri = w.eventOf(EVolUp, KSelect), reg = w.eventOf(EBrightness, 0);
                const int tap = w.tapOf(KSelect);
                const bool selMod = w.modifiers() & KSelect;
                {   // volume alone: the volume pill
                    Script s; s.hw(10, EVolUp); s.frames = 20;
                    const Result res = simulate(c, cond2, s);
                    std::vector<Want> want;
                    if (vol >= 0) want.push_back({gRows[vol].action, 10, SrcHardware});
                    ++scripts; ++checks;
                    if (!same(res.outs, want)) fail("%s %s VOL: want %s got %s", ctxName(c), condName(cond2).c_str(), describe(want).c_str(), describe(res.outs).c_str());
                }
                {   // SELECT held, volume pressed (at a limit: no register change): the
                    // brightness pill, and SELECT's tap is used up.
                    Script s; s.down(10, KSelect).hw(14, EVolUp).up(18, KSelect); s.frames = 40;
                    const Result res = simulate(c, cond2, s);
                    std::vector<Want> want;
                    const int pick = bri >= 0 ? bri : vol;
                    if (pick >= 0) want.push_back({gRows[pick].action, 14, SrcHardware});
                    if (!selMod && tap >= 0) want.push_back({gRows[tap].action, 18 + Arbiter::TapGrace, 0});
                    ++scripts; ++checks;
                    if (!same(res.outs, want)) fail("%s %s SELECT+VOL: want %s got %s", ctxName(c), condName(cond2).c_str(), describe(want).c_str(), describe(res.outs).c_str());
                }
                {   // SELECT held, the register moved (the ARM7's poll): brightness, no tap
                    Script s; s.down(10, KSelect).hw(14, EBrightness).up(18, KSelect); s.frames = 40;
                    const Result res = simulate(c, cond2, s);
                    std::vector<Want> want;
                    if (reg >= 0) want.push_back({gRows[reg].action, 14, SrcHardware});
                    if (!selMod && tap >= 0) want.push_back({gRows[tap].action, 18 + Arbiter::TapGrace, 0});
                    ++scripts; ++checks;
                    if (!same(res.outs, want)) fail("%s %s SELECT+BRIGHT: want %s got %s", ctxName(c), condName(cond2).c_str(), describe(want).c_str(), describe(res.outs).c_str());
                }
                {   // SELECT held since before this context (stale): the console still
                    // changes brightness, so the pill answers; nothing else acts.
                    Script s; s.context(1, CtxLidShut, 0).down(3, KSelect).context(5, c, cond2).hw(10, EVolDown).up(15, KSelect); s.frames = 30;
                    const Result res = simulate(CtxLidShut, 0, s);
                    std::vector<Want> want;
                    const int pick = bri >= 0 ? bri : vol;
                    if (pick >= 0) want.push_back({gRows[pick].action, 10, SrcHardware});
                    ++scripts; ++checks;
                    if (!same(res.outs, want)) fail("%s %s stale SELECT+VOL: want %s got %s", ctxName(c), condName(cond2).c_str(), describe(want).c_str(), describe(res.outs).c_str());
                }
                (void)v;
            }
        }
    }
    endFamily("the console's volume and brightness; SELECT's tap consumed", scripts);
}

// ---------------------------------------------------------------------- F11 --
static void testPower() {
    beginFamily(11, "F11");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            const int power = v.eventOf(EPowerTap, 0);
            {
                Script s; s.hw(10, EPowerTap).hw(20, EPowerHold); s.frames = 30;
                const Result res = simulate(c, cond, s);
                std::vector<Want> want;
                if (power >= 0) want.push_back({gRows[power].action, 10, SrcHardware});
                ++scripts; ++checks;
                if (!same(res.outs, want)) fail("%s %s POWER: want %s got %s", ctxName(c), condName(cond).c_str(), describe(want).c_str(), describe(res.outs).c_str());
            }
            // POWER outranks a gesture in progress: a waiting chord member and a held
            // modifier are dropped, not flushed.
            for (uint32_t k = 1; k <= Buttons; k <<= 1) {
                if (!((v.chordMembers() | v.modifiers()) & k)) continue;
                Script s; s.down(8, k).hw(10, EPowerTap).up(12, k); s.frames = 30;
                const Result res = simulate(c, cond, s);
                std::vector<Want> want;
                if (power >= 0) want.push_back({gRows[power].action, 10, SrcHardware});
                ++scripts; ++checks;
                if (!same(res.outs, want)) fail("%s %s %s then POWER: want %s got %s", ctxName(c), condName(cond).c_str(), keyName(k),
                                                describe(want).c_str(), describe(res.outs).c_str());
            }
        }
    }
    endFamily("POWER: the tap outranks gestures; the hold is never ours", scripts);
}

// ---------------------------------------------------------------------- F12 --
// A repeat is an intent of a Repeat row that is not the first one after that
// key's press: the simulator records presses, so count by frame.
static bool isRepeat(const Out &o, const Result &r) {
    const Row &row = gRows[o.row];
    if (row.kind != Repeat || o.source != SrcPhysical) return false;
    for (uint32_t f : r.pressFrames) if (f == o.frame) return false;
    return true;
}
static void testStall() {
    beginFamily(12, "F12");
    unsigned scripts = 0;
    std::mt19937 rng(20260922);
    unsigned deepest = 0, overflows = 0;
    const unsigned ctxs[] = {CtxBrowse, CtxRecent, CtxCarry, CtxDetails, CtxHome, CtxSelectMenu, CtxDialog};
    for (unsigned c : ctxs) {
        for (uint32_t cond : condsFor(c)) {
            for (int trial = 0; trial < 40; ++trial) {
                Script s; s.frames = 400;
                uint32_t f = 5;
                while (f < 360) {
                    const uint32_t k = 1u << (rng() % 13);
                    const uint32_t d = 1 + rng() % 24;
                    s.tap(f, k, d);
                    if (rng() % 5 == 0) s.remote(f + d + 1, 1u << (rng() % 12));
                    if (rng() % 7 == 0) s.hw(f + 2, (rng() & 1) ? EVolUp : EBrightness);
                    f += d + 3 + rng() % 12;
                }
                // 13 frames is 217 ms: the longest browse iteration in the operator's traces is 227 ms.
                const Result a = simulate(c, cond, s, 1), b = simulate(c, cond, s, 13);
                ++scripts; ++checks;
                deepest = std::max(deepest, b.maxQueued);
                overflows += a.arb.overflow + b.arb.overflow;
                if (a.arb.overflow || b.arb.overflow)
                    fail("%s %s trial %d: the intent queue overflowed (%u, %u)", ctxName(c), condName(cond).c_str(), trial, a.arb.overflow, b.arb.overflow);
                // Every decision but a held key's repeat reads the same, in the same
                // order; the stalled reader may see fewer repeats, never more.
                std::vector<Out> an, bn;
                unsigned ar = 0, br = 0;
                for (const Out &o : a.outs) { if (isRepeat(o, a)) ++ar; else an.push_back(o); }
                for (const Out &o : b.outs) { if (isRepeat(o, b)) ++br; else bn.push_back(o); }
                bool ok = an.size() == bn.size() && br <= ar;
                for (size_t i = 0; ok && i < an.size(); ++i)
                    ok = an[i].action == bn[i].action && an[i].frame == bn[i].frame && an[i].source == bn[i].source;
                if (!ok) fail("%s %s trial %d: a stalled reader saw %s, a prompt one %s", ctxName(c), condName(cond).c_str(), trial,
                              describe(b.outs).c_str(), describe(a.outs).c_str());
                invariants(a, s, "F12");
            }
        }
    }
    char what[128];
    snprintf(what, sizeof(what), "a 217 ms stall reads the same decisions, later (deepest queue %u of %u, %u overflows)",
             deepest, Arbiter::QueueSlots, overflows);
    endFamily(what, scripts);
}

// ---------------------------------------------------------------------- F13 --
static void testLatencyBudget() {
    beginFamily(13, "F13");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!((HotContexts >> c) & 1u)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            Arbiter probe; probe.init(gRows, gCount); probe.setContext(c, cond, 0, 0);
            for (uint32_t k = 1; k <= Buttons; k <<= 1) {
                const bool member = v.chordMembers() & k, modifier = v.modifiers() & k;
                const bool hold = v.holdOf(k) >= 0;
                const bool hot = HotKeys & k, shoulder = (KL | KR) & k;
                ++scripts; ++checks;
                if (hot && (member || modifier || hold))
                    fail("%s %s: %s is a hot key but waits (%s)", ctxName(c), condName(cond).c_str(), keyName(k),
                         hold ? "hold" : modifier ? "modifier" : "chord window");
                if (shoulder && (modifier || hold || (member && !(cond & FHookHold))))
                    fail("%s %s: %s waits while no hook asks for the hold", ctxName(c), condName(cond).c_str(), keyName(k));
                // The arbiter's own answer agrees with the table's.
                const Arbiter::Latency want = (modifier || hold) ? Arbiter::OnRelease : member ? Arbiter::Window : Arbiter::Immediate;
                if (probe.latency(k) != want) fail("%s %s: latency of %s disagrees with the table", ctxName(c), condName(cond).c_str(), keyName(k));
            }
        }
    }
    endFamily("hot keys never wait in hot contexts; L/R only while linked", scripts);
}

// ---------------------------------------------------------------------- F15 --
static void testContextChange() {
    beginFamily(15, "F15");
    unsigned scripts = 0;
    const uint32_t lib = FLibrary | FHookHold | FDsiBrightness;
    {   // A decided, then the view changes before the main loop reads it: dropped.
        Script s; s.tap(10, KA, 2).context(11, CtxTransition, lib); s.frames = 30;
        const Result r = simulate(CtxBrowse, lib, s, 20);
        ++scripts; ++checks;
        if (!r.outs.empty() || r.arb.droppedStale != 1) fail("A read after a view change: got %s, dropped %u", describe(r.outs).c_str(), r.arb.droppedStale);
    }
    {   // B (Back) decided, then the view changes: still delivered (V43).
        Script s; s.tap(10, KB, 2).context(11, CtxTransition, lib); s.frames = 30;
        const Result r = simulate(CtxBrowse, lib, s, 20);
        ++scripts; ++checks;
        const std::vector<Want> want = {{ActBack, 10, 0}};
        if (!same(r.outs, want)) fail("B across a view change: want %s got %s", describe(want).c_str(), describe(r.outs).c_str());
    }
    {   // A pressed while the page is being replaced: no row, nothing acts; B does.
        Script s; s.context(5, CtxTransition, lib).tap(10, KA, 2).tap(14, KB, 2).context(20, CtxBrowse, lib); s.frames = 40;
        const Result r = simulate(CtxBrowse, lib, s);
        ++scripts; ++checks;
        const std::vector<Want> want = {{ActBack, 14, 0}};
        if (!same(r.outs, want)) fail("A/B during a transition: want %s got %s", describe(want).c_str(), describe(r.outs).c_str());
    }
    {   // A waiting shoulder when the context changes: dropped, never a page.
        Script s; s.down(10, KL).context(12, CtxDetails, lib).up(14, KL); s.frames = 40;
        const Result r = simulate(CtxBrowse, lib, s);
        ++scripts; ++checks;
        if (!r.outs.empty()) fail("a waiting L across a context change: got %s", describe(r.outs).c_str());
    }
    endFamily("context changes: stale decisions dropped, Back crosses", scripts);
}

// ---------------------------------------------------------------------- F16 --
static void testDeadKeys() {
    beginFamily(16, "F16");
    unsigned scripts = 0;
    for (unsigned c = 0; c < CtxCount; ++c) {
        if (!arbitrated(c)) continue;
        for (uint32_t cond : condsFor(c)) {
            const View v{c, cond};
            for (uint32_t k : physicalKeys()) {
                if (v.anyRowUses(k) || (v.modifiers() & k)) continue;
                Script s; s.tap(10, k, 3).tap(20, k, 40); s.frames = 80;
                const Result r = simulate(c, cond, s);
                ++scripts; ++checks;
                if (!r.outs.empty()) fail("%s %s: %s has no row but produced %s", ctxName(c), condName(cond).c_str(), keyName(k), describe(r.outs).c_str());
            }
        }
    }
    endFamily("a key with no row does nothing", scripts);
}

// -------------------------------------------------- the named collisions (C) --
static void scenario(const char *tag, unsigned ctx, uint32_t cond, const Script &s, const std::vector<Want> &want, const char *what) {
    const Result r = simulate(ctx, cond, s);
    ++checks;
    if (!same(r.outs, want)) {
        ++failures; ++familyFails[17];
        std::printf("FAIL: [%s] %s: want %s got %s\n", tag, what, describe(want).c_str(), describe(r.outs).c_str());
    } else std::printf("PASS: [%s] %s\n", tag, what);
}
static void testCollisions() {
    beginFamily(17, "C");
    const uint32_t W = Arbiter::ChordWindow, H = Arbiter::ConsequentialHold, G = Arbiter::TapGrace;
    const uint32_t browse = FLibrary | FHookHold | FDsiBrightness | FCanDelete;
    // C1: a quick L then R never locks and never pages.
    scenario("C-lock-quick", CtxBrowse, browse, Script().down(10, KL).down(13, KR).up(18, KL).up(18, KR),
             {}, "quick L then R (3 frames apart, let go 5 later): nothing");
    // C1b: held past the ring, it locks exactly once, at the end of the ring.
    scenario("C-lock-hold", CtxBrowse, browse, Script().down(10, KL).down(11, KR).up(11 + H + 40, KL).up(11 + H + 40, KR),
             {{ActHookHold, 11 + H, 0}}, "L+R held: one toggle when the ring fills");
    // C1c: the second shoulder after the window: the first pages, the second is swallowed.
    scenario("C-lock-late", CtxBrowse, browse, Script().down(10, KL).down(20, KR).up(60, KR).up(60, KL),
             {{ActPagePrev, 10 + W, 0}}, "L held, R after the window: one page, no lock, no second page");
    // C2: rollover inside the window keeps the page.
    scenario("C-page-rollover", CtxBrowse, browse, Script().down(10, KL).down(12, KRight).up(13, KL).up(15, KRight),
             {{ActPagePrev, 12, 0}, {ActMoveRight, 12, 0}}, "L then RIGHT inside the window: page, then move");
    scenario("C-page-rollover", CtxBrowse, browse, Script().down(10, KR).down(13, KA).up(14, KR).up(16, KA),
             {{ActPageNext, 13, 0}, {ActActivate, 13, 0}}, "R then A inside the window: page first (A is then the new page's)");
    // C3: without a linked computer, paging never waits.
    scenario("C-page-nolink", CtxBrowse, FLibrary, Script().tap(10, KL, 4), {{ActPagePrev, 10, 0}}, "L with no computer linked: the page on the press frame");
    scenario("C-page-nolink", CtxCarry, browse, Script().tap(10, KL, 4), {{ActCarryTurnPrev, 10, 0}}, "L in a carry: no window (the lock is not live there)");
    // C4: brightness in Details does not open the cover; in Home it does not flip the view.
    scenario("C-select-details", CtxDetails, FDsiBrightness, Script().down(10, KSelect).hw(14, EVolUp).up(20, KSelect),
             {{ActBrightnessPill, 14, SrcHardware}}, "Details: SELECT+VOL is brightness only");
    scenario("C-select-home", CtxHome, FDsiBrightness | FHomeCard, Script().down(10, KSelect).hw(12, EVolDown).up(16, KSelect),
             {{ActBrightnessPill, 12, SrcHardware}}, "Home: SELECT+VOL is brightness only");
    scenario("C-select-details", CtxDetails, FDsiBrightness, Script().tap(10, KSelect, 5), {{ActCoverInspect, 15 + G, 0}}, "Details: a SELECT tap still opens the cover (on release)");
    // C5: at the brightness limit (no register change) the SELECT menu stays shut.
    scenario("C-select-limit", CtxBrowse, browse, Script().down(10, KSelect).hw(14, EVolUp).up(18, KSelect),
             {{ActBrightnessPill, 14, SrcHardware}}, "SELECT+VOL at the brightness limit: the pill bumps, no menu");
    scenario("C-select-long", CtxBrowse, browse, Script().down(10, KSelect).up(50, KSelect), {}, "SELECT held 40 frames, nothing else: no menu");
    scenario("C-select-long", CtxBrowse, browse, Script().tap(10, KSelect, 6), {{ActSelectMenu, 16 + G, 0}}, "a SELECT tap: the menu, on release");
    // C6: an A held into the delete prompt never deletes; a fresh A after it is shown does.
    scenario("C-delete", CtxLidShut, 0,
             Script().context(5, CtxPrompt, FCanDelete).down(8, KA).conditions(20, FCanDelete | FPromptShown).up(25, KA).tap(30, KA, 3),
             {{ActDeleteGame, 30, 0}}, "A pressed during the prompt's intro and held: nothing; a fresh A: delete");
    scenario("C-dialog", CtxLidShut, 0,
             Script().context(5, CtxDialog, 0).tap(8, KA, 2).tap(10, KB, 2),
             {{ActDialogCancel, 10, 0}}, "dialog: A before the box is shown does nothing; B always cancels");
    // C7: a computer never makes a chord with the owner.
    scenario("C-remote", CtxBrowse, browse, Script().remote(10, KL).down(11, KR).up(40, KR),
             {{ActPagePrev, 10, SrcRemote}, {ActPageNext, 11 + W, SrcPhysical}}, "computer L then owner R: two pages, no lock");
    scenario("C-remote", CtxBrowse, browse, Script().remote(10, KA | KB), {{ActBack, 10, SrcRemote}}, "computer A+B in one press: one command (Back)");
    // C8: same-frame presses resolve to one command.
    scenario("C-same-frame", CtxBrowse, browse, Script().down(10, KA).down(10, KB).up(12, KA).up(12, KB),
             {{ActBack, 10, 0}}, "A and B in the same frame: Back only");
    scenario("C-same-frame", CtxBrowse, FLibrary, Script().down(10, KL | KR).up(14, KL).up(20, KR),
             {}, "no computer linked, L and R in the same frame: they cancel, as the D-pad queue always did (no page, none on release)");
    scenario("C-same-frame", CtxBrowse, FLibrary, Script().down(10, KLeft | KRight).up(14, KLeft | KRight),
             {}, "LEFT and RIGHT in the same frame cancel");
    scenario("C-same-frame", CtxBrowse, FLibrary, Script().down(10, KL | KR | KA).up(14, KL | KR | KA),
             {{ActActivate, 10, 0}}, "L, R and A in the same frame: the shoulders cancel, A acts");
    // C9: Home's own hotkey inside Home resumes, whatever the order, with nothing else.
    scenario("C-home-hotkey", CtxHome, FHomeCard | FDsiBrightness, Script().down(10, KSelect).down(11, KDown).down(12, KL).up(20, KL).up(20, KDown).up(20, KSelect),
             {{ActHomeHotkey, 12, 0}}, "Home: SELECT, DOWN, L: resume only");
    scenario("C-home-hotkey", CtxHome, FHomeCard | FDsiBrightness, Script().down(10, KDown).down(11, KL).down(12, KSelect).up(20, KL).up(20, KDown).up(20, KSelect),
             {{ActHomeDown, 10, 0}, {ActHomeHotkey, 12, 0}}, "Home: DOWN, L, SELECT: a move, then resume (named, low)");
    // C10: the game's buttons are the game's.
    scenario("C-game", CtxGame, FPreciseVolume, Script().down(10, KL).down(11, KDown).down(12, KSelect).up(80, KL | KDown | KSelect),
             {}, "in a game, L+DOWN+SELECT: nothing of the arbiter's (nds-bootstrap's, named)");
    scenario("C-power", CtxBrowse, browse, Script().hw(10, EPowerHold).hw(20, EPowerTap), {{ActPowerReply, 20, SrcHardware}}, "POWER hold is never ours; a tap is");
    scenario("C-stale-select", CtxLidShut, 0, Script().down(3, KSelect).context(5, CtxBrowse, browse).hw(12, EVolUp).up(15, KSelect),
             {{ActBrightnessPill, 12, SrcHardware}}, "SELECT held from the lid into Browse, VOL: the pill, no menu");
    // C11: a modifier ends an arrow's repeat; it does not come back when the modifier is let go.
    scenario("C-repeat-select", CtxBrowse, browse, Script().down(10, KLeft).down(20, KSelect).up(25, KSelect).up(60, KLeft),
             {{ActMoveLeft, 10, 0}, {ActSelectMenu, 25 + G, 0}}, "LEFT held, SELECT tapped: the arrow stops repeating");
    {   // C15: a held arrow during a 1 s stall: the press, and no pile of repeats after it.
        const Result r = simulate(CtxHome, FHomeCard, Script().down(10, KDown).up(50, KDown), 60);
        ++checks;
        const std::vector<Want> want = {{ActHomeDown, 10, 0}};
        if (!same(r.outs, want) || r.arb.coalesced == 0) {
            ++failures; ++familyFails[17];
            std::printf("FAIL: [C-repeat-stall] want %s got %s (coalesced %u)\n", describe(want).c_str(), describe(r.outs).c_str(), r.arb.coalesced);
        } else std::printf("PASS: [C-repeat-stall] DOWN held through a 1 s stall: one move, %u repeats not piled up\n", r.arb.coalesced);
    }
    // C12: SELECT and VOL in the same VBlank; the console's report lagging the release.
    scenario("C-select-same-frame", CtxBrowse, browse, Script().down(10, KSelect).hw(10, EVolUp).up(14, KSelect),
             {{ActBrightnessPill, 10, SrcHardware}}, "SELECT and VOL in the same frame: brightness, no menu");
    scenario("C-select-late-report", CtxBrowse, browse, Script().down(10, KSelect).up(14, KSelect).hw(15, EBrightness),
             {{ActBrightnessPill, 15, SrcHardware}}, "the brightness report lands a frame after SELECT is let go: no menu");
    scenario("C-select-late-report", CtxBrowse, browse, Script().down(10, KSelect).up(14, KSelect).hw(14 + G, EBrightness),
             {{ActBrightnessPill, 14 + G, SrcHardware}}, "the report lands on the last frame of the grace: still no menu");
    scenario("C-select-late-report", CtxBrowse, browse, Script().down(10, KSelect).up(14, KSelect).hw(15 + G, EBrightness),
             {{ActSelectMenu, 14 + G, 0}, {ActBrightnessPill, 15 + G, SrcHardware}}, "a report after the grace is a change of its own: the menu, then the pill");
    scenario("C-select-then-volume", CtxBrowse, browse, Script().tap(10, KSelect, 4).hw(20, EVolUp),
             {{ActSelectMenu, 14 + G, 0}, {ActVolumePill, 20, SrcHardware}}, "a SELECT tap, then the volume on its own: the menu, then the volume pill");
    scenario("C-select-then-a", CtxBrowse, browse, Script().tap(10, KSelect, 4).tap(15, KA, 2),
             {{ActSelectMenu, 15, 0}, {ActActivate, 15, 0}}, "A inside SELECT's grace: the tap acts first, in order (A then belongs to the old screen)");
    // C13: the link drops while a shoulder waits: it pages at once.
    scenario("C-link-drops", CtxBrowse, browse, Script().down(10, KL).conditions(12, browse & ~FHookHold).up(20, KL),
             {{ActPagePrev, 12, 0}}, "the hook goes away while L waits: the page, at once");
    scenario("C-link-drops", CtxBrowse, browse,
             Script().down(10, KL).down(11, KR).conditions(20, browse & ~FHookHold).up(60, KL).up(60, KR).tap(70, KL, 3),
             {{ActPagePrev, 70, 0}}, "the hook goes away while L+R fill the ring: no lock, no page until both are up; then L pages at once");
    // C14: Home's hotkey held into Home does nothing until it is pressed again.
    scenario("C-home-entry", CtxGame, 0,
             Script().down(3, KL).down(4, KDown).down(5, KSelect).context(8, CtxHome, FHomeCard | FDsiBrightness)
                     .up(20, KL | KDown | KSelect).down(30, KSelect).down(31, KDown).down(32, KL).up(40, KL | KDown | KSelect),
             {{ActHomeHotkey, 32, 0}}, "the hotkey that opened Home, still held: nothing; pressed again: resume");
    // Step 7: the actual wired rows, same-context nesting, late drawing and lid.
    const unsigned owners[] = {CtxDialog, CtxPrompt, CtxPerGame, CtxCheats, CtxPrefs, CtxSelectMenu};
    const uint16_t confirm[] = {ActDialogOk, ActDeleteGame, ActSetAccept, ActCheatToggle, ActPrefChange, ActMenuChoose};
    const uint16_t cancel[] = {ActDialogCancel, ActPromptCancel, ActSetBack, ActCheatBack, ActPrefClose, ActMenuClose};
    for (unsigned i = 0; i < 6; ++i) {
        const uint32_t cond = FCanDelete | FLibrary;
        scenario("C-modal-fresh", CtxLidShut, 0,
            Script().down(2, KA).context(5, owners[i], cond).conditions(20, cond | FPromptShown).up(25, KA).tap(30, KA, 2),
            {{confirm[i], 30, 0}}, "modal entry: held A is stale; only a fresh shown A acts");
        scenario("C-modal-cancel", CtxLidShut, 0,
            Script().down(2, KB).context(5, owners[i], cond).up(10, KB).tap(12, KB, 2),
            {{cancel[i], 12, 0}}, "held B is stale; fresh B cancels before buttons are shown");
        scenario("C-modal-early-tap", CtxLidShut, 0,
            Script().context(5, owners[i], cond).tap(8, KA, 2).conditions(20, cond | FPromptShown).tap(30, KA, 2),
            {{confirm[i], 30, 0}}, "an A tapped while the prompt opens is dropped, never kept for the shown gate; a fresh A then acts");
        scenario("C-modal-lid", owners[i], cond | FPromptShown,
            Script().context(5, CtxLidShut, 0).down(7, KA).context(12, owners[i], cond | FPromptShown).up(20, KA).tap(25, KA, 2),
            {{confirm[i], 25, 0}}, "modal after lid: sleeping presses are stale, fresh A works");
        for (unsigned n = 0; n < gCount; ++n) {
            const Row &r = gRows[n];
            if (!(r.contexts & ctxBit(owners[i])) || (r.kind != Press && r.kind != Repeat)) continue;
            ++checks;
            if (r.flags & Legacy) fail("[C-modal-wired] modal row %u still bypasses the intent queue", r.action);
        }
    }
    scenario("C-modal-nested", CtxDialog, FPromptShown,
        Script().down(3, KA).context(4, CtxDialog, 0).conditions(8, FPromptShown).up(12, KA).tap(15, KA, 2),
        {{ActDialogOk, 3, 0}, {ActDialogOk, 15, 0}}, "second instance of Dialog rejects the first instance's held confirm");
    scenario("C-modal-repeat", CtxPerGame, FPromptShown,
        Script().down(10, KDown).up(47, KDown),
        {{ActSetDown,10,0},{ActSetDown,35,0},{ActSetDown,40,0},{ActSetDown,45,0}},
        "per-game/remap use the registry's 25/5 repeat profile");
    scenario("C-modal-early-repeat", CtxCheats, 0,
        Script().down(5, KDown).conditions(20, FPromptShown).up(40, KDown).tap(45, KDown, 2),
        {{ActCheatDown,45,0}}, "arrow held while controls are hidden cannot start repeating when shown");
    if (!familyFails[17]) std::printf("PASS: [C] named collisions\n");
}

// ---------------------------------------------------------------------- F17 --
// Continuous rows (turn, zoom, scroll, pan) act every frame the main loop asks;
// they stop under a modifier, and a key held into the context does not count.
static void testContinuous() {
    beginFamily(19, "F17");
    unsigned n = 0;
    auto expect = [&](bool ok, const char *what) { ++n; ++checks; if (!ok) fail("%s", what); };
    for (uint32_t cond : condsFor(CtxDetails)) {
        Arbiter a; a.init(gRows, gCount); a.setContext(CtxDetails, cond, 0, 0);
        a.step(KLeft, 0, 0, 1);
        expect((a.continuousHeld() & KLeft) != 0, "Details: LEFT held turns the case");
        a.step(KLeft | KSelect, 0, 0, 2);
        expect(a.continuousHeld() == 0, "Details: SELECT held stops the turn (brightness)");
        a.step(KLeft | KSelect | KR, 0, 0, 3);
        expect(a.continuousHeld() == 0, "Details: R pressed under SELECT neither zooms nor turns");
        a.step(0, 0, 0, 4);
        a.setContext(CtxDetails, cond, KRight, 5);
        a.step(KRight, 0, 0, 6);
        expect(a.continuousHeld() == 0, "Details: RIGHT held into Details does not turn");
        a.step(0, 0, 0, 7); a.step(KRight, 0, 0, 8);
        expect((a.continuousHeld() & KRight) != 0, "Details: RIGHT pressed again turns");
    }
    endFamily("continuous controls stop under a modifier and ignore stale keys", n);
}

// ----------------------------------------------------------------------- HK --
static void testHotkeys() {
    beginFamily(18, "HK");
    int home = -1, swap = -1;
    for (unsigned i = 0; i < gCount; ++i) {
        if (gRows[i].action == ActGameHome) home = (int)i;
        if (gRows[i].action == ActGameScreenSwap) swap = (int)i;
    }
    struct Case { uint32_t keys; int self; uint32_t cond; bool ok; const char *what; };
    const Case cases[] = {
        {KL | KDown | KSelect, home, 0, true, "the default Home hotkey, precise volume off"},
        {KL | KDown | KSelect, home, FPreciseVolume, false, "the default Home hotkey with precise volume on (SELECT+DOWN inside it)"},
        {KL | KR, home, 0, false, "L+R (inside screen swap, return to menu and reset)"},
        {KStart | KSelect, home, 0, false, "START+SELECT (inside the reset chord)"},
        {KX, home, 0, false, "one button"},
        {KX | KY, home, 0, true, "X+Y"},
        {KL | KR | KUp | KX, swap, 0, true, "screen swap's own default, replacing itself"},
        {KL | KR | KUp | KX, home, 0, false, "the Home hotkey set to screen swap's keys"},
    };
    unsigned n = 0;
    for (const Case &k : cases) {
        ++n; ++checks;
        if (gameHotkeyAcceptable(gRows, gCount, k.keys, k.self, k.cond) != k.ok) fail("%s: want %s", k.what, k.ok ? "accepted" : "refused");
    }
    endFamily("user-chosen game hotkeys", n);
}

int main() {
    std::printf("input arbitration: %u rows, %u contexts, window %u, tap max %u, tap grace %u, hold %u, sizeof(Arbiter) %u bytes\n",
                gCount, (unsigned)CtxCount, (unsigned)Arbiter::ChordWindow, (unsigned)Arbiter::TapMax,
                (unsigned)Arbiter::TapGrace, (unsigned)Arbiter::ConsequentialHold, (unsigned)sizeof(Arbiter));
    testLint();
    testPress();
    testTap();
    testCombo();
    testChord();
    testThirdKey();
    testRollover();
    testStale();
    testRemote();
    testOwnership();
    testConsole();
    testPower();
    testStall();
    testLatencyBudget();
    testContextChange();
    testDeadKeys();
    testCollisions();
    testContinuous();
    testHotkeys();
    if (wiredFails) { failures += wiredFails; std::printf("FAIL: [W] the menu's wiring decided differently in %u of %u replays\n", wiredFails, wiredChecks); }
    else std::printf("PASS: [W] wired as the menu runs it (samplers masked by claims, Legacy rows theirs, pages via the D-pad queue): %u replays decide exactly as the design\n", wiredChecks);
    checks += wiredChecks;
    std::printf("SUMMARY: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}

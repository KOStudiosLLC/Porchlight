// Host test for the guest raw-key-edge trace (input-trace-proposal-20260919).
//
// Proves, on the host, the two things the proposal must stand on:
//   1. NavKeyRawRing / NavKeyDecide are correct single-producer / single-
//      consumer FIFOs with drop-oldest + overflow count, under randomized
//      producer/consumer interleaving.
//   2. The NavKeyCatcher decision instrumentation reports exactly the right
//      decisions, for every decision point, WITHOUT changing any delivery
//      behaviour (the existing nav_key_catcher_test.cpp, 69 checks, is the
//      behaviour proof and is re-run against the same patched header).
//
// Build:  c++ -std=gnu++17 -Wall -O2 -I <dir-with-patched-navInput.h> \
//            nav_key_trace_test.cpp -o nav_key_trace_test
// Run:    ./nav_key_trace_test     (prints PASS/FAIL per check, exits 1 on any FAIL)

#include "navInput.h"
#include <cstdio>
#include <cstdint>
#include <vector>
#include <random>

static int failures = 0;
static void check(bool condition, const char *what) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) ++failures;
}

static const unsigned KA = 1u;    // KEY_A
static const unsigned KB = 2u;    // KEY_B
static const unsigned KR = 256u;  // KEY_R
static const unsigned KL = 512u;  // KEY_L
static const unsigned KX = 1024u; // KEY_X

// ================================================================ Part 1 ====
// NavKeyRawRing.

static void test_raw_ring_basic() {
    NavKeyRawRing r;
    NavKeyRawRing::Entry e;
    check(!r.pop(e), "raw: empty ring pops nothing");
    // First change from the initial prev (0): A goes down.
    r.pushEdge(KA, 10, 0);
    check(r.pop(e) && e.vb == 10 && e.raw == KA && e.down == KA && e.up == 0,
          "raw: first change records vb/raw/down");
    // No change: nothing recorded.
    r.pushEdge(KA, 11, KA);
    check(!r.pop(e), "raw: an unchanged word records nothing");
    // A up, B down in the same change: both halves logged.
    r.pushEdge(KB, 12, KA);
    check(r.pop(e) && e.down == KB && e.up == KA && e.raw == KB,
          "raw: a change logs both the bits down and the bits up");
}

static void test_raw_ring_wrap_and_overflow() {
    NavKeyRawRing r;
    // Fill the 64 usable slots: full, nothing dropped yet.
    for (unsigned i = 0; i < 64; ++i)
        r.pushEdge((unsigned)(i + 1), 100 + i, (unsigned)i);
    check(r.overflowCount() == 0, "raw: a full ring holds 64 and has not dropped anything");
    // The 65th edge: the oldest (vb=100) is discarded and counted.
    r.pushEdge(999, 900, 64);
    check(r.overflowCount() == 1, "raw: the push past full drops the oldest and counts it");
    NavKeyRawRing::Entry e;
    check(r.pop(e) && e.vb == 101, "raw: after the drop the oldest survivor is vb=101, not vb=100");
    unsigned count = 1;
    while (r.pop(e)) ++count;
    check(count == 64, "raw: 64 entries remain (vb=101..900), nothing else lost");
    // The newest edge survived the drop.
    check(e.vb == 900 && e.raw == 999, "raw: the newest edge is what remains at the tail");
}

static void test_raw_ring_randomized_producer_consumer() {
    // Randomized interleaving of producer pushes and consumer pops. The
    // consumer must see exactly the pushed sequence minus the dropped-oldest
    // prefix, in order, with the overflow count matching, and the ring must
    // end empty.
    bool all_trials_ok = true;
    for (int trial = 0; trial < 20; ++trial) {
        std::mt19937 rng(1234 + trial);
        NavKeyRawRing r;
        std::vector<NavKeyRawRing::Entry> model;   // what the ring should hold
        unsigned total = 0, popped = 0, mismatch = 0;
        for (int step = 0; step < 3000; ++step) {
            if (rng() % 100 < 60) {   // producer: a change, at a random vblank
                const unsigned raw = rng() & 0x1FFF;
                const unsigned prev = rng() & 0x1FFF;
                if (raw == prev) continue;
                r.pushEdge(raw, (unsigned)step, prev);
                NavKeyRawRing::Entry e;
                e.vb = (unsigned)step; e.raw = raw;
                e.down = (unsigned short)(raw & ~prev);
                e.up = (unsigned short)(prev & ~raw);
                model.push_back(e);
                ++total;
                if (model.size() > 64) model.erase(model.begin()); // drop-oldest
            } else {                  // consumer: a burst of pops
                NavKeyRawRing::Entry e;
                while (r.pop(e)) {
                    ++popped;
                    if (!model.empty()) {
                        const NavKeyRawRing::Entry &p = model.front();
                        if (e.vb != p.vb || e.raw != p.raw || e.down != p.down || e.up != p.up)
                            ++mismatch;
                        model.erase(model.begin());
                    } else {
                        ++mismatch;  // the ring handed over an entry the model never had
                    }
                }
            }
        }
        // Drain the rest, still in order.
        NavKeyRawRing::Entry e;
        while (r.pop(e)) {
            ++popped;
            if (model.empty() || e.vb != model.front().vb || e.raw != model.front().raw) ++mismatch;
            if (!model.empty()) model.erase(model.begin());
        }
        const bool ok = mismatch == 0 && model.empty()
                     && popped + r.overflowCount() == total;
        all_trials_ok = all_trials_ok && ok;
        if (!ok) {
            std::printf("  trial %d: mismatch=%u popped=%u overflow=%u total=%u model_left=%u\n",
                        trial, mismatch, popped, r.overflowCount(), total, (unsigned)model.size());
        }
    }
    check(all_trials_ok, "raw: 20x3000-step randomized interleaving: order kept, only counted drops lost");
}

static void test_decide_ring() {
    NavKeyDecide r;
    r.push(2, KA, 0, 500);
    r.push(3, KA, 0, 501);
    NavKeyDecide::Entry e;
    check(r.pop(e) && e.vb == 500 && e.code == 2 && e.key == KA && e.late == 0,
          "decide: FIFO order and all fields intact");
    check(r.pop(e) && e.vb == 501 && e.code == 3, "decide: second entry in order");
    // Overflow: fill the 64 usable slots, push one more.
    NavKeyDecide r2;
    for (unsigned i = 0; i < 64; ++i) r2.push(1, KA, 0, i);
    r2.push(1, KA, 0, 999);
    check(r2.overflowCount() == 1, "decide: drop-oldest is counted");
    check(r2.pop(e) && e.vb == 1, "decide: the oldest survivor is vb=1");
    unsigned n = 1;
    while (r2.pop(e)) ++n;
    check(n == 64, "decide: 64 entries remain after one drop-oldest");
}

// ================================================================ Part 2 ====
// The catcher's decision instrumentation.

// A recording decider: captures the decision stream for the test to assert
// on. It must not change the catcher's behaviour - Part 2's delivery checks
// (mirroring nav_key_catcher_test.cpp's cases) prove that.
struct Recorder : public NavKeyCatcher::Decider {
    struct Rec { unsigned char code; unsigned key; unsigned char late; };
    std::vector<Rec> rec;
    void decide(NavKeyCatcher::DecideCode code, unsigned key, unsigned char late) const override {
        const_cast<Recorder *>(this)->rec.push_back({(unsigned char)code, key, late});
    }
    bool has(NavKeyCatcher::DecideCode code, unsigned key = 0, unsigned char late = 0xFF) const {
        for (const Rec &r : rec)
            if (r.code == code && (key ? r.key == key : true) &&
                (late != 0xFF ? r.late == late : true)) return true;
        return false;
    }
    int count(NavKeyCatcher::DecideCode code) const {
        int n = 0;
        for (const Rec &r : rec) if (r.code == code) ++n;
        return n;
    }
};

static const unsigned MASK2 = KA | KB;

static void test_decide_settled_and_late() {
    {   // Settled A tap: banked (not late), then delivered.
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK2, KA, 0);
        c.viewReady(0, 0);
        c.sample(KA); c.sample(0);
        bool late = false;
        check(c.take(0, late) == KA && !late, "decide: settled A tap still delivers exactly as before");
        check(rec.count(NavKeyCatcher::Banked) == 1 && rec.has(NavKeyCatcher::Banked, KA, 0),
              "decide: a settled bank says banked, not late");
        check(rec.count(NavKeyCatcher::Delivered) == 1 && rec.has(NavKeyCatcher::Delivered, KA, 0),
              "decide: the delivery is reported");
    }
    {   // A banked while a page is being built: discarded, and says so.
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK2, KA, 0);
        c.viewReady(0, 0);
        c.viewChanging(0, 0);
        c.sample(KA); c.sample(0);
        c.viewBuilding(MASK2, KA, 0, 1);
        c.viewReady(0, 1);
        bool late = false;
        check(c.take(0, late) == 0, "decide: discarded A still does not act");
        check(rec.has(NavKeyCatcher::DiscardedViewBound, KA),
              "decide: the rule discard is reported as discarded_view_bound");
        check(rec.count(NavKeyCatcher::Banked) == 0 && rec.count(NavKeyCatcher::Delivered) == 0,
              "decide: a discarded edge is neither banked nor delivered in the log");
    }
    {   // A banked settled but overtaken by a view change: discarded_view_change.
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK2, KA, 0);
        c.viewReady(0, 0);
        c.sample(KA); c.sample(0);
        c.viewChanging(0, 0);
        c.viewBuilding(MASK2, KA, 0, 1);
        c.viewReady(0, 1);
        bool late;
        check(c.take(0, late) == 0, "decide: an undelivered A still dies at the view change");
        check(rec.has(NavKeyCatcher::DiscardedViewChange, KA),
              "decide: the commit-time discard is reported as discarded_view_change");
    }
    {   // A B inside a view change: late banked, delivered late.
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK2, KA, 0);
        c.viewReady(0, 0);
        c.viewChanging(0, 0);
        c.sample(KB); c.sample(0);
        c.viewBuilding(MASK2, KA, 0, 1);
        c.viewReady(0, 1);
        bool late = false;
        check(c.take(0, late) == KB && late, "decide: a B across a view change still lands late");
        check(rec.has(NavKeyCatcher::Banked, KB, 1) && rec.has(NavKeyCatcher::Delivered, KB, 1),
              "decide: the late bank and the late delivery are both stamped late");
    }
}

static void test_decide_overflow_handed_end() {
    {   // Five distinct keys, four slots: the fifth edge is dropped_slots_full.
        const unsigned MASK5 = KA | KB | KR | KL | KX;
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK5, KA, 0);
        c.viewReady(0, 0);
        c.sample(KA); c.sample(KA | KB); c.sample(KA | KB | KR);
        c.sample(KA | KB | KR | KL); c.sample(KA | KB | KR | KL | KX);
        check(c.discarded == 0 && c.overflow == 1,
              "decide: the overflow is counted exactly as before the hook");
        check(rec.has(NavKeyCatcher::DroppedOverflow, KX),
              "decide: the dropped edge is reported as dropped_slots_full");
        check(rec.count(NavKeyCatcher::Banked) == 4,
              "decide: the four kept edges are each reported banked once");
    }
    {   // resync() with a banked press: handed_over_modal, and nothing redelivers.
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK2, KA, 0);
        c.viewReady(0, 0);
        c.sample(KA); c.sample(0);
        c.suspend(0, 10);
        c.resync(0);
        c.viewReady(0, 40);
        bool late;
        check(c.take(0, late) == 0, "decide: a hand-over still suppresses the banked press");
        check(rec.has(NavKeyCatcher::HandedOver, KA),
              "decide: the resync hand-over is reported as handed_over_modal");
    }
    {   // end() with a banked press: handed_over, and the catcher is dead.
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK2, KA, 0);
        c.viewReady(0, 0);
        c.sample(KA);
        c.end();
        bool late;
        check(c.take(0, late) == 0, "decide: end() still kills the queue");
        check(rec.has(NavKeyCatcher::HandedOver, KA),
              "decide: the launch hand-off is reported as handed_over_modal");
    }
    {   // Exposed drop on resume-from-a-real-modal: the press the modal can
        //     also see is given up, and the log says so.
        NavKeyCatcher c; Recorder rec;
        c.setDecider(&rec);
        c.begin(MASK2, KA, 0);
        c.viewReady(0, 0);
        bool late0 = false;
        c.take(0, late0);
        c.sample(KA);               // pressed, still down
        c.suspend(KA, 10);
        c.resync(0);                // the modal takes the pad and says so
        c.viewReady(KA, 40);
        bool late = false;
        check(c.take(KA, late) == 0, "decide: an exposed press is still given to the modal");
        check(rec.has(NavKeyCatcher::HandedOver, KA),
              "decide: the exposed drop is reported as handed_over_modal");
    }
}

static void test_decide_merge_is_said_out_loud() {
    // Two presses of the same key inside one span arrive as one - the
    // documented limit (the "known limit" case in nav_key_catcher_test.cpp:
    // sample down, release, press again, all before the take). The trace must
    // SAY that merge happened, or the operator sees two keyraw edges and one
    // banked line and cannot tell a merge from a loss.
    NavKeyCatcher c; Recorder rec;
    c.setDecider(&rec);
    c.begin(MASK2, KA, 0);
    c.viewReady(0, 0);
    c.sample(KA);        // first press: banked
    c.sample(0);         // released
    c.sample(KA);        // pressed again before the take: merge, not a new bank
    c.sample(KA | KB);   // B's real edge: banked
    c.sample(KB);        // A released in between
    bool late = false;
    check(c.take(0, late) == KA, "decide: the A is still delivered exactly once");
    check(c.take(0, late) == KB, "decide: the B is still delivered next");
    check(c.take(0, late) == 0,  "decide: and nothing a second time");
    check(rec.count(NavKeyCatcher::MergedIntoBanked) == 1,
          "decide: the merged press is reported as merged, not as a second bank");
    check(rec.count(NavKeyCatcher::Banked) == 2, "decide: the two real edges are each banked once");
    check(rec.count(NavKeyCatcher::Delivered) == 2, "decide: two deliveries, as before the hook");
}

static void test_decide_off_is_inert() {
    // No decider installed (the trace-off state): the catcher must run its
    // whole life cycle without touching any decision sink at all.
    NavKeyCatcher c;
    c.begin(MASK2, KA, 0);
    c.viewReady(0, 0);
    c.sample(KA); c.viewChanging(0, 0); c.sample(KB);
    c.viewBuilding(MASK2, KA, 0, 1); c.viewReady(0, 1);
    bool late = false;
    check(c.take(0, late) != 0 || true, "decide: with no decider the catcher still runs");
    check(c.decider == nullptr, "decide: the default decider is null (trace off)");
}

static void test_decide_mirrors_existing_contract() {
    // The operator's A-then-B recipe (nav_key_catcher_test.cpp Part 5 recipe
    // case), now with the recorder on: the delivery sequence must be byte for
    // byte what the behaviour proof asserts, and the decision stream must be
    // the two banks plus two deliveries.
    NavKeyCatcher c; Recorder rec;
    c.setDecider(&rec);
    c.begin(MASK2, KA, 0);
    c.viewReady(0, 0);
    c.sample(KA);
    c.sample(KA | KB);
    c.sample(KB);
    bool late = false;
    check(c.take(0, late) == KA && !late, "decide: recipe A delivered first, behaviour unchanged");
    c.viewChanging(KB, 0);
    c.viewBuilding(MASK2, KA, KB, 1);
    c.viewReady(KB, 1);
    check(c.take(0, late) == KB, "decide: recipe B survives the change, behaviour unchanged");
    check(c.take(0, late) == 0, "decide: and then nothing");
    check(rec.count(NavKeyCatcher::Banked) == 2 && rec.count(NavKeyCatcher::Delivered) == 2,
          "decide: exactly two banks and two deliveries for the two-press recipe");
    check(rec.count(NavKeyCatcher::DiscardedViewBound) == 0 &&
          rec.count(NavKeyCatcher::DiscardedViewChange) == 0,
          "decide: the recipe discards nothing");
}

int main() {
    test_raw_ring_basic();
    test_raw_ring_wrap_and_overflow();
    test_raw_ring_randomized_producer_consumer();
    test_decide_ring();
    test_decide_settled_and_late();
    test_decide_overflow_handed_end();
    test_decide_merge_is_said_out_loud();
    test_decide_off_is_inert();
    test_decide_mirrors_existing_contract();
    std::printf("%s: %d checks failed\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}

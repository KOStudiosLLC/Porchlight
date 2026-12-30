// V57k - the gapless A/B key catcher, proved against a timeline model of the
// WHOLE browse state machine rather than of its idle loop alone.
//
// This file does NOT replace nav_edge_latch_test.cpp. That one still ships and
// still runs: V43's six NavEdgeLatch cases, V49's NavKeyLatch cases and V49's
// idle-loop timeline model with its 100k trials, all unchanged, against the
// unchanged types they were written for. This file adds what those two proofs
// could not see, because their model had only one state.
//
// What they missed. The browse loop is not one loop, it is a small state
// machine, and the V49 model only ever modelled its inner iteration:
//
//   PROLOGUE     a page is being built (dir scan, catalogue, page setup, row
//                staging). Measured in the operator's own traces at 14.5ms,
//                101.6ms and 226.8ms of scan plus 20.3ms, 28.7ms and 29.6ms of
//                page setup; delivery-to-row-ready 67ms, 201ms and 318ms.
//   ITER HEAD    scanKeys() and the latch take. One instant.
//   ITER TAIL    the idle tail: history INI, deferred settings flush, log,
//                folder peek, icon streaming. Measured at 152.5ms, 213.5ms and
//                87.9ms when the 120-vblank quiet timer fires.
//   OUTER EARLY  the outer pass up to the first point a modal can own the pad:
//                navEnsureSlot (card), navTransitionFinish (waits out a row
//                slide, up to nine vblanks), releasePresentation.
//   OUTER SUSP   the rest of the pass. Either sub-millisecond arithmetic, or a
//                loop that scans the pad itself for as long as the player
//                leaves a dialog open.
//   COMMIT       navTransitionBegin's blocking wait, the fade, the chdir.
//
// V49 armed its latch across ITER TAIL only. It DISARMED at the top of OUTER
// EARLY - and the disarm also threw away an edge that had already been banked -
// and re-armed at the next ITER HEAD. So OUTER EARLY + OUTER SUSP + COMMIT +
// PROLOGUE was one span with no scanKeys() and no armed latch. V43's Back latch
// covered B from COMMIT onward, and A never at all. A press that began and ended
// inside the uncovered span was seen by nobody.
//
// What is proved here:
//   Part 3  the catcher's own cases, INCLUDING every case V43 and V49 covered,
//           replayed through it, so collapsing the two latches into one is shown
//           and not asserted.
//   Part 4  the operator's own A-then-B recipe against four builds - V38 (no
//           latches), V43 (Back latch only), V49/V56c (Back + idle latch and
//           the disarm) and V57k - reporting the landing the guard would see,
//           plus a phase sweep that measures how much of the timeline each
//           build leaves uncovered.
//   Part 5  100k random timelines with 30-120ms presses at random phases across
//           EVERY span, against the contract below, plus a quiet-machine subset
//           where the contract has no escape hatch.
//   Part 6  negative controls: five deliberately broken catchers, each missing
//           exactly one property, must FAIL the assertions that pass in Part 5.
//
// THE CONTRACT (this is the rule the packet chose, stated once):
//   R1  A press whose edge is banked while the browse loop owns the pad and the
//       page is settled is delivered exactly once, at the same page it was
//       pressed on. For A the "same page" is enforced: if the page is replaced
//       before the press is delivered, the press is DISCARDED exactly once
//       instead - no action, no sound - because activating a tile nobody has
//       seen is worse than dropping the press. B is not page-bound: it means
//       "leave the screen I am on" and it is delivered on the new page.
//   R2  A press whose edge is banked while a page is being replaced: B is
//       delivered exactly once on the new page (this is what V43 was for); A is
//       discarded exactly once.
//   R3  A press made while a nested loop owns the pad belongs to that loop. The
//       browse loop neither delivers nor discards it.
//   R4  Nothing is ever delivered twice.
#include "navInput.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>
#include <random>
#include <algorithm>

static int failures = 0;
static void check(bool condition, const char *what) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) ++failures;
}

static const unsigned KA = 1u;    // KEY_A
static const unsigned KB = 2u;    // KEY_B
static const unsigned MASK = KA | KB;
static const uint64_t VB = 16743;  // one vblank, microseconds

// ============================================================== Part 3 =======
// The catcher's own cases. The first block is every case V43's NavEdgeLatch and
// V49's NavKeyLatch were written for, replayed through NavKeyCatcher, so that
// "these two collapse into one" is demonstrated rather than claimed.

static NavKeyCatcher makeSettled(unsigned down = 0) {
    NavKeyCatcher c;
    c.begin(MASK, KA, down);
    c.viewReady(down, 0);
    return c;
}
static unsigned take1(NavKeyCatcher &c, unsigned down) {
    bool late = false;
    return c.take(down, late);
}

static void test_catcher_covers_v43_cases() {
    {   // V43: unarmed delivers nothing.
        NavKeyCatcher c;
        c.sample(KB);
        check(take1(c, KB) == 0, "catcher/V43: off delivers nothing");
    }
    {   // V43: a tap inside the window is delivered once, and only once.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KB); c.sample(0);
        check(take1(c, 0) == KB, "catcher/V43: tap delivered on take");
        check(take1(c, 0) == 0,  "catcher/V43: second take delivers nothing");
    }
    {   // V43: a key already down when the window opens is not a press.
        NavKeyCatcher c = makeSettled(KB);
        c.sample(KB); c.sample(0);
        check(take1(c, 0) == 0, "catcher/V43: held-before-arm then released delivers nothing");
    }
    {   // V43: pressed and still held at the take is delivered once.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KB);
        check(take1(c, KB) == KB, "catcher/V43: pressed-and-held delivered once");
        check(take1(c, KB) == 0,  "catcher/V43: pressed-and-held second take delivers nothing");
    }
    {   // V43: press, release, press inside one window is one delivery.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KB); c.sample(0); c.sample(KB);
        check(take1(c, KB) == KB, "catcher/V43: press-release-press delivered once");
        check(take1(c, KB) == 0,  "catcher/V43: press-release-press second take delivers nothing");
    }
    {   // V43: the window re-opening while the key is still down is not a press.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KB);
        check(take1(c, KB) == KB, "catcher/V43: rearm-setup first press delivered once");
        c.viewReady(KB, 0);
        c.sample(KB);
        check(take1(c, KB) == 0, "catcher/V43: still-held across a re-arm delivers nothing");
    }
    {   // V43's actual job: a B pressed and released entirely inside a directory
        //     change reaches the new page, and says so.
        NavKeyCatcher c = makeSettled(0);
        c.viewChanging(0, 0);
        c.sample(KB); c.sample(0);
        c.viewBuilding(MASK, KA, 0, 1);
        c.viewReady(0, 1);
        bool late = false;
        const unsigned got = c.take(0, late);
        check(got == KB && late, "catcher/V43: a B inside a directory change lands on the new page");
    }
}

static void test_catcher_covers_v49_cases() {
    {   // V49: an A tapped inside the idle tail is delivered.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA); c.sample(0);
        check(take1(c, 0) == KA, "catcher/V49: A tapped inside the idle tail delivers A");
        check(take1(c, 0) == 0,  "catcher/V49: second take delivers nothing");
    }
    {   // V49: an A held from before the window is not a press.
        NavKeyCatcher c = makeSettled(KA);
        c.sample(KA); c.sample(0);
        check(take1(c, 0) == 0, "catcher/V49: A held from before the window delivers nothing");
    }
    {   // V49: an undelivered edge survives the loop re-arming each iteration.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KB);
        c.viewReady(KB, 0);                 // the loop's next iteration
        check(take1(c, KB) == KB, "catcher/V49: a re-arm keeps an undelivered edge");
        check(take1(c, KB) == 0,  "catcher/V49: and it is delivered only once");
    }
    {   // V49 delivered A and B in ONE bitmask. The catcher delivers the older
        //     one and keeps the other, which is the correction: handing both
        //     over at once is how the second was lost.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA);                       // A first
        c.sample(KA | KB);                  // then B
        c.sample(0);
        check(take1(c, 0) == KA, "catcher: A and B in one window - the older, A, is delivered first");
        check(take1(c, 0) == KB, "catcher: and the B arrives on the next iteration, not lost");
        check(take1(c, 0) == 0,  "catcher: and then nothing");
    }
    {   // Order is the press order, not the bit order.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KB);
        c.sample(KA | KB);
        c.sample(0);
        check(take1(c, 0) == KB, "catcher: B pressed first is delivered first");
        check(take1(c, 0) == KA, "catcher: then the A");
    }
}

// Quick presses on a folder: A goes in, B out, each `gap` refreshes after the one before, while a page takes `into` and `out` refreshes
// to stand. Where it ends: 0 the row the folder stands in, 1 in the folder, -1 one row too far out ("Recently played"), 9 a game started.
static int quickPresses(const char *keys, int gap, int into, int out, int *startedAt = nullptr) {
    NavKeyCatcher c = makeSettled(0); int at = 0, busy = 0; const int n = (int)std::strlen(keys);
    for (int t = 1; t < n * gap + 400; ++t) {
        const int k = (t - 1) / gap; const unsigned down = k < n && (t - 1) % gap < (gap + 1) / 2 ? (keys[k] == 'A' ? KA : KB) : 0;
        c.sample(down, t);
        if (busy) { if (--busy) continue; c.viewBuilding(MASK, KA, down, t); c.viewReady(down, t); }
        const unsigned got = take1(c, down);
        if (got == KA) { if (at != 0) { if (startedAt) *startedAt = at; return 9; } at = 1; c.viewChanging(down, t); busy = into; }
        else if (got == KB) { if (at < 0) continue; --at; c.viewChanging(down, t, MASK); busy = out; }
    }
    return at;
}
static void test_quick_presses() {
    int wrong = 0, started = 0, first = 0;
    for (int gap = 3; gap <= 24; ++gap) for (int into = 1; into <= 24; ++into) for (int out = 1; out <= 24; ++out) for (const char *keys : {"AB", "ABA", "ABAB", "ABABA", "ABABAB"}) {
        const int want = std::strlen(keys) & 1, got = quickPresses(keys, gap, into, out);
        if (into / gap > 4 || out / gap > 4) continue;   // the bank has four places: twenty presses a second fill it while a page is built, no hand does
        if (got == 9) ++started; else if (got != want) { if (!first++) std::printf("      first: %s every %d, in %d, out %d ends at %d\n", keys, gap, into, out, got); ++wrong; }
    }
    std::printf("      quick A B A B: %d end at the wrong place, %d start a game\n", wrong, started);
    check(started == 0, "quick: A B A B A B on a folder never starts a game");
    check(wrong == 0, "quick: and it ends where the presses lead");
    // The double tap: the second A while the folder opens is meant for nobody.
    int doubled = 0; for (int gap = 3; gap <= 24; ++gap) for (int into = gap + 1; into <= 40; ++into) doubled += quickPresses("AA", gap, into, 8) != 1;
    check(doubled == 0, "quick: a double tap on a folder opens it and starts nothing");
    // ... also behind a way there and back.
    NavKeyCatcher c = makeSettled(0);
    c.viewChanging(0, 0); c.sample(KB, 1); c.sample(0, 2); c.sample(KA, 3); c.sample(0, 4); c.sample(KA, 5); c.sample(0, 6);
    c.viewReady(0, 7); check(take1(c, 0) == KB, "quick: the B that waited goes first"); c.viewChanging(0, 8, MASK); c.viewReady(0, 9);
    check(take1(c, 0) == KA, "quick: then the A behind it, on the row"); c.viewChanging(0, 10); c.viewReady(0, 11);
    check(take1(c, 0) == 0, "quick: and a double tap there is one A");
}

static void test_catcher_rule() {
    {   // The rule: an A banked while the page is being replaced is discarded.
        NavKeyCatcher c = makeSettled(0);
        c.viewChanging(0, 0);
        c.sample(KA); c.sample(0);
        c.viewBuilding(MASK, KA, 0, 1);
        c.viewReady(0, 1);
        check(take1(c, 0) == 0, "rule: an A pressed during a folder change never acts on the new page");
        check(c.discarded == 1, "rule: and it is counted as discarded, exactly once");
    }
    {   // An A banked on the settled page but overtaken by a view change the
        //     same pass committed is discarded too - the page it aimed at is gone.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA); c.sample(0);          // banked while settled, not delivered
        c.viewChanging(0, 0);               // something else committed
        c.viewBuilding(MASK, KA, 0, 1);
        c.viewReady(0, 1);
        check(take1(c, 0) == 0, "rule: an undelivered A does not survive a view change");
        check(c.discarded == 1, "rule: it is discarded once, not silently dropped");
    }
    {   // A row that is seen coming from the press itself: an A pressed behind that press waits for it.
        NavKeyCatcher c = makeSettled(0);
        c.viewChanging(0, 0, KA);
        c.sample(KA, 1); c.sample(0, 2);
        c.viewBuilding(MASK, KA, 0, 3);
        c.viewReady(0, 4);
        check(take1(c, 0) == KA && c.discarded == 0, "rule: an A behind up, down, L, R or out of a folder waits for the row");
        c.viewChanging(0, 5);
        c.sample(KA, 6); c.sample(0, 7);
        c.viewReady(0, 8);
        check(take1(c, 0) == 0 && c.discarded == 1, "rule: and the next change without that word drops it again");
    }
    {   // But a B in the same position does survive: that is the whole point.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KB); c.sample(0);
        c.viewChanging(0, 0);
        c.viewBuilding(MASK, KA, 0, 1);
        c.viewReady(0, 1);
        check(take1(c, 0) == KB, "rule: an undelivered B does survive a view change");
        check(c.discarded == 0, "rule: and nothing is discarded");
    }
    {   // The operator's A-then-B, both banked in one long iteration: A enters,
        //     B comes back. Net landing is where they started. (The B is not
        //     flagged `late` here because it was banked while the page was still
        //     settled - it crossed the view change in the queue, not in the ISR.)
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA);
        c.sample(KA | KB);
        c.sample(KB);
        check(take1(c, KB) == KA, "recipe: the A is delivered first");
        c.viewChanging(KB, 0);              // the A commits the folder enter
        c.viewBuilding(MASK, KA, KB, 1);
        c.viewReady(KB, 1);
        check(take1(c, KB) == KB,
              "recipe: and the B survives the folder change and comes straight back");
    }
    {   // A nested loop owning the pad: nothing it saw reaches the browse loop.
        NavKeyCatcher c = makeSettled(0);
        c.suspend(0, 100);
        c.sample(KB); c.sample(0);          // ignored: not armed
        c.viewReady(0, 140);                // 40 vblanks later - a real dialog
        check(take1(c, 0) == 0, "modal: a press made inside a dialog is not re-delivered by the browse loop");
    }
    {   // And a key the dialog is still holding is not a fresh press afterwards.
        NavKeyCatcher c = makeSettled(0);
        c.suspend(0, 100);
        c.viewReady(KB, 140);               // dismissed with B still down
        c.sample(KB);
        check(take1(c, KB) == 0, "modal: a key still held when the dialog closes is not a new press");
    }
    {   // An edge that happened between the last VBlank and the suspend is
        //     banked BY the suspend. Without that the re-sync on resume folds it
        //     into the level and the press vanishes - which is exactly what the
        //     timeline model caught in the first draft of this packet.
        NavKeyCatcher c = makeSettled(0);
        c.suspend(KB, 100);                 // B went down since the last sample
        c.viewChanging(KB, 101);
        c.viewBuilding(MASK, KA, KB, 102);
        c.viewReady(KB, 102);
        check(take1(c, KB) == KB, "suspend: an edge in the last vblank before the suspend is not swallowed");
    }
    {   // A press banked just before the suspend survives a suspend too short
        //     for anyone else to have run.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA); c.sample(0);
        c.suspend(0, 10);
        c.viewReady(0, 11);                 // one vblank: nobody else ran
        check(take1(c, 0) == KA, "modal: a press banked before a sub-frame suspend is still delivered");
    }
    {   // Released before the dialog opened: libnds reports a press once, against
        //     the previous scan, so a key that is already UP cannot be reported to
        //     the dialog at all. That press is still ours and is still delivered.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA); c.sample(0);          // pressed AND released
        c.suspend(0, 10);                   // nothing down at the hand-over
        c.viewReady(0, 40);                 // thirty vblanks: a dialog ran
        check(take1(c, 0) == KA, "modal: a press already released when the dialog opens is still ours");
    }
    {   // Still held when the dialog opens, and NOT held at our last take, so the
        //     dialog's own first scan reports it as a fresh press and acts on it.
        //     Then it is the dialog's press, and we give it up.
        NavKeyCatcher c = makeSettled(0);
        take1(c, 0);                        // a take with nothing down
        c.sample(KA);                       // pressed, still down
        c.suspend(KA, 10);
        c.viewReady(KA, 40);                // thirty vblanks: a dialog ran
        check(take1(c, KA) == 0, "modal: a press the dialog can also see is given up to it");
    }
    {   // Held since BEFORE our last take: libnds already reported that edge to
        //     us, so no later scan can report it to the dialog. Ours, still.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA);
        check(take1(c, KA) == KA, "modal: setup - the first press is delivered to us");
        c.sample(KA); c.sample(0); c.sample(KA);   // released and pressed again
        c.suspend(KA, 10);
        c.viewReady(KA, 40);
        check(take1(c, KA) == KA, "modal: a second press of a key we already own is not given away");
    }
    {   // Added after the blind review (v57k-blind-review-20260918): a real
        //     modal that opens, consumes a press and closes again INSIDE the
        //     carry window. Duration alone cannot tell that apart from "no
        //     hand-over happened at all", so the modal says who owns the pad on
        //     the way in - resync() - and the resume then re-syncs however few
        //     frames it took. Without that, the resume samples the still-held key
        //     as a fresh edge and the browse loop acts on it a second time.
        //     FAILS against the header as v57k shipped it; PASSES with the
        //     explicit-ownership change.
        NavKeyCatcher c = makeSettled(0);
        take1(c, 0);                        // a take with nothing down
        c.suspend(0, 10);                   // the browse loop stands down
        c.resync(0);                        // the modal takes the pad and says so
        // the player presses B; the modal's own scanKeys sees it and closes
        c.viewReady(KB, 12);                // TWO vblanks later, B still held
        check(take1(c, KB) == 0, "modal: a press a short modal consumed is not re-delivered by the browse loop");
    }
    {   // The same hand-over, but the press was banked BEFORE the modal opened
        //     and the modal acted on it. The queue goes with the pad.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA); c.sample(0);          // banked, already released
        c.suspend(0, 10);
        c.resync(0);                        // the modal takes the pad
        c.viewReady(0, 12);                 // two vblanks: inside the carry window
        check(take1(c, 0) == 0, "modal: a banked press handed to a short modal is not delivered twice");
    }
    {   // The launch hand-off: nothing survives it.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA);
        c.end();
        check(take1(c, KA) == 0, "launch: the catcher is off and cannot fire a second launch");
    }
    {   // Two presses of the same key inside one blocking span still arrive as
        //     one - the same limit V43 and V49 had. Stated, not hidden.
        NavKeyCatcher c = makeSettled(0);
        c.sample(KA); c.sample(0);
        c.sample(KA); c.sample(0);
        check(take1(c, 0) == KA, "known limit: two A presses inside one span arrive as one");
        check(take1(c, 0) == 0,  "known limit: and only one");
    }
    {   // BLOCKER pin (positive): checkSdEject() must not resync() every frame
        //     while the browse loop is settled. With the per-frame call gone,
        //     an A banked in the idle tail survives to the next take.
        NavKeyCatcher c = makeSettled(0);
        take1(c, 0);                        // the inner loop's own take
        c.sample(KA);                       // A banked in the idle tail
        c.viewReady(0, 1);                  // next inner iteration, no resync
        check(take1(c, 0) == KA,
              "checkSdEject: with no per-frame resync, a banked A survives the idle tail");
    }
    {   // BLOCKER pin (negative control, must show the loss): this is what
        //     checkSdEject() used to do - resync() unconditionally, every
        //     single frame - modelled directly so the mechanism is shown, not
        //     just asserted.
        NavKeyCatcher c = makeSettled(0);
        take1(c, 0);
        c.sample(KA);
        c.resync(0);                        // the old per-frame checkSdEject() call
        c.viewReady(0, 1);
        check(take1(c, 0) == 0,
              "control: a per-frame resync does drop a banked A - the defect this pin documents");
    }
}

// ============================================================== Part 4/5 =====
// Timeline model of the whole state machine.

enum Phase { PhPrologue = 0, PhIterTail, PhOuterEarly, PhOuterSusp, PhCommit, PhCount };

enum Build {
    BuildV38,        // no latch of any kind
    BuildV43,        // Back latch only, B only, armed at the commit
    BuildV49,        // Back latch + idle latch + the disarm. This is V56c.
    BuildV57k,       // the catcher
    BuildBrokenNoSuspend,   // never stands down for a modal
    BuildBrokenStaleA,      // lets an A cross a view change
    BuildBrokenBothAtOnce,  // hands A and B over in one take
    BuildBrokenDropQueue,   // a view change throws the whole queue away
    BuildBrokenSuspendBlind,// suspends without sampling (the bug found above)
    BuildBrokenNoSwallow    // lets libnds deliver a press the rule discarded
};
static bool isCatcher(Build b) { return b >= BuildV57k; }

struct Press { uint64_t down, up; unsigned key; };

// What the schedule says about one instant.
struct Seg { uint64_t t0, t1; int phase; int epoch; };

struct Sample { uint64_t t; int phase; int epoch; bool isTake; };

struct Sim {
    Build build = BuildV57k;
    uint64_t now = 0, nextIsr = 0;
    uint32_t vb = 0;
    int epoch = 0, phase = PhPrologue;
    unsigned keysAtLastScan = 0;             // libnds keysDown() state
    bool modalSpan = false;                  // set from Plan::modal

    NavEdgeLatch backLatch;
    NavKeyLatch  idleLatch;
    NavKeyCatcher catcher;

    const std::vector<Press> *presses = nullptr;
    std::vector<Seg> segs;                   // the phase timeline
    std::vector<Sample> samples;             // every instant the pad is looked at
    // deliveries, in order, with the epoch each happened at
    std::vector<std::pair<unsigned, int>> delivered;

    unsigned liveAt(uint64_t t) const {
        unsigned keys = 0;
        for (const Press &p : *presses)
            if (t >= p.down && t < p.up) keys |= p.key;
        return keys;
    }
    unsigned live() const { return liveAt(now); }

    void enterPhase(int p) {
        if (!segs.empty()) segs.back().t1 = now;
        segs.push_back({now, now, p, epoch});
        phase = p;
    }
    void closeTimeline() { if (!segs.empty()) segs.back().t1 = now; }

    void isrTick() {
        ++vb;
        const unsigned keys = liveAt(now);
        switch (build) {
            case BuildV38: break;
            case BuildV43: backLatch.sample(keys & KB); break;
            case BuildV49: backLatch.sample(keys & KB); idleLatch.sample(keys); break;
            default: catcher.sample(keys); break;
        }
        // Only an armed sampler makes this instant an observation of the pad.
        bool observing = true;
        if (build == BuildV38) observing = false;
        else if (build == BuildV43) observing = backLatch.armed;
        else if (build == BuildV49) observing = (idleLatch.armedMask != 0) || backLatch.armed;
        else observing = catcher.armed();
        if (observing) samples.push_back({now, phase, epoch, false});
        // A loop that owns the pad scans it itself, which consumes the libnds
        // edge exactly as the real dialogs and the select menu do.
        if (phase == PhOuterSusp && modalSpan) keysAtLastScan = keys;
    }

    void advance(uint64_t dt) {
        const uint64_t end = now + dt;
        while (nextIsr <= end) { now = nextIsr; isrTick(); nextIsr += VB; }
        now = end;
        // The modal's final scan before it hands the pad back.
        if (phase == PhOuterSusp && modalSpan) keysAtLastScan = liveAt(now);
    }

    unsigned scanAndTake() {
        const unsigned nowKeys = live();
        samples.push_back({now, phase, epoch, true});
        unsigned got = (nowKeys & ~keysAtLastScan) & MASK;       // libnds keysDown()
        keysAtLastScan = nowKeys;
        // fileBrowse.cpp REPLACES the A/B bits with the catcher's verdict, so
        // libnds can neither deliver a discarded press nor hand over two keys in
        // one iteration behind the catcher's back. BuildBrokenNoSwallow keeps
        // the old merge, as the negative control for exactly that.
        if (isCatcher(build) && build != BuildBrokenNoSwallow) got = 0;
        switch (build) {
            case BuildV38: break;
            case BuildV43: if (backLatch.take(nowKeys & KB)) got |= KB; break;
            case BuildV49:
                if (backLatch.take(nowKeys & KB)) got |= KB;
                got |= idleLatch.take(nowKeys);
                idleLatch.arm(MASK, nowKeys);
                break;
            case BuildBrokenBothAtOnce: {
                bool late = false; unsigned one;
                while ((one = catcher.take(nowKeys, late)) != 0) got |= one;
                break;
            }
            default: { bool late = false; got |= catcher.take(nowKeys, late); break; }
            // (BuildBrokenNoSwallow falls through to the same take, but with
            //  libnds's bits still merged in - the control.)
        }
        if (got & KA) delivered.push_back({KA, epoch});
        if (got & KB) delivered.push_back({KB, epoch});
        return got;
    }

    void viewReady()    { if (isCatcher(build)) catcher.viewReady(live(), vb); enterPhase(PhIterTail); }
    void viewBuilding() { if (isCatcher(build)) catcher.viewBuilding(MASK, KA, live(), vb); enterPhase(PhPrologue); }
    void outerPassBegins() {
        if (build == BuildV49) idleLatch.disarm();               // fileBrowse.cpp:4516
        enterPhase(PhOuterEarly);
    }
    void suspend() {
        if (build == BuildBrokenNoSuspend) { enterPhase(PhOuterSusp); return; }
        if (isCatcher(build)) {
            if (build == BuildBrokenSuspendBlind) {
                // Broken on purpose: stand down WITHOUT sampling, so an edge
                // since the last vblank is folded into the level on resume.
                catcher.state = NavKeyCatcher::Suspended;
                catcher.exposed = catcher.keyMask;
                catcher.suspendedAt = vb;
            } else {
                samples.push_back({now, phase, epoch, false});
                catcher.suspend(live(), vb);
            }
        }
        enterPhase(PhOuterSusp);
    }
    void commitBegins() {
        switch (build) {
            case BuildV38: break;
            case BuildV43:
            case BuildV49: backLatch.arm(live() & KB); break;
            case BuildBrokenStaleA: {
                const unsigned saved = catcher.viewBound;
                catcher.viewBound = 0;                            // A now crosses
                catcher.viewChanging(live(), vb);
                catcher.viewBound = saved;
                break;
            }
            case BuildBrokenDropQueue:
                catcher.end();                                    // V49's disarm
                catcher.begin(MASK, KA, live());
                break;
            default: catcher.viewChanging(live(), vb); break;
        }
        enterPhase(PhCommit);
    }
};

struct Plan {
    uint64_t prologue, tail, longTailAt, longTail, outerEarly, outerSusp, commit, until;
    bool commitOnA, commitOnB;
    bool modal;   // does the suspended span belong to a loop that scans the pad?
};

struct RunResult { int depth = 1; };

static RunResult runMachine(Sim &sim, const Plan &plan) {
    RunResult r;
    sim.modalSpan = plan.modal;
    bool longTailDone = plan.longTailAt == 0;
    sim.viewBuilding();
    sim.advance(plan.prologue);

    while (sim.now < plan.until) {
        sim.viewReady();
        unsigned got = 0;
        while (sim.now < plan.until) {
            got = sim.scanAndTake();
            if (got) break;
            uint64_t dur = plan.tail;
            if (!longTailDone && sim.now >= plan.longTailAt) { dur = plan.longTail; longTailDone = true; }
            sim.advance(dur);
        }
        if (!got) break;

        sim.outerPassBegins();
        sim.advance(plan.outerEarly);
        sim.suspend();
        sim.advance(plan.outerSusp);

        const bool commits = ((got & KA) && plan.commitOnA) || ((got & KB) && plan.commitOnB);
        if (commits) {
            sim.commitBegins();
            sim.advance(plan.commit);
            if (got & KA) ++r.depth; else --r.depth;
            ++sim.epoch;
            sim.viewBuilding();
            sim.advance(plan.prologue);
        }
    }
    sim.closeTimeline();
    return r;
}

// ============================================================== Part 4 =======
// The operator's recipe, as the harness actually runs it.
//
//   sendkey(A, 80ms); wait 20ms; sendkey(B, 80ms); wait 1.8s; screenshot; OCR.
//
// The numbers are the measured ones, not the nominal ones. The host's real
// A-call to B-call interval is 217.3-244.0ms (V38) / 218.9-240.3ms (V56c), not
// the requested 20ms gap - the helper adds a 60ms release wait and process
// overhead. The capture adds time before the next cycle: the V56c trace puts
// cycle 4's A at -2646ms against cycle 5's at 0. The menu's own 120-vblank quiet
// timer then fires a forced history write plus a settings flush 2.01s after the
// last input - which is exactly where that trace shows it, beginning at -371.6ms
// and ending at -158.1ms. The jitter that decides whether a cycle fails is the
// capture time, which moves the A across that flush and across the tail of the
// previous cycle's own page rebuild.
//
// Landing: start inside "Nintendo DS" (depth 1). A enters "Arcade & Racing"
// (depth 2), B returns (depth 1). A lost -> B leaves the start folder -> depth 0,
// "one directory too high". B lost -> depth 2, "still inside Arcade". Both lost
// -> depth 1, which the guard cannot tell from a pass; the model counts it.
struct RecipeStats { int cycles = 0, tooHigh = 0, stillInside = 0, bothLost = 0;
                     int lost() const { return tooHigh + stillInside; } };

static RecipeStats runRecipe(Build build, int cycles, uint32_t seed,
                             int prologueLoUs = 67000, int prologueHiUs = 318000) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> abGapUs(217000, 244000);
    std::uniform_int_distribution<int> captureUs(300000, 900000);
    std::uniform_int_distribution<int> flushUs(88000, 214000);      // measured
    std::uniform_int_distribution<int> prologueUs(prologueLoUs, prologueHiUs);
    std::uniform_int_distribution<int> commitUs(33000, 70000);
    // navTransitionFinish waits out a running row slide - up to nine vblanks -
    // and releasePresentation is observed crossing vblanks too.
    std::uniform_int_distribution<int> outerEarlyUs(0, 150000);

    RecipeStats stats;
    for (int cycle = 0; cycle < cycles; ++cycle) {
        // t = 0 is the previous cycle's B release, which is what restarts the
        // menu's 120-vblank quiet timer and what the host's 1.8s wait counts from.
        const uint64_t aDown = 1800000 + (uint64_t)captureUs(rng);
        const int gap = abGapUs(rng);
        const uint64_t hold = 80000;
        std::vector<Press> ps = {
            { aDown, aDown + hold, KA },
            { aDown + (uint64_t)gap, aDown + (uint64_t)gap + hold, KB },
        };

        Plan plan;
        plan.prologue   = (uint64_t)prologueUs(rng);
        plan.tail       = VB;
        plan.longTailAt = 2010000;                        // the quiet timer
        plan.longTail   = (uint64_t)flushUs(rng);
        plan.outerEarly = (uint64_t)outerEarlyUs(rng);
        plan.outerSusp  = 100;                            // no modal in the recipe
        plan.commit     = (uint64_t)commitUs(rng);
        plan.until      = aDown + (uint64_t)gap + hold + 1800000;
        // (the guard reads the landing here; the machine has long settled)
        plan.commitOnA  = true;
        plan.commitOnB  = true;

        Sim sim;
        sim.build = build;
        sim.presses = &ps;
        const RunResult r = runMachine(sim, plan);

        int a = 0, b = 0;
        for (const auto &d : sim.delivered) { if (d.first == KA) ++a; else ++b; }
        ++stats.cycles;
        if (r.depth < 1) ++stats.tooHigh;
        else if (r.depth > 1) ++stats.stillInside;
        else if (!a && !b) ++stats.bothLost;
    }
    return stats;
}

static void report(const char *name, const RecipeStats &s) {
    std::printf("      %-30s cycles %d  too-high %d  still-inside %d  both-lost %d  visible-failures %d (%.1f%%)\n",
                name, s.cycles, s.tooHigh, s.stillInside, s.bothLost, s.lost(),
                100.0 * s.lost() / (s.cycles ? s.cycles : 1));
}

// How much of the timeline each build leaves uncovered, independent of where the
// host happens to put its presses: sweep an 80ms A across a whole cycle and count
// the phases at which it never reaches the loop.
static double uncoveredFraction(Build build, int steps) {
    int lost = 0;
    for (int i = 0; i < steps; ++i) {
        const uint64_t aDown = 100 + (uint64_t)i * (2600000 / steps);
        std::vector<Press> ps = { { aDown, aDown + 80000, KA } };
        Plan plan;
        plan.prologue = 200000; plan.tail = VB; plan.longTailAt = 2010000;
        plan.longTail = 150000; plan.outerEarly = 75000; plan.outerSusp = 100;
        plan.commit = 50000; plan.until = 9000000;
        plan.commitOnA = true; plan.commitOnB = true; plan.modal = false;
        Sim sim; sim.build = build; sim.presses = &ps;
        runMachine(sim, plan);
        bool seen = false;
        for (const auto &d : sim.delivered) if (d.first == KA) seen = true;
        const bool accountedForByRule = isCatcher(build) && sim.catcher.discarded > 0;
        if (!seen && !accountedForByRule) ++lost;
    }
    return 100.0 * lost / steps;
}

static void test_operator_recipe() {
    const int cycles = 20000;
    const RecipeStats v38  = runRecipe(BuildV38,  cycles, 20260918u);
    const RecipeStats v43  = runRecipe(BuildV43,  cycles, 20260918u);
    const RecipeStats v49  = runRecipe(BuildV49,  cycles, 20260918u);
    const RecipeStats v57k = runRecipe(BuildV57k, cycles, 20260918u);
    report("V38  (no latches)", v38);
    report("V43  (Back latch only)", v43);
    report("V49/V56c (Back + idle latch)", v49);
    report("V57k (catcher)", v57k);
    std::printf("      uncovered fraction of a cycle, 80ms A swept across every phase:\n");
    std::printf("        V38 %.1f%%   V43 %.1f%%   V49/V56c %.1f%%   V57k %.1f%%\n",
                uncoveredFraction(BuildV38, 20000), uncoveredFraction(BuildV43, 20000),
                uncoveredFraction(BuildV49, 20000), uncoveredFraction(BuildV57k, 20000));

    // The operator measured V38 at 31 of 100, split 17 one-directory-too-high /
    // 14 still-inside. The model is driven by the measured intervals and is not
    // tuned to that number, so what is asserted is the order of magnitude and
    // the SPLIT, not a digit.
    // The prologue range above is MEASURED ON V56c. V38 predates the V52/V53b/
    // V54 rendering work that lengthened it, and no V38-era span timing exists
    // in the packet, so the honest statement is a bracket, not a digit: the
    // operator's measured 31 of 100 has to fall between what the model gives
    // for a short V38-era page rebuild and what it gives for a V56c-era one.
    const RecipeStats v38short = runRecipe(BuildV38, cycles, 20260918u, 20000, 90000);
    report("V38, short (V38-era) rebuild", v38short);
    const double lo = 100.0 * v38short.lost() / v38short.cycles;
    const double hi = 100.0 * v38.lost() / v38.cycles;
    std::printf("      V38 modelled loss brackets the measured 31%%: %.1f%% .. %.1f%%\n", lo, hi);
    check(lo <= 31.0 && hi >= 31.0,
          "recipe: the model brackets V38's measured 31 of 100 across plausible rebuild times");
    check(v38.tooHigh > 0 && v38.stillInside > 0,
          "recipe: V38 fails BOTH ways, as the operator's 17/14 split records");
    check(v43.stillInside < v38.stillInside, "recipe: V43's Back latch cuts the still-inside failures");
    check(v49.lost() < v38.lost(),           "recipe: V49's idle latch cuts the rest of V38's loss");
    check(v49.lost() > 0,                    "recipe: V49/V56c still loses cycles - the defect this packet fixes");
    check(v57k.lost() == 0,                  "recipe: V57k loses no cycle in 20000");
    check(v57k.bothLost == 0,                "recipe: and never silently swallows both keys");
    check(uncoveredFraction(BuildV57k, 20000) == 0.0,
          "sweep: V57k leaves no phase of a cycle uncovered for an 80ms A");
    check(uncoveredFraction(BuildV49, 20000) > 0.0,
          "sweep: V49/V56c does leave phases uncovered (failing-first control)");
}

// One iteration longer than the A-to-B interval banks BOTH keys. The operator's
// traces contain iterations of 152ms, 213ms and 227ms against a ~220ms interval,
// so this is not hypothetical. Landing must still be where the cycle started.
static int landingWithBothInOneBank(Build build) {
    const uint64_t aDown = 2030000;             // firmly inside the long iteration
    const uint64_t gap = 230000;
    std::vector<Press> ps = { { aDown, aDown + 80000, KA },
                              { aDown + gap, aDown + gap + 80000, KB } };
    Plan plan;
    plan.prologue = 200000; plan.tail = VB; plan.longTailAt = 2010000;
    plan.longTail = 600000;                     // one iteration spanning both
    plan.outerEarly = 40000; plan.outerSusp = 100; plan.commit = 50000;
    plan.until = 9000000; plan.commitOnA = true; plan.commitOnB = true; plan.modal = false;
    Sim sim; sim.build = build; sim.presses = &ps;
    return runMachine(sim, plan).depth;
}

static void test_both_keys_one_bank() {
    check(landingWithBothInOneBank(BuildV57k) == 1,
          "one bank: A and B caught in a single iteration still land back where they started");
    check(landingWithBothInOneBank(BuildBrokenBothAtOnce) != 1,
          "control: handing both over in one take DOES lose the B (still inside)");
    check(landingWithBothInOneBank(BuildV49) != 1,
          "control: V49/V56c loses that B too - the second failure mode in the operator's V38 split");
}

// ============================================================== Part 5 =======
// Random timelines. One A and at most one B per trial, so which press a delivery
// belongs to is never ambiguous; the merge case has its own explicit test above.
// The expected outcome is derived from the SCHEDULE - the phase at the first
// instant the pad is actually looked at while the browse loop owns it - not from
// the catcher's own state, so the oracle is independent of the code under test.

struct Verdict { int lost = 0, doubled = 0, wrongContext = 0, modalLeak = 0, overDiscard = 0; };

enum Expect { ExpDeliver, ExpDiscard, ExpModal, ExpInvisible };

static Expect expectedFor(const Sim &sim, const Press &p, int &epochAtBank) {
    // A press made while a loop that scans the pad itself owns it belongs to
    // that loop, whatever the browse machine does afterwards.
    if (sim.modalSpan)
        for (const Seg &sg : sim.segs)
            if (sg.phase == PhOuterSusp && p.down >= sg.t0 && p.down < sg.t1) return ExpModal;

    // Otherwise: the first instant the pad is actually looked at, at or after
    // the down edge and before the release. Instants where nothing is armed do
    // not count; a take always counts.
    for (const Sample &s : sim.samples) {
        if (s.t < p.down || s.t >= p.up) continue;
        epochAtBank = s.epoch;
        // A modal that opens before this press has been delivered also sees it -
        // but only if the press is STILL DOWN when the modal starts AND the
        // browse loop's last take did not already consume its libnds edge. A
        // press that was down at that take, or released before the modal, is
        // invisible to it and is still ours.
        if (sim.modalSpan) {
            uint64_t nextTake = UINT64_MAX, lastTake = 0;
            for (const Sample &t : sim.samples) {
                if (!t.isTake) continue;
                if (t.t <= s.t) lastTake = t.t;
                if (t.t >= s.t) { nextTake = t.t; break; }
            }
            for (const Seg &sg : sim.segs) {
                if (sg.phase != PhOuterSusp) continue;
                if (sg.t0 < s.t || sg.t0 >= nextTake) continue;
                const bool downAtModal = (sim.liveAt(sg.t0) & p.key) != 0;
                const bool downAtLastTake = (sim.liveAt(lastTake) & p.key) != 0;
                if (downAtModal && !downAtLastTake) return ExpModal;
            }
        }
        if (!s.isTake && (s.phase == PhPrologue || s.phase == PhCommit))
            return p.key == KA ? ExpDiscard : ExpDeliver;      // R2
        return ExpDeliver;                                     // R1
    }
    return ExpInvisible;
}

static int g_debug = 0;
static void classifySubject(const Sim &sim, const Press &p, int driverDeliveriesOfA, Verdict &v) {
    int epochAtBank = -1;
    const Expect want = expectedFor(sim, p, epochAtBank);
    int got = 0, gotEpoch = -1;
    for (const auto &d : sim.delivered)
        if (d.first == p.key) { ++got; gotEpoch = d.second; }
    if (p.key == KA) got -= driverDeliveriesOfA;       // the driver's own delivery
    if (got < 0) got = 0;
    // The driver is an A pressed on a settled page, so if the build discards
    // A's it can consume one discard that is not the subject's. The driver is
    // never discarded by a correct build, so this only matters for the controls.
    const int discards = (p.key == KA && isCatcher(sim.build)) ? (int)sim.catcher.discarded : 0;
    if (got > 1) {
        ++v.doubled;
        if (g_debug > 0) {
            --g_debug;
            std::printf("   [dbg DOUBLE] key=%u down=%llu up=%llu got=%d driverA=%d deliveries=%zu\n",
                p.key, (unsigned long long)p.down, (unsigned long long)p.up, got,
                driverDeliveriesOfA, sim.delivered.size());
            for (const auto &d : sim.delivered)
                std::printf("        delivered key=%u epoch=%d\n", d.first, d.second);
        }
        return;
    }
    switch (want) {
        case ExpDeliver:
            if (got == 0) {
                if (p.key == KA && discards > 0) break;   // R1's own escape hatch
                ++v.lost;
                if (g_debug > 0) {
                    --g_debug;
                    std::printf("   [dbg LOST] key=%u down=%llu up=%llu bankEpoch=%d deliveries=%zu driverA=%d discards=%d\n",
                        p.key, (unsigned long long)p.down, (unsigned long long)p.up,
                        epochAtBank, sim.delivered.size(), driverDeliveriesOfA, discards);
                    for (const Seg &sg : sim.segs)
                        if (sg.t1 >= p.down && sg.t0 <= p.up + 400000)
                            std::printf("        seg phase=%d epoch=%d [%llu..%llu]\n", sg.phase, sg.epoch,
                                (unsigned long long)sg.t0, (unsigned long long)sg.t1);
                    for (const auto &d : sim.delivered)
                        std::printf("        delivered key=%u epoch=%d\n", d.first, d.second);
                }
            } else if (p.key == KA && gotEpoch != epochAtBank) {
                ++v.wrongContext;
            }
            break;
        case ExpDiscard:
            if (got) ++v.wrongContext;
            else if (discards == 0) ++v.lost;
            break;
        case ExpModal:
            if (got) {
                ++v.modalLeak;
                if (g_debug > 0) {
                    --g_debug;
                    std::printf("   [dbg MODALLEAK] key=%u down=%llu up=%llu got=%d\n",
                        p.key, (unsigned long long)p.down, (unsigned long long)p.up, got);
                    for (const Seg &sg : sim.segs)
                        if (sg.phase == PhOuterSusp || (sg.t1 >= p.down && sg.t0 <= p.up))
                            std::printf("        seg phase=%d [%llu..%llu]\n", sg.phase,
                                (unsigned long long)sg.t0, (unsigned long long)sg.t1);
                }
            }
            break;
        case ExpInvisible:
            // Nothing looked at the pad while this press was down, so the loop
            // could not have seen it. Delivering it anyway would be a fault.
            if (got) ++v.doubled;
            break;
    }
}

// Every trial has a DRIVER press, placed in a quiet idle tail so that it is
// always delivered, and a SUBJECT press placed at a uniformly random offset
// after it. The driver is what puts the machine into the outer pass, the commit
// and the re-entry prologue; the offset sweep is what walks the subject across
// every one of those spans at every phase. Only the subject is judged.
static void randomTimelines(Build build, int trials, bool quiet, Verdict &v,
                            long long &deliveries, uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> holdUs(30000, 120000);
    std::uniform_int_distribution<int> prologueUs(14000, 320000);   // measured
    std::uniform_int_distribution<int> tailPick(0, 9);
    std::uniform_int_distribution<int> longTailUs(80000, 230000);   // measured
    std::uniform_int_distribution<int> outerEarlyUs(0, 150000);
    std::uniform_int_distribution<int> modalUs(400000, 3000000);
    std::uniform_int_distribution<int> commitUs(33000, 120000);     // measured
    std::uniform_int_distribution<int> modalRoll(0, 3);
    std::uniform_int_distribution<int> keyRoll(0, 1);
    std::uniform_int_distribution<int> driverRoll(0, 9);

    for (int trial = 0; trial < trials; ++trial) {
        Plan plan;
        plan.prologue   = (uint64_t)prologueUs(rng);
        plan.tail       = VB * (tailPick(rng) > 7 ? 3 : 1);
        plan.longTail   = (uint64_t)longTailUs(rng);
        plan.outerEarly = (uint64_t)outerEarlyUs(rng);
        plan.modal      = modalRoll(rng) == 0;
        plan.outerSusp  = plan.modal ? (uint64_t)modalUs(rng) : 100;
        plan.commit     = (uint64_t)commitUs(rng);
        plan.commitOnA  = !quiet;
        plan.commitOnB  = !quiet;
        plan.longTailAt = 400000;
        plan.until      = 14000000;   // far past every press, so the model never
                                      // truncates a delivery the code would make

        const bool withDriver = driverRoll(rng) > 1;      // 80% of trials
        const uint64_t driverDown = 1200000;              // settled idle tail
        // The widest span the driver can open: outer early + modal + commit +
        // prologue, plus a couple of iterations either side.
        const uint64_t reach = plan.outerEarly + plan.outerSusp + plan.commit
                             + plan.prologue + 4 * VB;
        const uint64_t subjectDown = withDriver
            ? driverDown + 1 + std::uniform_int_distribution<uint64_t>(0, reach)(rng)
            : 1 + std::uniform_int_distribution<uint64_t>(0, 900000)(rng);

        std::vector<Press> ps;
        if (withDriver) ps.push_back({driverDown, driverDown + 80000, KA});
        const unsigned key = keyRoll(rng) ? KA : KB;
        const uint64_t hold = (uint64_t)holdUs(rng);
        // Two overlapping presses of the SAME key are one physical hold, not two
        // presses; the subject starts after the driver is released in that case.
        const uint64_t safeDown = (withDriver && key == KA && subjectDown <= driverDown + 80000 + 2 * VB)
                                ? driverDown + 80000 + 2 * VB : subjectDown;
        ps.push_back({safeDown, safeDown + hold, key});
        const size_t subject = ps.size() - 1;
        std::sort(ps.begin(), ps.end(), [](const Press &a, const Press &b) { return a.down < b.down; });

        Sim sim;
        sim.build = build;
        sim.presses = &ps;
        runMachine(sim, plan);
        deliveries += (long long)sim.delivered.size();

        // The driver is an A placed where it is always delivered, so its own
        // delivery is subtracted before the subject is judged. A build that
        // loses the DRIVER is reported separately rather than silently changing
        // what the subject's counts mean.
        int driverDeliveries = 0;
        if (withDriver) {
            for (const auto &d : sim.delivered)
                if (d.first == KA && d.second == 0) { driverDeliveries = 1; break; }
        }
        classifySubject(sim, ps[subject], withDriver ? driverDeliveries : 0, v);
    }
}

static void test_random_timelines() {
    const int trials = 100000;
    long long deliveries = 0;
    Verdict busy, calm;
    randomTimelines(BuildV57k, trials, false, busy, deliveries, 0xC0FFEEu);
    randomTimelines(BuildV57k, trials, true,  calm, deliveries, 0x5EEDu);
    std::printf("      %d busy + %d quiet timelines, %lld deliveries\n", trials, trials, deliveries);
    std::printf("      busy:  lost %d doubled %d wrong-context %d modal-leak %d\n",
                busy.lost, busy.doubled, busy.wrongContext, busy.modalLeak);
    std::printf("      quiet: lost %d doubled %d wrong-context %d modal-leak %d\n",
                calm.lost, calm.doubled, calm.wrongContext, calm.modalLeak);
    check(busy.lost == 0,         "100k busy timelines: no press is ever lost");
    check(busy.doubled == 0,      "100k busy timelines: no press is ever delivered twice");
    check(busy.wrongContext == 0, "100k busy timelines: no A ever acts on a page it was not pressed on");
    check(busy.modalLeak == 0,    "100k busy timelines: no press made inside a modal leaks out");
    check(calm.lost == 0,         "100k quiet timelines: every press is delivered");
    check(calm.doubled == 0,      "100k quiet timelines: none delivered twice");
    check(calm.wrongContext == 0, "100k quiet timelines: none discarded when no page ever changes");

    Verdict old; long long oldDeliveries = 0;
    randomTimelines(BuildV49, trials, true, old, oldDeliveries, 0x5EEDu);
    std::printf("      control V49/V56c on the SAME quiet timelines: lost %d\n", old.lost);
    check(old.lost > 0, "control: V49/V56c loses presses on timelines V57k does not");
}

// ============================================================== Part 6 =======
// Negative controls. Each broken build is the catcher with exactly one property
// removed, and each MUST fail the check that property exists for.

static void test_negative_controls() {
    const int trials = 40000;
    long long dummy = 0;

    Verdict noSuspend;
    randomTimelines(BuildBrokenNoSuspend, trials, false, noSuspend, dummy, 0xC0FFEEu);
    check(noSuspend.modalLeak > 0,
          "control: a catcher that never stands down DOES leak presses out of a modal");

    Verdict staleA;
    randomTimelines(BuildBrokenStaleA, trials, false, staleA, dummy, 0xC0FFEEu);
    check(staleA.wrongContext > 0,
          "control: a catcher that lets an A cross a view change DOES act on the wrong page");

    Verdict blind;
    randomTimelines(BuildBrokenSuspendBlind, trials, false, blind, dummy, 0xC0FFEEu);
    check(blind.lost > 0,
          "control: standing down WITHOUT sampling DOES lose the last vblank before the suspend");

    Verdict noSwallow;
    randomTimelines(BuildBrokenNoSwallow, trials, false, noSwallow, dummy, 0xC0FFEEu);
    check(noSwallow.wrongContext > 0,
          "control: not striking out a discarded press DOES let libnds act on the new page");

    const RecipeStats drops = runRecipe(BuildBrokenDropQueue, 20000, 20260918u);
    report("BROKEN view-change drops queue", drops);
    check(drops.lost() > 0,
          "control: a view change that throws the queue away DOES lose cycles");

    // (The blind-suspend defect only bites when a modal actually runs, which the
    // operator's recipe never does; the random-timeline control above is where
    // it shows up, and it does.)
}

// `nav_key_catcher_test debug` re-runs one slice with the first few contract
// violations dumped, which is how the two real defects in this packet's first
// draft were found. The normal run takes no arguments.
int main(int argc, char **argv) {
    (void)argv;
    if (argc > 1) {
        g_debug = 6;
        Verdict v; long long d = 0;
        randomTimelines(BuildV57k, 20000, true, v, d, 0x5EEDu);
        std::printf("debug quiet: lost %d doubled %d wc %d modal %d\n", v.lost, v.doubled, v.wrongContext, v.modalLeak);
        std::printf("bothInOneBank: v57k=%d broken=%d v49=%d\n",
            landingWithBothInOneBank(BuildV57k), landingWithBothInOneBank(BuildBrokenBothAtOnce),
            landingWithBothInOneBank(BuildV49));
        return 0;
    }
    std::printf("-- Part 3a: NavKeyCatcher covers every V43 NavEdgeLatch case --\n");
    test_catcher_covers_v43_cases();
    std::printf("\n-- Part 3b: NavKeyCatcher covers every V49 NavKeyLatch case --\n");
    test_catcher_covers_v49_cases();
    std::printf("\n-- Part 3c: the rule this packet chose --\n");
    test_catcher_rule();
    test_quick_presses();

    std::printf("\n-- Part 4: the operator's A-then-B recipe, four builds --\n");
    test_operator_recipe();

    std::printf("\n-- Part 4b: both keys banked in one iteration --\n");
    test_both_keys_one_bank();

    std::printf("\n-- Part 5: 100k random timelines across every span --\n");
    test_random_timelines();

    std::printf("\n-- Part 6: negative controls (each MUST show the failure) --\n");
    test_negative_controls();

    if (failures) { std::printf("\n%d check(s) FAILED\n", failures); return 1; }
    std::printf("\nAll checks passed\n");
    return 0;
}

// lane/lost-press (2026-09-23): a press inside one long iteration of the
// Details / open-case loop (gameOverview.cpp) is delivered, never lost.
//
// What was found. On the Persona 5 theme an A on the Details screen sometimes
// did nothing (frames 1700, 1760, 1820 of the system-text lane's captures;
// 1780, 1860, 1880 opened the case). The frame-exact rig showed the same on
// every theme: the Details loop reads the pad ONCE per iteration with
// scanKeys()/keysDown(), a plain iteration is two or three frames, and once a
// second the theme music's card refill (snd().updateStream() inside
// bgOperations) makes an iteration of seven or eight frames, during which the
// VBlank ISR also slips one frame. keysDown() reports a press only if the key
// is still down at the next scan, so a press that began and ended inside that
// span was seen by nobody. The key catcher does not cover the modal: it is
// handed over at the modal's entry (navKeyCatcherResync). Persona was only the
// phase: on the integration head the 1700 press works and the 1780 one is
// lost, because the once-a-second refill moved by one frame.
//
// Measured on the rig (baseline ROM, Persona Details, frames 1690-1749, one
// press per frame): 4-frame taps 4/60 lost, 2-frame taps 13/60, 1-frame taps
// 36/60. All four lost 4-frame taps sat inside the refill's iteration.
//
// The fix. The modal's edge keys (A, B, X, Y, LEFT, RIGHT) are sampled at
// VBlank while the modal is up - navModalButtonsBegin/Take/End in navInput.h,
// a NavKeyLatch of their own, exactly the carry's mechanism - and the loop's
// read takes edges from that latch instead of from keysDown():
//
//     const unsigned edges = navModalButtonsTake();
//     const unsigned down = ((keysDown() & ~modalEdgeKeys) | edges) & ~decided;
//
// A nested loop that scans the pad itself (the launch, the manual reader, the
// cover inspection, per-game settings) is followed by a fresh Begin, so what
// it consumed is not delivered a second time.
//
// This file proves the rule on the rig's own measured timeline: the frame of
// every read of the Details loop and every frame the VBlank ISR missed, taken
// from an instrumented run (frames 1300-1889 of a Persona Details idle run,
// 240 reads: gaps of 2 frames x178, 3 x51, 4 x1, 7 x6, 8 x3).
//
// THE RULE
//   M1  A press of two frames or more, at any frame of the timeline, is
//       delivered exactly once, at the first read at or after the press.
//       On this timeline that is within 7 frames of the press; within 2 on a
//       plain iteration.
//   M2  A one-frame tap is delivered unless its only frame is one the VBlank
//       ISR missed (once a second, inside the refill): the documented
//       residual, and the only one.
//   M3  A key already down when the modal begins (the Y that opened Details is
//       still held) is not a press.
//   M4  A press a nested loop consumed is not delivered again on return; a
//       press after the return is delivered once.
//   M5  Nothing is delivered twice.
// NEGATIVE CONTROLS
//   N1  The old read (keysDown() only) on the same timeline LOSES presses, and
//       every lost 4-frame tap lies inside an iteration of five frames or more
//       - the bug, restored, so this file is shown to see it.
//   N2  A latch sampled only at the read (no VBlank sampling) loses exactly the
//       same presses as N1: the VBlank sampling is the property.
//   N3  Re-arming without a disarm after a nested loop delivers its press a
//       second time: the fresh Begin (disarm + arm) is the property.
#include "navInput.h"
#include <cstdio>
#include <vector>
#include <set>
#include <algorithm>

static int failures = 0;
static void check(bool condition, const char *what) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) ++failures;
}

static const unsigned KA = 1u;  // KEY_A
static const unsigned KY = 2048u;  // KEY_Y
static const unsigned MASK = 1u | 2u | 1024u | 2048u | 32u | 16u;  // A B X Y LEFT RIGHT, as gameOverview.cpp

// The measured timeline (frame 0 = rig frame 1300 of the idle Details run).
static const int kReads[] = {
    9, 13, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46, 49, 52, 54, 56, 64, 67, 69,
    71, 73, 75, 77, 80, 83, 86, 88, 90, 92, 94, 96, 99, 102, 105, 107, 109, 111, 114, 117,
    124, 127, 130, 133, 135, 137, 139, 141, 143, 146, 149, 151, 153, 155, 157, 159, 161, 164, 167, 169,
    171, 173, 175, 177, 185, 188, 190, 192, 194, 196, 198, 200, 202, 204, 206, 208, 210, 212, 214, 216,
    218, 220, 222, 224, 226, 228, 230, 232, 234, 236, 243, 245, 247, 249, 251, 253, 255, 257, 259, 261,
    263, 265, 267, 269, 271, 273, 275, 277, 279, 281, 283, 285, 287, 289, 291, 293, 295, 298, 305, 307,
    310, 312, 314, 316, 318, 320, 322, 325, 328, 330, 332, 334, 336, 338, 341, 344, 346, 348, 350, 352,
    354, 356, 364, 367, 369, 371, 373, 375, 377, 380, 383, 386, 388, 390, 392, 394, 396, 399, 402, 405,
    407, 409, 411, 413, 415, 418, 425, 428, 430, 432, 434, 436, 438, 440, 443, 446, 448, 450, 452, 454,
    456, 459, 462, 465, 467, 469, 471, 474, 476, 483, 485, 487, 489, 491, 493, 495, 497, 499, 501, 503,
    505, 507, 509, 511, 513, 515, 517, 519, 521, 523, 525, 527, 529, 531, 533, 535, 537, 544, 546, 548,
    550, 552, 554, 556, 558, 560, 562, 564, 566, 568, 570, 572, 574, 576, 578, 580, 582, 584, 586, 588
};
// Frames in which the VBlank ISR never ran (its sample of that frame's pad is
// missing; the ISR ran late, in the next frame, and sampled that one instead).
static const int kBlind[] = { 2, 58, 119, 179, 238, 300, 358, 420, 478, 539 };
static const int kFrames = 590;

static const std::vector<int> READS(kReads, kReads + sizeof(kReads) / sizeof(kReads[0]));
static const std::set<int> BLIND(kBlind, kBlind + sizeof(kBlind) / sizeof(kBlind[0]));

// A frame f: the loop's read, if f is a read frame, comes first (the loop wakes
// from swiWaitForVBlank at the very start of the frame); the VBlank sample
// comes at line 192 of the same frame. Both see the pad as the rig set it for
// frame f.
struct Press { int at, hold; unsigned key; };
static unsigned level(const Press &p, int f) { return (f >= p.at && f < p.at + p.hold) ? p.key : 0u; }

// How the loop reads edges. Fixed: from the VBlank latch, exactly as
// gameOverview.cpp does. Bug: keysDown() alone (the old line). NoVBlank: the
// latch, but sampled only at the read (control N2).
enum class Read { Fixed, Bug, NoVBlank };

struct Delivery { std::vector<int> frames; };

static Delivery run(const Press &p, Read how, int firstRead = 0) {
    NavKeyLatch latch;
    Delivery d;
    unsigned prevScan = level(p, READS[firstRead]);
    latch.arm(MASK, prevScan);                     // Begin: keys down at entry are held
    for (size_t i = firstRead; i < READS.size(); ++i) {
        const int r = READS[i];
        // VBlank samples since the previous read (frames between the reads,
        // and the previous read's own frame after its read).
        if (i > firstRead && how != Read::NoVBlank)
            for (int f = READS[i - 1]; f < r; ++f)
                if (!BLIND.count(f)) latch.sample(level(p, f));
        const unsigned scan = level(p, r);
        const unsigned keysDown = scan & ~prevScan;
        prevScan = scan;
        unsigned down;
        if (how == Read::Bug) down = keysDown;
        else down = (keysDown & ~MASK) | latch.take(scan);
        if (down & p.key) d.frames.push_back(r);
    }
    return d;
}

static int firstReadAtOrAfter(int f) {
    for (int r : READS) if (r >= f) return r;
    return -1;
}
static int iterationLengthAt(int f) {
    for (size_t i = 1; i < READS.size(); ++i)
        if (READS[i - 1] <= f && f < READS[i]) return READS[i] - READS[i - 1];
    return 0;
}

static void test_rule_M1_M2_M5() {
    const int holds[] = {1, 2, 3, 4, 6};
    for (int hold : holds) {
        int lost = 0, twice = 0, late = 0, maxDelay = 0, wrongFrame = 0, residual = 0;
        // Presses after the modal's first read: a key down at the modal's entry
        // is held, not pressed (M3), and the timeline's first read is its entry.
        for (int at = READS.front() + 1; at + hold <= kFrames && at < READS.back(); ++at) {
            const Press p{at, hold, KA};
            const Delivery d = run(p, Read::Fixed);
            if (d.frames.size() > 1) ++twice;
            if (d.frames.empty()) {
                ++lost;
                // M2: only a one-frame tap on a blind frame that is not a read frame.
                const bool allowed = hold == 1 && BLIND.count(at) && firstReadAtOrAfter(at) != at;
                if (!allowed) ++late; else ++residual;
                continue;
            }
            const int expect = firstReadAtOrAfter(at);
            if (d.frames[0] != expect) ++wrongFrame;
            maxDelay = std::max(maxDelay, d.frames[0] - at);
        }
        char what[160];
        if (hold >= 2) {
            std::snprintf(what, sizeof what, "M1: every %d-frame press is delivered (lost %d)", hold, lost);
            check(lost == 0, what);
        } else {
            std::snprintf(what, sizeof what, "M2: a 1-frame tap is lost only on an ISR-blind frame (%d lost, all on blind frames: %s)", lost, late == 0 ? "yes" : "NO");
            check(late == 0 && residual == lost, what);
            std::snprintf(what, sizeof what, "M2: the residual is one frame per second (%d of %d frames)", residual, kFrames);
            check(residual >= 8 && residual <= 10, what);
        }
        std::snprintf(what, sizeof what, "M1: a %d-frame press is delivered at the first read at or after it (%d wrong)", hold, wrongFrame);
        check(wrongFrame == 0, what);
        std::snprintf(what, sizeof what, "M1: a %d-frame press is delivered within 7 frames (max %d)", hold, maxDelay);
        check(maxDelay <= 7, what);
        std::snprintf(what, sizeof what, "M5: no %d-frame press is delivered twice (%d)", hold, twice);
        check(twice == 0, what);
    }
    // The plain iteration: outside the refill a press waits at most two frames.
    int maxPlain = 0;
    for (int at = READS.front() + 1; at + 4 <= kFrames && at < READS.back(); ++at) {
        if (iterationLengthAt(at) > 3) continue;
        const Delivery d = run(Press{at, 4, KA}, Read::Fixed);
        if (!d.frames.empty()) maxPlain = std::max(maxPlain, d.frames[0] - at);
    }
    char what[120];
    std::snprintf(what, sizeof what, "M1: on a plain iteration a press waits at most 2 frames (max %d)", maxPlain);
    check(maxPlain <= 2, what);
}

static void test_rule_M3_held_at_entry() {
    // The Y that opened Details (a 4-frame press in the browse loop) is still
    // down when the modal begins: it must not open per-game settings.
    const int entry = READS[0];
    const Press y{entry - 2, 4, KY};   // down from two frames before the first read
    const Delivery d = run(y, Read::Fixed);
    check(d.frames.empty(), "M3: a key held when the modal begins is not a press");
    // Let go and pressed again later: one delivery.
    const Press again{entry + 5, 3, KY};
    const Delivery d2 = run(again, Read::Fixed);
    check(d2.frames.size() == 1 && d2.frames[0] == firstReadAtOrAfter(entry + 5), "M3: the same key pressed again after release is delivered once");
}

// A nested loop owns the pad from read i (inclusive of its consumption) until
// it returns before read j; the modal then Begins afresh (disarm + arm), as
// gameOverview.cpp does after gameLaunchRun / gameManualInspect /
// gameCoverInspect / perGameSettings. `rearmOnly` is control N3.
static Delivery runNested(const Press &p, size_t i, size_t j, bool rearmOnly) {
    NavKeyLatch latch;
    Delivery d;
    unsigned prevScan = level(p, READS[0]);
    latch.arm(MASK, prevScan);
    for (size_t k = 0; k < READS.size(); ++k) {
        const int r = READS[k];
        if (k > 0) for (int f = READS[k - 1]; f < r; ++f) if (!BLIND.count(f)) latch.sample(level(p, f));
        if (k > i && k < j) continue;                 // the nested loop is reading the pad
        if (k == j) {                                 // back from the nested loop
            if (!rearmOnly) latch.disarm();
            latch.arm(MASK, level(p, r));
            prevScan = level(p, r);
        }
        const unsigned scan = level(p, r);
        const unsigned keysDown = scan & ~prevScan;
        prevScan = scan;
        const unsigned down = (keysDown & ~MASK) | latch.take(scan);
        if (down & p.key) d.frames.push_back(r);
    }
    return d;
}

static void test_rule_M4_nested() {
    const size_t i = 20, j = 30;   // nested from read 20 to read 30
    // A press wholly inside the nested loop's span belongs to it.
    const Press inside{READS[i] + 3, 3, KA};
    check(runNested(inside, i, j, false).frames.empty(), "M4: a press a nested loop consumed is not delivered on return");
    // A press after the return, before the next read, is delivered once.
    const Press after{READS[j] + 1, 3, KA};
    const Delivery d = runNested(after, i, j, false);
    check(d.frames.size() == 1 && d.frames[0] == READS[j + 1], "M4: a press after the nested loop returns is delivered once");
    // Still held on return: not a press.
    const Press held{READS[j] - 2, 5, KA};
    check(runNested(held, i, j, false).frames.empty(), "M4: a key still held when the nested loop returns is not a press");
    // N3: re-arming without the disarm would deliver the consumed press again.
    check(!runNested(inside, i, j, true).frames.empty(), "N3: without the disarm a consumed press IS delivered again (control)");
}

static void test_controls_N1_N2() {
    // N1: the old read on the same timeline loses presses, all inside long iterations.
    int lost4 = 0, lost4Long = 0, lost2 = 0, lost1 = 0;
    std::set<int> lostBug4, lostNoVb4;
    for (int at = READS.front() + 1; at + 4 <= kFrames && at < READS.back(); ++at) {
        if (run(Press{at, 4, KA}, Read::Bug).frames.empty()) { ++lost4; lostBug4.insert(at); if (iterationLengthAt(at) >= 5) ++lost4Long; }
        if (run(Press{at, 4, KA}, Read::NoVBlank).frames.empty()) lostNoVb4.insert(at);
        if (run(Press{at, 2, KA}, Read::Bug).frames.empty()) ++lost2;
        if (run(Press{at, 1, KA}, Read::Bug).frames.empty()) ++lost1;
    }
    char what[200];
    std::snprintf(what, sizeof what, "N1: the old read loses 4-frame presses on this timeline (%d of %d, all inside iterations of 5+ frames: %s)", lost4, kFrames, lost4 == lost4Long ? "yes" : "NO");
    check(lost4 > 0 && lost4 == lost4Long, what);
    std::snprintf(what, sizeof what, "N1: the old read loses more of the shorter taps (2-frame %d, 1-frame %d)", lost2, lost1);
    check(lost2 > lost4 && lost1 > lost2, what);
    // Roughly what the rig measured on a 60-frame window: 4-frame 4/60, 2-frame 13/60, 1-frame 36/60.
    std::snprintf(what, sizeof what, "N1: the old read's loss rates match the rig's sweep to within a factor of two (4f %.1f%%, 2f %.1f%%, 1f %.1f%%)",
                  100.0 * lost4 / kFrames, 100.0 * lost2 / kFrames, 100.0 * lost1 / kFrames);
    check(100.0 * lost4 / kFrames >= 3.3 && 100.0 * lost4 / kFrames <= 13.4
          && 100.0 * lost2 / kFrames >= 10.8 && 100.0 * lost2 / kFrames <= 43.4
          && 100.0 * lost1 / kFrames >= 30.0, what);
    check(lostBug4 == lostNoVb4, "N2: a latch sampled only at the read loses exactly the old read's presses (the VBlank sampling is the property)");
}

int main() {
    test_rule_M1_M2_M5();
    test_rule_M3_held_at_entry();
    test_rule_M4_nested();
    test_controls_N1_N2();
    if (failures) { std::printf("FAILED: %d\n", failures); return 1; }
    std::printf("ALL PASS\n");
    return 0;
}

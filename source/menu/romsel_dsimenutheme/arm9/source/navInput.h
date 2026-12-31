#pragma once
#include <stdint.h>
#include <initializer_list>
#include "navConsoleEvents.h"

// Sample physical d-pad edges at VBlank, independently of the browse loop.
// Only real presses queue. Hold-repeat never accumulates behind slow I/O.
class NavDpad {
public:
    static constexpr unsigned Right = 1u << 4, Left = 1u << 5,
        Up = 1u << 6, Down = 1u << 7, Next = 1u << 8, Prev = 1u << 9;
    static constexpr unsigned Mask = Right | Left | Up | Down | Next | Prev;
    // `heldIsStale`: an arrow held now belongs to whoever had the pad before
    // (a sheet that is closing) - it is not a press and does not repeat here
    // until it has been let go.
    void reset(unsigned held, uint32_t tick, bool heldIsStale = false) {
        running = false;
        head = tail = 0; previous = held & Mask;
        stale = heldIsStale ? previous : 0;
        repeatAt = tick + 18; overflow = age = 0;
    }
    void sample(unsigned held, uint32_t tick) {
        held &= Mask;
        for (unsigned pair : {Left | Right, Up | Down, Next | Prev})
            if ((held & pair) == pair) held &= ~pair;
        const unsigned down = held & ~previous;
        if (down) {
            for (unsigned bit = 1; bit <= Prev; bit <<= 1) {
                if (!(down & bit)) continue;
                const unsigned next = (head + 1) % Capacity;
                if (next != tail) { queue[head] = bit; queuedAt[head] = tick; head = next; }
                else ++overflow;
            }
            repeatAt = tick + 18;
        }
        if (!(held & (Left | Right))) repeatAt = tick + 18;
        if (down || !(held & (Left | Right))) running = false;
        previous = held;
        stale &= held;
    }
    // A page the input arbiter decided (navArbiterWiring.h): it joins the queue
    // exactly as a sampled shoulder press would, in order with everything else.
    bool push(unsigned bit, uint32_t tick) {
        const unsigned next = (head + 1) % Capacity;
        if (next == tail) { ++overflow; return false; }
        queue[head] = bit; queuedAt[head] = tick; head = next;
        repeatAt = tick + 18;
        return true;
    }
    unsigned pop(uint32_t tick) {
        age = 0; repeat = false;
        if (tail != head) {
            const unsigned result = queue[tail]; age = tick - queuedAt[tail]; tail = (tail + 1) % Capacity;
            if ((int32_t)(repeatAt - (tick + 6)) < 0) repeatAt = tick + 6;
            return result;
        }
        if (due(tick)) {
            repeatAt = tick + 6; repeat = running = true;
            return previous;
        }
        return 0;
    }
    unsigned dropped() const { return overflow; }
    unsigned lastAge() const { return age; }
    // The last pop() handed over a held arrow's repeat rather than a press.
    bool lastRepeat() const { return repeat; }
    // A held arrow's next step has come: with nothing queued pop() hands it over at this tick.
    bool due(uint32_t tick) const { return (previous == Left || previous == Right) && !(stale & previous) && (int32_t)(tick - repeatAt) >= 0; }
    // Left or right is held and has begun to repeat.
    bool runs() const { return running; }
    // A queued D-pad repeat is not a new refusal. Physical keysDown on
    // non-DSi themes and a hook's fresh press have no queued repeat flag.
    static bool freshHorizontal(unsigned pressed, unsigned queued,
                                bool queuedRepeat, unsigned remoteFresh) {
        const unsigned horizontal = Left | Right;
        return (pressed & horizontal) &&
               (!(queued & horizontal) || !queuedRepeat || (remoteFresh & horizontal));
    }
    bool pending() const { return tail != head; }
    unsigned count() const { return (head + Capacity - tail) % Capacity; }
    unsigned newest() const { return queue[(head + Capacity - 1) % Capacity]; }
    uint32_t oldestAt() const { return queuedAt[tail]; }      // only while pending()
    unsigned at(unsigned i) const { return queue[(tail + i) % Capacity]; }           // the i-th that waits, below count()
    uint32_t whenAt(unsigned i) const { return queuedAt[(tail + i) % Capacity]; }
private:
    static constexpr unsigned Capacity = 16;
    volatile unsigned queue[Capacity] = {};
    volatile uint32_t queuedAt[Capacity] = {};
    unsigned age = 0;
    bool repeat = false;
    volatile bool running = false;
    volatile unsigned head = 0, tail = 0, previous = 0, overflow = 0, stale = 0;
    volatile uint32_t repeatAt = 0;
};

// A folder change blocks the main thread long enough to swallow a B that is
// pressed and released before it returns. Only B is latched here - A never
// is, since nothing may be activated on a screen the user has not seen.
struct NavEdgeLatch { bool armed=false, level=false, latched=false;
    void arm(bool down){ armed=true; level=down; latched=false; }
    void sample(bool down){ if(!armed) return; if(down && !level) latched=true; level=down; }
    bool take(bool down){ if(!armed) return false; sample(down); const bool r=latched; armed=false; latched=false; return r; } };

// The same one-shot idea over a SET of keys, for the browse loop's own idle
// tail rather than a directory change.
//
// That tail contains synchronous card writers - the folder-history INI
// (navHistorySave) and the deferred settings flush - and the loop scans the
// keys exactly once per iteration. A complete short press that began and ended
// inside one of those writes was therefore seen by nobody: `keysDown()` had
// already been read before it, and the next `keysDown()` comes after it. The
// D-pad queue does not cover this, because NavDpad::Mask is directions only.
// That is what dropped one A in the operator's 20-cycle A/B replay, after
// which the following B left the parent folder as well - one level too high.
//
// A is latched here and NOT in NavEdgeLatch above, and the difference is the
// screen: this latch is only ever armed across work that leaves the displayed
// row exactly as it was, so a press delivered afterwards still acts on the
// entry the player was looking at. A directory change moves the view under the
// press, so there B remains the only thing that may survive it.
struct NavKeyLatch {
    volatile unsigned armedMask = 0, level = 0, latched = 0;
    // Re-arming keeps an edge that has not been delivered yet: the loop arms
    // once per iteration, and an edge must never be lost to that.
    void arm(unsigned mask, unsigned down) { armedMask = mask; level = down & mask; }
    void disarm() { armedMask = 0; latched = 0; }
    void sample(unsigned down) {
        if (!armedMask) return;
        down &= armedMask;
        latched |= down & ~level;
        level = down;
    }
    unsigned take(unsigned down) {
        if (!armedMask) return 0;
        sample(down);
        const unsigned result = latched;
        latched = 0;
        return result;
    }
};
// V57k: NavEdgeLatch and NavKeyLatch above are no longer wired to the browse
// loop - NavKeyCatcher below replaces both. They are kept unchanged, because
// the V43 and V49 host proofs are written against them and those proofs must
// keep standing exactly as they were written. NavKeyLatch has one instance
// again, used as it is: the buttons of a lift-and-carry (navCarryButtons*).

// ---------------------------------------------------------------------------
// ONE catcher for A and B, armed across the WHOLE browse state machine.
//
// What the two latches above left open. The browse loop scans the pad once per
// iteration. NavKeyLatch covered the iteration's idle tail; NavEdgeLatch covered
// B (only B) across a directory change. Between them sat a span neither covered:
// from the disarm at the top of the outer pass to the next cycle in the inner
// loop there was no scanKeys() and no armed latch, and disarm() additionally
// THREW AWAY an edge that had already been banked. That span contains the whole
// re-entry prologue of a folder change - directory scan, catalogue, page setup,
// row rebuild, transition waits - which the operator's own traces time at 14 to
// 227 ms. An 80 ms A that began and ended inside it was seen by nobody, and the
// B that followed was then applied to the folder the A should have left: one
// directory too high.
//
// Two things this type adds that neither latch had.
//
// 1. It knows whether the page is SETTLED. A is view-bound: it activates the
//    tile under the cursor, so it may only act on a page that was already up
//    when the player pressed it. An A banked while a new page is being built is
//    DISCARDED - counted and traced, no sound, no action - because activating a
//    tile nobody has seen is worse than dropping the press. B is not view-bound:
//    it means "leave the screen I am on", and it survives a view change exactly
//    as V43's Back latch made it. That is the whole of the rule.
//
// 2. It delivers the OLDEST undelivered edge and only that one. When a single
//    loop iteration is longer than the gap between two presses - the operator's
//    traces contain iterations of 152 ms, 213 ms and 227 ms against a ~220 ms
//    A-to-B interval - both edges land in the same bank. Handing over both at
//    once loses the second: the outer pass acts on the first, returns to rebuild
//    the page, and the local `pressed` holding the other is discarded with the
//    stack frame. Delivering one per iteration is what makes "exactly once"
//    true for that case.
//
// States:
//   Off        nothing is ours; nothing is banked.
//   Suspended  a nested loop (a dialog, the select menu, a launch hand-off,
//              the lid) is reading the pad itself, so we bank nothing and it
//              cannot be delivered twice. On resume the level is re-synced from
//              the live pad, so a key that loop is still holding is not an edge.
//   Unsettled  armed, but the page on screen is being replaced.
//   Settled    armed, the page is up and the loop is taking input.
struct NavKeyCatcher {
    enum State : unsigned char { Off = 0, Suspended = 1, Unsettled = 2, Settled = 3 };
    // Four is one more than the pad can produce between two takes with a two-key
    // mask; overflow is counted rather than silently wrapped.
    static constexpr unsigned Slots = 4;

    volatile unsigned keyMask = 0;    // keys this catcher samples
    volatile unsigned viewBound = 0;  // subset that may not cross a view change
    volatile unsigned level = 0;      // last sampled level, for edge detection
    volatile unsigned slotKey[Slots] = {};
    volatile unsigned char slotLate[Slots] = {};  // banked while unsettled
    volatile uint32_t slotAt[Slots] = {};         // the frame it went down in: a button and an arrow act in the order they were pressed
    volatile unsigned barred = 0;     // what is dropped while the view is replaced: viewBound, less what its change lets through
    volatile unsigned char queued = 0;
    volatile unsigned char state = Off;
    volatile unsigned discarded = 0, delivered = 0, overflow = 0;
    volatile unsigned takeLevel = 0;  // what was down at the last take
    volatile unsigned exposed = 0;    // queued keys a nested loop can also see
    volatile uint32_t suspendedAt = 0;
    // Set by resync(): a loop that scans the pad itself has said so out loud.
    // Cleared by the next suspend(), so it only ever describes the hand-over
    // that is in progress. See the CarryVblanks note below.
    volatile unsigned char handedOver = 0;
    volatile unsigned answering = 0;  // the key the loop took last, until its next take or until the pad goes to what came of it
    volatile uint32_t answeringAt = 0;   // the frame it went down in

    // How long a suspend may last before it counts as "somebody else had the
    // pad". The browse loop suspends at one point in its outer pass, and from
    // there exactly two things can happen. Either the pass finishes in
    // arithmetic and comes back within the same frame - its blocking work,
    // navEnsureSlot() and navTransitionFinish(), is above the suspend, and a
    // commit announces itself and re-arms - or it handed the pad to a loop that
    // scans it itself, which always costs many frames. A suspend at or under
    // this is treated as no hand-over at all: the resume just samples, so a
    // press inside that sub-frame window is still caught. A longer one means a
    // modal ran, and then only the presses that modal could ALSO have seen are
    // dropped - see `exposed`.
    //
    // The blind review (v57k-blind-review-20260918) showed why duration
    // alone is not enough: a real modal that opens, consumes a banked press and
    // closes inside this window leaves the press in the queue, and the browse
    // loop then acts on it a second time. Duration is a heuristic; raising it
    // only widens the hole. So the modals say who owns the pad instead - every
    // loop that scans the pad itself calls navKeyCatcherResync() on the way in,
    // which sets `handedOver`, and the resume then takes the re-sync path
    // however few frames it took. The window is kept for what it was for: a
    // hand-over that never happened at all.
    static constexpr uint32_t CarryVblanks = 2;

    // Instrumentation hook. A null decider (the default, and the state when
    // NAV_TRACE is off) makes noteDecision() a single null check; the catcher's
    // behaviour is byte-for-byte what it was before the hook existed. See
    // NavKeyDecide below and navInput.cpp's navInputAttachKeyTrace() for who
    // sets it and when.
    enum DecideCode : unsigned char {
        Banked = 1,            // an edge was banked (late says the page was being replaced)
        Delivered = 2,         // take() handed the edge to the browse loop
        DiscardedViewBound = 3,// A banked while a page is being built: discarded by the rule
        DiscardedViewChange = 4,// an undelivered view-bound edge went with the commit
        DroppedOverflow = 5,   // the 4 slots were full: the edge was counted, not kept
        HandedOver = 6,        // a nested loop / launch took the pad: the queue is its now
        IgnoredOff = 8,
        IgnoredSuspended = 9,
        MergedIntoBanked = 7   // a second edge of a key still banked: it is the
                               // documented limit (two presses in one span arrive
                               // as one); the log must say so or the operator sees
                               // two keyraw edges and one banked line and cannot
                               // tell merge from loss
    };
    struct Decider {
        virtual ~Decider() {}
        // const: the hook is looked up through the volatile pointer without
        // mutating the catcher; implementations write wherever they like.
        virtual void decide(DecideCode code, unsigned key, unsigned char late) const = 0;
    };
    Decider * volatile decider = nullptr;
    void setDecider(Decider *d) { decider = d; }
    void noteDecision(DecideCode code, unsigned key, unsigned char late) const {
        // Read the installed hook once; attaching it holds the IRQ mask.
        const Decider *d = decider;
        if (d) d->decide(code, key, late);
    }

    bool armed() const { return state == Unsettled || state == Settled; }
    // A tap of the pen waits (navPenVBlank()). Bound to the view it was aimed at, like A.
    volatile bool penWaits = false;
    bool settled() const { return state == Settled; }
    unsigned pending() const {
        unsigned m = 0;
        for (unsigned i = 0; i < queued; ++i) m |= slotKey[i];
        return m;
    }

    void begin(unsigned mask, unsigned bound, unsigned down) {
        keyMask = mask; viewBound = barred = bound;
        level = down & mask; queued = 0; state = Unsettled; penWaits = false;
        takeLevel = level; exposed = 0; handedOver = 0; answering = 0;
    }
    void end() {
        state = Off; penWaits = false;
        for (unsigned i = 0; i < queued; ++i) noteDecision(HandedOver, slotKey[i], 0);
        queued = 0; level = 0; takeLevel = 0; exposed = 0; handedOver = 0; answering = 0;
    }
    // Sample on the way down. Without it an edge that happened after the last
    // VBlank but before the suspend is never banked, and the re-sync on resume
    // then folds it into `level` as if the key had always been held - the press
    // vanishes. The host model finds this within a few thousand trials of the
    // operator's own recipe: it is the last vblank before the suspend, and at a
    // 220ms A-to-B interval the B lands in it often enough to matter.
    void suspend(unsigned down, uint32_t tick) {
        if (!armed()) return;
        // A fresh hand-over: nobody has claimed the pad for this one yet.
        handedOver = 0;
        sample(down, tick);
        // What a loop that scans the pad from here could ALSO act on: a key
        // that is down now but was not down at our last take. libnds reports a
        // press once, against the previous scan, so a key already down at that
        // take has had its edge consumed there and no later scan can see it -
        // and a key that has been released cannot be seen at all. Only these
        // are given up when that loop hands the pad back.
        exposed = (down & keyMask) & ~takeLevel;
        state = Suspended; penWaits = false;
        suspendedAt = tick;
    }

    // A page is being built. Called once per pass of the outer browse loop, so
    // it catches every path that rebuilds one - the initial listing, a page
    // flip, a re-entry after a directory change - without needing a call at
    // each of them. A commit that already announced itself keeps its own state.
    void viewBuilding(unsigned mask, unsigned bound, unsigned down, uint32_t tick) {
        if (state == Unsettled) return;
        if (state == Off) { begin(mask, bound, down); return; }
        if (state == Suspended) { state = Settled; resumeFrom(down, tick); }
        barred = viewBound;
        dropViewBound();
        state = Unsettled; penWaits = false;
    }

    // The page is up and the loop is about to take input.
    void viewReady(unsigned down, uint32_t tick) {
        if (state == Off) return;
        if (state == Suspended) { state = Settled; resumeFrom(down, tick); }
        state = Settled;
    }

    // A commit is replacing the page the player is looking at. Every undelivered
    // view-bound edge goes with it; anything else stays banked and is delivered
    // on the new page.
    //
    // `through`: the row that comes is seen from the press itself (up, down, L, R, out of a folder), and
    // what is pressed behind that press means the tile the row lands on. Those keys wait for the page
    // instead. Into a folder A and START do not: the second half of a double tap would start its first game.
    // But one that went down behind a waiting B means the page that B leads back to, whatever is being built meanwhile: it
    // stays in its place behind it. Dropped, it left the next B one too many: A B A B on a folder ended in Recent, and one
    // more A started the game there.
    void viewChanging(unsigned down, uint32_t tick, unsigned through = 0) {
        if (state == Off) return;
        if (state == Suspended) { state = Settled; resumeFrom(down, tick); }
        barred = viewBound & ~through;
        dropViewBound();
        state = Unsettled; penWaits = false;
    }

    // Somebody else consumed whatever is on the pad (a modal loop, the lid).
    // Nothing it saw may reach the browse loop. Called by every loop that scans
    // the pad itself, on the way in: that is the explicit ownership the blind
    // review asked for, and it is what makes the hand-over safe no matter how
    // few frames the modal lasts.
    //
    // Returns the keys that went down behind the press this owner came of: they are the owner's.
    unsigned resync(unsigned down) {
        if (state == Off) return 0;
        const unsigned after = answering ? pending() | (down & keyMask & ~level) : 0;
        answering = 0;
        level = down & keyMask;
        for (unsigned i = 0; i < queued; ++i) noteDecision(HandedOver, slotKey[i], 0);
        queued = 0; penWaits = false;
        handedOver = 1;
        return after;
    }

    void sample(unsigned down, uint32_t tick = 0) {
        if (!armed()) return;
        down &= keyMask;
        const unsigned edges = down & ~level;
        level = down;
        if (!edges) return;
        for (unsigned bit = 1; bit && bit <= edges; bit <<= 1) {
            if (!(edges & bit)) continue;
            if (state == Unsettled && (bit & barred) && !leavesAt(queued)) {
                ++discarded;
                noteDecision(DiscardedViewBound, bit, 0);
                continue;
            }
            const unsigned char late = state == Unsettled ? 1 : 0;
            switch (push(bit, late != 0, tick)) {
                case PushKept:   noteDecision(Banked, bit, late); break;
                case PushMerged: noteDecision(MergedIntoBanked, bit, late); break;
                case PushDropped: noteDecision(DroppedOverflow, bit, 0); break;
            }
        }
    }

    // Deliver the oldest undelivered edge. `late` reports that it was banked
    // while the page was being replaced - the case V43's Back latch existed for.
    unsigned take(unsigned down, bool &late, uint32_t tick = 0) {
        late = false;
        if (!armed()) return 0;
        sample(down, tick);
        takeLevel = level;
        answering = 0;
        if (!queued) return 0;
        const unsigned out = slotKey[0];
        const uint32_t outAt = slotAt[0];
        late = slotLate[0] != 0;
        for (unsigned i = 1; i < queued; ++i) {
            slotKey[i - 1] = slotKey[i];
            slotLate[i - 1] = slotLate[i];
            slotAt[i - 1] = slotAt[i];
        }
        --queued;
        ++delivered;
        answering = out; answeringAt = outAt;
        noteDecision(Delivered, out, late ? 1 : 0);
        return out;
    }

    // `key` is judged beside this bank (SELECT, by the arbiter, once it is let go) and is what the loop answers now: `since`,
    // the frame it was let go in. What went down behind it belongs to its sheet (resync), the button this very pass took too;
    // what went down before it does not.
    void answersBeside(unsigned key, uint32_t since) {
        if (!armed()) return;
        const auto behind = [&](uint32_t at) { return (int32_t)(at - since) >= 0; };
        unsigned kept = 0;
        for (unsigned i = 0; i < queued; ++i) {
            if (!behind(slotAt[i])) { noteDecision(HandedOver, slotKey[i], 0); continue; }
            slotKey[kept] = slotKey[i];
            slotLate[kept] = slotLate[i];
            slotAt[kept] = slotAt[i];
            ++kept;
        }
        queued = (unsigned char)kept;
        if (answering && behind(answeringAt)) push(answering, false, answeringAt);
        answering = key; answeringAt = since;
    }

    // Taking the pad back from a suspend.
    void resumeFrom(unsigned down, uint32_t tick) {
        if (!handedOver && (uint32_t)(tick - suspendedAt) <= CarryVblanks) {
            // Nobody claimed the pad and it was too short for any other loop to
            // have run a frame: this was not a hand-over at all, so just carry
            // on sampling. Re-syncing here instead would fold an edge made
            // inside that window into the level and lose the press, which is
            // the only thing libnds used to cover.
            sample(down, tick);
            exposed = 0;
            return;
        }
        // A loop that scans the pad has been running - either it said so, or it
        // ran long enough that it must have. Whatever it could see is its
        // press, not ours; the level re-syncs so a key it is still holding is
        // not read as a fresh edge here.
        level = down & keyMask;
        dropExposed();
        handedOver = 0;
    }
    void dropExposed() {
        if (!exposed) return;
        unsigned kept = 0;
        for (unsigned i = 0; i < queued; ++i) {
            if (slotKey[i] & exposed) { noteDecision(HandedOver, slotKey[i], 0); continue; }
            slotKey[kept] = slotKey[i];
            slotLate[kept] = slotLate[i];
            slotAt[kept] = slotAt[i];
            ++kept;
        }
        queued = (unsigned char)kept;
        exposed = 0;
    }

    // The three outcomes: kept (this edge is now banked), merged (the key was
    // the last one banked - the documented limit: two presses in one span arrive
    // as one), dropped (the four slots were full - counted in `overflow`
    // exactly as before the hook existed).
    enum PushResult { PushKept, PushMerged, PushDropped };
    PushResult push(unsigned bit, bool late, uint32_t tick = 0) {
        if (queued && slotKey[queued - 1] == bit) return PushMerged;   // the same key twice is one; with another between them it is not
        if (queued >= Slots) { ++overflow; return PushDropped; }
        slotKey[queued] = bit;
        slotAt[queued] = tick;
        slotLate[queued] = late ? 1 : 0;
        ++queued;
        return PushKept;
    }
    // Does a B wait among the first `n`?
    bool leavesAt(unsigned n) const {
        for (unsigned i = 0; i < n; ++i) if (!(slotKey[i] & viewBound)) return true;
        return false;
    }
    void dropViewBound() {
        unsigned kept = 0;
        for (unsigned i = 0; i < queued; ++i) {
            if ((slotKey[i] & barred) && !leavesAt(kept)) { ++discarded; noteDecision(DiscardedViewChange, slotKey[i], 0); continue; }
            slotKey[kept] = slotKey[i];
            slotLate[kept] = slotLate[i];
            slotAt[kept] = slotAt[i];
            ++kept;
        }
        queued = (unsigned char)kept;
    }
};

void navKeyCatcherViewBuilding();
void navKeyCatcherViewReady();
// `through`: keys that wait for the new page instead of being dropped (NavKeyCatcher::viewChanging).
void navKeyCatcherViewChanging(unsigned through = 0);
void navKeyCatcherSuspend();
// Returns the keys pressed behind the one this owner came of. The arrows' queue stops, unless the owner reads it.
unsigned navKeyCatcherResync(bool readsArrows = false);
void navKeyCatcherEnd();
// A tap of the pen that came and went while a pass of the browse loop was busy (a card read, a cover being drawn):
// keysDown() never saw it. Noted with its place at every VBlank. `answered`: this pass has a press already.
void navPenVBlank();
bool navPenTake(int &x, int &y, bool answered);
// Delivers at most one key; `late` says it crossed a view change.
unsigned navKeyCatcherTake(bool &late);
// The keys the catcher owns: the browse loop takes these from it, never from
// keysDown() (A and B since V57k; X, Y and START since 2026-09-23).
unsigned navKeyCatcherKeys();
unsigned navKeyCatcherDiscarded();
// The A/B the catcher holds banked and has not delivered yet, without taking or
// sampling anything. They count as the owner's input.
unsigned navKeyCatcherBanked();
// A button waits that went down before the oldest waiting arrow: it is answered first, and the arrow after it.
bool navInputButtonFirst();
// Interrupts masked (Home's vertical blank): a button other than these waits, or the loop is at one's answer
// and has not given the pad to what comes of it yet.
bool navKeyCatcherBusyBut(unsigned keys);

// `heldIsStale` (a modal handing the queue back): an arrow held at the switch
// neither presses nor repeats until it is let go.
void navInputEnable(bool enabled, bool heldIsStale = false);
// Whether the D-pad queue is sampling (navInputEnable), for a modal that
// switches it off while it owns the pad and must give it back as it was.
bool navInputEnabled();
// The D-pad queue is Browse's (and the carry's) sampler. While a modal owns the
// pad it is switched off, so an arrow pressed in a sheet is never banked for
// the loop underneath to replay after the sheet has gone; it is given back as
// it was, and switched on again it starts empty, an arrow still held not counted
// as a press. Every NavDialogInput holds one; so does Details, which reads the
// pad itself.
class NavDpadPause {
    bool was, over = false;
public:
    NavDpadPause() : was(navInputEnabled()) { navInputEnable(false); }
    ~NavDpadPause() { if (!over) navInputEnable(was, true); }
    void end() { over = true; }   // the pad is the row's again already (navPadBackToRow): what is queued since is its own
    NavDpadPause(const NavDpadPause &) = delete;
    NavDpadPause &operator=(const NavDpadPause &) = delete;
};
// The lid (customSleep; navInput.cpp): the pad is CtxLidShut's while it is shut,
// and on opening goes back to its owner with nothing pressed in the dark acting -
// no A or B, no queued arrow or shoulder, no console event for the HUD.
void navInputLidClose();
void navInputLidWake();
void navInputVBlank();
unsigned navInputNow();   // the pad as the last refresh read it, for what only ends when anything is pressed: a press itself is taken elsewhere

// The input arbiter (navArbiterWiring.h), run with every read of the pad above.
// Main loop only; each takes the IRQ mask like the catcher's functions.
//
// navArbiterOwn(): who owns the pad (a NavArb::Ctx). The browse loop names
// Browse or Recent at the top of every pass (free when it already owns it) and
// the carry names Carry. navKeyCatcherResync() - every loop that scans the pad
// itself calls it on the way in - hands the pad to the dialog context, and
// navKeyCatcherEnd() (the launch) to the committed one, so no shortcut of
// Browse's can act anywhere else.
void navArbiterOwn(unsigned ctx);
// A new modal instance (including a nested instance of the same context).
// `behind`: keys that went down for it before it had the pad; they are its first presses.
void navArbiterEnter(unsigned ctx, uint32_t conditions, unsigned behind = 0);
unsigned navArbiterContext();
uint32_t navArbiterConditionBits();
// The registry this menu runs (navShortcutTable.h), for readers that must show
// exactly what it answers (footer B, graphics/navFooter.h): one copy of it.
namespace NavArb { struct Row; }
const NavArb::Row *navArbiterTable(unsigned &count);
// Fresh hinge state: modal intent consumers no longer update libnds scanKeys.
bool navInputLidClosed();
// A modal's read (NavDialogInput::take): the oldest decision of its own
// generation, judged on the pad as it is now. It also keeps libnds's latch as
// current as the modal's own scanKeys() used to, for the passive readers of
// keysHeld() (the ring, the header, a hook) and so the
// loop that gets the pad back sees no edge the modal already answered.
unsigned navDialogTake();
// The conditions its rows depend on (NavArb::F*): set every pass, free if unchanged.
void navArbiterConditions(uint32_t cond);
// The oldest decision for the main loop (a NavArb::Action), or 0.
unsigned navArbiterTake();
// How far a consequential hold has filled (the L+R hold's ring): 0 none, 1..256.
unsigned navArbiterRing();
// The keys the arbiter has decided, judged on the pad as it is now: a loop that
// reads keysDown() itself masks them out (SELECT, a key under SELECT, a
// shoulder held back for the lock).
unsigned navArbiterJudge();
// Once per pass of the browse loop, on a console whose SELECT+volume changes
// the backlight: asks the ARM7 to report a change while SELECT is held or its
// tap is waiting, so the tap is taken back by it.
void navArbiterBrightnessService(bool dsiBrightness);
// The line "Brightness" of a page (pages/pageYourDsi.cpp), beside the console's own keys. 0 to 4; -1: not known yet. The console keeps it itself.
bool navBrightnessThere();
void navBrightnessAsk();         // the ARM7 says where it stands, some refreshes later
int navBrightness();             // once a pass: also sees to it that a change by the keys is told
void navBrightnessSet(int level);

// The console's own events for the HUD (navConsoleEvents.h): volume and
// brightness changes, the POWER tap, fresh presses. Oldest first. The HUD
// layer's VBlank step takes them (navHudLayer.h); IRQs are masked inside.
bool navConsoleEventTake(NavConsoleEvent &out);
#ifdef HOME_GUEST
void navConsoleBrightness(int level, bool changed);   // Home has no FIFO_USER_04 report: its status sample says it
int navConsoleStands();                              // the same after a page over Home, for all three; the level (-1: not known)
void navConsoleButton();                             // and that the volume button went down
void navConsoleVolumeStands(int level);              // where the volume is as a visit begins: neither pill nor note
#endif
// Once the power chip can be read (dsiFeatures() && !sys().i2cBricked()): the
// VBlank starts watching the volume level for volume events. On a console whose
// keys change the brightness that is watched too, on every page.
void navConsoleEventsEnable(bool volumeChip);
// The ARM7's POWER tap, when it reports one (HUD spec 4.8, step 7; nothing
// does yet). Safe from an interrupt handler.
void navConsolePostPowerTap();
// One queued press, or a held Left/Right's repeat, or 0. `repeat`, when given,
// says which of the two it was.
unsigned navInputPoll(bool *repeat = nullptr);
bool navInputPending();
// The ups and downs that wait behind the one the loop is at: the slide turns for all of them now (navTransitionTurnAhead), and the
// loop takes them as answered. A loop that fell behind once has caught up with this, however fast they come.
void navInputTurnsAhead();
bool navInputRuns();              // left or right is held and repeats
bool navInputStepDue();           // the held arrow's next step has come: a loop that waits for another refresh first makes it late
// The tile of the row the presses that wait lead to, from `tile`: arrows a tile each, L and R to the end where `glides` has the key.
// Nothing is taken from the queue. It ends at the first press that is something else, that the end of the row refuses, or whose
// tile may not be gone to yet. presses: how many it counted.
int navInputRowAhead(int tile, int last, unsigned glides, bool (*may)(int), int &presses);
#if CRASH_TEST_KEYS
// Debug builds only (make CRASH_TEST_KEYS=1, navCrashRecord.cpp): the keys held
// right now, sampled through the same judged read as the other input consumers.
// Called once at boot, before the VBlank samplers run; the initial dialog
// context claims no keys, so the held crash-test combo stays visible.
unsigned navInputCrashTestHeld();
#endif

// A lift-and-carry's buttons (fileBrowse.cpp). A, B, X and Y end a carry, and
// a step blocks the carry loop for about ten frames: read once per pass, a
// quick press made while a step slid by was never seen. While a carry is up
// they are sampled at VBlank, like the d-pad queue, so every press still
// counts. Begin takes the keys already down as held, not pressed.
void navCarryButtonsBegin(unsigned mask);
// Every press of those keys since the last take (or since Begin).
unsigned navCarryButtonsTake();
void navCarryButtonsEnd();
// For the VBlank handler only, after this VBlank's read: the carry's buttons
// pressed and not yet taken (nothing is taken). The carry's arrow answers the
// press that ends it with them (graphics.cpp) while its loop acts on it as always.
unsigned navCarryButtonsPeek();

// A modal that reads the pad once per iteration - Details and the open case
// (gameOverview.cpp) - can spend many frames inside one iteration: a plain
// iteration is two or three frames, and the theme music's card refill makes
// one of seven or eight, once a second. A press that began and ended inside
// that span was seen by nobody: the catcher is handed over at the modal's
// entry, and keysDown() compares two scans with nothing between them (the
// Persona 5 Details A that did nothing, 2026-09-23: a 4-frame A inside the
// refill's iteration). The modal's edge keys are sampled at VBlank while it is
// up, like a carry's buttons above, and every press is delivered once at the
// modal's next read. Begin takes the keys already down as held; a nested loop
// that scans the pad itself is followed by a fresh Begin, so nothing it
// consumed is delivered a second time.
void navModalButtonsBegin(unsigned mask, unsigned already = 0);   // `already`: pressed before the modal had the pad, for it (navKeyCatcherResync)
unsigned navModalButtonsTake();
void navModalButtonsEnd();
// A sheet over the row is closing for good: from here every press is the row's, not only once the sheet is off the screen.
void navPadBackToRow();

#if NAV_RENAME_PROTOTYPE
// Coordinates for a registry-owned ActDialogTouch; this does not sample buttons.
void navDialogPointerPosition(int &x, int &y);
#endif


// Reader presses retarget the requested page immediately at VBlank. They do
// not accumulate a playback queue behind drawing or file I/O. Clamp each
// press in order, so Previous-at-page-1 followed by Next still reaches page 2.
// What moves the page (the cross, L and R) and what shows it whole (X) is kept until the page can answer: it may still be flying
// in, turning, or on its way from the card. `whole` comes before the steps: what was moved before X no longer counts.
struct NavReaderMoves { bool whole; int x, y, z; };
struct NavReaderButtons {
    static constexpr unsigned Mask = 1u | 2u | 1024u | 2048u | 0x3F0u;   // 0x3F0: right, left, up, down, R, L
    volatile int target = 0, count = 0;
    volatile unsigned previous = 0, pending = 0;
    volatile bool whole = false; volatile unsigned char taps[6] = {};
    // `plain`: a reader that makes its own sense of the keys. It gets every press, one after the other as they went down; B passes the rest.
    volatile bool plain = false; volatile unsigned short line[8] = {}; volatile int lined = 0;
    // pages 0: a cover, Y turns it over; -1: a cover of which there is one side only.
    void reset(int page, int pages, unsigned held, bool own = false) {
        plain = own; lined = 0; target = page; count = pages; previous = held & Mask; pending = 0; forget();
    }
    unsigned take(unsigned wanted) {         // `wanted`: what can be answered now; the first that cannot keeps those behind it waiting
        const unsigned b = pending; pending = 0; if (!plain || b) return b;
        if (!lined || line[0] & ~wanted) return 0;
        const unsigned down = line[0]; lined = lined - 1; for (int i = 0; i < lined; ++i) line[i] = line[i + 1]; return down;
    }
    void forget() { whole = false; for (volatile unsigned char &t : taps) t = 0; }
    // Every press once, and a key that is down goes on as long as it is (where X is answered: from the next time on).
    NavReaderMoves moves() {
        int n[6]; for (int i = 0; i < 6; ++i) { const int tapped = taps[i], down = !whole && previous >> (4 + i) & 1; n[i] = tapped > down ? tapped : down; }
        const NavReaderMoves m{whole, n[0] - n[1], n[3] - n[2], n[4] - n[5]}; forget(); return m;
    }
    void sample(unsigned held) {
        held &= Mask; const unsigned down = held & ~previous; previous = held;
        pending |= down & 2u;
        if (pending & 2u) return;
        if (plain) { if (down && lined < 8) { line[lined] = down; lined = lined + 1; } return; }
        if (down & 1024u) { forget(); whole = true; }
        if (down & 0x3F0u) for (int i = 0; i < 6; ++i) if (down >> (4 + i) & 1 && taps[i] < 99) taps[i] = taps[i] + 1;
        if (!count) { if (down & 2048u) target = !target; return; }
        const int step = bool(down & 1u) - bool(down & 2048u);
        if (step && target + step >= 0 && target + step < count) target += step;
    }
};
void navReaderInputBegin(int page, int pages, bool plain = false);
void navReaderInputEnd();
unsigned navReaderInputPoll(int &target, unsigned wanted = ~0u);   // B, once, and the page that is asked for; for a plain one: the next press, if it is one of `wanted`
unsigned navReaderInputHeld();               // the cross, L, R, A, B, X and Y as they are down now, by the same judge as the presses
NavReaderMoves navReaderInputMoves();        // only where the page answers them: from here on they are used up

// Cancel is latched across a synchronous filesystem call, so a complete short
// B press cannot vanish between preparation checkpoints.
void navCancelInputBegin();
void navCancelInputEnd();
bool navCancelInputCalls();                     // B was pressed since navCancelInputBegin(), as the interrupt saw it; false again from navCancelInputEnd() on
bool navCancelInputRequested();
// A launch lead-in has the pad and draws its own action strip on the bar
// (gameLaunch.cpp): footer B steps aside for it.
bool navCancelInputActive();
// Fixed RAM rings. Producers and the drain run with interrupts masked.
// Formatting and SD logging happen only after the drain releases the mask.
// Overflow drops the oldest entry and is reported; missing trace rows are
// inconclusive if either ring or the downstream log queue overflowed.
struct NavKeyRawRing {
    // 65 slots, 64 usable: a full ring holds 64 edges, and the 65th edge
    // drops the oldest (counted). `size` is tracked explicitly rather than
    // derived from head/tail, because head==tail is true BOTH for the empty
    // ring and for the full ring in a modulo-Capacity layout - the classic
    // reserved-slot convention cannot hold 64 usable entries in 64 slots,
    // and deriving size would make "empty" and "full" indistinguishable.
    static constexpr unsigned Capacity = 65;
    struct Entry { unsigned int vb; unsigned short raw; unsigned short down; unsigned short up; unsigned char state; };
    volatile unsigned head = 0;    // producer only (write position)
    volatile unsigned tail = 0;    // consumer only (read position) + drop advance
    volatile unsigned size = 0;    // producer: push/drop, consumer: pop
    volatile unsigned overflow = 0; // producer only
    Entry slots[Capacity] = {};
    // Producer: the VBlank ISR. `prev` is the ring's own previous raw word,
    // so the caller never re-reads the register; an unchanged word records
    // nothing (that IS the edge filter). When the ring is already full (64
    // edges waiting) the oldest unread edge is discarded and counted BEFORE
    // the new one is written, so the log loses the oldest, never the newest,
    // and the count says how many went that way.
    void pushEdge(unsigned int raw, unsigned int vb, unsigned int prev, unsigned char state = 0) {
        const unsigned short down = (unsigned short)(raw & ~prev);
        const unsigned short up   = (unsigned short)(prev & ~raw);
        if (!down && !up) return;
        if (size == Capacity - 1) {   // full: drop the oldest, count it
            tail = (tail + 1) % Capacity;
            --size;
            ++overflow;
        }
        const unsigned slot = head;
        slots[slot].vb = vb;
        slots[slot].raw = (unsigned short)raw;
        slots[slot].state = state;
        slots[slot].down = down;
        slots[slot].up = up;
        head = (slot + 1) % Capacity;
        ++size;
    }
    // Consumer: the main loop's drain only.
    bool pop(Entry &out) {
        if (size == 0) return false;
        out = slots[tail];
        tail = (tail + 1) % Capacity;
        --size;
        return true;
    }
    unsigned overflowCount() const { return overflow; }
};

// One entry per catcher decision; the vb stamp is the join key to the raw
// ring (a decision at vb=N belongs to the edge the raw ring logged at N, or,
// for take-time edges, to the next raw change it causes).
struct NavKeyDecide {
    static constexpr unsigned Capacity = 65;   // 64 usable, as NavKeyRawRing
    struct Entry { unsigned int vb; unsigned char code; unsigned char key; unsigned char late; };
    volatile unsigned head = 0;
    volatile unsigned tail = 0;
    volatile unsigned size = 0;
    volatile unsigned overflow = 0;
    Entry slots[Capacity] = {};
    // Producer: the catcher's decision points, always inside the caller's
    // critical section (see NavKeyRawRing for the IRQ-safety argument).
    void push(unsigned char code, unsigned char key, unsigned char late, unsigned int vb) {
        if (size == Capacity - 1) {
            tail = (tail + 1) % Capacity;
            --size;
            ++overflow;
        }
        const unsigned slot = head;
        slots[slot].vb = vb;
        slots[slot].code = code;
        slots[slot].key = key;
        slots[slot].late = late;
        head = (slot + 1) % Capacity;
        ++size;
    }
    bool pop(Entry &out) {
        if (size == 0) return false;
        out = slots[tail];
        tail = (tail + 1) % Capacity;
        --size;
        return true;
    }
    unsigned overflowCount() const { return overflow; }
};

// Wire the decision hook in when the trace is on. Called once, from
// navTraceInit(), after traceOn is known. With the trace off the catcher's
// decider stays null and every noteDecision is a null check.
void navInputAttachKeyTrace(void);
// Drain both rings into the navTrace log. Main loop only (the browse loop
// calls it once per iteration, before scanKeys); never from the ISR.
void navKeyTraceDrain(void);

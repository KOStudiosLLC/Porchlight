#pragma once
// navArbiterWiring.h - the input arbiter as the menu runs it (navInput.cpp).
//
// The arbiter (universal/include/common/navInputArbiter.h) decides what each
// press means; its table (navShortcutTable.h) lists every shortcut. The menu's
// own samplers - the key catcher, the D-pad queue, the carry latch, the reader
// and cancel buttons - still deliver the plain presses they always delivered
// (the table's Legacy rows). This header is the seam between the two, kept
// free of libnds so the host tests drive exactly this code.
//
// ONE READ OF THE PAD, THE ARBITER FIRST. step() runs the arbiter on the very
// read every sampler is about to get, hands the pages it decided to the D-pad
// queue before that queue samples the same read (so a page stays in order with
// the arrows around it), and returns the read with the claimed keys masked
// out: no sampler can also deliver a press the arbiter decided. navInput.cpp
// calls it at VBlank AND at every main-loop sample of the pad (navInputPoll(),
// the key catcher's take, ...), because a press that lands between a VBlank
// and such a sample must be judged before anything sees it - a shoulder pressed
// mid-frame would otherwise page before the arbiter could hold it back for the
// lock. Several steps in one frame are the same frame to the arbiter.
//
// WHAT THE SAMPLERS HONOUR, widened one PLAN step at a time
// (ds/agent-coordination-20260916/input-arbitration/PLAN.md). Step 4 moves L
// and R (Owned: their pages, and a hook's hold - L+R held through a 0.5 s
// ring, D-IA3) and SELECT, whose claims as a modifier cover every key: SELECT
// itself, a key held when it goes down and a key pressed under it reach no
// sampler until let go. Any other claim on A, B, the arrows, X, Y, START or the
// pen (two of them in the same frame, law L7) is only the arbiter's opinion
// until PLAN step 10, so they reach the key catcher, the D-pad queue and
// keysDown() exactly as before.
#include <stdint.h>
#ifndef NAVARB_NO_CITES
#define NAVARB_NO_CITES 1   // the console carries no cite strings
#endif
#include "common/navShortcutTable.h"

struct NavArbiterWiring {
    static constexpr uint32_t Owned = NavArb::KL | NavArb::KR;

    NavArb::Arbiter arb;
    uint32_t mask = 0;          // what the samplers may not see, as of the last step
    uint32_t navDropped = 0;    // pages decided while the D-pad queue was off
    bool ready = false;

    // Nobody's pad until an owner names itself: the dialog context has no
    // pages, no lock and no SELECT gestures.
    void init(uint32_t keys, uint32_t tick) {
        arb.init(NavArb::kShortcuts, NavArb::kShortcutCount);
        arb.setWired(true);
        arb.setContext(NavArb::CtxDialog, 0, keys & NavArb::Physical, tick);
        mask = 0; navDropped = 0; ready = true;
    }

    // One read of the pad. `pushPage(bit)` gives a decided page (the shoulder's
    // own bit, KEY_L or KEY_R, which is also the D-pad queue's Prev/Next) to the
    // D-pad queue and says whether it took it; a page decided while the queue
    // is off is dropped and counted, as the queue itself drops a shoulder
    // pressed then. Returns the read with the claimed, owned keys masked out.
    template <class PushPage>
    uint32_t step(uint32_t keys, uint32_t events, uint32_t tick, PushPage pushPage) {
        if (!ready) init(keys, tick);
        arb.step(keys & NavArb::Physical, events, 0, tick);
        NavArb::Intent it;
        while (arb.takeNav(it))
            if (!pushPage(it.key & (NavArb::KL | NavArb::KR))) ++navDropped;
        mask = (arb.claimed() & Owned) | arb.modifierClaimed();
        return keys & ~mask;
    }

    // The owner of the pad. Naming the owner that already has it changes
    // nothing, so the browse loop can say so on every pass; a real change makes
    // every key held now stale until it is let go (law L6).
    void own(unsigned ctx, uint32_t keys, uint32_t tick) {
        if (!ready) init(keys, tick);
        if (ctx != arb.context()) arb.setContext(ctx, arb.conditions(), keys & NavArb::Physical, tick);
    }

    // The conditions the rows depend on (NavArb::F*). Unchanged costs nothing.
    void conditions(uint32_t cond, uint32_t tick) {
        if (ready) arb.setConditions(cond, tick);
    }
};

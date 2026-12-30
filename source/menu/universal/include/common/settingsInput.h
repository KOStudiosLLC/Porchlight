#pragma once
// settingsInput.h - the two input rules the Settings app borrows from the
// menu's shortcut registry (COLLISIONS.md C21 and C8).
//
//   C21  The macro-mode screen swap moves from SELECT's PRESS to SELECT's tap:
//        on release, clean (no volume or brightness event while it was held),
//        held at most TapMax frames, waiting TapGrace frames for a late
//        brightness report - the exact rules the menu's own SELECT uses
//        (navInputArbiter.h law L3). Settings is a separate program, so it
//        runs the same Arbiter over the same table with its own context.
//   C8   The in-game hotkey setters (bootstrapHotkey, screenSwapHotkey) ask
//        gameHotkeyAcceptable() before storing, and the clash helper names the
//        shortcut a refusal points at.
//
// Host-compilable on purpose: tools/host-tests/settings_input_test.cpp runs
// these exact functions frame by frame, and the ARM9 build of settings/ calls
// them the same way. The events (EVolUp/EVolDown/EBrightness) are the
// caller's job: in the Settings app they come from the ARM7's status word
// (FIFO_USER_03) and the backlight report (FIFO_USER_04), wired in
// settings/arm9/source/main.cpp and watched in settings/arm7/source/main.c.
//
// Design and plan: ds/agent-coordination-20260916/input-arbitration
// (PLAN.md steps 6 and 8).
#include "navShortcutTable.h"

namespace SettingsInput {

// MaxLive-sized scratch for the game rows the hotkey setter checks against.
constexpr unsigned MaxGameRows = 12;

// ---- C21: the SELECT screen-swap as a tap ------------------------------------
class SelectTap {
public:
    // Once when the Settings loop takes the pad. Everything held now is stale.
    void begin(uint32_t held, uint32_t frame) {
        arb_.init(NavArb::kShortcuts, NavArb::kShortcutCount);
        arb_.setWired(true);   // plain presses stay the Settings GUI's own; we take only the tap
        arb_.setContext(NavArb::CtxSettingsApp, 0, held, frame);
    }
    // Once per frame (the Settings loop waits one VBlank per pass). True on
    // exactly the frame the swap acts: SELECT released, clean, within TapMax,
    // TapGrace frames after the release.
    bool step(uint32_t held, uint32_t events, uint32_t frame) {
        arb_.step(held, events, 0, frame);
        NavArb::Intent it;
        bool swap = false;
        while (arb_.take(it))
            if (it.action == NavArb::ActAppScreenSwap) swap = true;
        return swap;
    }
    // True while SELECT is held or its tap is waiting out the grace: the only
    // time the ARM7 should watch the backlight register (one report per ask).
    bool wantsBrightness() const { return arb_.modifierActive(NavArb::KSelect); }

private:
    NavArb::Arbiter arb_;
};

// ---- C8: the hotkey setter's gate ---------------------------------------------
// The conditions the live game rows are checked under (the table's External
// rows for CtxGame; precise volume is opt-in, bootstrapsettings.cpp).
inline uint32_t hotkeyConditions(bool preciseVolumeControl) {
    return preciseVolumeControl ? NavArb::FPreciseVolume : 0u;
}

// The game shortcuts the setter must not clash with, copied out of the table
// with the user's current values in place of the two rows they can change.
// `homeRow`/`swapRow` come back as the index of each in `out` (-1 if absent).
// Returns the row count.
inline unsigned gameHotkeyRows(NavArb::Row *out, unsigned max,
                               uint32_t bootstrapHotkey, uint32_t screenSwapHotkey,
                               int *homeRow, int *swapRow) {
    unsigned n = 0;
    if (homeRow) *homeRow = -1;
    if (swapRow) *swapRow = -1;
    for (unsigned i = 0; i < NavArb::kShortcutCount && n < max; ++i) {
        const NavArb::Row &r = NavArb::kShortcuts[i];
        if (r.kind != NavArb::External) continue;
        if (!((r.contexts >> NavArb::CtxGame) & 1u)) continue;
        out[n] = r;
        if (r.action == NavArb::ActGameHome) {
            out[n].keys = bootstrapHotkey;
            if (homeRow) *homeRow = (int)n;
        }
        if (r.action == NavArb::ActGameScreenSwap) {
            out[n].keys = screenSwapHotkey;
            if (swapRow) *swapRow = (int)n;
        }
        ++n;
    }
    return n;
}

// The row a candidate clashes with - contains it or sits inside it, the same
// predicate gameHotkeyAcceptable() uses - or -1 for none. `self` is the row
// being replaced (skipped), `cond` from hotkeyConditions().
inline int gameHotkeyClash(const NavArb::Row *rows, unsigned n, uint32_t keys,
                           int self, uint32_t cond) {
    keys &= NavArb::Physical;
    if (NavArb::popcount(keys & NavArb::Buttons) < 2) return -2; // too few buttons
    for (unsigned i = 0; i < n; ++i) {
        if ((int)i == self) continue;
        const NavArb::Row &r = rows[i];
        if (!NavArb::rowLive(r, NavArb::CtxGame, cond) || r.kind != NavArb::External) continue;
        const uint32_t k = r.keys & NavArb::Physical;
        if (NavArb::popcount(k) < 2) continue;
        if ((k & keys) == k || (k & keys) == keys) return (int)i;
    }
    return -1;
}

// Which shortcut a refusal points at, in words the Settings screen can show.
// Plain English; the same wording rules as the menu's own notices.
inline const char *gameHotkeyName(uint16_t action) {
    switch (action) {
        case NavArb::ActGameHome:         return "in-game Home";
        case NavArb::ActGameScreenSwap:   return "screen swap";
        case NavArb::ActGameReturnToMenu: return "return to menu";
        case NavArb::ActGameReset:        return "reset";
        case NavArb::ActGamePreciseUp:
        case NavArb::ActGamePreciseDown:  return "precise volume";
        default:                          return "another shortcut";
    }
}

} // namespace SettingsInput

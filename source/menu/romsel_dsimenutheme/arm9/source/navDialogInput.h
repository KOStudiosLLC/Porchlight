#pragma once
#include "navInput.h"
#include "navArbiterWiring.h"
#include "gameWait.h"      // gameWaitQuestion

// Every modal is a new owner, even a second Dialog inside a Dialog. Save the
// caller's rows, abandon its held keys/queued decisions, and restore it fresh.
// Buttons become live only after their complete text page has been published.
// B has no FPromptShown requirement, so it also cancels an opening prompt.
//
// `base`: conditions the dialog's rows depend on from the moment it takes the
// pad (FLibrary for the Menu's Preferences, FCanDelete for a deletable entry),
// so the footer can promise what the rows will do once the sheet is shown.
// While it owns the pad the D-pad queue is paused (NavDpadPause, navInput.h):
// an arrow pressed in the sheet is never replayed into Browse once it closes.
class NavDialogInput {
    NavDpadPause dpad;   // given back after the owner is (members go last)
    unsigned previous;
    uint32_t conditions, base;
    bool over = false, asks;
    // Over the waiting game's own tile the row is read-only (X closes it there); a sheet opened from it is not, where Home writes.
    static uint32_t readOnly(uint32_t c) {
#if defined(HOME_GUEST) && HOME_WRITES
        if (hgSdMayWrite()) return 0;
#endif
        return c & NavArb::FReadOnly;
    }
public:
    explicit NavDialogInput(unsigned context, uint32_t base = 0)
        : previous(navArbiterContext()), conditions(navArbiterConditionBits()), base(((base & ~NavArb::FReadOnly) | readOnly(base | conditions)) & ~NavArb::FPromptShown) {
        // A B behind the press that opened this sheet closes it.
        const unsigned behind = navKeyCatcherResync() & NavArb::KB;
        navArbiterEnter(context, this->base, behind);
        asks = gameWaitQuestion(true);
    }
    // The key catcher may be armed under a modal (a file-operation notice from
    // Browse's idle wait): what it banked meanwhile answered this modal, so it
    // is dropped here and never reaches the loop that gets the pad back.
    ~NavDialogInput() {
        if (asks) gameWaitQuestion(false);
        if (over) return;
        navKeyCatcherResync();
        navArbiterEnter(previous, conditions & ~NavArb::FPromptShown);
    }
    NavDialogInput(const NavDialogInput &) = delete;
    NavDialogInput &operator=(const NavDialogInput &) = delete;
    void shown(uint32_t extra = 0) {
        // Sample under the old gate first: a press during the final drawing
        // call is held, not a new confirmation when that call returns.
        navArbiterJudge();
        navArbiterConditions(base | extra | NavArb::FPromptShown);
    }
    unsigned take() { return navDialogTake(); }
    // Closed for good, over the row: the row has the pad while the sheet still goes, and what is pressed now is its own.
    void backToRow() {
        over = true;
        navPadBackToRow();
        navArbiterConditions(conditions & ~NavArb::FPromptShown);
        dpad.end();
    }
};

#include "home_flow.h"

#include <string.h>

static void emit(home_flow_t *f, hf_event_t event, uint32_t value) {
    if (f->callbacks.event) f->callbacks.event(f->callbacks.context, event, value);
}

static uint32_t next_generation(uint32_t value) {
    ++value;
    return value ? value : 1u;
}

static uint32_t page_count(const home_flow_t *f) {
    return f->catalogue ? shc_page_count(f->catalogue) : 0u;
}

static uint32_t expected_page_items(const home_flow_t *f, uint32_t page) {
    uint32_t first, remaining;
    if (!f->catalogue || page >= page_count(f)) return 0;
    first = page * SHC_PAGE_ENTRIES;
    remaining = f->catalogue->entry_count - first;
    return remaining < SHC_PAGE_ENTRIES ? remaining : SHC_PAGE_ENTRIES;
}

static void disarm_touch(home_flow_t *f) {
    f->touchArmed = false;
    f->touchIdentity = 0;
}

static void cancel_preview(home_flow_t *f) {
    uint32_t cancelled;
    if (!f->previewIssued) return;
    cancelled = f->previewGeneration;
    f->previewIssued = false;
    f->previewPending = false;
    if (f->callbacks.cancel_preview)
        f->callbacks.cancel_preview(f->callbacks.context, cancelled);
    emit(f, HF_EV_PREVIEW_CANCEL, cancelled);
    f->previewGeneration = next_generation(f->previewGeneration);
}

static void cancel_page(home_flow_t *f) {
    uint32_t cancelled;
    if (!f->pagePending) return;
    cancelled = f->pageGeneration;
    f->pagePending = false;
    if (f->callbacks.cancel_page)
        f->callbacks.cancel_page(f->callbacks.context, cancelled);
    emit(f, HF_EV_PAGE_CANCEL, cancelled);
    f->pageGeneration = next_generation(f->pageGeneration);
}

static void cancel_validation(home_flow_t *f) {
    if (!f->validationPending) return;
    f->validationPending = false;
    f->validationGeneration = next_generation(f->validationGeneration);
}

static void clear_candidate(home_flow_t *f) {
    cancel_preview(f);
    f->candidateValid = false;
    f->candidateIdentity = 0;
    f->candidateIndex = 0;
    disarm_touch(f);
}

static void invalidate_loaded_page(home_flow_t *f) {
    f->pageReady = false;
    f->loadedPage = 0;
    f->logicalItemCount = 0;
    memset(&f->pageData, 0, sizeof(f->pageData));
    clear_candidate(f);
}

static bool current_target(const home_flow_t *f, uint32_t *page,
                           uint32_t *slot, uint32_t *catalogueIndex) {
    uint32_t index;
    if (!f->catalogue) return false;
    if (f->view == HF_BROWSE) {
        if (f->browsePage >= page_count(f) ||
            f->browseCursor >= expected_page_items(f, f->browsePage)) return false;
        *page = f->browsePage;
        *slot = f->browseCursor;
        *catalogueIndex = f->browsePage * SHC_PAGE_ENTRIES + f->browseCursor;
        return true;
    }
    if (f->view != HF_RECENT || f->recentCursor >= f->recentCount) return false;
    index = f->recentIndices[f->recentCursor];
    if (index >= f->catalogue->entry_count) return false;
    *page = index / SHC_PAGE_ENTRIES;
    *slot = index % SHC_PAGE_ENTRIES;
    *catalogueIndex = index;
    return true;
}

const shc_page_item_t *hf_selected_item(const home_flow_t *f) {
    uint32_t page, slot, index;
    const shc_page_item_t *item;
    if (!f || !f->pageReady || !current_target(f, &page, &slot, &index) ||
        f->loadedPage != page || f->pageData.page_index != page ||
        slot >= f->pageData.item_count) return NULL;
    item = &f->pageData.items[slot];
    return item->catalogue_index == index ? item : NULL;
}

static void focus_loaded(home_flow_t *f) {
    const shc_page_item_t *item = hf_selected_item(f);
    if (!item) {
        clear_candidate(f);
        return;
    }
    if (item->catalogue_index == f->currentIndex &&
        item->identity != f->currentIdentity) {
        clear_candidate(f);
        emit(f, HF_EV_ERROR, 3);
        return;
    }
    if (f->candidateValid && f->previewIssued && f->candidateIdentity == item->identity &&
        f->candidateIndex == item->catalogue_index) return;
    cancel_preview(f);
    disarm_touch(f);
    f->candidateValid = true;
    f->candidateIdentity = item->identity;
    f->candidateIndex = item->catalogue_index;
    f->previewGeneration = next_generation(f->previewGeneration);
    f->previewPending = true;
    f->previewIssued = true;
    emit(f, HF_EV_FOCUS, item->catalogue_index);
    emit(f, HF_EV_PREVIEW_REQUEST, f->previewGeneration);
    if (f->callbacks.request_preview)
        f->callbacks.request_preview(f->callbacks.context, item->catalogue_index,
                                     item->identity, f->previewGeneration);
}

static void request_page(home_flow_t *f, uint32_t page) {
    if (!f->catalogue || page >= page_count(f)) {
        cancel_page(f);
        invalidate_loaded_page(f);
        emit(f, HF_EV_ERROR, (uint32_t)-SHC_ERR_RANGE);
        return;
    }
    cancel_page(f);
    invalidate_loaded_page(f);
    f->pendingPage = page;
    f->pageGeneration = next_generation(f->pageGeneration);
    f->pagePending = true;
    emit(f, HF_EV_PAGE_REQUEST, page);
    if (f->callbacks.request_page)
        f->callbacks.request_page(f->callbacks.context, page, f->pageGeneration);
}

static void ensure_selection(home_flow_t *f) {
    uint32_t page, slot, index;
    if (!current_target(f, &page, &slot, &index)) {
        cancel_page(f);
        invalidate_loaded_page(f);
        if (f->view == HF_BROWSE) emit(f, HF_EV_ERROR, (uint32_t)-SHC_ERR_RANGE);
        return;
    }
    (void)slot;
    (void)index;
    if (f->pageReady && f->loadedPage == page) {
        f->logicalItemCount = f->view == HF_RECENT ? f->recentCount : f->pageData.item_count;
        focus_loaded(f);
    } else if (!f->pagePending || f->pendingPage != page) {
        request_page(f, page);
    }
}

static void set_stable_view(home_flow_t *f, hf_view_t view) {
    cancel_validation(f);
    disarm_touch(f);
    f->view = view;
    f->lastView = view;
    emit(f, HF_EV_VIEW, (uint32_t)view);
    if (view == HF_BROWSE || view == HF_RECENT) ensure_selection(f);
    else {
        cancel_page(f);
        clear_candidate(f);
    }
}

static void resume_game(home_flow_t *f) {
    cancel_validation(f);
    cancel_page(f);
    clear_candidate(f);
    f->active = false;
    emit(f, HF_EV_RESUME, 0);
}

static void cancel_confirmation(home_flow_t *f) {
    hf_view_t target = f->confirmReturnView;
    cancel_validation(f);
    f->confirmChoice = HF_CONFIRM_CANCEL;
    emit(f, HF_EV_CANCEL, 0);
    set_stable_view(f, target);
}

static void enter_switch_confirmation(home_flow_t *f) {
    if (!f->candidateValid) return;
    if (f->candidateIdentity == f->currentIdentity) {
        resume_game(f);
        return;
    }
    f->confirmReturnView = f->view;
    f->confirmChoice = HF_CONFIRM_CANCEL;
    cancel_preview(f);
    disarm_touch(f);
    f->view = HF_SWITCH_CONFIRM;
    emit(f, HF_EV_CONFIRM_SWITCH, f->candidateIndex);
    emit(f, HF_EV_CONFIRM_CHOICE, HF_CONFIRM_CANCEL);
}

static void enter_close_confirmation(home_flow_t *f) {
    clear_candidate(f);
    f->confirmReturnView = f->view;
    f->confirmChoice = HF_CONFIRM_CANCEL;
    f->view = HF_CLOSE_CONFIRM;
    emit(f, HF_EV_CONFIRM_CLOSE, 0);
    emit(f, HF_EV_CONFIRM_CHOICE, HF_CONFIRM_CANCEL);
}

static void request_revalidation(home_flow_t *f) {
    hf_validation_kind_t kind;
    uint64_t identity;
    if (f->validationPending) return;
    if (f->view == HF_SWITCH_CONFIRM) {
        if (!f->candidateValid || f->candidateIdentity == f->currentIdentity) return;
        kind = HF_VALIDATE_SWITCH;
        identity = f->candidateIdentity;
    } else if (f->view == HF_CLOSE_CONFIRM) {
        kind = HF_VALIDATE_CLOSE;
        identity = f->currentIdentity;
    } else return;
    f->validationGeneration = next_generation(f->validationGeneration);
    f->validationIdentity = identity;
    f->validationPending = true;
    emit(f, HF_EV_REVALIDATE, f->validationGeneration);
    if (f->callbacks.request_revalidation)
        f->callbacks.request_revalidation(f->callbacks.context, kind, identity,
                                          f->validationGeneration);
}

static bool move_browse(home_flow_t *f, int direction) {
    uint32_t count = expected_page_items(f, f->browsePage);
    if (direction < 0) {
        if (f->browseCursor) --f->browseCursor;
        else if (f->browsePage) {
            --f->browsePage;
            f->browseCursor = expected_page_items(f, f->browsePage) - 1u;
        } else return false;
    } else {
        if (f->browseCursor + 1u < count) ++f->browseCursor;
        else if (f->browsePage + 1u < page_count(f)) {
            ++f->browsePage;
            f->browseCursor = 0;
        } else return false;
    }
    return true;
}

static bool move_recent(home_flow_t *f, int direction) {
    if (!f->recentCount) return false;
    if (direction < 0) {
        if (!f->recentCursor) return false;
        --f->recentCursor;
    } else {
        if (f->recentCursor + 1u >= f->recentCount) return false;
        ++f->recentCursor;
    }
    return true;
}

void hf_init(home_flow_t *f, const shc_catalogue_t *catalogue,
             uint32_t currentIndex, uint64_t identity, const char *title,
             const uint16_t *recent, uint32_t recentCount,
             home_flow_callbacks_t callbacks) {
    uint32_t i, j;
    memset(f, 0, sizeof(*f));
    f->catalogue = catalogue;
    f->callbacks = callbacks;
    f->view = HF_BROWSE;
    f->lastView = HF_BROWSE;
    f->confirmReturnView = HF_BROWSE;
    f->currentIdentity = identity;
    f->currentIndex = currentIndex;
    if (catalogue && currentIndex < catalogue->entry_count) {
        f->browsePage = currentIndex / SHC_PAGE_ENTRIES;
        f->browseCursor = currentIndex % SHC_PAGE_ENTRIES;
    } else {
        f->currentIndex = UINT32_MAX;
    }
    if (title) {
        strncpy(f->currentTitle, title, sizeof(f->currentTitle) - 1u);
        f->currentTitle[sizeof(f->currentTitle) - 1u] = 0;
    }
    if (!catalogue || !recent) return;
    for (i = 0; i < recentCount && f->recentCount < HF_MAX_RECENT; ++i) {
        if (recent[i] >= catalogue->entry_count) continue;
        for (j = 0; j < f->recentCount; ++j)
            if (f->recentIndices[j] == recent[i]) break;
        if (j == f->recentCount) f->recentIndices[f->recentCount++] = recent[i];
    }
}

bool hf_restore_position(home_flow_t *f, hf_view_t view, uint32_t browseIndex, uint32_t recentCursor) {
    if (!f) return false;
    if (f->view != HF_BROWSE && f->view != HF_RECENT) return false;   /* never over a confirmation */
    if (view != HF_BROWSE && view != HF_RECENT) return false;
    /* Both rows are restored, each on its own validity, before either is made
     * active: Browse and Recent are companion contexts and switching views later
     * must find the other row where the player left it, not at the default. */
    bool any = false;
    if (f->catalogue && browseIndex < f->catalogue->entry_count) {
        f->browsePage = browseIndex / SHC_PAGE_ENTRIES;
        f->browseCursor = browseIndex % SHC_PAGE_ENTRIES;
        any = true;
    }
    if (f->recentCount && recentCursor < f->recentCount) {
        f->recentCursor = recentCursor;
        any = true;
    }
    /* Recent can only be made active if it has entries; otherwise stay in Browse. */
    if (view == HF_RECENT && !f->recentCount) view = HF_BROWSE;
    if (!any && view == f->view) return false;
    f->view = view;
    f->lastView = view;
    f->confirmReturnView = view;
    disarm_touch(f);
    ensure_selection(f);   /* same settling a move performs: loads the page and focuses */
    return any;
}

void hf_enter(home_flow_t *f, uint16_t heldKeys) {
    hf_view_t target;
    if (!f) return;
    cancel_validation(f);
    cancel_page(f);
    clear_candidate(f);
    f->active = true;
    f->sleeping = false;
    f->inputGate = heldKeys != 0;
    target = f->lastView;
    f->view = target;
    emit(f, HF_EV_VIEW, (uint32_t)target);
    if (target == HF_BROWSE || target == HF_RECENT) ensure_selection(f);
}

void hf_release(home_flow_t *f, uint16_t heldKeys) {
    if (f && !heldKeys) f->inputGate = false;
}

void hf_lid_close(home_flow_t *f) {
    if (!f || !f->active || f->sleeping) return;
    f->sleeping = true;
    cancel_validation(f);
    cancel_page(f);
    cancel_preview(f);
    disarm_touch(f);
    emit(f, HF_EV_SLEEP, 0);
}

void hf_lid_wake(home_flow_t *f, uint16_t heldKeys) {
    if (!f || !f->active || !f->sleeping) return;
    f->sleeping = false;
    f->inputGate = heldKeys != 0;
    emit(f, HF_EV_WAKE, 0);
    if (f->view == HF_BROWSE || f->view == HF_RECENT) ensure_selection(f);
}

void hf_action(home_flow_t *f, hf_action_t action, uint16_t heldKeys) {
    bool moved;
    if (!f || !f->active || f->sleeping || action == HF_NONE) return;
    if (f->inputGate) {
        if (!heldKeys) f->inputGate = false;
        return;
    }
    if (action == HF_RESUME || action == HF_TOUCH_RESUME || action == HF_HOME_KEY) {
        resume_game(f);
        return;
    }
    if (action == HF_B) {
        if (f->view == HF_SWITCH_CONFIRM || f->view == HF_CLOSE_CONFIRM)
            cancel_confirmation(f);
        else resume_game(f);
        return;
    }
    if (f->view == HF_SWITCH_CONFIRM || f->view == HF_CLOSE_CONFIRM) {
        if (action == HF_LEFT || action == HF_UP ||
            action == HF_RIGHT || action == HF_DOWN) {
            hf_confirm_choice_t choice = (action == HF_RIGHT || action == HF_DOWN)
                                           ? HF_CONFIRM_ACCEPT : HF_CONFIRM_CANCEL;
            if (choice != f->confirmChoice) {
                f->confirmChoice = choice;
                emit(f, HF_EV_CONFIRM_CHOICE, (uint32_t)choice);
            }
        } else if (action == HF_A) {
            if (f->confirmChoice == HF_CONFIRM_CANCEL) cancel_confirmation(f);
            else request_revalidation(f);
        }
        return;
    }
    if (f->view != HF_BROWSE && f->view != HF_RECENT) return;
    if (action == HF_TOUCH_RECENT) {
        set_stable_view(f, HF_RECENT);
        return;
    }
    if (action == HF_TOUCH_BROWSE) {
        set_stable_view(f, HF_BROWSE);
        return;
    }
    if (action == HF_TOUCH_CLOSE) {
        enter_close_confirmation(f);
        return;
    }
    if (action == HF_TOUCH_CANCEL) {
        disarm_touch(f);
        return;
    }
    if (action == HF_TOUCH_RELEASE) {
        disarm_touch(f);
        return;
    }
    if (f->view == HF_RECENT && !f->recentCount &&
        (action == HF_A || action == HF_TOUCH_ITEM)) {
        set_stable_view(f, HF_BROWSE);
        return;
    }
    if (action == HF_UP || action == HF_LEFT ||
        action == HF_RIGHT || action == HF_DOWN) {
        disarm_touch(f);
        moved = f->view == HF_BROWSE
                    ? move_browse(f, (action == HF_UP || action == HF_LEFT) ? -1 : 1)
                    : move_recent(f, (action == HF_UP || action == HF_LEFT) ? -1 : 1);
        if (moved) ensure_selection(f);
        else emit(f, HF_EV_BOUNDARY, 0);
        return;
    }
    if (action == HF_TOUCH_ITEM) {
        focus_loaded(f);
        if (f->candidateValid) {
            f->touchArmed = true;
            f->touchIdentity = f->candidateIdentity;
        }
        return;
    }
    if (action == HF_A) enter_switch_confirmation(f);
}

void hf_page_complete(home_flow_t *f, uint32_t generation,
                      shc_status_t status, const shc_page_t *page) {
    uint32_t expected, first, i;
    if (!f || !f->pagePending || generation != f->pageGeneration) return;
    f->pagePending = false;
    if (status != SHC_OK || !page) {
        invalidate_loaded_page(f);
        emit(f, HF_EV_ERROR, (uint32_t)(status == SHC_OK ? -SHC_ERR_READ : -status));
        return;
    }
    expected = expected_page_items(f, f->pendingPage);
    if (page->page_index != f->pendingPage || page->page_count != page_count(f) ||
        page->item_count != expected || page->item_count > SHC_PAGE_ENTRIES) {
        invalidate_loaded_page(f);
        emit(f, HF_EV_ERROR, (uint32_t)-SHC_ERR_FORMAT);
        return;
    }
    first = f->pendingPage * SHC_PAGE_ENTRIES;
    for (i = 0; i < page->item_count; ++i) {
        const shc_page_item_t *item = &page->items[i];
        uint32_t j;
        if (item->catalogue_index != first + i || !item->identity ||
            item->game_id[4] != 0 || item->label[0] == 0 ||
            !memchr(item->label, 0, sizeof(item->label))) {
            invalidate_loaded_page(f);
            emit(f, HF_EV_ERROR, (uint32_t)-SHC_ERR_FORMAT);
            return;
        }
        for (j = 0; j < 4; ++j)
            if (!((item->game_id[j] >= 'A' && item->game_id[j] <= 'Z') ||
                  (item->game_id[j] >= '0' && item->game_id[j] <= '9'))) {
                invalidate_loaded_page(f);
                emit(f, HF_EV_ERROR, (uint32_t)-SHC_ERR_FORMAT);
                return;
            }
    }
    f->pageData = *page;
    f->loadedPage = f->pendingPage;
    f->pageReady = true;
    f->logicalItemCount = f->view == HF_RECENT ? f->recentCount : page->item_count;
    focus_loaded(f);
}

void hf_preview_complete(home_flow_t *f, uint32_t generation, bool usable) {
    if (!f || !f->previewPending || generation != f->previewGeneration) return;
    f->previewPending = false;
    if (!usable) emit(f, HF_EV_ERROR, 1);
}

void hf_revalidation(home_flow_t *f, hf_validation_kind_t kind,
                     uint32_t generation, bool valid) {
    hf_validation_kind_t expected;
    if (!f || !f->validationPending || generation != f->validationGeneration) return;
    expected = f->view == HF_SWITCH_CONFIRM ? HF_VALIDATE_SWITCH : HF_VALIDATE_CLOSE;
    if ((f->view != HF_SWITCH_CONFIRM && f->view != HF_CLOSE_CONFIRM) || kind != expected)
        return;
    f->validationPending = false;
    if (!valid || (kind == HF_VALIDATE_SWITCH &&
                   (!f->candidateValid || f->candidateIdentity != f->validationIdentity))) {
        if (kind == HF_VALIDATE_SWITCH) f->candidateValid = false;
        f->confirmChoice = HF_CONFIRM_CANCEL;
        emit(f, HF_EV_CONFIRM_CHOICE, HF_CONFIRM_CANCEL);
        emit(f, HF_EV_ERROR, 2);
        return;
    }
    f->active = false;
    f->inputGate = true;
    if (kind == HF_VALIDATE_CLOSE) emit(f, HF_EV_COMMIT_CLOSE, 0);
    else emit(f, HF_EV_COMMIT_SWITCH, f->candidateIndex);
}

hf_view_t hf_view(const home_flow_t *f) { return f ? f->view : HF_BROWSE; }
uint32_t hf_page_index(const home_flow_t *f) {
    return f && f->view == HF_BROWSE ? f->browsePage : 0;
}
uint32_t hf_cursor(const home_flow_t *f) {
    if (!f) return 0;
    return f->view == HF_RECENT ? f->recentCursor : f->browseCursor;
}
uint32_t hf_item_count(const home_flow_t *f) { return f ? f->logicalItemCount : 0; }
uint32_t hf_page_generation(const home_flow_t *f) { return f ? f->pageGeneration : 0; }
uint32_t hf_preview_generation(const home_flow_t *f) { return f ? f->previewGeneration : 0; }
uint32_t hf_validation_generation(const home_flow_t *f) { return f ? f->validationGeneration : 0; }
uint64_t hf_candidate_identity(const home_flow_t *f) {
    return f && f->candidateValid ? f->candidateIdentity : 0;
}
bool hf_is_loading(const home_flow_t *f) {
    return f && (f->pagePending || f->previewPending || f->validationPending);
}
bool hf_is_active(const home_flow_t *f) { return f && f->active; }
bool hf_is_sleeping(const home_flow_t *f) { return f && f->sleeping; }
hf_confirm_choice_t hf_confirm_choice(const home_flow_t *f) {
    return f ? f->confirmChoice : HF_CONFIRM_CANCEL;
}

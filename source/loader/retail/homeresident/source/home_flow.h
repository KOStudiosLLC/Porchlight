#ifndef HOME_FLOW_H
#define HOME_FLOW_H

#include <stdbool.h>
#include <stdint.h>
#include "suspend_catalogue.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HF_MAX_RECENT 20u

typedef enum { HF_BROWSE, HF_RECENT, HF_SWITCH_CONFIRM, HF_CLOSE_CONFIRM } hf_view_t;
typedef enum {
    HF_NONE, HF_HOME_KEY, HF_UP, HF_DOWN, HF_LEFT, HF_RIGHT, HF_A, HF_B,
    HF_TOUCH_RECENT, HF_TOUCH_BROWSE, HF_TOUCH_RESUME, HF_TOUCH_CLOSE,
    HF_TOUCH_ITEM, HF_RESUME, HF_TOUCH_RELEASE, HF_TOUCH_CANCEL
} hf_action_t;
typedef enum { HF_CONFIRM_CANCEL, HF_CONFIRM_ACCEPT } hf_confirm_choice_t;
typedef enum { HF_VALIDATE_SWITCH, HF_VALIDATE_CLOSE } hf_validation_kind_t;
typedef enum {
    HF_EV_VIEW, HF_EV_FOCUS, HF_EV_RESUME, HF_EV_CONFIRM_SWITCH,
    HF_EV_CONFIRM_CLOSE, HF_EV_CONFIRM_CHOICE, HF_EV_CANCEL, HF_EV_BOUNDARY,
    HF_EV_PAGE_REQUEST, HF_EV_PAGE_CANCEL, HF_EV_PREVIEW_REQUEST,
    HF_EV_PREVIEW_CANCEL, HF_EV_REVALIDATE, HF_EV_COMMIT_SWITCH,
    HF_EV_COMMIT_CLOSE, HF_EV_SLEEP, HF_EV_WAKE, HF_EV_ERROR
} hf_event_t;

typedef struct home_flow home_flow_t;
typedef struct {
    void (*event)(void *context, hf_event_t event, uint32_t value);
    void (*request_page)(void *context, uint32_t page, uint32_t generation);
    void (*cancel_page)(void *context, uint32_t generation);
    void (*request_preview)(void *context, uint32_t catalogue_index,
                            uint64_t identity, uint32_t generation);
    void (*cancel_preview)(void *context, uint32_t generation);
    void (*request_revalidation)(void *context, hf_validation_kind_t kind,
                                 uint64_t identity, uint32_t generation);
    void *context;
} home_flow_callbacks_t;

struct home_flow {
    const shc_catalogue_t *catalogue;
    home_flow_callbacks_t callbacks;
    hf_view_t view, lastView, confirmReturnView;
    hf_confirm_choice_t confirmChoice;
    uint32_t browsePage, browseCursor, recentCursor, recentCount;
    uint16_t recentIndices[HF_MAX_RECENT];
    /* One physical catalogue page. Recent cursors are logical and must be
     * resolved through hf_selected_item(), never indexed into this directly. */
    shc_page_t pageData;
    uint32_t loadedPage, pendingPage, logicalItemCount;
    uint32_t pageGeneration, previewGeneration, validationGeneration;
    uint64_t currentIdentity, candidateIdentity, validationIdentity;
    uint32_t currentIndex, candidateIndex;
    char currentTitle[128];
    bool active, sleeping, inputGate;
    bool pagePending, pageReady, previewPending, validationPending;
    /* An issued generation owns media until cancelled, even after loading. */
    bool previewIssued;
    bool candidateValid, touchArmed;
    uint64_t touchIdentity;
};

void hf_init(home_flow_t *, const shc_catalogue_t *, uint32_t currentIndex,
             uint64_t currentIdentity, const char *,
             const uint16_t *recentIndices, uint32_t recentCount,
             home_flow_callbacks_t);
void hf_enter(home_flow_t *, uint16_t heldKeys);
/* Restore a previously remembered browsing position. This is the only way to
 * open Home somewhere other than the suspended game, because hf_init's
 * currentIndex also marks which game is suspended and must keep doing so.
 * Both the Browse and the Recent cursor are restored, each on its own validity,
 * so the companion row is not lost; the view is then selected, falling back to
 * Browse if Recent has no entries. Rejects a non-library view or a flow that is
 * not idle in a library view, and reports whether any cursor took effect. */
bool hf_restore_position(home_flow_t *, hf_view_t view, uint32_t browseIndex, uint32_t recentCursor);
void hf_action(home_flow_t *, hf_action_t action, uint16_t heldKeys);
void hf_release(home_flow_t *, uint16_t heldKeys);
void hf_lid_close(home_flow_t *);
void hf_lid_wake(home_flow_t *, uint16_t heldKeys);
void hf_page_complete(home_flow_t *, uint32_t generation, shc_status_t,
                      const shc_page_t *);
void hf_preview_complete(home_flow_t *, uint32_t generation, bool usable);
void hf_revalidation(home_flow_t *, hf_validation_kind_t, uint32_t generation,
                     bool valid);

hf_view_t hf_view(const home_flow_t *);
uint32_t hf_page_index(const home_flow_t *);
uint32_t hf_cursor(const home_flow_t *);
/* Logical selectable count. In Recent it may exceed the one loaded catalogue
 * page; use hf_selected_item(), never pageData.items[hf_cursor()]. */
uint32_t hf_item_count(const home_flow_t *);
uint32_t hf_page_generation(const home_flow_t *);
uint32_t hf_preview_generation(const home_flow_t *);
uint32_t hf_validation_generation(const home_flow_t *);
uint64_t hf_candidate_identity(const home_flow_t *);
const shc_page_item_t *hf_selected_item(const home_flow_t *);
bool hf_is_loading(const home_flow_t *);
bool hf_is_active(const home_flow_t *);
bool hf_is_sleeping(const home_flow_t *);
hf_confirm_choice_t hf_confirm_choice(const home_flow_t *);

#ifdef __cplusplus
}
#endif
#endif

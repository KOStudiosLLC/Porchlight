/* Pure exit validation, shared by the supervisor and its host controls.
 * Context comes from the supervisor, never the guest-writable boot block. */
#ifndef HOME_EXIT_H
#define HOME_EXIT_H
#include <stddef.h>
#include "homeGuestAbi.h"
#include "home_switch.h"
typedef struct HsvExitPlan { uint32_t code, refuse; } HsvExitPlan;
/* A Home resume chord can reuse the opening chord. It still must be fully
 * released before the paused game's hotkey gate resumes. */
static inline uint32_t hsvResumeKeysUp(uint32_t held, uint32_t atPause, uint32_t homeKeys) {
    const uint32_t gameKeys = 0x1FFFu; /* buttons, X/Y, pen; exclude hinge */
    return !(held & ((~atPause & gameKeys) | (homeKeys & gameKeys)));
}
static inline uint32_t hsvExitCheck(const HomeGuestExit *r) {
    const uint8_t *p = (const uint8_t *)r;
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < offsetof(HomeGuestExit, check); ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}
#ifndef HSV_EXIT_PLAN_KIND
#define HSV_EXIT_PLAN_KIND inline
#endif
static HSV_EXIT_PLAN_KIND HsvExitPlan hsvExitPlan(uint32_t code, const HomeGuestExit *r,
                                    uint32_t endsReady, uint32_t mutexHeld,
                                    uint32_t saveAge, const char gameCode[4], uint32_t session) {
    HsvExitPlan p = { HGA_EXIT_RESUME, 0 };
    /* Faults and old guests resume without reading an optional record. */
    if (code == HGA_EXIT_RESUME || (code & 0x80000000u)) return p;
    p.refuse = HGA_XR_RECORD;
    if (code > HGA_EXIT_RESET || !r || r->magic != HGA_EXIT_MAGIC || r->code != code ||
        r->check != hsvExitCheck(r) || (r->flags & ~HGA_XF_MAIN_SCREEN) || r->mainScreen > 2u ||
        (r->flags && code != HGA_EXIT_RESET) || (!r->flags && r->mainScreen) ||
        r->holdTop != 0x7FFFu || r->holdBottom != 0x7FFFu) return p;
    if (!session || r->reserved[0] != session) return p;
    if (r->reserved[8] >> 24) return p;   /* reserved[1] and on: a name that ends in them, or zeros (home_next.h) */
    if (!mutexHeld) { p.refuse = HGA_XR_NO_MUTEX; return p; }
    if (saveAge < 60u) { p.refuse = HGA_XR_SAVE_OPEN; return p; }
    if (r->fsClean != 1u) { p.refuse = HGA_XR_FS; return p; }
    if (code == HGA_EXIT_SWITCH && (!gameCode ||
        !homeSwitchValid((const HomeSwitchRequest *)(const void *)r->launch, gameCode))) {
        p.refuse = HGA_XR_SWITCH; return p;
    }
    if (!endsReady) { p.refuse = HGA_XR_UNSUPPORTED; return p; }
    p.code = code; p.refuse = 0; return p;
}
#endif

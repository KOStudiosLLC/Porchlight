#pragma once
/* launchSteps.h - the steps of starting a program, for the two .nds loaders, which the menu, Settings and the manual share.
 *
 * The menu's top-screen sprites and their memory go before the hand-over and come back when a start fails before it
 * (navHudLayer.h). Settings and the manual have no such layer. A part of one's own is asked at each step (navHooks.h). */
#include "common/navHooks.h"

#ifdef __cplusplus
extern "C" {
#endif
#if CURRENT_SCREEN_MODE == 3
void hudLayerSuspend(void);
void hudLayerResume(void);
#endif
#ifdef __cplusplus
}
#endif

#define LAUNCH_REFUSED 16   /* the error of a start that was refused before anything was handed over */

#if NAV_HOOKS && !defined(HOME_GUEST)
#define NAV_REFUSES 1
#else
#define NAV_REFUSES 0        /* nothing here refuses a start */
#endif

static inline void launchBegin(void) {
#if CURRENT_SCREEN_MODE == 3
	hudLayerSuspend();
#endif
	navHookLaunchBegin();
}
static inline int launchRefused(void) { return navHookLaunchRefused(); }
/* The last moment before the loader masks interrupts and takes the video memory. */
static inline void launchCommit(void) { navHookLaunchCommit(); }
/* A start that failed before that: the menu carries on. Returns the error. */
static inline int launchFailed(int error) {
#if CURRENT_SCREEN_MODE == 3
	if (error) hudLayerResume();
#endif
	navHookLaunchFailed();
	return error;
}

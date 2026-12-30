#pragma once
/* Something is started from the menu: a new version that is on trial has shown that it works (source/porchlight). Nothing in every other program. */
#if PORCH_UPDATES && !defined(HOME_GUEST)
#ifdef __cplusplus
extern "C"
#endif
void porchUpdatesStart(void);
static inline void porchLaunchBegins(void) { porchUpdatesStart(); }
#else
static inline void porchLaunchBegins(void) {}
#endif

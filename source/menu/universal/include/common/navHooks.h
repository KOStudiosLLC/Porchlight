#pragma once
/* navHooks.h - the places where a build of one's own may add a part to the menu.
 *
 * The menu has no such part, and without NAV_HOOKS every call below is empty: nothing is compiled, linked or shown,
 * and Home, Settings and the manual never have one. `make NAV_HOOKS=<folder>` (relative to arm9 and arm7) takes
 * <folder>/hooks9.mk and hooks7.mk into the two Makefiles; the part defines these functions. C and C++. */
#include <stdint.h>

#if NAV_HOOKS && !defined(HOME_GUEST)
#ifdef __cplusplus
extern "C" {
#endif
#ifdef ARM7
void navHook7Start(void);                /* after the messages between the processors are set up */
void navHook7Services(void);             /* after the sound service started, before Maxmod */
void navHook7Frame(uint32_t vblanks);    /* once a frame, from the main loop */
unsigned navHook7Busy(void);             /* the lid is shut: not 0 = the console cannot stop yet */
#else
void navHookStart(void);                 /* once, before the settings are read */
void navStartAt(const char *place);      /* before the first page (main.cpp): one line in preview.log, on the card at once, so that a start that stands still names its place */
void navHookFrame(void);                 /* every pass of bgOperations(); may be called more than once a frame */
void navHookChanged(void);               /* the list, the page or the selection is another one */
void navHookStandsOn(int tile);          /* every pass while the row is read: the tile the frame stands on, from 1; 0 = none */
void navHookDialog(void);                /* a dialog took the screen */
/* Keys. The owner's are in pressed and held already; the part may add its own, and says afterwards which they were. */
void navHookKeys(uint32_t physicalHeld, int *pressed, int *held);
uint32_t navHookOtherKeys(void);
void navHookCarry(int active);           /* the owner lifted an entry (1), or let it go (0) */
/* L+R held together (NavArb::ActHookHold, live with NavArb::FHookHold). */
int navHookHoldLive(void);
void navHookHoldRing(unsigned ring);     /* 0 none, 1..256 */
void navHookHoldDone(void);
/* Starting a program (common/launchSteps.h). */
void navHookLidShut(void);               /* the lid is shut and navHook7Busy() is not 0: let go; called again until it is */
void navHookLaunchBegin(void);
int navHookLaunchRefused(void);          /* asked right after: 1 = not now, the menu carries on */
void navHookLaunchCommit(void);
void navHookLaunchFailed(void);
void navHookReport(void *file);          /* lines of its own in the open log */
void navHookVBlankBeforePreview(void);   /* VBlank interrupt: before a preview's page flip */
void navHookVBlank(void);                /* VBlank interrupt: after the top screen's sprites are committed */
/* The status bar: something of its own between the clock and the battery, and left of the date. */
int navHookBarWidth(void);               /* pixels it needs between clock and battery */
void navHookBarPrepare(int dateLeft, int profileRight, int itemX, int shown);
uint32_t navHookBarKey(void);            /* changes when a pixel of it would */
void navHookBarDraw(uint16_t *rows, int height);
void navHookBarQueued(void);
void navHookBarVBlank(void);
void navHookBarLid(int black);
#endif
#ifdef __cplusplus
}
#endif

#else
#ifdef ARM7
static inline void navHook7Start(void) {}
static inline void navHook7Services(void) {}
static inline void navHook7Frame(uint32_t vblanks) { (void)vblanks; }
static inline unsigned navHook7Busy(void) { return 0; }
#else
static inline void navHookStart(void) {}
static inline void navStartAt(const char *place) { (void)place; }
static inline void navHookFrame(void) {}
static inline void navHookChanged(void) {}
static inline void navHookStandsOn(int tile) { (void)tile; }
static inline void navHookDialog(void) {}
static inline void navHookKeys(uint32_t physicalHeld, int *pressed, int *held) { (void)physicalHeld; (void)pressed; (void)held; }
static inline uint32_t navHookOtherKeys(void) { return 0; }
static inline void navHookCarry(int active) { (void)active; }
static inline int navHookHoldLive(void) { return 0; }
static inline void navHookHoldRing(unsigned ring) { (void)ring; }
static inline void navHookHoldDone(void) {}
static inline void navHookLidShut(void) {}
static inline void navHookLaunchBegin(void) {}
static inline int navHookLaunchRefused(void) { return 0; }
static inline void navHookLaunchCommit(void) {}
static inline void navHookLaunchFailed(void) {}
static inline void navHookReport(void *file) { (void)file; }
static inline void navHookVBlankBeforePreview(void) {}
static inline void navHookVBlank(void) {}
static inline int navHookBarWidth(void) { return 0; }
static inline void navHookBarPrepare(int dateLeft, int profileRight, int itemX, int shown) { (void)dateLeft; (void)profileRight; (void)itemX; (void)shown; }
static inline uint32_t navHookBarKey(void) { return 0; }
static inline void navHookBarDraw(uint16_t *rows, int height) { (void)rows; (void)height; }
static inline void navHookBarQueued(void) {}
static inline void navHookBarVBlank(void) {}
static inline void navHookBarLid(int black) { (void)black; }
#endif
#endif

#ifndef HOME_NEXT_H
#define HOME_NEXT_H
/* A game that only the console's restart can start (a DSi enhanced one), chosen in a Home whose game is closed: the restart opens this
 * loader itself, not the menu.
 *
 * Home leaves on the card what the menu would leave for this loader: the settings' text and the game's scene (HomeNext). In its request, an ordinary
 * Switch (home_switch.h), behind "the voice has been heard" and before the paper's four bytes: which loader, its complement, and the sum
 * of that file. And in its exit record, in the eight spare words before the request (HomeGuestExit.reserved[1] and on), the name of the file that is to
 * open, as it lies under /_nds/, with its end: the supervisor writes it over the menu's in the restart's record (sv_main.c, endHold), if the restart opens
 * the menu itself. The loader takes the file if its sum is the request's, and the request is done. Else (the power went while it was written, another
 * card) it opens the menu, for which the request is a Switch like any other.
 *
 * A supervisor that knows the name says HGA_BOOT_NAMES; one from before would refuse the exit. A loader that knows the file has version 1 or more
 * in its header (pack.sh). Home looks at both before it asks. */
#include "home_switch.h"

#define HGA_BOOT_NAMES     (1u << 30)    /* with HGA_BOOT_PAGES (homeGuestAbi.h) */
#define HOME_NEXT_NAME     32u           /* bytes, the last one 0 */

#define HOME_NEXT_FILE     "sd:/_nds/nds-bootstrap/home/next.bin"
#define HOME_NEXT_MAGIC    0x3154584Eu   /* "NXT1" */
#define HOME_NEXT_NIGHTLY  'N'           /* /_nds/nds-bootstrap-nightly.nds */
#define HOME_NEXT_RELEASE  'R'
#define HOME_NEXT_AT       (HOME_SWITCH_PAPER_AT - 6u)
#define HOME_NEXT_SCENE    564u          /* WaitBlock (waitscene.h) */
typedef struct {
    uint32_t magic, bytes;               /* bytes: of the whole file, the text with it */
    uint32_t lights;                     /* 'LT', then the power chip's registers 0x30 (WiFi) and 0x63 (power light); 0: they stay */
    uint32_t reserved;
    uint8_t  scene[HOME_NEXT_SCENE];     /* or zeros: it has none */
    HomeStartFile start;                 /* its magic, bytes, sum, keeps and text */
} HomeNext;
#define HOME_NEXT_ROOM     (sizeof(HomeNext) + HOME_START_ROOM)
#define HOME_NEXT_LIGHTS   0x4C540000u

static inline void homeNextSet(HomeSwitchRequest *r, int which, uint32_t sum) {
    uint8_t *p = (uint8_t *)r->path + HOME_NEXT_AT;
    if (r->pathBytes >= HOME_NEXT_AT - 2u) return;
    p[0] = (uint8_t)which; p[1] = (uint8_t)~which;
    for (unsigned i = 0; i < 4u; ++i) p[2 + i] = (uint8_t)(sum >> (8u * i));
}
/* 0: the menu, as ever. (A request that is no start has its 'T' two bytes before, home_then.h.) */
static inline int homeNext(const HomeSwitchRequest *r, uint32_t *sum) {
    const uint8_t *p = (const uint8_t *)r->path + HOME_NEXT_AT;
    if (r->pathBytes >= HOME_NEXT_AT - 2u || p[-2] == 'T' || (uint8_t)(p[0] ^ p[1]) != 0xFFu || (p[0] != HOME_NEXT_NIGHTLY && p[0] != HOME_NEXT_RELEASE)) return 0;
    if (sum) *sum = p[2] | (uint32_t)p[3] << 8 | (uint32_t)p[4] << 16 | (uint32_t)p[5] << 24;
    return p[0];
}
#ifdef HOME_NEXT_TAKES   /* the loader's own */
/* The request that a restart has just carried here, or 0. */
static inline HomeSwitchRequest *homeNextAsked(void) {
    HomeSwitchRequest *const r = (HomeSwitchRequest *)HOME_SWITCH_HANDOFF;
    const volatile uint32_t *const word = (const volatile uint32_t *)0x02000000u;
    return (word[0] & HOME_SWITCH_BOOT_BIT) && word[1] == 0x54455352u && homeSwitchValid(r, 0) && homeNext(r, 0) ? r : 0;
}
#endif
#endif

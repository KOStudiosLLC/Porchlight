#ifndef HOME_SWITCH_CONSUMER_H
#define HOME_SWITCH_CONSUMER_H
/* Reference consumer for the launcher side of a confirmed Home switch.
 *
 * Not used by nds-bootstrap itself. It is the exact reading the launcher's first
 * stage after the reboot should do (TWiLight Menu++ title/arm9 titleMode, before
 * it rewrites 0x02000004 or reads TWLCFG over 0x02000000). Pass the reboot area,
 * (void *)0x02000000 on the console.
 *
 * Returns 1 and the target path ("sd:/....nds") only when the reboot word says
 * 'RSET' and carries HOME_SWITCH_BOOT_BIT and the record is valid. The bit and the
 * record are cleared either way, so a request is acted on at most once. With 0,
 * the launcher proceeds exactly as today: bit 2 ("skip last-run game") is still
 * set by the loader return, so it opens its menu. */
#include "home_switch.h"
#include <string.h>

static inline int homeSwitchConsume(void *rebootArea, char path[HOME_SWITCH_PATH_BYTES]) {
    uint32_t *w = (uint32_t *)rebootArea;
    path[0] = 0;
    if (w[1] != 0x54455352u || !(w[0] & HOME_SWITCH_BOOT_BIT)) return 0;   /* 'RSET' */
    w[0] &= ~HOME_SWITCH_BOOT_BIT;
    HomeSwitchRequest *r = (HomeSwitchRequest *)((uint8_t *)rebootArea + (HOME_SWITCH_HANDOFF - 0x02000000u));
    const int ok = homeSwitchValid(r, NULL);
    if (ok) memcpy(path, r->path, (size_t)r->pathBytes + 1u);
    r->magic = 0;
    return ok;
}

#endif

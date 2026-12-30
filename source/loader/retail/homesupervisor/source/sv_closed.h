/* The only extra range offered after a Close. No guest-supplied addresses.
 * Called with the supervisor map loaded. See closedOpen() for publication. */
#ifndef SV_CLOSED_H
#define SV_CLOSED_H
#include "sv_window.h"
#include "home_exit.h"

/* Same validator as the eventual exit, plus the stricter rule for staying
 * inside Home. All arguments except the sealed record belong to the supervisor. */
static inline bool svClosedAccept(const HomeGuestExit *r, bool hidden, uint32_t mutex,
                                  uint32_t age, uint32_t session)
{
    return !hidden && age == 0xFFFFFFFFu &&
           hsvExitPlan(HGA_EXIT_CLOSE, r, true, mutex, age, NULL, session).code == HGA_EXIT_CLOSE;
}

static inline uint32_t svClosedEnd(uint32_t dtcmVisit)
{
    const uint32_t dtcm = dtcmVisit & 0xFFFFF000u;
    if (dtcm >= HGA_CLOSED_END || dtcm + 0x4000u <= HGA_CLOSED_BASE) return HGA_CLOSED_END;
    return dtcm >= HGA_CLOSED_BASE + HGA_CLOSED_LEAST ? dtcm : 0;
}

/* The high heap reaches the top carve-out in both current builds. Fold
 * its 02C00000 bank into the main data region and use the recovered entry
 * to keep 02600000..027FFFFF read-only, even on DS where the exception
 * page inside it still needs uncached writes. Higher numbers win.
 * The new low space holds data and one page of Home's own code (menu: cold
 * page "folder"). The upper heap at 02C00000 is in the same region, and no
 * region is left to part them: it can run too from now on, which it could
 * not before. Nothing else changes for the upper heaps, the warm image, the
 * supervisor, the keeper and BIOS; no place gains a write. */
static inline bool svClosedMpu(uint32_t t[13])
{
#ifdef HSV_KEPT
    if (t[5] != SV_RGN(SV_WIN_HI2_BASE, 22) || t[3] != SV_RGN(HGA_SV_RESERVE_BASE, 21)) return false;
#else
    if (t[6] != SV_RGN(SV_WIN_HI2_BASE, 22) || t[3] != SV_RGN(SV_BIOS_PAGE, 12)) return false;
    t[6] = t[7];                         /* preserve the exact top carve-out */
    t[7] = t[3];                         /* exception page wins */
#endif
    t[3] = SV_RGN(0x02600000u, 21);     /* engine, tables, header */
    t[4] = SV_RGN(0x02800000u, 22);     /* Home image and supervisor */
    t[5] = SV_RGN(HGA_LENT_HI_BASE, 20); /* original high heap */
    t[8] = t[10] = 0x3Au;               /* data cache and buffer: 1,3,4,5 */
    t[9] = 0x3Au;                       /* instruction cache: 1,3,4,5 */
    t[11] = 0x15155511u;                /* RW: 0,1,5,7. RO: 2,3,4,6 */
    t[12] = 0x00111510u;                /* executable: BIOS, 1,3,4,5 */
    return true;
}
#endif

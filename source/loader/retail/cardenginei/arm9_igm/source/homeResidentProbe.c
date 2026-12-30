#if defined(HOME_RESIDENT_PROOF) && !defined(B4DS)
#include "home_resident.h"
#ifdef HOME_DISPLAY_PROOF
#include "home_display_probe.h"
#endif
#ifdef HOME_THEMED
#include "home_pack.h"
#endif

_Static_assert(offsetof(HomeResidentProof, status) == 36, "payload ABI");
_Static_assert(offsetof(HomeResidentProof, entries) == 40, "payload ABI");
_Static_assert(offsetof(HomeResidentProof, lastSp) == 48, "payload ABI");
_Static_assert(offsetof(HomeResidentProof, stackLow) == 52, "payload ABI");

#include "home_diag.h"

#if defined(__arm__) && !defined(HOME_DISPLAY_HOST_TEST)
#define HOME_ARENA_SCAN_DECL __attribute__((target("thumb"), noinline))
#else
#define HOME_ARENA_SCAN_DECL
#endif
#include "home_arena_scan.h"


/* Called before the old IGM takes display ownership. Deliberately expensive
 * full-arena validation measures ownership, not final Home entry latency. */
#if defined(__arm__) && !defined(HOME_DISPLAY_HOST_TEST)
__attribute__((target("thumb"), noinline))
#endif
void homeResidentProbe(void) {
    const unsigned hdiagT0 = hdiagNow();
    volatile HomeResidentProof *p = (void *)HOME_RESIDENT_BASE;

    if (!homeResidentDescriptorValid(p)) { hdiagDur(HDIAG_D_RESIDENT, hdiagT0); return; }
    if (p->status != HOME_RESIDENT_READY && p->status != HOME_RESIDENT_RETURNED) { hdiagDur(HDIAG_D_RESIDENT, hdiagT0); return; }
    if (homeResidentHash((void *)p->entry, p->payloadBytes) != p->payloadHash) {
        p->status = HOME_RESIDENT_BAD_CODE; ++p->failures; hdiagDur(HDIAG_D_RESIDENT, hdiagT0); return;
    }
    if (!homeArenaGuardsIntact()) {
        p->status = HOME_RESIDENT_BAD_GUARD; ++p->failures; hdiagDur(HDIAG_D_RESIDENT, hdiagT0); return;
    }
    ++p->guardChecks;
    /* No MPU or cache policy changes: execution is tested under the existing
     * paused-game mapping. Clean code was installed before game startup. */
    uint32_t (*entry)(volatile HomeResidentProof *, uint32_t) = (void *)p->entry;
    const uint32_t before = p->entries;
    const uint32_t result = entry(p, p->stackTop);
    if (result != 1 || p->status != HOME_RESIDENT_RETURNED ||
        p->entries != before + 1 || p->lastSp != HOME_RESIDENT_STACK_TOP - 256 ||
        p->stackLow != p->lastSp) {
        p->status = HOME_RESIDENT_BAD_RETURN; ++p->failures; hdiagDur(HDIAG_D_RESIDENT, hdiagT0); return;
    }
    /* The combined Home path immediately enters homeDisplayProbe. Keep its
     * LATER scan, before reveal, instead of reusing an earlier scan result.
     * The intervening code touches only excluded owned regions (proof and
     * display evidence, saved display state) and the key mailbox. Even an
     * unexpected intervening writer is caught by that retained later scan.
     * Standalone resident and diagnostic builds retain this assertion. */
#if !defined(HOME_DISPLAY_PROOF) || defined(HOME_DIAG_ENTRY_TIMING)
    if (!homeArenaGuardsIntact()) { p->status = HOME_RESIDENT_BAD_GUARD; ++p->failures; }
    else ++p->guardChecks;
#endif
    hdiagDur(HDIAG_D_RESIDENT, hdiagT0);
}
#endif

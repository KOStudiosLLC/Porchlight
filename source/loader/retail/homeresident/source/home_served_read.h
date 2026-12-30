#ifndef HOME_SERVED_READ_H
#define HOME_SERVED_READ_H
/* Served SD reads while the game is suspended (HOME_SERVED_READ).
 *
 * The payload asks the ARM7 for bounded reads of the one file the loader
 * allowlisted at launch (conf_sd.cpp setHomeCatalogue:
 * sd:/_nds/TWiLightMenu/extras/suspend-catalogue.shc), through the existing HCIO
 * protocol (home_catalogue_io.h). The ARM7 serves it on its own owned 1 KiB
 * stack (homeCatalogueIo.c / homeCatalogueStack.s, unchanged). Requests carry
 * an offset and a length of at most 128 bytes, never an address. One request is
 * in flight at a time, and nothing waits on it.
 *
 * What is read, and when:
 *   - each Home entry: the 64-byte file header, then a deliberate short read of
 *     the last 32 bytes (asking for 128), to exercise EOF;
 *   - each time the player moves the focus to another title: that title's
 *     24-byte catalogue entry, then its path string (at most 128 bytes), located
 *     from the served entry itself.
 * Every served byte is compared with the same bytes of the pack's baked
 * catalogue, which is built from the same file; this is telemetry, never shown.
 * A read in flight is completed (or given up after 60 frames) before any
 * Resume, Close, Switch or legacy hand-off is reported. */
#include <stdint.h>
#include "home_pack.h"
#include "home_catalogue_io.h"

_Static_assert(HOME_LAUNCH_OFFSET + sizeof(HomeLaunchRecord) <= HOME_CATALOGUE_IO_OFFSET,
               "the launch record and the served-read record share the menu image tail without overlap");

#define HOME_SERVED_READ_MAGIC 0x31525348u /* HSR1 */
enum { HSR_STEP_HEADER = 1, HSR_STEP_TAIL, HSR_STEP_ENTRY, HSR_STEP_PATH };

/* Telemetry, 256 bytes at HOME_SERVED_READ_BASE (guard-skipped BSS region). It
 * persists across Home entries of one boot, so repeated Home/Resume cycles
 * accumulate. */
typedef struct {
    uint32_t magic, version, bytes;
    uint32_t homeEntries;       /* hsrBegin with a valid record */
    uint32_t navigations;       /* focus moves by the player that asked for a title */
    uint32_t posted, completed;
    uint32_t statusCount[9];    /* by HomeCatalogueIoStatus (0..8) */
    uint32_t verified;          /* reads whose bytes equal the pack's */
    uint32_t mismatches;        /* OK/EOF reads whose bytes or length differ */
    uint32_t protocolErrors;    /* completion that broke the record's rules */
    uint32_t titlesVerified;    /* entry and path of one title both verified */
    uint32_t busySkips;         /* wanted to post but the mailbox was not MENU */
    uint32_t maxPendingPolls;   /* frames the longest request was in flight */
    uint32_t heldForAction;     /* frames a Resume/Close/Switch waited on a read */
    uint32_t abandoned;         /* reads given up after 60 frames at a hand-off */
    uint32_t lastStep, lastIndex, lastOffset, lastRequested, lastTransferred, lastStatus, lastHash, lastMatch;
    uint32_t fileBytes;         /* as the loader recorded it; 0 = file not staged */
    uint32_t reserved[31];
} HomeServedReadTelemetry;
_Static_assert(sizeof(HomeServedReadTelemetry) == 256, "served-read telemetry slot");

void hsrBegin(uint32_t ioRecord, uint32_t commandWord, const uint8_t *packShc, uint32_t packShcBytes);
void hsrWant(uint32_t catalogueIndex);   /* the player focused this title */
void hsrPoll(void);                       /* once per frame; never blocks */
int  hsrHoldForAction(void);              /* 1 while a hand-off must wait for a read */

#endif

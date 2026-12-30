#ifndef HOME_SWITCH_H
#define HOME_SWITCH_H
/* Confirmed game switch: the request that crosses the console reboot.
 *
 * Producer: the resident Home payload builds it in its arena slot after
 * validating the target against the pack's catalogue, before anything is
 * released. The ARM7 checks it again when it takes the SWCH command, against
 * the game that is actually running, and only then copies it to
 * HOME_SWITCH_HANDOFF and reboots through the existing loader return.
 *
 * Consumer: the launcher's first stage after the reboot (TWiLight Menu++
 * title/arm9 titleMode). When the reboot word at 0x02000000 carries
 * HOME_SWITCH_BOOT_BIT and homeSwitchValid() accepts the record, it launches
 * `path` through its ordinary last-run launch and clears `magic` so the switch
 * happens once. A launcher that does not know this bit sees an ordinary return
 * with "skip last-run game" set and opens its menu: the old game is never
 * restarted by mistake.
 *
 * Every field is little-endian and fixed-size; the whole record is 256 bytes. */
#include <stdint.h>

#define HOME_SWITCH_MAGIC     0x31575348u /* 'HSW1' */
#define HOME_SWITCH_VERSION   1u
#define HOME_SWITCH_BYTES     256u
#define HOME_SWITCH_PATH_BYTES 212u        /* "sd:/" + catalogue path + NUL */
#define HOME_SWITCH_COMMAND   0x48435753u /* 'SWCH': ARM9 -> ARM7 mailbox command */
#define HOME_SWITCH_REFUSED   0x4F4E5753u /* 'SWNO': ARM7 -> ARM9 in sharedAddr[3] */
#define HOME_SWITCH_HANDOFF   0x02000100u /* inside the reboot area the loader return already owns */
#define HOME_SWITCH_BOOT_BIT  (1u << 5)   /* in the reboot word at 0x02000000; bits 0-4 are the launcher's */

typedef struct {
    uint32_t magic;
    uint16_t version, bytes;
    uint32_t activeIdentityLo, activeIdentityHi; /* the suspended session being released */
    uint32_t targetIdentityLo, targetIdentityHi; /* captured when the confirmation opened */
    uint32_t targetIndex;                        /* catalogue index of the target */
    char     activeGameCode[4];                  /* checked by the ARM7 against the running game */
    char     targetGameCode[4];
    uint16_t pathBytes;                          /* strlen(path) */
    uint16_t flags;                              /* 0; reserved */
    char     path[HOME_SWITCH_PATH_BYTES];       /* "sd:/roms/....nds", NUL-terminated */
    uint32_t check;                              /* FNV-1a 32 over every byte before it */
} HomeSwitchRequest;
_Static_assert(sizeof(HomeSwitchRequest) == HOME_SWITCH_BYTES, "switch record ABI");

static inline uint32_t homeSwitchCheck(const HomeSwitchRequest *r) {
    const uint8_t *p = (const uint8_t *)r;
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < HOME_SWITCH_BYTES - 4u; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

/* Accepts only a complete, self-consistent record for an SD .nds path. When
 * runningGameCode is given (the ARM7's check), the record must also name that
 * game as the session being released. */
static inline int homeSwitchValid(const HomeSwitchRequest *r, const char *runningGameCode) {
    if (r->magic != HOME_SWITCH_MAGIC || r->version != HOME_SWITCH_VERSION || r->bytes != HOME_SWITCH_BYTES) return 0;
    if (r->flags != 0 || r->check != homeSwitchCheck(r)) return 0;
    const uint32_t n = r->pathBytes;
    if (n < 9u || n >= HOME_SWITCH_PATH_BYTES || r->path[n] != 0) return 0;
    for (uint32_t i = 0; i < n; ++i) if ((uint8_t)r->path[i] < 0x20u || r->path[i] == '\\') return 0;
    if (r->path[0] != 's' || r->path[1] != 'd' || r->path[2] != ':' || r->path[3] != '/') return 0;
    if (r->path[n - 4] != '.' || (r->path[n - 3] | 0x20) != 'n' || (r->path[n - 2] | 0x20) != 'd' || (r->path[n - 1] | 0x20) != 's') return 0;
    if (r->activeIdentityLo == r->targetIdentityLo && r->activeIdentityHi == r->targetIdentityHi) return 0;
    if (runningGameCode)
        for (uint32_t i = 0; i < 4u; ++i) if (r->activeGameCode[i] != runningGameCode[i]) return 0;
    return 1;
}

/* A start without the console's restart. Home has read all that the start needs and names the place in its own image that goes on from
 * here: in targetIndex, which is a small number otherwise. Once the ARM7 has taken the Switch (the game is released) the supervisor calls
 * that place, interrupts off, its own memory map on, both screens as Home left them; it never returns. The ARM7 is quiet by then and waits
 * for HOME_SWITCH_GO7 in the word at HOME_SWITCH_GO_AT: from there on the boot helper's bank is mapped to it, and it jumps there. */
#define HOME_SWITCH_GO_AT  0x02FFFE34u        /* where a program's ARM7 start is named; nothing starts in the VRAM */
#define HOME_SWITCH_GO7    0x06000000u
static inline uint32_t homeSwitchGo(const HomeSwitchRequest *r) { return r->targetIndex >> 24 == 2u ? r->targetIndex : 0u; }

/* The settings of such a start (nds-bootstrap.ini, whole). Home writes nothing to the card: it leaves them here, where the boot helper
 * clears nothing, and the first program writes the file before it reads it. */
#define HOME_START_AT      0x02002000u
#define HOME_START_ROOM    (0x2000u - 16u)
#define HOME_START_MAGIC   0x31494E48u        /* "HNI1" */
#define HOME_START_SCFG    0x93FFFB06u        /* the ARM7's SCFG_EXT as a start from the menu finds it. Here it is locked, and reads as 0 */
#define HOME_START_KEEPS_CHEATS  1u           /* what lies in _nds/nds-bootstrap/ for the next start is this game's: cheatData.bin, */
#define HOME_START_KEEPS_WIDE    2u           /* wideCheatData.bin, */
#define HOME_START_KEEPS_RATING  4u           /* esrb.bin. Else the first program removes it: it is the last game's */
typedef struct { uint32_t magic, bytes, sum, keeps; char text[]; } HomeStartFile;   /* sum: FNV-1a over the text */
static inline uint32_t homeStartSum(const char *p, uint32_t n) { uint32_t h = 2166136261u; while (n--) h = (h ^ (uint8_t)*p++) * 16777619u; return h; }

/* The paper of the target's scene (retail/waitscene/paper.h): what both screens show from Home's end to the first picture of
 * that scene. In the path's last four bytes, behind its end: upper and lower colour, each with bit 15. A producer that
 * knows none leaves them 0, a path that needs the room has none, and a consumer that does not look sees nothing new. */
#define HOME_SWITCH_PAPER_AT  (HOME_SWITCH_PATH_BYTES - 4u)
static inline int homeSwitchPaper(const HomeSwitchRequest *r, uint16_t two[2]) {
    const uint8_t *p = (const uint8_t *)r->path + HOME_SWITCH_PAPER_AT;
    if (r->pathBytes >= HOME_SWITCH_PAPER_AT || !(p[1] & p[3] & 0x80u)) return 0;
    two[0] = (uint16_t)(p[0] | (p[1] & 0x7Fu) << 8);
    two[1] = (uint16_t)(p[2] | (p[3] & 0x7Fu) << 8);
    return 1;
}
static inline void homeSwitchPaperSet(HomeSwitchRequest *r, const uint16_t two[2]) {
    uint8_t *p = (uint8_t *)r->path + HOME_SWITCH_PAPER_AT;
    if (r->pathBytes >= HOME_SWITCH_PAPER_AT) return;
    p[0] = (uint8_t)two[0]; p[1] = (uint8_t)(two[0] >> 8 | 0x80u);
    p[2] = (uint8_t)two[1]; p[3] = (uint8_t)(two[1] >> 8 | 0x80u);
}

#endif

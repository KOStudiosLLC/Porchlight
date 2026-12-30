#ifndef HOME_DISPLAY_PROBE_H
#define HOME_DISPLAY_PROBE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "home_resident.h"
#include "home_display_owner.h"

/* Opt-in native two-screen display transaction inside the reserved resident
 * arena (HOME_RESIDENT_PROOF). This is the diagnostic display milestone, not
 * the themed Home presentation ABI. Every byte of the 3 MiB arena outside the
 * descriptor, payload, dedicated stack and the three regions below remains a
 * canary guard that is scanned before each transaction. */
#define HOME_DISPLAY_FRAME_BYTES    98304u                     /* 256 x 192 RGB15 */
#define HOME_DISPLAY_FRAMES_BASE    (HOME_RESIDENT_BASE + 0x280000u) /* 0x02A80000 */
#define HOME_DISPLAY_FRAME_TOP      HOME_DISPLAY_FRAMES_BASE
#define HOME_DISPLAY_FRAME_BOTTOM   (HOME_DISPLAY_FRAMES_BASE + HOME_DISPLAY_FRAME_BYTES)
#define HOME_DISPLAY_FRAMES_BYTES   (2u * HOME_DISPLAY_FRAME_BYTES) /* 0x30000 */
#define HOME_DISPLAY_SCRATCH_BASE   (HOME_DISPLAY_FRAMES_BASE + HOME_DISPLAY_FRAMES_BYTES) /* 0x02AB0000 */
#define HOME_DISPLAY_SCRATCH_BYTES  263168u                    /* 0x40400: 2 banks + sub OAM */
#define HOME_DISPLAY_EVIDENCE_BASE  (HOME_DISPLAY_SCRATCH_BASE + HOME_DISPLAY_SCRATCH_BYTES) /* 0x02AF0400 */
#define HOME_DISPLAY_EVIDENCE_BYTES 3072u
#define HOME_DISPLAY_OWNED_END      (HOME_DISPLAY_EVIDENCE_BASE + HOME_DISPLAY_EVIDENCE_BYTES) /* 0x02AF1000 */

_Static_assert(HOME_DISPLAY_FRAMES_BASE > HOME_RESIDENT_GUARDS, "display regions sit inside the guard span");
_Static_assert(HOME_DISPLAY_OWNED_END <= HOME_RESIDENT_STACK_BOTTOM, "display regions must not reach the stack");
_Static_assert((HOME_DISPLAY_SCRATCH_BASE % 4u) == 0u && (HOME_DISPLAY_EVIDENCE_BASE % 4u) == 0u, "alignment");

#define HOME_DISPLAY_MAGIC   0x31504448u /* HDP1 */
#define HOME_DISPLAY_VERSION 2u /* prefix-only VRAM saves; separately sealed untouched tails */
#define HOME_DISPLAY_HASH_SEED 2166136261u

/* Reasons recorded in lastDenyBits / lastFlags. */
enum {
    HOME_DISPLAY_DENY_DMA        = 1u << 0, /* a DMA0..3 channel is enabled */
    HOME_DISPLAY_DENY_CAPTURE    = 1u << 1, /* display capture enabled */
    HOME_DISPLAY_DENY_POWER      = 1u << 2, /* a 2D engine is powered off */
    HOME_DISPLAY_DENY_BANK_D     = 1u << 3, /* VRAM D is ARM7 or texture mapped */
    HOME_DISPLAY_DENY_MAIN_BANK  = 1u << 4, /* no safe A/B/C bank */
    HOME_DISPLAY_DENY_GUARD      = 1u << 5, /* arena guard canaries damaged */
    HOME_DISPLAY_DENY_OWNER      = 1u << 6, /* hd_enter refused after precheck passed */
    HOME_DISPLAY_DENY_LEAVE      = 1u << 7, /* hd_leave failed: display not restored */
    HOME_DISPLAY_FLAG_STALE_ACTIVE = 1u << 8, /* previous transaction never left; cleared */
    HOME_DISPLAY_FLAG_REDY_TIMEOUT = 1u << 9, /* ARM7 did not consume REDY; legacy path ran untouched */
    HOME_DISPLAY_FLAG_MAILBOX_LEFT = 1u << 10, /* mailbox left MENU during the hold */
    HOME_DISPLAY_FLAG_VBLANK_TIMEOUT = 1u << 11, /* leave restored without a confirmed VBlank */
    HOME_DISPLAY_FLAG_STALE_REPLAYED = 1u << 12, /* previous saved copy was restored first */
    HOME_DISPLAY_FLAG_STALE_INVALID = 1u << 13, /* stale record failed validation; not replayed */
    HOME_DISPLAY_FLAG_EXIT_REPOSTED = 1u << 14, /* ARM7 overwrote EXIT with MENU; EXIT posted again */
    HOME_DISPLAY_FLAG_CLOSE = 1u << 15, /* themed Close confirmed; display restored, then QUIT posted */
    HOME_DISPLAY_FLAG_SWITCH = 1u << 16, /* themed Switch confirmed; display restored, then SWCH posted */
    HOME_DISPLAY_FLAG_HANDOFF_DECLINED = 1u << 17 /* the ARM7 declined SWCH (or never took it): resumed instead */
};

typedef struct {
    uint32_t dispcntMain, dispcntSub;
    uint16_t brightMain, brightSub, bldcntSub, bldalphaSub, power;
    uint8_t bankMain, bankD, bankI, pad;
    uint16_t pad2;
} HomeDisplayRegs; /* 24 bytes */

/* Engineering evidence in the arena. Only the game-independent ARM9 IGM writes
 * it. Fixed 32-bit fields precede the owner so a host validator can parse them
 * without knowing the target pointer size. */
typedef struct {
    uint32_t magic, version, bytes;                          /* 0 */
    uint32_t framesBase, framesBytes, scratchBase, scratchBytes; /* 12 */
    uint32_t entries, admitted, denied, resumed, legacy, failures; /* 28 */
    uint32_t lastDenyBits, lastFlags, planBank;              /* 52 */
    uint32_t initialCanariesIntact;                          /* 64: 1 yes, 0 no */
    uint32_t frameHash, frameHashChecks, frameHashMismatches; /* 68 */
    uint32_t savedHash, restoredHash, restoreMismatches;     /* 80 */
    uint32_t enterWriteHash, enterMismatches, scratchHashAfterLeave; /* 92 */
    uint32_t registerMismatches, guardChecks, holdFrames, staleActive; /* 104 */
    uint32_t snapDma[4], snapCapture, snapBanksLow, snapBanksHigh; /* 120: A..D, E..I */
    uint32_t inputSamples;                                   /* 148 */
    struct { uint32_t frame, held; } input[16];              /* 152 .. 279 */
    HomeDisplayRegs saved, post;                             /* 280, 304 */
    uint32_t snapBankI, staleReplays, vblankTimeouts;        /* 328, 332, 336 */
    uint32_t exitReposts;                                    /* 340 */
    uint32_t themedStatus;                                   /* 344: 0 not attempted, 1 themed shown, else fallback code */
    uint32_t residentStackLow;                               /* 348: lowest touched resident stack address, 0 unknown */
    HdOwner owner;                                           /* 352 */
    /* Appended after every existing field so the offsets the validator and the
     * saved-state tooling already use do not move. Entry cost attributed to its
     * stages, in scanlines, so the interval between the hotkey and the screens
     * going dark is measured rather than guessed: 0 arena guard scan,
     * 1 re-entry frame hash, 2 admission precheck, 3 themed begin (pack and
     * payload validation, BSS zero, first paint), 4 post-begin frame hash,
     * 5 hd_enter copies, 6 whole probe entry, 7 hd_leave copies. */
    uint32_t entryStages[8];
    uint32_t entryClockLines, entryClockLast;
} HomeDisplayEvidence;

_Static_assert(offsetof(HomeDisplayEvidence, input) == 152, "evidence ABI");
_Static_assert(offsetof(HomeDisplayEvidence, saved) == 280, "evidence ABI");
_Static_assert(offsetof(HomeDisplayEvidence, snapBankI) == 328, "evidence ABI");
_Static_assert(offsetof(HomeDisplayEvidence, owner) == 352, "evidence ABI");
_Static_assert(sizeof(HomeDisplayEvidence) <= HOME_DISPLAY_EVIDENCE_BYTES, "evidence fits its region");

static inline uint32_t homeDisplayHash16(uint32_t hash, const uint16_t *words, uint32_t count) {
    while (count--) hash = (hash ^ *words++) * 16777619u;
    return hash;
}

typedef enum {
    HOME_DISPLAY_NOT_AVAILABLE = 0, /* nothing happened; legacy menu runs unchanged */
    HOME_DISPLAY_LEGACY = 1,        /* REDY sent; display restored or denied; continue legacy */
    HOME_DISPLAY_RESUME = 2,        /* REDY sent; display restored; EXIT handshake complete */
    HOME_DISPLAY_CLOSE = 3,         /* REDY sent; display restored; QUIT taken by ARM7, which returns to the loader */
    HOME_DISPLAY_SWITCH = 4         /* REDY sent; display restored; SWCH taken by ARM7, which returns to the loader with the switch request */
} HomeDisplayResult;

/* Runs before any legacy sub-screen write. font is the IGM 1bpp 8x8 glyph set. */
HomeDisplayResult homeDisplayProbe(const uint8_t *font);

#ifdef HOME_DISPLAY_HOST_TEST
/* Host oracle seams: bounded address model, frame/delay stepping, flush. */
uintptr_t homeDisplayHostAddress(uintptr_t address);
void homeDisplayHostFrame(void);
void homeDisplayHostDelay(void);
void homeDisplayHostFlush(const void *base, uint32_t bytes);
extern volatile uint32_t *homeDisplayHostShared;
#ifndef HD_NATIVE_ADDRESS
#define HD_NATIVE_ADDRESS(a) homeDisplayHostAddress((uintptr_t)(a))
#endif
#endif

#endif

#ifndef HOME_PACK_H
#define HOME_PACK_H

#include <stdint.h>
#include <stddef.h>

#include "home_resident.h"

/* Themed resident library: shared ABI between the host pack generator, the
 * frontend (launch record), the bootloader (pack load), the in-game menu
 * supervisor and the separately linked resident payload. All integers are
 * little-endian. Nothing here is reachable in a default-off build. */

/* ---- HPK1 container (staged on SD, loaded once at boot) ------------------ */
#define HOME_PACK_MAGIC          0x314B5048u /* HPK1 */
#define HOME_PACK_VERSION        1u
#define HOME_PACK_HEADER_BYTES   64u
#define HOME_PACK_ENTRY_BYTES    32u
#define HOME_PACK_MAX_SECTIONS   8u
#define HOME_PACK_BASE           (HOME_RESIDENT_BASE + 0x10000u) /* 0x02810000 */
#define HOME_PACK_MAX_BYTES      0x230000u                       /* to 0x02A40000 */
#define HOME_PACK_SECTOR_BYTES   512u                            /* file size must be a whole number of sectors */
#define HOME_PACK_PAYLOAD_OFFSET 0x1000u                         /* PAYL data offset */
#define HOME_PAYLOAD_BASE        (HOME_PACK_BASE + HOME_PACK_PAYLOAD_OFFSET) /* 0x02811000 */
#define HOME_PAYLOAD_MAX_BYTES   0x10000u
#define HOME_RESIDENT_BSS_BASE   (HOME_RESIDENT_BASE + 0x240000u) /* 0x02A40000 */
#define HOME_RESIDENT_BSS_BYTES  0x40000u                        /* to frames at 0x02A80000 */
#define HOME_THEMED_CTX_BASE     HOME_RESIDENT_BSS_BASE           /* first 256 bytes */
#define HOME_THEMED_CTX_BYTES    256u
#define HOME_PAYLOAD_BSS_BASE    (HOME_RESIDENT_BSS_BASE + HOME_THEMED_CTX_BYTES)
/* Remembered Home state lives at the top of the BSS region, past anything the
 * payload can claim, because the supervisor zeroes the payload's BSS on every
 * entry and this must survive between entries. The guard scan already skips the
 * whole BSS region, so it needs no canary exemption of its own. */
#define HOME_SESSION_BYTES       256u
#define HOME_SESSION_BASE        (HOME_RESIDENT_BSS_BASE + HOME_RESIDENT_BSS_BYTES - HOME_SESSION_BYTES)
#ifdef HOME_SWITCH
/* The confirmed-switch request (home_switch.h) is built just below the session
 * block, also outside the payload BSS and also skipped by the guard scan. */
#define HOME_SWITCH_BASE         (HOME_SESSION_BASE - 256u)
#ifdef HOME_SERVED_READ
/* Served-read telemetry (home_served_read.h), below the switch slot. */
#define HOME_SERVED_READ_BASE    (HOME_SESSION_BASE - 512u)
#define HOME_PAYLOAD_BSS_MAX     (HOME_RESIDENT_BSS_BYTES - HOME_THEMED_CTX_BYTES - HOME_SESSION_BYTES - 512u)
#else
#define HOME_PAYLOAD_BSS_MAX     (HOME_RESIDENT_BSS_BYTES - HOME_THEMED_CTX_BYTES - HOME_SESSION_BYTES - 256u)
#endif
#else
#define HOME_PAYLOAD_BSS_MAX     (HOME_RESIDENT_BSS_BYTES - HOME_THEMED_CTX_BYTES - HOME_SESSION_BYTES)
#endif

#define HOME_SESSION_MAGIC 0x314E5348u /* HSN1 */
/* One suspended session's Home state. Bound to the launched game's identity, so
 * a different game (or a fresh launch of the same one) starts at that game
 * rather than inheriting a stale position. */
typedef struct {
    uint32_t magic, version, bytes;
    uint32_t identityLo, identityHi;  /* the launch record's game identity */
    uint32_t entries;                 /* Home entries observed for this session */
    uint32_t view;                    /* 0 Browse, 1 Recent */
    uint32_t browsePage, browseCursor, recentCursor;
    int32_t  rowPos;                  /* settled row position, for the entry pose */
    uint32_t checksum;                /* FNV-1a over everything above */
    uint32_t reserved[4];
} HomeSession;
_Static_assert(sizeof(HomeSession) <= HOME_SESSION_BYTES, "session block fits its slot");

_Static_assert(HOME_PACK_BASE + HOME_PACK_MAX_BYTES == HOME_RESIDENT_BSS_BASE, "pack region ends at the BSS region");
_Static_assert(HOME_RESIDENT_BSS_BASE + HOME_RESIDENT_BSS_BYTES == HOME_RESIDENT_BASE + 0x280000u, "BSS region ends at the frames");

typedef struct {
    uint32_t magic;          /* HPK1 */
    uint16_t version;        /* 1 */
    uint16_t headerBytes;    /* 64 */
    uint32_t totalBytes;     /* exact file size */
    uint16_t sectionCount;   /* <= 8 */
    uint16_t entryBytes;     /* 32 */
    uint32_t tocOffset;      /* 64 */
    uint32_t crc32;          /* whole file with this field zero */
    char     theme[32];      /* NUL padded theme directory name */
    uint32_t reserved[2];
} HomePackHeader;
_Static_assert(sizeof(HomePackHeader) == HOME_PACK_HEADER_BYTES, "pack header ABI");

typedef struct {
    uint32_t type;           /* 'PAYL' 'THPK' 'SHC1' 'ICON' 'GEOM' 'META' as little-endian chars */
    uint32_t offset;         /* from file start, 4-aligned */
    uint32_t bytes;
    uint32_t crc32;          /* over the section bytes */
    uint32_t flags;
    uint32_t reserved[3];
} HomePackEntry;
_Static_assert(sizeof(HomePackEntry) == HOME_PACK_ENTRY_BYTES, "pack entry ABI");

#define HOME_PACK_TYPE(a, b, c, d) ((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))
#define HOME_PACK_SECTION_PAYL HOME_PACK_TYPE('P', 'A', 'Y', 'L')
#define HOME_PACK_SECTION_THPK HOME_PACK_TYPE('T', 'H', 'P', 'K')
#define HOME_PACK_SECTION_SHC1 HOME_PACK_TYPE('S', 'H', 'C', '1')
#define HOME_PACK_SECTION_ICON HOME_PACK_TYPE('I', 'C', 'O', 'N')
#define HOME_PACK_SECTION_GEOM HOME_PACK_TYPE('G', 'E', 'O', 'M')
#define HOME_PACK_SECTION_META HOME_PACK_TYPE('M', 'E', 'T', 'A')

/* ICON section: header then one entry per catalogue index. */
#define HOME_ICON_MAGIC 0x314E4349u /* ICN1 */
#define HOME_ICON_ENTRY_BYTES 548u  /* flags + 512 B 4bpp tiles + 32 B palette */
typedef struct { uint32_t magic, count, entryBytes, reserved; } HomeIconHeader;
typedef struct { uint32_t flags; uint16_t icon[256]; uint16_t palette[16]; } HomeIconEntry;
_Static_assert(sizeof(HomeIconEntry) == HOME_ICON_ENTRY_BYTES, "icon entry ABI");
#define HOME_ICON_PRESENT 1u

/* GEOM section: the theme.ini values the presentation needs. */
#define HOME_GEOM_MAGIC 0x314D4547u /* GEM1 */
typedef struct {
    uint32_t magic;
    uint16_t version, flags;                 /* flags: bit0 titlebox palette, bit1 dialog palette, bit2 overlay palette */
    uint16_t fontPalette[4];
    uint16_t fontPaletteTitlebox[4];
    uint16_t fontPaletteDialog[4];
    uint16_t fontPaletteOverlay[4];
    uint8_t  startBorderRenderY, startBorderSpriteW, startBorderSpriteH, startTextRenderY;
    uint8_t  titleboxRenderY, titleboxMaxLines, titleboxTextY, titleboxTextLarge;
    uint16_t titleboxTextW;
    uint8_t  bubbleTipRenderX, bubbleTipRenderY;
    uint8_t  reserved[12];
} HomePackGeometry;
_Static_assert(sizeof(HomePackGeometry) == 64, "geometry ABI");
#define HOME_GEOM_TITLEBOX_PALETTE 1u
#define HOME_GEOM_DIALOG_PALETTE   2u
#define HOME_GEOM_OVERLAY_PALETTE  4u

/* ---- pack descriptor written by the bootloader ------------------------- */
#define HOME_PACK_DESCRIPTOR_BASE (HOME_RESIDENT_BASE + 0x40u) /* 0x02800040, after the 60-byte resident descriptor */
#define HOME_PACK_DESCRIPTOR_MAGIC 0x444B5048u /* HPKD */
enum {
    HOME_PACK_ABSENT = 0,      /* no pack staged / not requested */
    HOME_PACK_LOADED = 1,      /* read and whole-file CRC verified */
    HOME_PACK_BAD_SIZE = 2,    /* header size or bounds rejected */
    HOME_PACK_READ_FAILED = 3, /* fileRead short */
    HOME_PACK_BAD_CRC = 4,     /* whole-file CRC mismatch */
    HOME_PACK_BAD_HEADER = 5   /* magic/version/toc rejected */
};
typedef struct {
    uint32_t magic, version, status, bytes, crc32, base;
    uint32_t reserved[2];
} HomePackDescriptor;
_Static_assert(sizeof(HomePackDescriptor) == 32, "pack descriptor ABI");
_Static_assert(HOME_PACK_DESCRIPTOR_BASE + sizeof(HomePackDescriptor) <= HOME_RESIDENT_ENTRY, "descriptor before the tiny payload");

/* ---- EMULATOR-ONLY pack-load trace ---------------------------------------
 * Records what the bootloader loader actually did, because two native runs
 * rejected a pack that the real loader accepts on the host: the loaded arena
 * came back with no pack bytes at all, zeros in a fresh image and stale data in
 * a reused one, over a region that held the canary beforehand. That is the
 * outcome, not the cause, and nothing in a host check can tell them apart.
 *
 * It lives at 0x02A70000, inside the payload BSS span that the guard scan skips
 * and that neither the supervisor's context zeroing (256 bytes at 0x02A40000)
 * nor the payload BSS clear (at 0x02A40100) reaches, so it is written once
 * before the game starts and survives to a saved state. Compiled only when
 * HOME_PACK_TRACE is defined; the shipping build has none of it. */
#define HOME_PACK_TRACE_BASE  0x02A70000u
#define HOME_PACK_TRACE_MAGIC 0x52544B50u /* 'PKTR' */
typedef struct {
    uint32_t magic, version;
    uint32_t reserved_flag;      /* homeResidentReserved */
    uint32_t onFlashcard;        /* bootstrapOnFlashcard */
    uint32_t cluster, bytes;     /* what the ARM9 handed across */
    uint32_t canaryBefore;       /* the word at HOME_PACK_BASE before the read */
    uint32_t fileFirstCluster, fileCurrentCluster, fileCurrentOffset, fileFatSettings;
    uint32_t got;                /* fileRead's return */
    uint32_t firstWordsAfter[8]; /* 32 bytes at HOME_PACK_BASE straight after the read */
    uint32_t nonZeroIn4K;        /* non-zero bytes in the first 4 KiB after the read */
    uint32_t retryGot;           /* a second, independent read of sector 0 */
    uint32_t retryWords[8];      /* what that retry delivered */
    uint32_t status;             /* the status finally published */
} HomePackTrace;
_Static_assert(sizeof(HomePackTrace) == 124, "pack trace ABI");

/* ---- resident payload header (first 64 bytes of the PAYL section) ------- */
#define HOME_PAYLOAD_MAGIC 0x314C5248u /* HRL1 */
#define HOME_THEMED_ABI    1u
typedef struct {
    uint32_t magic;      /* HRL1 */
    uint32_t abi;        /* HOME_THEMED_ABI */
    uint32_t bytes;      /* code + rodata bytes hashed (whole PAYL section) */
    uint32_t hash;       /* FNV-1a 32 over the section with this field zero */
    uint32_t bssStart, bssBytes;   /* must lie in HOME_PAYLOAD_BSS_BASE.. */
    uint32_t stackBytes; /* required resident stack */
    uint32_t begin;      /* int (*)(HomeThemedContext *) address (Thumb bit allowed) */
    uint32_t frame;      /* int (*)(HomeThemedContext *) address */
    uint32_t reserved[7];
} HomePayloadHeader;
_Static_assert(sizeof(HomePayloadHeader) == 64, "payload header ABI");

/* ---- launch record written by the frontend into the IGM image tail ------ */
#define HOME_LAUNCH_OFFSET  (39u * 1024u) /* same tail the disabled catalogue I/O used */
#define HOME_LAUNCH_MAGIC   0x314C4C48u   /* HLL1 */
#define HOME_LAUNCH_VERSION 1u
#define HOME_LAUNCH_RECENT  20u
#define HOME_LAUNCH_NO_INDEX 0xFFFFFFFFu
typedef struct {
    uint32_t magic, version, bytes;
    uint32_t catalogueIndex;         /* HOME_LAUNCH_NO_INDEX when the title is not catalogued */
    uint32_t identityLo, identityHi; /* SHC identity of the launched title, 0 if unknown */
    uint32_t flags;                  /* bit0 pack resolved, bit1 icon from ROM, bit2 recent read */
    uint32_t packBytes;
    char     gameId[8];
    char     title[128];             /* banner title first line(s), UTF-8, NUL terminated */
    uint16_t icon[256];              /* 32x32 4bpp tiles */
    uint16_t palette[16];
    uint16_t recentCount;
    uint16_t recent[HOME_LAUNCH_RECENT];
    char     packTheme[32];
    uint8_t  reserved[24];
} HomeLaunchRecord;
_Static_assert(sizeof(HomeLaunchRecord) <= 1024, "launch record fits the IGM tail");
#define HOME_LAUNCH_FLAG_PACK   1u
#define HOME_LAUNCH_FLAG_ICON   2u
#define HOME_LAUNCH_FLAG_RECENT 4u

/* ---- supervisor <-> payload context (at HOME_THEMED_CTX_BASE) ----------- */
#define HOME_THEMED_CTX_MAGIC 0x31435448u /* HTC1 */
#define HOME_THEMED_PHASES 6u
enum { HOME_THEMED_NONE = 0, HOME_THEMED_RESUME = 1, HOME_THEMED_LEGACY = 2, HOME_THEMED_CLOSE = 3, HOME_THEMED_SWITCH = 4 };
enum {
    HOME_THEMED_OK = 0,
    HOME_THEMED_BAD_CTX = 1,
    HOME_THEMED_BAD_PACK = 2,
    HOME_THEMED_BAD_THEME = 3,
    HOME_THEMED_BAD_CATALOGUE = 4, /* Browse disabled, Resume kept */
    HOME_THEMED_BAD_ICONS = 5,     /* icons unavailable, boxes only */
    HOME_THEMED_BAD_LAUNCH = 6     /* no launch record: Browse from index 0 */
};
typedef struct {
    uint32_t magic, version;
    uint32_t pack;        /* HPK1 address */
    uint32_t packBytes;
    uint32_t top, bottom; /* RGB15 256x192 frames */
    uint32_t launch;      /* HomeLaunchRecord address, 0 if absent */
    uint32_t keys;        /* held key mask (12 bits) for this frame */
    /* outputs */
    uint32_t action;      /* HOME_THEMED_* */
    uint16_t dirtyTop0, dirtyTop1, dirtyBottom0, dirtyBottom1; /* [y0, y1) rows changed */
    uint32_t status;      /* HOME_THEMED_OK or the most serious data problem */
    uint32_t frames, renders, renderLines, maxRenderLines;
    uint32_t stackLow;    /* lowest SP observed by the payload */
    char     reason[32];  /* short status for the supervisor and the top panel */
    uint32_t lateSamples;  /* 100: key changes caught by the supervisor's post-prepare resample */
    uint32_t mailbox;      /* 104: address of the ARM7 key word; the payload polls it while rendering */
    uint32_t latchedPresses; /* 108: press edges retained by in-render polling */
    uint32_t prepareCalls, prepareLines, maxPrepareLines; /* 112: every payload frame call, late ones included */
    uint32_t publishCalls, publishLines, maxPublishLines, publishDeferred; /* 124: VBlank publication */
    uint32_t pendingTop, pendingBottom; /* 140, 144: whole bands still unpublished, y0 | y1 << 16 */
    uint32_t copyCost16;      /* 148: worst measured scanlines per 4 KiB copied, in 1/16 lines (calibrated on the hardware) */
    uint32_t publishOverruns; /* 152: bands that ended after the VBlank window although they were admitted */
    uint32_t publishBlanked;  /* 156: bands too large for any VBlank, published behind one forced-blank frame */
    uint32_t clockLines;      /* 160: monotonic scanline clock (supervisor and payload observations) */
    uint32_t clockLast;       /* 164: last VCOUNT observation */
    uint16_t frameMemory, codeMemory; /* 168: same cache flags, each uses only 11 bits */
    uint32_t transitionBrightness; /* 172: main/sub MASTER_BRIGHT, context version2 */
    /* 176: preparation time attributed to what the frame actually drew, so a
     * native run says which phase the remaining cost is in rather than leaving
     * it to a host prediction. Buckets: 0 idle, 1 row only (motion), 2 row and
     * label, 3 panel repaint, 4 panel repaint with the dialog open, 5 entry. */
    uint32_t phaseCount[HOME_THEMED_PHASES];
    uint32_t phaseLines[HOME_THEMED_PHASES];
    uint32_t phaseMax[HOME_THEMED_PHASES];
    uint32_t sessionRestored; /* 248: this entry reopened a remembered Home position */
    uint32_t sessionEntries;  /* 252: Home entries counted for this suspended session */
} HomeThemedContext;
_Static_assert(sizeof(HomeThemedContext) == 256, "context layout (validator offsets)");
_Static_assert(sizeof(HomeThemedContext) <= HOME_THEMED_CTX_BYTES, "phase counters fit the reserved slot");
_Static_assert(sizeof(HomeThemedContext) <= HOME_THEMED_CTX_BYTES, "context fits its slot");

typedef int (*HomeThemedEntry)(HomeThemedContext *ctx);

static inline uint32_t homePackHash32(const uint8_t *p, uint32_t n, uint32_t skipOffset) {
    /* FNV-1a over n bytes, treating the four bytes at skipOffset as zero. */
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t b = (i >= skipOffset && i < skipOffset + 4u) ? 0u : p[i];
        h = (h ^ b) * 16777619u;
    }
    return h;
}

#endif

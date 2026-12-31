/*
 * homeGuestAbi.h - guest Home ABI, version 2.3 (Stage 3, 2026-09-25)
 *
 * The contract between the Home supervisor (supervisor v2: part of the Home
 * loader, the nds-bootstrap fork, resident in the Home arena during a paused
 * DS game) and a guest image (the menu built with HOME_GUEST, or the Stage 1
 * stand-in guest). One file, plain C99 / C++, <stdint.h> only, usable from
 * ARM9 code and from host tools. Little-endian. Every address is an ARM9
 * address in the cached 0x02000000 alias of main RAM unless it says otherwise.
 *
 * Owner: the Stage 1 supervisor lane (lane/home-guest-supervisor in the
 * home-suspend repository). Published copy:
 *   ds/suspend-home-20260915/architecture-20260922/stage1/abi/homeGuestAbi.h
 * The loader builds against a byte-identical copy in
 *   retail/common/include/homeGuestAbi.h
 *
 * Versioning: a supervisor enters a guest only when header.abiMajor equals
 * HGA_ABI_MAJOR and header.abiMinor <= HGA_ABI_MINOR. Minor bumps only add
 * fields at the end of a structure or give meaning to a reserved field or
 * flag bit; anything else is a major bump.
 *
 * 2.5 (stage 1b, 2026-12-17) adds, without moving anything, the hardware
 * session (section 6c): a guest that sets HGA_GUEST_F_HARDWARE draws with the
 * console's own two 2D engines instead of handing frames to present() (no
 * trap on the game's writes: the guest keeps off the hidden words); the
 * supervisor puts the paused game's video memory and words aside before the
 * guest runs and puts them back after it. Also: pen coordinates in the keys
 * record, the heap as a list of pieces said in so many words, the loader's
 * in-game menu ranges by name.
 *
 * History: 1.0 (2026-09-22) was withdrawn before any guest was built against it.
 * 2.0 makes the Home display rule part of the contract: zero foreign
 * frames. The guest no longer draws into a displayed bank at entry; it hands
 * frames to boot->present(), which takes the screen over at a VBlank with no
 * dark gap, and the supervisor keeps the paused game's picture intact until
 * then (section 6).
 * 2.1 adds, without moving anything: boot->gameFrame, the paused game's own
 * picture captured from the frame after the press when a VRAM bank can be
 * borrowed for it (section 6a); the fault catcher (a CPU exception in the
 * guest ends the session and resumes the game, section 4) with the previous
 * session's exit in boot->prev*; present() rules made exact (frame pointer
 * check, IRQs masked only for the copy, raster DMAs re-armed by present());
 * report.writtenTop, how far the guest wrote in lent memory, so the game keeps
 * the rest of its card cache (section 3).
 * 2.2 adds, without moving anything (Stage 2, the whole menu as the guest):
 * the write window: the session MPU makes every byte of main RAM read-only to
 * the guest except the window (its span, the heap the header budgets, the
 * supervisor's small guest area) and the BIOS exception page, so a guest bug
 * can never write the paused game's card cache outside the lent memory, which
 * is emptied whole at entry after its hottest slots were moved out (section
 * 3; report.writtenTop is now a diagnostic); header.heapBudgetBytes;
 * header.firstFrame, which the supervisor shows itself on the frame after the
 * press when the game's picture is not captured (section 6); the SD sector
 * service (boot->sdMailbox, section 3a), read-only; the status line
 * (boot->statusAddress, section 3b): the clock's date and time and the power
 * chip's battery, volume and backlight, sampled by the ARM7 service.
 * 2.3 adds, without moving anything (Stage 3, the menu on both screens):
 * boot->present2, which shows the guest's frames on the other screen (engine
 * B's), and HGA_DISP_PRESENT2 when it can this session (section 6b); and the
 * warm set (section 2a): a file the guest's own normal build prepares, which
 * the loader copies into the arena after the guest image at game boot
 * (boot->warmAddress, boot->warmBytes), so Home starts from memory instead of
 * the card.
 * 2.8 adds, without moving anything, for a paused program that owns all of
 * main memory (its pages are moved out of the lent memory at every entry, and
 * back): header.imageSum, a quick sum of the image; HGA_GUEST_F_LENDS and
 * boot->lend, by which the guest asks for the heap it did not need at first
 * (section 3c).
 * 2.9 adds, without moving anything, for the same kind of program: the guest's
 * first page is kept as a picture (HGA_GUEST_F_PAGE, boot->pageKeep) and stands
 * at the next tap before the guest itself does (HGA_BOOT_PAGE, section 6f).
 *
 * Decisions this version records (from the Stage 1 brief and the runtime lane's
 * requests of 2026-09-22):
 *  - The guest is entered as a plain function in SYS mode and leaves by
 *    returning an exit code. It owns its own stacks and its exit-from-anywhere
 *    unwinding; the supervisor saves and restores every banked register.
 *  - While the guest runs, the BIOS IRQ handler ([DTCM+3FFCh]) is the
 *    supervisor's tail dispatcher, which pushes nothing, acknowledges nothing
 *    and branches to the guest's own IRQ entry with the BIOS's lr and SP_irq,
 *    so the guest sees exactly the BIOS call (section 5).
 *  - The image in the arena stays pristine for the whole game session: the
 *    guest never writes the arena (the session MPU makes it read-only).
 *    Initialised data is copied by the guest into lent memory at every entry.
 *  - The loader, not the normal menu, captures the launcher's DSi user settings
 *    and the backlight word at boot, before the game's binaries overwrite them.
 *    It is the only party present on every launch path.
 */
#ifndef HOME_GUEST_ABI_H
#define HOME_GUEST_ABI_H

#include <stdint.h>

#define HGA_ABI_MAJOR 2u
#define HGA_ABI_MINOR 9u

#if defined(__cplusplus)
#define HGA_STATIC_ASSERT(c, m) static_assert(c, m)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define HGA_STATIC_ASSERT(c, m) _Static_assert(c, m)
#else
#define HGA_SA_CAT2(a, b) a##b
#define HGA_SA_CAT(a, b) HGA_SA_CAT2(a, b)
#define HGA_STATIC_ASSERT(c, m) typedef char HGA_SA_CAT(hga_static_assert_, __LINE__)[(c) ? 1 : -1]
#endif

/* ------------------------------------------------------------------------ */
/* 1. Memory map of a DS-mode Home session (16 MiB main RAM)                 */
/* ------------------------------------------------------------------------ */

/* The Home arena: reserved at game boot, never used by the game. */
#define HGA_ARENA_BASE          0x02800000u
#define HGA_ARENA_END           0x02B00000u   /* 3,072 KiB */

/* The guest image: load address == run address, header at offset 0. */
#define HGA_GUEST_BASE          0x02800000u
#define HGA_GUEST_MAX_BYTES     0x00200000u   /* 2,048 KiB ceiling; the fit guard fails at 1,792 KiB */

/* Reserved inside the arena; the guest must not assume any content there. */
#define HGA_WARM_BASE           0x02A00000u   /* warm set area, 640 KiB (2.2: its top 256 KiB, 0x02A60000-0x02A9FFFF,
                                                 hold the supervisor's two bank saves during a session; 2.3: the warm
                                                 set itself goes right after the guest image, below HGA_WARM_LIMIT,
                                                 section 2a) */
#define HGA_WARM_BYTES          0x000A0000u
#define HGA_SCRATCH_BASE        0x02AA0000u   /* supervisor transition scratch, 192 KiB */
#define HGA_SCRATCH_BYTES       0x00030000u
#define HGA_SUPERVISOR_BASE     0x02AD0000u   /* supervisor code/data + ARM7 service mailbox, 192 KiB */
#define HGA_SUPERVISOR_BYTES    0x00030000u

/* 2.5, a hardware session (section 6c): the arena from HGA_HW_ASIDE_BASE up to
 * the supervisor's standing records in the scratch area holds the paused game's
 * video memory and words while the guest runs, so a hardware guest's image and
 * its warm set (which follows the image) must end below HGA_HW_ASIDE_BASE, less
 * the 68 KiB there that hold the image's guard (home_guard.h); the
 * image's own ceiling stays HGA_GUEST_MAX_BYTES. One list: a change of these
 * four lines is the whole change of the split. */
#define HGA_HW_ASIDE_BASE       0x02A13000u   /* 661 KiB: nine video blocks (656 KiB), both sprite tables and
                                                 palettes (4 KiB), the kept words (1 KiB) */
#define HGA_HW_ASIDE_END        0x02AB8400u   /* the card cache's tables at entry and the standing records follow */
#define HGA_HW_GUEST_MAX_BYTES  (HGA_HW_ASIDE_BASE - HGA_GUEST_BASE)   /* 2,124 KiB: image and warm set together */
#define HGA_HW_VIDEO_BYTES      0x000A4000u   /* blocks A-D 4 x 128, E 64, F 16, G 16, H 32, I 16 KiB */

/* The card cache nds-bootstrap lends to Home while the game is paused. These
 * are the ranges a guest may be LINKED into (its BSS starts at
 * HGA_LENT_HI_BASE); the exact extents for a session are in boot->lent[],
 * which is authoritative and may be smaller (the supervisor refuses to enter a
 * guest whose header.lentHiBytes does not fit the session's first lent_hi range). */
#define HGA_LENT_HI_BASE        0x02B00000u
#define HGA_LENT_HI_END         0x02FFC000u   /* 5,104 KiB */
#define HGA_LENT_LO_BASE        0x02400000u
#define HGA_LENT_LO_END         0x027C0000u   /* 3,840 KiB */

/* The supervisor keeps the first 512 KiB of lent_lo for itself (the game-state
 * backup, the boot block, default stacks). It is never part of boot->lent[]. */
#define HGA_SV_RESERVE_BASE     0x02400000u
#define HGA_SV_RESERVE_BYTES    0x00080000u

/* Inside the lent ranges, the loader's own in-game menu borrows two pieces by
 * exchanging them with its page file (cardengine.c loadInGameMenu /
 * unloadInGameMenu). The exchange is exact, and the in-game menu never opens
 * while a guest runs (the game's first processor is inside the supervisor), so
 * a guest sees these bytes as any other lent memory. Named here so that a
 * change on either side is checked against the other. */
#define HGA_IGM_HI_BASE         0x02F88000u   /* locations.h INGAME_MENU_LOCATION */
#define HGA_IGM_HI_BYTES        0x0000A000u
#define HGA_IGM_LO_BASE         0x026B8000u   /* locations.h INGAME_MENU_EXT_LOCATION */
#define HGA_IGM_LO_BYTES        0x00040000u

/* Forbidden to the guest at all times (Stage 0 guard, check 5):
 *   0x02000000-0x023FFFFF  the paused game's RAM (2.2: read-only in the session MPU)
 *   0x027C0000-0x027FFFFF  nds-bootstrap tables, ce9, DS shared page, the game's
 *                          DTCM (2.2: read-only; the BIOS exception page
 *                          0x027FF000-0x027FFFFF is writable for the BIOS's own
 *                          exception stack and put back by the supervisor)
 *   0x02FFC000-0x02FFFFFF  FAT cluster maps and top-of-RAM words (2.2: read-only)
 *   0x03000000-0x03FFFFFF  shared/new WRAM, the game's ARM7 (no access)
 *   both TCMs, the arena (read-only), HGA_SV_RESERVE_* outside boot->write[].
 * Writable by the guest: boot->lent[] ranges, boot->report, the SD mailbox,
 * the registers listed in section 6, and the displayed frame after its first
 * present(). In 2.2 main RAM outside boot->write[] is read-only in hardware. */

/* ------------------------------------------------------------------------ */
/* 2. The guest image                                                        */
/* ------------------------------------------------------------------------ */

/* A flat binary of [HGA_GUEST_BASE, HGA_GUEST_BASE + imageBytes), header at
 * offset 0. The loader reads it once at game boot (ABI 2.0 file:
 * sd:/_nds/nds-bootstrap/home/guest.hgi; absent -> the loader installs its
 * built-in stand-in guest) and checks magic, version, size and CRC. */
#define HGA_GUEST_MAGIC         0x31494748u   /* 'HGI1' */
#define HGA_GUEST_FILE          "sd:/_nds/nds-bootstrap/home/guest.hgi"

/* 2a. The warm set (2.3). sd:/_nds/nds-bootstrap/home/warm.bin, written by
 * the guest's own normal build (the menu, outside Home) with whatever lets
 * its guest start from memory: the loader knows nothing of its contents. At
 * game boot, after installing the guest image, the loader copies the file
 * whole to the first 4 KiB boundary after the image, when it fits below
 * HGA_WARM_LIMIT (it is left out otherwise, and when absent or empty), and the
 * boot block says where (boot->warmAddress, boot->warmBytes; 0 = none). It is
 * read-only arena memory for the whole game session, like the image. The
 * guest checks its own contents (the loader copies bytes, nothing more); a
 * guest that finds nothing it can use there starts as without it. */
#define HGA_WARM_FILE           "sd:/_nds/nds-bootstrap/home/warm.bin"
#define HGA_WARM_LIMIT          0x02A60000u   /* the supervisor's bank saves start here (HGA_WARM_BASE + 384 KiB) */
#define HGA_WARM_ALIGN          0x1000u

/* 2a2. The guest's pieces. sd:/_nds/nds-bootstrap/home/pieces.bin comes beside guest.hgi and is made from the same link: what
 * Home opens only later (a page, Settings), so that it comes by a copy and not from the card. The loader copies the file to
 * HGA_PIECES_BASE once the game plays and reads nothing itself (home_hop.h HopLate), 4 KB in a picture, so an early visit may
 * find a part of it, or nothing yet; and it takes that place out of the card store before it is laid out: no visit writes there, the hop
 * takes no slot there, the guest may only read. With no such file it is the card store's as ever. The loader says nothing
 * about it: the guest looks at the head (magic, version, guestCrc32 = its own header's imageCrc32, tableSum), copies a
 * piece, and sums the copy. Anything else than right: it reads the card, as without. A program that owns all of main memory
 * has no such place. Sums: words added up. */
#define HGA_PIECES_FILE         "sd:/_nds/nds-bootstrap/home/pieces.bin"
#define HGA_PIECES_BASE         0x02780000u
#define HGA_PIECES_BYTES        0x00040000u
#define HGA_PIECES_MAGIC        0x43504748u   /* 'HGPC' */
#define HGA_PIECES_VERSION      1u
typedef struct HomeGuestPiece { uint32_t name, at, bytes, sum; } HomeGuestPiece;     /* at: from the file's start, a multiple of 32; bytes: of 4 */
typedef struct HomeGuestPieces { uint32_t magic, version, guestCrc32, count, bytes, tableSum, zero[2]; HomeGuestPiece piece[]; } HomeGuestPieces;   /* bytes: the whole file */

typedef struct HomeGuestHeader {
    uint32_t magic;          /* HGA_GUEST_MAGIC */
    uint16_t abiMajor;       /* HGA_ABI_MAJOR the guest was built against */
    uint16_t abiMinor;
    uint32_t headerBytes;    /* sizeof(HomeGuestHeader) = 64 */
    uint32_t imageBytes;     /* whole image incl. this header; multiple of 4; <= HGA_GUEST_MAX_BYTES; == file size */
    uint32_t imageCrc32;     /* CRC-32 (IEEE 802.3, as zlib crc32) of the image with this field zero */
    uint32_t entry;          /* uint32_t entry(const HomeGuestBoot *): inside the image; bit 0 set = Thumb */
    uint32_t irqEntry;       /* BIOS-style IRQ handler, ARM or Thumb (bit 0); 0 = the guest never enables IRQs (section 5) */
    uint32_t lentHiBytes;    /* bytes the guest uses from HGA_LENT_HI_BASE upward (BSS, data run copy, stacks) */
    uint32_t minHeapBytes;   /* the supervisor refuses entry if boot->lent[] leaves less than this beyond lentHiBytes */
    uint32_t flags;          /* HGA_GUEST_F_* */
    uint32_t heapBudgetBytes;/* 2.2: the most heap the guest takes in a session. The supervisor lends the
                                guest's span plus this (rounded up to its write window, section 3), and
                                that is all the guest can write; 0 = not said (a 2.1 guest): the largest
                                window. At least minHeapBytes. */
    uint32_t firstFrame;     /* 2.2: offset from HGA_GUEST_BASE of a 256x192 BGR555 frame (98,304 bytes,
                                32-byte aligned, inside the image): the first frame of the guest's entry
                                transition when the paused game's picture is not captured, which the
                                supervisor shows itself from the frame after the press (section 6);
                                0 = none (the guest's own first present() is the takeover) */
    uint32_t keep;           /* 2.6, a hardware guest (section 6d): offset from HGA_GUEST_BASE of its HomeGuestKeep,
                                inside the image, 4-byte aligned; 0 = none (no photo, never kept) */
    uint32_t imageSum;       /* 2.8: a quick sum of the image, HGA_IMAGE_SUM; 0 = none */
    uint32_t heapFirstBytes; /* 2.8, with HGA_GUEST_F_LENDS: the first bytes of the lent_lo heap that are there at
                                entry (section 3c); a multiple of 4 KiB, 0 = all */
    uint32_t pen7;           /* address of a routine for the ARM7 in the image's constant part, void f(uint32_t) (bit 0: Thumb);
                                0 = none. The supervisor has it called about once a round of the ARM7 service's loop from just
                                before the guest is called until it is back. Was reserved, zero: a loader that does not know it
                                calls nothing, and the guest has no pen */
} HomeGuestHeader;
HGA_STATIC_ASSERT(sizeof(HomeGuestHeader) == 64, "HomeGuestHeader is 64 bytes");

#define HGA_GUEST_F_MUSIC       (1u << 2)  /* requests the separate DSi audio processor */
#define HGA_GUEST_F_TIMERS23    (1u << 0)  /* the guest wants ARM9 timers 2 and 3 (Calico ticks) */
#define HGA_GUEST_F_ARENA_RW    (1u << 1)  /* bring-up only: map the arena read-write for the session */
#define HGA_GUEST_F_HARDWARE    (1u << 3)  /* 2.5: a hardware session (section 6c). The guest never calls present();
                                              a supervisor that cannot give one refuses the entry (the game goes on) */
#define HGA_GUEST_F_LID_SLEEP   (1u << 4)  /* 2.5, with HARDWARE only: the guest answers a shut lid itself, with
                                              HGA_SD_SLEEP (section 3a); the forced return then listens to POWER only.
                                              Valid when boot->flags has HGA_BOOT_LID_SLEEP; without it the guest
                                              leaves on a shut lid as before */
#define HGA_GUEST_F_STANDS      (1u << 5)  /* 2.7, with HARDWARE only: the guest knows HGA_BOOT_STANDS */
#define HGA_GUEST_F_LENDS       (1u << 6)  /* 2.8: the guest calls boot->lend before it writes to more of its heap */
#define HGA_GUEST_F_PAGE        (1u << 7)  /* 2.9, with HARDWARE only: the guest keeps its page and knows HGA_BOOT_PAGE */
#define HGA_GUEST_F_LOWER       (1u << 8)  /* with HARDWARE and a keep only: HomeGuestKeep.lower is there (HGA_DISP_LOWER) */

/* 2.8, header.imageSum: over the image's words behind the header, for a file of whole sectors: s = word + (s rotated
 * right by one), from s = 0. HGA_IMAGE_SUM: 0 stands for none, so that sum is written as 1. */
#define HGA_IMAGE_SUM(s)        ((s) ? (s) : 1u)

/* ------------------------------------------------------------------------ */
/* 3. What the supervisor passes in: the boot block                          */
/* ------------------------------------------------------------------------ */

typedef struct HomeGuestRange {
    uint32_t start;          /* inclusive, 32-byte aligned */
    uint32_t end;            /* exclusive, 32-byte aligned */
} HomeGuestRange;

#define HGA_LENT_MAX 8u

/* The ARM7 service's key sample. The ARM7 writes it; the guest only reads it,
 * through boot->keysAddress. 2.1: an uncached alias, so no cache maintenance.
 * 2.2: the cached alias (in the arena, read-only): invalidate its line before
 * each read. Seqlock: seq is odd while the ARM7 is writing. Read seq, the
 * fields, seq again; use the sample only if both reads are equal and even. */
typedef struct HomeGuestKeys {
    uint32_t seq;
    uint16_t held;           /* 1 = held. bits 0-9 KEYINPUT order (A,B,SELECT,START,RIGHT,LEFT,UP,DOWN,R,L),
                                10 X, 11 Y, 12 pen down, 13 hinge (lid) closed; 2.4: 14 POWER (HGA_KEY_POWER) */
    uint16_t homeKeys;       /* 2.4: the Home combination, nds-bootstrap's hotkey, in held's bits (0: not said).
                                Pressed again in Home it resumes the game (DECISIONS 2026-09-26) */
    uint32_t samples;        /* ARM7 samples since the service started this session */
    uint32_t powerTaps;      /* 2.4: POWER taps the service took from the power chip this session (the tap
                                never reaches the game; a tap resumes it, DECISIONS 2026-09-26) */
    uint16_t penX;           /* 2.5: with bit 12 of held and HGA_BOOT_TOUCH: the pen's place on the bottom screen in
                                dots, 0-255 */
    uint16_t penY;           /* 0-191. Without HGA_BOOT_TOUCH both are 0 and only bit 12 is meaningful */
    uint32_t reserved0;      /* bit 0: this visit begins with a second tap (HGA_HW_REPORT_HOME): open the choice. Set before the guest is called */
    uint32_t pen;            /* HGA_PEN_*: written by the guest's own routine on the ARM7 (header.pen7), by nobody else */
    uint32_t reserved;
} HomeGuestKeys;
HGA_STATIC_ASSERT(sizeof(HomeGuestKeys) == 32, "HomeGuestKeys is one cache line");
/* HomeGuestKeys.pen: the chip's own values, x in bits 0-11, y in bits 12-23, right with DOWN only. COUNT goes on once a
 * picture as long as the routine is called: a word whose count stands for long is an old one, and the pen is up. (The loop's
 * round can take 1 to 3 pictures when it reads or writes the card at length.) */
#define HGA_PEN_ONE     (1u << 24)
#define HGA_PEN_COUNT   (63u << 24)
#define HGA_PEN_DOWN    (1u << 30)
#define HGA_PEN_LATE    (1u << 31)      /* the routine's own */
#define HGA_PEN_NO_BUS  1u              /* not down, and for a person who looks why: the game had a transfer open, nobody was asked */
#define HGA_PEN_NO_FACE 2u              /* ... or the chip gave half an answer */
#define HGA_KEYS7       0x02AE8100u     /* where that routine finds this line; a guest that is given another has no pen */
#define HGA_PEN7        0x02AE8118u     /* .pen in it */
HGA_STATIC_ASSERT(__builtin_offsetof(HomeGuestKeys, pen) == HGA_PEN7 - HGA_KEYS7, "the pen's word");

#define HGA_KEY_A       (1u << 0)
#define HGA_KEY_B       (1u << 1)
#define HGA_KEY_SELECT  (1u << 2)
#define HGA_KEY_START   (1u << 3)
#define HGA_KEY_RIGHT   (1u << 4)
#define HGA_KEY_LEFT    (1u << 5)
#define HGA_KEY_UP      (1u << 6)
#define HGA_KEY_DOWN    (1u << 7)
#define HGA_KEY_R       (1u << 8)
#define HGA_KEY_L       (1u << 9)
#define HGA_KEY_X       (1u << 10)
#define HGA_KEY_Y       (1u << 11)
#define HGA_KEY_TOUCH   (1u << 12)
#define HGA_KEY_LID     (1u << 13)
#define HGA_KEY_POWER_DOWN (1u << 15) /* the loader's, new: POWER is down, its tap or its hold not reported yet; 40 refreshes at most */
#define HGA_KEY_POWER   (1u << 14)   /* 2.4: held for the three frames after a POWER tap (keys.powerTaps counts them) */

/* The guest's exit report: the only part of the boot block the guest writes. */
typedef struct HomeGuestReport {
    uint32_t exitDetail;     /* guest-defined detail for the exit code (0 = none) */
    uint32_t heapHighWater;  /* bytes */
    uint32_t allocFailures;
    uint32_t framesShown;
    uint32_t writtenTop;     /* 2.1: every lent byte the guest wrote is below this address or in its own
                                span at HGA_LENT_HI_BASE (header.lentHiBytes); 0 = not said (see lent[] below).
                                2.2: a diagnostic */
    uint32_t failCaller;     /* 2.2: the return address of the last allocation the heap refused (0 = none) */
    uint32_t reserved[2];    /* 2.5, a hardware session (section 6c): [0] the guest's HomeGuestHwReport,
                                [1] HGA_HW_REPORT_* */
} HomeGuestReport;
HGA_STATIC_ASSERT(sizeof(HomeGuestReport) == 32, "HomeGuestReport is 32 bytes");

#define HGA_BOOT_MAGIC 0x31424748u /* 'HGB1' */

typedef struct HomeGuestBoot {
    uint32_t magic;          /* HGA_BOOT_MAGIC */
    uint16_t abiMajor;       /* the supervisor's HGA_ABI_MAJOR/MINOR */
    uint16_t abiMinor;
    uint32_t bytes;          /* sizeof(HomeGuestBoot) as the supervisor built it */
    uint32_t flags;          /* HGA_BOOT_* */
    uint32_t session;        /* Home entries in this game session, counting from 1 */
    uint32_t reason;         /* HGA_REASON_* */
    uint32_t irqAllowed;     /* IE bits the guest may enable this session (section 5) */
    uint32_t dmaFree;        /* ARM9 DMA channels (bit n = channel n) the guest may use (section 6) */

    /* Memory the guest owns for this session: disjoint, 32-byte aligned;
     * lent[0] is the range that starts at HGA_LENT_HI_BASE, the others follow
     * in ascending address order; the game's DTCM window is carved out;
     * HGA_SV_RESERVE_* and everything forbidden in section 1 are excluded.
     * The contents are card-cache leftovers, not zero.
     * Lent memory is the paused game's card cache (2.1). 2.2: the supervisor
     * lends exactly the guest's span plus header.heapBudgetBytes, rounded up
     * to the session's write window (write[] below), and nothing more:
     *   - at entry, before the guest runs, the hottest card data inside the
     *     window (the slots the game used last, by ce9's LRU counters) is
     *     moved into the coldest slots outside it, and then every slot inside
     *     the window is emptied (0xFFFFFFFF matches no sector);
     *   - while the guest runs, the session MPU makes all main RAM read-only
     *     to it except write[] and the BIOS exception page (section 7): a
     *     stray store anywhere else aborts before it lands (the fault catcher
     *     ends the session, section 4), so the card cache outside the window
     *     is never written, whatever the guest does; the ARM7's SD service
     *     writes only inside the window too (section 3a);
     *   - the game keeps every slot outside the window, card data intact.
     * report.writtenTop is a diagnostic in 2.2 (the supervisor no longer
     * relies on it). */
    uint32_t lentCount;
    HomeGuestRange lent[HGA_LENT_MAX];

    /* Display (section 6). */
    uint32_t displayFlags;   /* HGA_DISP_* */
    uint32_t fbBank;         /* the VRAM bank present() shows frames from: 0..3 = A..D */
    uint32_t present;        /* HomeGuestPresent: show a 256x192 frame from the next VBlank (section 6) */

    /* Services. */
    uint32_t keysAddress;    /* HomeGuestKeys: 2.1 the uncached alias (0x0C000000 + offset); 2.2 guests get the
                                cached alias in the arena and invalidate its line before each read */
    uint32_t sdMailbox;      /* HomeGuestSd, the SD sector service (2.2, section 3a), in the supervisor's guest
                                area; 0 = not available (ABI 2.0, 2.1) */

    /* The paused game (valid when HGA_FIXED_GAME is set). */
    char     gameCode[4];    /* from the game's NDS header */

    /* Values the menu reads from fixed addresses outside a session (Stage 0a
     * relocation list). Each is valid only when its HGA_FIXED_* bit is set. */
    uint32_t fixedValid;
    uint32_t backlightLevel; /* was 0x02003000: the boot chain's backlight word, captured by the loader at boot */
    uint32_t mbkWord;        /* was 0x02FFE1A0: DSi-header MBK word of the program the menu launched (the loader), at boot */
    uint32_t arm7ScfgLocked; /* was 0x02FFFDF0: 1 = the ARM7 SCFG is locked (always 1 in a DS-mode session) */
    uint32_t dsiWramMirror;  /* the systemdetails.cpp WRAM probe's answer: 0 = no DSi WRAM for the guest */
    uint8_t  dsiSettings[0x100]; /* was 0x02000400..0x020004FF: the launcher's DSi user settings, captured by the loader at boot */
    uint8_t  personalData[0x70]; /* was 0x02FFFC80: NVRAM personal data (the game's DS-mode copy, same console data) */
    char     menuPath[256];  /* the menu's own .nds path for NitroFS, NUL-terminated. ABI 2.0 fills the
                                standard install path (sd:/_nds/TWiLightMenu/dsimenu.srldr) and sets
                                HGA_FIXED_MENU_PATH only once the launch record carries the real one */

    HomeGuestReport report;  /* written by the guest before it returns */
    uint32_t fbAddress;      /* the displayed frame in VRAM (LCDC address of fbBank), valid after the first
                                present(); a guest may write it directly if it avoids tearing itself */
    /* ABI 2.1 */
    uint32_t gameFrame;      /* the paused game's picture (section 6a): 256x192 BGR555, 512-byte rows, in VRAM
                                (LCDC address of gameFrameBank); 0 = not available this session */
    uint32_t gameFrameBank;  /* 0..3 = VRAM bank A..D holding it; 0xFFFFFFFF when gameFrame is 0 */
    uint32_t gameFrameWhy;   /* HGA_GF_*: why gameFrame is 0 (HGA_GF_OK when it is set) */
    uint32_t prevExitCode;   /* the previous session's exit code (HGA_EXIT_*), 0 in the first session */
    uint32_t prevFaultPc;    /* with prevExitCode == HGA_EXIT_FAULT: the faulting instruction's address */
    uint32_t prevFaultPsr;   /* with prevExitCode == HGA_EXIT_FAULT: bits 0-4 the exception mode (0x17 abort,
                                0x1B undefined), bits 8-12 the mode the guest was in, bit 13 Thumb */
    /* ABI 2.2 */
    uint32_t firstFrameShown;/* 1: the supervisor has put header.firstFrame on the present() screen (from the
                                frame after the press): the takeover is done, and the guest's first present()
                                shows the transition's second frame; 0: the guest's first present() is the
                                takeover (as in 2.1) */
    uint32_t heapBudget;     /* the heap this session's lent[] leaves beyond the span (header.heapBudgetBytes,
                                rounded up to the window; the whole window when the header said 0) */
    uint32_t writeCount;     /* the ranges the session MPU lets the guest write (section 7): lent[] lies inside */
    HomeGuestRange write[3]; /* them, and the supervisor's guest area (the boot block, the default stacks,
                                present()'s state, the SD mailbox) is the rest; 32-byte aligned */
    uint32_t statusAddress;  /* HomeGuestStatus (section 3b), in the arena (cached alias, read-only): invalidate
                                its line before each read; 0 = not available (ABI 2.0, 2.1) */
    /* ABI 2.3 */
    uint32_t present2;       /* HomeGuestPresent: the other screen's frame (section 6b); 0 = not offered */
    uint32_t warmAddress;    /* the warm set in the arena (section 2a), 4 KiB aligned; 0 = none */
    uint32_t warmBytes;      /* its length (the file's) */
    /* 2.4: capabilities stay off until the corresponding service is verified. */
    uint32_t exitRecord;     /* HomeGuestExit, fixed writable guest-area slot; cleared every entry */
    uint32_t saveAge;        /* frames since last save at pause; UINT32_MAX = at least 60; 0 if unknown */
    uint32_t prevRefuse;     /* HGA_XR_*, the previous exit refusal (0 none) */
    uint32_t gameInfo;       /* read-only HomeGuestGameInfo in arena, 0 when unavailable */
    uint32_t sdWrite;        /* HGA_SDW_*, ON is never implied by the ABI version */
    uint32_t gameMainScreen; /* 0 automatic, 1 top, 2 bottom; resume options not enabled yet */
    uint32_t settingsRecords; /* settings-only record capability; never general sector writes */
    uint32_t reserved[5];    /* [4] the audio callback with HGA_BOOT_MUSIC; [0]-[3] (and [4] without music) the
                                supervisor's record of the previous visit's sound path, not for the guest */
    /* 2.6 */
    uint16_t gameScroll[4];  /* with HGA_BOOT_SCROLL: the game's values of the four HGA_HW_MAIN_WO words, in that
                                order, as the supervisor read them at this tap */
    /* 2.7 */
    uint16_t photoShrink;    /* with HGA_BOOT_PHOTO: how far the photo has shrunk already on the screen (section 6e),
                                Q12: 0 it stands whole, 4096 the card at rest */
    uint16_t reserved7;      /* zero */
    /* 2.8 */
    uint32_t lend;           /* HomeGuestLend (section 3c); 0: all of lent[] is there */
    /* 2.9 (section 6f) */
    uint32_t pageKeep;       /* HomeGuestPageKeep; 0: no page is kept */
    uint32_t pageSum;        /* with HGA_BOOT_PAGE: the sum the page on the screen was kept with */
    uint16_t pageKeys[32];   /* with HGA_BOOT_PAGE: what was pressed since the tap (HGA_PAGE_KEYS) */
    uint32_t lower;          /* with HGA_DISP_PAINTS: HomeGuestLower */
    uint32_t levels;         /* the guest's to set: the address, in its write window, of three words: the colours the level display has in its theme (home_close.h
                                HOME_LEVELS_KEY). When it is left the supervisor gives them to the display over the game. 0: they stay */
} HomeGuestBoot;
HGA_STATIC_ASSERT(sizeof(HomeGuestBoot) == 1024, "HomeGuestBoot layout");

/* 3c. Memory on demand (2.8). A program that owns all of main memory has its pages moved out of lent[] before the guest
 * runs. For a guest with HGA_GUEST_F_LENDS not all of them: its span (header.lentHiBytes, and 32 bytes behind it), and
 * header.heapFirstBytes from the start of the lent_lo range. boot->lend(end), with end inside a lent range or its end,
 * has the pages up to there moved out too and returns how far they are now (at least end), or 0: that memory is not to be
 * had, and nothing in it may be written. It takes no more than HGA_LEND_STACK bytes of the caller's stack. Interrupts that
 * may come at the call go on meanwhile; it can be called where none may, and it must not be called while it runs. */
typedef uint32_t (*HomeGuestLend)(uint32_t end);
/* THE LOWER SCREEN'S PICTURE of a held game whose main engine is ABOVE (HGA_DISP_PAINTS): painted by the loader out of what is put aside of it. to: 98,304 bytes of
 * the guest's, 32-byte aligned. HGA_LOWER_ROWS rows from row `from` on: the first call with 0, each next with what the one before returned. HGA_LOWER_DONE: it is
 * there; 0: this game has none. No interrupt comes during a call, some 160 lines: just after a blank's work. */
typedef uint32_t (*HomeGuestLower)(uint32_t to, uint32_t from);
#define HGA_LOWER_ROWS          32u
#define HGA_LOWER_DONE          192u
#define HGA_LEND_STACK          512u

/* boot->gameFrameWhy */
#define HGA_GF_OK               0u  /* gameFrame is set */
#define HGA_GF_NO_BANK          1u  /* every bank A-D feeds engine A's picture, engine B, or VRAM display */
#define HGA_GF_DISPLAY_MODE     2u  /* engine A was not showing its graphics (display off, VRAM or main-memory display) */
#define HGA_GF_LATE             3u  /* the bank is the ARM7's and the ARM7 did not reach its key service in time */
#define HGA_GF_INCOMPLETE       4u  /* the capture did not finish (reported at the first present(); gameFrame stays 0) */
#define HGA_GF_NO_SCROLL        5u  /* 2.6: the photo was taken, but the game's scroll words could not be read behind it */

/* boot->flags */
/* With this flag, reserved[4] is the address of a HomeGuestAudio callback.
 * Query with count=0 for the current mono cursor. Write at most 2048
 * mono samples. UINT32_MAX indicates a stalled or unavailable device. */
typedef uint32_t (*HomeGuestAudio)(uint32_t pos, const int16_t *samples, uint32_t count);
#define HGA_BOOT_MUSIC          (1u << 8)
#define HGA_BOOT_CLOCK_133      (1u << 0)  /* the session runs the ARM9 at 133 MHz */
#define HGA_BOOT_CLOCK_LOCKED   (1u << 1)  /* SCFG was locked: the session runs at 67 MHz */
#define HGA_BOOT_TIMERS23       (1u << 2)  /* the guest may use ARM9 timers 2 and 3 and their IRQs */
#define HGA_BOOT_SAVE_OPEN      (1u << 4)  /* non-resume exits refused */
#define HGA_BOOT_ENDS           (1u << 5)  /* verified teardown/reset service available */
#define HGA_BOOT_BOUND_EXIT     (1u << 7)  /* Close and Switch require reserved[0] = session in exit */
#define HGA_BOOT_SWITCH         (1u << 6)  /* confirmed switch through ARM7 loader return available */
#define HGA_BOOT_ARENA_RW       (1u << 3)  /* the arena is writable this session (HGA_GUEST_F_ARENA_RW) */
#define HGA_BOOT_HARDWARE       (1u << 11) /* 2.5 (bit 9 is home_trace.h's HGT_FLAG, set on every visit): this is a hardware session (section 6c): both 2D engines, the video
                                              memory, sprite tables and palettes are the guest's until it returns */
#define HGA_BOOT_LID_SLEEP      (1u << 12) /* 2.5: HGA_SD_SLEEP is served and a shut lid does not force a return
                                              (the guest's header has HGA_GUEST_F_LID_SLEEP) */
#define HGA_BOOT_TOUCH          (1u << 10) /* 2.5: keys.penX / penY are filled */
#define HGA_BOOT_PHOTO          (1u << 13) /* 2.6 (section 6d): the paused game's main picture stands on its screen as
                                              the guest's own twelve sprites; boot->gameFrameBank says which case */
#define HGA_BOOT_KEEP           (1u << 14) /* 2.6: after HGA_EXIT_ASIDE the guest stays in memory */
#define HGA_BOOT_KEPT           (1u << 15) /* 2.6: this call is keep->goOn of a guest that stayed in memory */
#define HGA_BOOT_SCROLL         (1u << 16) /* 2.6: boot->gameScroll[] holds the game's four HGA_HW_MAIN_WO values. Set
                                              with every HGA_BOOT_PHOTO (with the photo standing nothing is black, so
                                              the guest cannot measure where it is not seen: the supervisor reads them
                                              behind the photo while it stands whole, and when that reading fails there
                                              is no photo that visit). The guest does NOT measure; it may write the
                                              four words at once, and reports as ever: scroll[] = these values and
                                              HGA_HW_REPORT_SCROLL_MEASURED before its first write to any of them. The
                                              supervisor writes its own reading back at the return whatever is reported */
#define HGA_BOOT_PREPARE        (1u << 17) /* 2.7 (section 6e): nobody asked for Home: get ready behind the held screens,
                                              show nothing, and return HGA_EXIT_ASIDE */
#define HGA_BOOT_WHITE          (1u << 18) /* 2.7 (section 6e): with HGA_BOOT_PHOTO: the screen without the photo stands
                                              full white by its engine's brightness word (0x4010), not 0 */
#define HGA_BOOT_STANDS         (1u << 19) /* 2.7 (section 6e): with HGA_BOOT_PREPARE: a picture stands on the screens */
#define HGA_BOOT_OPENED         (1u << 26) /* Only after the supervisor has accepted this session's sealed Close (HGA_BOOT_STAYS).
                                              The last entry added to lent[] is now available to the guest and card service until exit.
                                              Nothing before this flag. Check the range first: DTCM can shorten it. The original heap
                                              does not grow. No other addresses become the guest's, even where the MPU would permit
                                              a store. There is no return to the game, including on fault or a broken Switch. */
#define HGA_CLOSED_BASE  0x02001000u       /* (the first 4 KB: the restart's record, home_close.h) */
#define HGA_CLOSED_END   0x02400000u
#define HGA_CLOSED_LEAST 0x00100000u       /* less than this is not worth the flag */
#define HGA_BOOT_PAGES          (1u << 25) /* after a Close that stayed, a request for the Settings or the manual that names the menu's ground, too
                                              (home_then.h), makes the console's restart open that program itself, not the menu. The loader does
                                              not look at the two files (a start would take longer): the guest names the ground only for one that
                                              is whole and built to be opened so (homeCloseMenuAllows, home_close.h), and else asks as without this */
#define HGA_BOOT_PAPER          (1u << 20) /* a hardware guest may leave by Close or Switch with both screens in the plain colours
                                              its exit record names (home_close.h, home_switch.h): no layer on either
                                              engine, both backdrops in them, both brightness words 0. The supervisor then
                                              keeps them. Without this flag such a guest leaves both screens white */
#define HGA_BOOT_PAGE           (1u << 22) /* 2.9 (section 6f): the page the guest kept stands on the main engine's screen */

#define HGA_BOOT_GROWS          (1u << 23) /* 2.8 (section 6d): the guest may put itself aside while its photo still grows: aside.pose says how far it is, and
                                              the supervisor goes on from there while it brings the game's memory back */
#define HGA_BOOT_SAVE_LOST      (1u << 24) /* 2.9: a piece of the game's last save is not on the memory card: it refused it four times. Said at every visit until
                                              a save went well. The guest tells the player */
#define HGA_BOOT_STAYS          (1u << 21) /* 2.8: after a Close the guest may stay, as the menu, until another title is started. It writes the sealed
                                              Close record as ever and does not return; at the next vertical blank it takes the supervisor
                                              notes that the game is closed (leave the record alone for two). From then on the game never comes
                                              back: whatever ends the guest but a Switch is this Close (a fault, HGA_EXIT_RESUME, a Switch record that
                                              does not check), POWER and the lid force nothing, and a Switch may name the closed title itself (with
                                              another activeIdentity). Without this flag (an older supervisor, or a visit in which a Close would be
                                              refused: a save just written) the guest returns with the record, as ever */
#define HGA_BOOT_PAGES          (1u << 25) /* after a Close that stayed, a request for the Settings or the manual that names the menu's ground, too
                                              (home_then.h), makes the console's restart open that program itself, not the menu. The loader does
                                              not look at the two files (a start would take longer): the guest names the ground only for one that
                                              is whole and built to be opened so (homeCloseMenuAllows, home_close.h), and else asks as without this */

/* 2.5 states what was already so: the heap is a LIST. lent[] holds up to HGA_LENT_MAX pieces (today two or
 * three: above the arena, and the low piece on both sides of the game's fast data memory); the guest's span
 * (header.lentHiBytes) is the start of lent[0], everything else is heap, and boot->heapBudget is its total
 * over all pieces. A request is served whole from one piece or refused: a guest must size anything it sizes
 * from "free memory" (a cover pool) from boot->heapBudget and the pieces in lent[], never from the distance
 * between one piece's end and its break, and no single block may exceed the largest piece. */

/* boot->reason */
#define HGA_REASON_HOTKEY       1u         /* the in-game Home hotkey */
#define HGA_GUEST_F_BELOW       (1u << 9)  /* with HARDWARE and a keep only: photo[1] of the keep is the way the lower picture stands while Home comes (HGA_DISP_BELOW),
                                              and the photo's way to the card stops at pose 1536 before the guest's call (photoShrink) */
#define HGA_REASON_POWER_TAP    2u         /* a POWER tap (later stages) */

/* boot->displayFlags */
#define HGA_DISP_ENGINE_A_TOP   (1u << 0)  /* present() frames appear on the top screen (engine A is on top);
                                              clear: on the bottom screen. The game's setting is kept. */
#define HGA_DISP_OTHER_DIMMED   (1u << 2)  /* legacy supervisor applied a Home dim to the other screen; no longer unconditional */
#define HGA_DISP_PRESENT2       (1u << 3)  /* 2.3: present2() can take the other screen this session */
#define HGA_DISP_PAINTS         (1u << 5)  /* boot->lower is there, this game's main engine is above, and its lower screen is not dimmed */
#define HGA_DISP_LOWER          (1u << 4)  /* the lower screen's picture as it was at the tap lies in the guest's rows for it (HomeGuestKeep.lower). For a game whose main
                                              engine is below: that one is captured beside the painting of the upper one. The others' comes out of their memory */

#define HGA_DISP_BELOW          (1u << 6)  /* the lower screen shows the game's own picture as it was at the tap, by photo[1] of the keep: block B, engine 0, twelve sprites.
                                              Clear: the plain colour, as ever */

/* boot->fixedValid */
#define HGA_FIXED_BACKLIGHT     (1u << 0)
#define HGA_FIXED_MBK           (1u << 1)
#define HGA_FIXED_SCFG7         (1u << 2)
#define HGA_FIXED_WRAM          (1u << 3)
#define HGA_FIXED_DSI_SETTINGS  (1u << 4)
#define HGA_FIXED_PERSONAL      (1u << 5)
#define HGA_FIXED_MENU_PATH     (1u << 6)
#define HGA_FIXED_GAME          (1u << 7)

/* ------------------------------------------------------------------------ */
/* 3a. The SD sector service (2.2)                                           */
/* ------------------------------------------------------------------------ */

/* nds-bootstrap's ARM7 (its Home key service, the same loop that samples the
 * keys) reads SD sectors for the guest: the DSi's SD card, 512-byte sectors
 * counted from the card's start (the guest parses the partition table
 * itself). Read-only in 2.2: any other op is refused.
 *
 * boot->sdMailbox points at a HomeGuestSd in the supervisor's guest area
 * (cached alias, two cache lines, each with one writer). One request at a
 * time:
 *   1. the guest makes sure no D-cache line covers the buffer (clean and
 *      invalidate [buffer, buffer + 512 * count)), fills req.op, sector,
 *      count and buffer and cleans the req line; then writes req.seq = the
 *      previous seq + 1 and cleans the line again (two write-backs, so the
 *      ARM7 never sees the new seq with old fields);
 *   2. the ARM7 checks the request (op, 1 <= count <= HGA_SD_MAX_SECTORS,
 *      buffer 32-byte aligned and wholly inside boot->lent[]), reads the
 *      sectors into the buffer, then writes rep.status and rep.sectors, and
 *      rep.seq = req.seq last;
 *   3. the guest polls rep.seq, invalidating the rep line before each read,
 *      until it equals req.seq; then rep.status says whether the buffer holds
 *      the sectors.
 * The ARM7 polls the mailbox continuously while the session is open (a few
 * microseconds apart). A request never started before the guest returns is
 * dropped; the guest must not return with one in flight. */
#define HGA_SD_READ             1u
#define HGA_SD_WRITE            2u
#define HGA_SD_SYNC             3u
#define HGA_SD_PROTECTED        4u
#define HGA_SD_WRITES_OFF       5u
#define HGA_SD_BUSY_TIMEOUT     6u
/* The lid (2.5, a hardware session whose boot->flags has HGA_BOOT_LID_SLEEP): op HGA_SD_SLEEP, the other request
 * words ignored. The guest makes it when keys.held shows HGA_KEY_LID, after it has stopped its own sound and with
 * no other request in flight. The ARM7 switches the sound amplifier off, then both backlights, waits until the
 * lid has been open for two frames, switches the backlights on, then the amplifier, lets two frames pass and
 * answers: rep.status HGA_SD_OK, rep.sectors = frames the lid was shut (0: it was open at the request, nothing
 * was switched). While it waits the keys and the status line stand still (the key sample is a fresh one when
 * the answer comes: the lid reads open); the guest goes on taking its
 * vertical-blank interrupts and draws nothing new. rep.status HGA_SD_BUSY_TIMEOUT: the paused game has a
 * transfer open on the power chip's bus (it stays so for the whole visit), so nothing was switched: the
 * backlights and the amplifier stayed on. The request waited for the lid all the same and rep.sectors is the
 * frames shut; the guest stays up. So the guest makes its own screens black and its own sound silent BEFORE
 * the request and brings them back after the answer, whichever status it gets. */
#define HGA_SD_SLEEP            12u         /* 7 to 11 are home_settings_store.h's */
/* The screens' brightness: op HGA_SD_BRIGHTNESS, req.sector = the level, 0 to 4, the other request words ignored. The ARM7 writes
 * it to the power chip's register 0x41 and nothing else; it stays when the game goes on, and nothing of it is kept in the console's
 * own memory. rep.status HGA_SD_OK, rep.sectors = the level; HGA_SD_BUSY_TIMEOUT: the chip's bus was in use or the chip did not
 * take it, ask again; HGA_SD_BAD_REQUEST: no such level, or a loader without this order. The status line
 * (HomeGuestStatus.brightness) says the new level from its next sample on. */
#define HGA_SD_BRIGHTNESS       20u         /* outside the quick swap commands, including the launch voice */
/* GAMES THAT WAIT (lanes/SWITCH, a trial: HOME_HOP=1; HGA_SD_BAD_REQUEST = not offered here: another build, or a program in DSi mode). Seven places, 1 to 7, or fewer;
 * of the open games, the running one counted, there are at most one fewer than places. The answer comes at once: rep.status HGA_SD_OK, rep.sectors 0 = yes, else why not (home_hop.h HOP_NO_*).
 * ASK 0: can the running game wait? (HOP_NO_ROOM: yes, if another one goes first. HOP_NO_CHIP: not this time.) ASK a place: can the game in it come back?
 *   Neither ASK nor GO ends anything: one that never can still waits there until the player was told and Home DROPs it (HOP_NO_NOW, _CARD, _FAT and _CHIP say
 *   nothing about it). req.buffer, if not 0: 512 bytes, its two paths (game, save) as HomeGuestGameInfo has them.
 * GO: go to the game in that place. HOP_NO_NOW: a save is under way, ask again. After a yes Home goes on drawing and ends itself (resume, or aside) when
 *   rep.reserved[1] is rep.reserved[2]; it may end before that. There is no way back but another hop.
 *   HOME STAYS over the hop if it ends by HGA_EXIT_ASIDE then (6d: its record as ever, photo 0): the first POWER in the other game calls goOn, as if Home
 *   had been put aside in that game. Its two last pictures stand as home_hop.h HOP_STAND_SUB says. At goOn all is as Home left it, picture memory, colours
 *   and sprites too, but for three stretches of 96 KB that hold anything: its rows (keep->rows; so not inside the blocks it gives away) and the first 96 KB
 *   of blocks B and C, where the two pictures lay. boot->session is the other game's count: not one more than the record's. Whatever Home knows of the
 *   running game is another's: paths, save, row, clock, settings. By any other exit it goes as before, and the next POWER starts it anew.
 * KEEP 0: the running game shall wait when Home ends by HGA_EXIT_SWITCH. DROP: the game in that place is an ordinary closed game from now on.
 *   KEEP a place, req.buffer: 512 bytes, the path of the game that starts, as the start gets it: the game in that place was chosen to close for it. It goes on
 *   waiting until the new one has really run (home_hop.h ONE TOO MANY): nothing is lost if it does not start. KEEP HOP_KEEP_BACK | the same number (0: none):
 *   taken back, up to the last refresh of Home.
 * PRINT: the running game's last picture, for its place: req.buffer: HOP_PRINT_SECTORS sectors in Home's memory, laid out as HOP_PICTURES says (home_hop.h),
 *   req.sector: the clock now, seconds since 2000. Answered at once, before a byte is written: the picture must lie there unchanged until Home ends or has
 *   made its choice (GO or KEEP answered). The second and third word of its sector 55, if not 0: where the upper and the lower
 *   picture lie (192 sectors each, for HOP_PICTURES +56 and +248), and then only the first 56 sectors are read from req.buffer. Bit 1 of the first word says that
 *   there is a lower one. The same holds for that memory. Without a PRINT in the visit in which it is left a game has no picture and no time.
 * LIST: req.buffer: HOP_SPOTS times 320 bytes (home_hop.h HopRow), one for each place, those with nothing in them all 0.
 * Live all the while, asked or not: rep.reserved[0] pieces of the running game that are out, [1] of the other one that have come, [2] how many there are of each.
 * Each costs one to three refreshes of the card's time, none of Home's. */
#define HGA_SD_HOP_GO           13u
#define HGA_SD_HOP_ASK          14u
#define HGA_SD_HOP_KEEP         15u
#define HGA_SD_HOP_DROP         16u
#define HGA_SD_HOP_PRINT        17u
#define HGA_SD_HOP_LIST         18u
#define HGA_SD_HOP_VOICE        19u   /* the next start's launch voice: `to`: the four words of a sound channel. It rings as soon as the held game's sound is noted down, while the rest of it
                                         is written away; sector 1: the console's restart follows, which waits for its end. No `to`: none after all */
#define HGA_SD_HOP_LAST         HGA_SD_HOP_VOICE
#if HGA_SD_BRIGHTNESS <= HGA_SD_HOP_LAST
#error "Brightness must follow the quick swap commands"
#endif
#define HGA_SDW_ON              (1u << 0)
#define HGA_SDW_NO_MUTEX        (1u << 1)
#define HGA_SDW_NO_LIST         (1u << 2)
#define HGA_SDW_FS              (1u << 3)
#define HGA_SDW_POWER           (1u << 4)
#define HGA_SDW_UNAVAILABLE     (1u << 5)  /* guard/service not integrated; no writes or SYNC success */
#define HGA_SDW_AFTER_CLOSE     (1u << 6)  /* HGA_SD_WRITE is served once the guest has given the game up (HGA_BOOT_STAYS, its record of the
                                              Close whole) and the game's last save is through; before that HGA_SD_WRITES_OFF. HGA_SD_OK
                                              means the sectors are on the card. Any sector but 0: the guest's file system knows where */
#define HGA_SD_MAX_SECTORS      128u        /* 64 KiB per request */
#define HGA_SD_OK               0u
#define HGA_SD_BAD_REQUEST      1u          /* op, count or seq */
#define HGA_SD_BAD_BUFFER       2u          /* not 32-byte aligned or not inside boot->lent[] */
#define HGA_SD_IO_ERROR         3u          /* the card did not answer; the buffer is undefined */

typedef struct HomeGuestSdRequest {         /* written by the guest */
    uint32_t seq;
    uint32_t op;             /* HGA_SD_READ */
    uint32_t sector;
    uint32_t count;          /* sectors */
    uint32_t buffer;         /* ARM9 address (0x02 alias), 32-byte aligned */
    uint32_t reserved[3];
} HomeGuestSdRequest;
typedef struct HomeGuestSdReply {           /* written by the ARM7 */
    uint32_t seq;            /* == req.seq once the request is answered */
    uint32_t status;         /* HGA_SD_* */
    uint32_t sectors;        /* sectors read */
    uint32_t served;         /* requests answered this session */
    uint32_t reserved[4];
} HomeGuestSdReply;
typedef struct HomeGuestSd {
    HomeGuestSdRequest req;
    HomeGuestSdReply rep;
} HomeGuestSd;
HGA_STATIC_ASSERT(sizeof(HomeGuestSdRequest) == 32 && sizeof(HomeGuestSdReply) == 32, "one writer per cache line");

/* ------------------------------------------------------------------------ */
/* 3b. The status line (2.2)                                                 */
/* ------------------------------------------------------------------------ */

/* The clock and the power chip belong to the ARM7, which the guest never
 * runs code on. The ARM7 service samples them for the guest while the session
 * is open: when it starts, the clock about once a second and the power chip
 * every 8 frames after that. boot->statusAddress points at one cache line in
 * the arena that only the ARM7 writes; the guest reads it like the key sample
 * (seqlock: invalidate the line, read seq, the fields, invalidate, seq again;
 * use it only if both reads are equal and even).
 *   - The clock is read only while no transaction of the paused game's is
 *     open on it (the chip select is low) and the service puts its control
 *     register back as it found it; otherwise the last sample stands.
 *   - The power chip (DSi only) is read only while its bus is idle.
 * rtc[] holds the clock's own registers, BCD, as read: year (20yy), month,
 * day, weekday, hour (bit 6: PM), minute, second; rtcStatus1 bit 1 says the
 * clock counts hours 0-23 (else 1-12 with the PM bit). It is the console's
 * local time, which the menu shows as it is. */
#define HGA_STATUS_RTC          (1u << 0)   /* rtc[] and rtcStatus1 hold a sample from this session */
#define HGA_STATUS_PM           (1u << 1)   /* battery, volume and brightness hold one */

typedef struct HomeGuestStatus {            /* written by the ARM7 */
    uint32_t seq;            /* odd while the ARM7 writes the line */
    uint32_t samples;        /* samples written this session (0: none yet) */
    uint8_t  rtc[7];         /* BCD: year, month, day, weekday, hour (bit 6 PM), minute, second */
    uint8_t  rtcStatus1;     /* the clock's status register 1 (bit 1: 24-hour mode) */
    uint8_t  battery;        /* power chip register 0x20: bits 0-3 the level, bit 7 charging */
    uint8_t  volume;         /* power chip register 0x40: 0-31 */
    uint8_t  brightness;     /* power chip register 0x41: the backlight level, 0-4 */
    uint8_t  valid;          /* HGA_STATUS_* */
    uint32_t rtcSamples;     /* clock samples this session */
    uint32_t rtcSkipped;     /* clock samples skipped: the game had a transaction open on it */
    uint32_t volumePresses;  /* volume-button presses, up or down, an end of the scale included (the levels alone cannot
                                show that one). In steps of 64, the chip's own bit (this block has no byte to spare);
                                never reset, and written between samples: homeGuestInput.h hgaVolumeEnds. Was reserved,
                                and a service that does not count leaves it alone */
} HomeGuestStatus;
HGA_STATIC_ASSERT(sizeof(HomeGuestStatus) == 32, "HomeGuestStatus is one cache line");

/* ------------------------------------------------------------------------ */
/* 4. Entry and exit                                                         */
/* ------------------------------------------------------------------------ */

/* Entry: uint32_t entry(const HomeGuestBoot *boot), reached with BLX.
 *   - ARM9 in SYS mode (0x1F), CPSR I=1 and F=1, IME=0, IE=0.
 *   - SP_sys, SP_irq and SP_svc point at supervisor-provided stacks (16 KiB,
 *     4 KiB, 4 KiB inside HGA_SV_RESERVE_*). The guest may set its own inside
 *     boot->lent[]; the supervisor saves and restores every banked register
 *     of the paused game (all modes), so the guest need not preserve banked
 *     SP/LR/SPSR for anyone.
 *   - With header.irqEntry set, [DTCM+3FFCh] holds the supervisor's tail
 *     dispatcher (section 5); with 0, it is unchanged and IRQs stay masked.
 *   - D-cache clean and invalidated, I-cache invalidated, session MPU active
 *     (section 7), clock as boot->flags says, display as section 6 says.
 *   - Lent memory is NOT zeroed: the guest clears its BSS and copies its
 *     initialised data from the image at every entry.
 *
 * Exit: return from entry with r0 = HGA_EXIT_*, from the entry frame (the
 * guest's own unwinding brings any exit-from-anywhere back there). Leave:
 *   - CPSR I=1, IME=0; the guest's timers stopped and their IE bits cleared;
 *   - DISPSTAT as it was at entry; D-cache clean and invalidated;
 *   - boot->report filled in.
 * The supervisor then restores everything else (section 8) and resumes. */
typedef uint32_t (*HomeGuestEntry)(const HomeGuestBoot *boot);

#define HGA_EXIT_RESUME         0u  /* give the game back */
#define HGA_EXIT_CLOSE          1u  /* end the game, go to the menu (ABI 2.0: logged, then resumes) */
#define HGA_EXIT_SWITCH         2u  /* launch another title (ABI 2.0: logged, then resumes) */
#define HGA_EXIT_POWEROFF       3u  /* power off (ABI 2.0: logged, then resumes) */
#define HGA_EXIT_RESET          4u  /* restart the paused title; requires HGA_BOOT_ENDS */
#define HGA_EXIT_ASIDE          5u  /* 2.6 (section 6d): give the game back, the photo's way; with HGA_BOOT_KEEP the
                                       guest stays in memory and the next visit calls keep->goOn */
#define HGA_EXIT_MAGIC          0x31584748u /* HGX1 */
#define HGA_XF_MAIN_SCREEN      (1u << 0)
#define HGA_XR_UNSUPPORTED      1u
#define HGA_XR_RECORD           2u
#define HGA_XR_FS               3u
#define HGA_XR_SAVE_OPEN        4u
#define HGA_XR_NO_MUTEX         5u
#define HGA_XR_SWITCH           6u

typedef struct HomeGuestExit {
    uint32_t magic, code, flags;
    uint16_t holdTop, holdBottom;
    uint32_t fsClean, mainScreen;
    uint32_t reserved[9];    /* [0] is session with HGA_BOOT_BOUND_EXIT, others zero */
    uint8_t launch[256];     /* HomeSwitchRequest (HSW1 v1), SWITCH only */
    uint32_t check;          /* FNV-1a over the preceding 316 bytes */
} HomeGuestExit;
HGA_STATIC_ASSERT(sizeof(HomeGuestExit) == 320, "HomeGuestExit layout");

#define HGA_GAME_INFO_MAGIC     0x31474748u /* HGG1 */
#define HGA_GAME_INFO_PATHS     1u
typedef struct HomeGuestGameInfo {
    uint32_t magic, flags;
    char ndsPath[256], savPath[256];
} HomeGuestGameInfo;
HGA_STATIC_ASSERT(sizeof(HomeGuestGameInfo) == 520, "HomeGuestGameInfo layout");

#define HGA_EXIT_FAULT          0x80000000u  /* never returned by a guest: the supervisor caught a CPU exception */
#define HGA_EXIT_FORCED         0x80000001u  /* never returned by a guest: 2.5, a hardware session the supervisor ended
                                                itself (section 6c: POWER or the lid not answered in HGA_HW_FORCE_FRAMES) */
#define HGA_EXIT_DAMAGED        0x80000002u  /* never returned by a guest: its image was damaged while it waited and could not be
                                                mended, so it was not called (home_guard.h) */
/* Any other value is logged as a guest fault and the game resumes.
 *
 * Faults (2.1): while the guest runs, the NDS BIOS debug vector [0x027FFD9C]
 * holds the supervisor's catcher (the game's value is put back at exit, with
 * the 32 bytes below it that the BIOS uses as its stack). A data or prefetch
 * abort (for example a stray access that the session MPU stops) or an
 * undefined instruction anywhere in the guest, in present() or in the IRQ
 * entry ends the session there: the supervisor records the fault, restores
 * the game's context exactly as for a return, and resumes the game, with the
 * guest's last presented frame (if any) replaced by the game's picture on the
 * next frame as after a normal exit. The next session's boot block reports it
 * (prevExitCode = HGA_EXIT_FAULT, prevFaultPc, prevFaultPsr). The guest gets
 * no chance to clean up, so nothing outside its lent memory may depend on its
 * exit path. Sessions need the NDS BIOS (nds-bootstrap runs DS titles on it);
 * with the DSi BIOS the supervisor refuses the session. */

/* ------------------------------------------------------------------------ */
/* 5. Interrupts and timers                                                  */
/* ------------------------------------------------------------------------ */

/* While the guest runs, [DTCM+3FFCh] = the supervisor's tail dispatcher. On
 * a VBlank (IE&IF bit 0, VCOUNT >= 192) it re-arms the paused game's repeating
 * raster DMAs, so the game's pictures still on screen stay intact (engine B's
 * for the whole session, engine A's until the first present()); then it
 * branches to header.irqEntry with lr = the BIOS return and SP_irq untouched.
 * It uses only r0-r3 and r12 (saved by the BIOS), pushes nothing and never
 * writes IF. So the guest's entry is called exactly as the BIOS calls any NDS9
 * IRQ handler: IRQ mode, ARM state, {r0-r3,r12,lr} pushed on SP_irq.
 *   - A guest that takes IRQs enables VBlank (bit 0) and acknowledges it every
 *     frame; its IE writes keep bit 0 set while its IRQs are on.
 *   - The guest may enable only the IE bits in boot->irqAllowed, and it
 *     acknowledges only the IE&IF bits it enabled. Other pending IF bits
 *     belong to the paused game: leave them set.
 *   - [DTCM+3FF8h] (BIOS IntrWait bits) is the game's word; the guest may use
 *     it through the BIOS during the session. The supervisor restores both
 *     DTCM words at exit.
 *   - Timers: the supervisor stops all four ARM9 timers at entry and restores
 *     counter, reload and control at exit. With HGA_BOOT_TIMERS23 the guest may
 *     use timers 2 and 3. At exit the supervisor puts IF bits 5-6 back to their
 *     entry values: a game timer IRQ that was pending and that the guest
 *     acknowledged is raised again; one the guest left pending is cleared.
 *   - VBlank/HBlank/VCount are periodic. At exit the supervisor puts IF bits
 *     0-2 back as they were when the game paused: a flag raised by the frames
 *     spent in Home that was not pending then is acknowledged, so the game
 *     never sees an interrupt for a frame it did not live through. */
#define HGA_IRQ_VBLANK          (1u << 0)
#define HGA_IRQ_HBLANK          (1u << 1)
#define HGA_IRQ_VCOUNT          (1u << 2)
#define HGA_IRQ_TIMER2          (1u << 5)
#define HGA_IRQ_TIMER3          (1u << 6)
#define HGA_IRQ_ALLOWED_BASE    (HGA_IRQ_VBLANK | HGA_IRQ_HBLANK | HGA_IRQ_VCOUNT)

/* ------------------------------------------------------------------------ */
/* 6c. The hardware session (2.5): the guest draws with the console's engines */
/* ------------------------------------------------------------------------ */

/* Asked for with HGA_GUEST_F_HARDWARE, granted with HGA_BOOT_HARDWARE. Sections
 * 6, 6a and 6b do not apply: boot->present, present2, gameFrame, fbAddress and
 * firstFrameShown are 0 and header.firstFrame is ignored.
 *
 * The rule behind every list below: a word of the screen hardware that cannot
 * be read back ("hidden": scroll, rotation and scale, window edges, mosaic,
 * fade level) still holds the paused game's value, and nothing notes the
 * game's writes to it in play (no trap: a trap moves the game's own stores in
 * time). So a hidden word is either never written by the guest, or measured by
 * the guest before its first write and written back by it before it returns.
 *
 * What the supervisor has done before entry(): the game's picture is cut to
 * black; every READABLE display word, the nine block-mapping words, both
 * sprite tables, both palettes and all 656 KiB of video memory are put aside;
 * the game's repeating block transfers are stopped. The 3D chip keeps drawing
 * the standing scene unseen and is not touched by anyone.
 *
 * What the guest finds:
 *   - both brightness words (0x0400006C, 0x0400106C) at full black (0x8010);
 *   - both display control words HGA_HW_DISPCNT_ENTRY (display on, no layer
 *     on: the backdrop colour, behind the black; never 0, "display off", which
 *     is white and which the brightness word may not cover); both engines'
 *     layer control, blend control, blend alpha, window in/out and the capture
 *     word 0; every hidden word of both engines as the game left it;
 *   - the nine block-mapping words 0 (nothing mapped); video memory, sprite
 *     tables and palettes hold leftovers, not zero;
 *   - the screen power word (0x04000304) with both 2D engines on; its
 *     screen-exchange bit as the game had it (boot->displayFlags says which
 *     engine is on top, as in section 6);
 *   - timers as in section 5; boot->dmaFree as in section 6;
 *   - no vertical-blank, line-blank or line-match interrupt pending from
 *     before: the first vertical-blank interrupt it takes after switching its
 *     own on is a vertical blank.
 *
 * The guest MAY write, from entry to its return:
 *   - second engine: display control, the four layer control words, blend
 *     control and blend alpha, window in/out, brightness. NO hidden word
 *     (0x04001010-0x0400104F, 0x04001054): a picture that needs none (sprites,
 *     layers at the game's scroll switched off);
 *   - main engine: display control EXCEPT bit 3 (3D on layer 0: stays 0); the
 *     four layer control words; blend control and blend alpha; window in/out;
 *     brightness; and of the hidden words ONLY the four in HGA_HW_MAIN_WO, and
 *     only after it has measured the game's values of exactly those (a known
 *     pattern on its own layers behind the black, one capture of the main
 *     engine into a block it has mapped, the pattern's place gives the values).
 *     For that it may write the capture word (0x04000064) during its first
 *     frames, before its picture comes up; the word is 0 again when it does;
 *   - all video memory through any mapping, both sprite tables, both palettes
 *     (extended palettes included), the nine block-mapping words;
 *   - the screen-exchange bit (bit 15) of the screen power word, nothing else
 *     in that word;
 *   - display status (0x04000004): its interrupt enables and line-compare.
 * The guest must NEVER write:
 *   - any other hidden word of the main engine: scroll of layers 0 and 3,
 *     rotation and scale (0x04000020-0x0400003F), window edges
 *     (0x04000040-0x04000047), mosaic (0x0400004C), fade level (0x04000054);
 *   - any 3D port (0x04000060, 0x04000320-0x040006A3) or the two 3D power bits;
 *   - a block-transfer word (2.5 hardware guests copy with the processor);
 *   - sound channels and sound words, timers 0 and 1, any DSi configuration
 *     word (0x04004000-0x04004FFF), the second processor's memory, anything
 *     outside boot->write[] (section 7 stops those).
 *
 * The four HGA_HW_MAIN_WO words: the guest puts the game's values, as it
 * measured them, into HomeGuestHwReport.scroll[] and sets
 * HGA_HW_REPORT_SCROLL_MEASURED in boot->report.reserved[1] BEFORE its first
 * write to any of them. The supervisor writes those values back at every
 * return, a fault and a forced return included (the guest need not). If the
 * measurement failed and the guest writes the words all the same, it sets
 * HGA_HW_REPORT_SCROLL_UNKNOWN instead: the supervisor then leaves them 0 and
 * the visit's record says "not exact". With neither bit set the supervisor
 * takes the words as never written.
 * At its return with HGA_EXIT_RESUME the guest leaves both brightness words at
 * full black, reached by its own closing motion (the supervisor writes them
 * black again in any case). At HGA_EXIT_CLOSE and HGA_EXIT_SWITCH it may leave
 * both at full white (0x4010) instead: they then stay white into the next
 * start. Everything else may be left as it is. The
 * supervisor puts all of it back under the black, lets a frame pass for the
 * 3D scene, brings the game's picture up and releases the game.
 * boot->report.reserved[0]: the address of the guest's HomeGuestHwReport,
 * inside memory it may write (0 = none); its counters go into the visit's
 * record (words 16 to 29).
 * The forced return: after a POWER tap (keys.powerTaps moves) or with the lid
 * closed (HGA_KEY_LID) the guest returns HGA_EXIT_RESUME within
 * HGA_HW_FORCE_FRAMES vertical blanks. If it has not, the supervisor ends the
 * session from the guest's next vertical-blank interrupt, wherever the guest
 * is, and goes back to the game as after a fault (boot->prevExitCode of the
 * next visit is HGA_EXIT_FORCED). It can only do so while the guest takes
 * that interrupt: a hardware guest keeps header.irqEntry set and the
 * vertical-blank interrupt enabled whenever it could wait on anything.
 * A hardware guest starts at entry() on every visit (nothing of it survives a
 * return except what it keeps through the settings records); a warm set
 * (section 2a) is given as before, placed between the image and
 * HGA_HW_ASIDE_BASE. A hardware guest never sets HGA_GUEST_F_ARENA_RW (what
 * is put aside lies in the arena). */
#define HGA_HW_BRIGHT_BLACK     0x8010u

/* ------------------------------------------------------------------------ */
/* 6d. The photo and the kept guest (2.6, hardware sessions only)             */
/* ------------------------------------------------------------------------ */

/* THE PHOTO. When a large video block (A-D) does not feed the game's MAIN
 * picture in the frame after the press, the supervisor photographs that
 * picture (the main engine's, 3D layer included, 256x192) into it, and the
 * guest is called with the photo STANDING ON ITS SCREEN AS THE GUEST'S OWN
 * TWELVE SPRITES: HGA_BOOT_PHOTO, no black frame before. Otherwise there is
 * no photo and everything is 2.5's: both screens black (boot->gameFrameWhy
 * says why). The block the photo is taken into is never the block the case's
 * pieces go to: when that is the game's only free one, there is no photo.
 * The photo is also left as plain rows (256x192, 512 bytes a row, top bit
 * set) at keep->rows, 98,304 bytes of the guest's own memory which the
 * supervisor uses as its working room around every call and return: the
 * guest must not count on its content between a return and the next call, and
 * keeps it out of the stretch its sum covers.
 * A game's brightness word that dims its main screen is worked into the dots
 * (pieces and rows): the photo is what was seen.
 *
 * The case: keep->photo[0] when the game's main picture is on the TOP screen,
 * keep->photo[1] when it is on the bottom; boot->gameFrameBank is the case
 * number and boot->gameFrame the pieces' address. The plan of a case names:
 *   - engine: which of the GUEST's engines shows that screen (0 main, 1
 *     second); it follows from keep->mainOnTop (photo[0].engine is 1 -
 *     mainOnTop, photo[1].engine is mainOnTop) and is checked against it; so
 *     it is that engine's sprite table and sprite memory;
 *   - blockWord: bits 0-7 the value, bits 8-11 which of the nine
 *     block-mapping words (0 = A .. 8 = I), that makes `pieces` exist;
 *   - pieces: where the twelve 64x64 pieces go (8 KiB each, one after the
 *     other; piece b = column b & 3, row b >> 2 of the picture; 128 bytes a
 *     row, a dot is 15-bit colour with the top bit set);
 *   - oamFirst, oam[12][3]: twelve consecutive entries of that sprite table,
 *     their three attribute words (an entry's fourth word is not written,
 *     but for a photo that is already shrinking: 2.7, section 6e);
 *   - dispcnt: that engine's display control word while the photo stands.
 * What the guest finds with HGA_BOOT_PHOTO, where it differs from 6c:
 *   - the screen-exchange bit as keep->mainOnTop says;
 *   - BOTH brightness words 0 (normal);
 *   - entry 0 of both engines' layer palettes = the plain colour (keep->plain
 *     at a fresh start, aside->plain at goOn): it shows around a shrinking
 *     photo and fills the other screen;
 *   - the photo's engine: display control as the plan says, the block word
 *     as named, the pieces and the twelve entries written, EVERY OTHER entry
 *     of that sprite table hidden (first word 0x0200);
 *   - the other engine: display control HGA_HW_DISPCNT_ENTRY: the plain
 *     colour, nothing else;
 *   - the other eight block words 0; video memory, the other sprite table
 *     and the other palettes: leftovers at a fresh start, what the guest left
 *     at goOn.
 * The guest must not write the pieces, those twelve entries, that block word
 * or that display word before its own picture is ready to take their place.
 *
 * HGA_EXIT_ASIDE, the return to the game of a 2.6 guest (HGA_EXIT_RESUME stays
 * 2.5's return: black, fade up, nothing kept). Before it the guest fills its
 * HomeGuestAside (at keep->aside, in memory it may write):
 *   - photo: the address of its copy of the photo as plain rows (256x192,
 *     512 bytes a row, top bit set), in memory it may write (keep->rows as
 *     it was found will do), or 0; never set in a visit that was not called
 *     with HGA_BOOT_PHOTO (it is then taken as 0). With a
 *     photo the guest's last frame shows it full size as its twelve sprites
 *     on its screen (the same dots) and the plain colour on the other, both
 *     brightness words 0. The supervisor shows that photo whole on the
 *     game's own main screen from the next vertical blank, puts the second
 *     screen's video memory back first and lets that screen show the game
 *     again, then the rest, and the game's main picture follows the photo
 *     with no other frame in between. With photo 0: 2.5's return (both
 *     brightness words black, fade up);
 *   - plain: the plain colour for the next call;
 *   - giveStart, giveEnd: whole 16 KiB store blocks inside its write window
 *     that the game's card store may use while the game plays (0, 0 = none);
 *     the guest takes them as holding anything at goOn;
 *   - sumAddress, sumBytes, sum: a stretch of its memory (4-byte aligned,
 *     at most 64 KiB; inside its write window or inside its image area from
 *     HGA_GUEST_BASE) and the 32-bit sum of its words as it leaves them;
 *     sumBytes 0 = no check.
 *
 * THE KEPT GUEST. With HGA_BOOT_KEEP, after HGA_EXIT_ASIDE the guest stays as
 * it is: its image; its whole write window but the blocks given (the window
 * leaves the game's card store at the first visit of a game session and stays
 * out); its video memory, both sprite tables and both palettes, which the
 * supervisor exchanges with the game's at every return and every call. The
 * next visit calls keep->goOn(boot) with HGA_BOOT_KEPT: a fresh call each
 * time, which returns to its caller like entry() does; a fresh boot block
 * (session, clock, battery, keys, displayFlags, the photo: the case may
 * differ from the visit before). goOn is entered on the stack pointer entry()
 * is entered on: it switches to the stack it saved before it pushes
 * anything, and gives the caller's stack pointer back when it returns.
 * Every hardware word is as at a fresh entry ("what the guest finds", 6c and
 * above): the guest writes its display words, interrupt enables and timers
 * again itself.
 * The guest is started fresh at entry() instead (no HGA_BOOT_KEPT) when: it
 * was not called before in this game session; its last return was not
 * HGA_EXIT_ASIDE (Close, Switch, a fault and a forced end drop it); its
 * HomeGuestAside does not check (magic, session, the sum). Without
 * HGA_BOOT_KEEP HGA_EXIT_ASIDE still gives the photo's way back, and the
 * next visit starts fresh. */
#define HGA_KEEP_MAGIC          0x314B4748u /* 'HGK1' */
#define HGA_ASIDE_MAGIC         0x53414748u /* 'HGAS' */
#define HGA_ASIDE_SUM_MAX       0x10000u
typedef struct HomeGuestPhotoCase {
    uint32_t pieces;         /* address of the first of the twelve 8 KiB pieces; 0 = no photo wanted in this case */
    uint32_t blockWord;      /* bits 0-7 value, bits 8-11 index (0 = A .. 8 = I) of the block-mapping word */
    uint32_t dispcnt;        /* the engine's display control word while the photo stands */
    uint16_t engine;         /* 0: the guest's main engine shows this screen, 1: its second engine */
    uint16_t oamFirst;       /* index (0-116) of the first of twelve consecutive sprite-table entries */
    uint16_t oam[12][3];     /* their attribute words 0, 1, 2, for the photo standing whole */
} HomeGuestPhotoCase;
typedef struct HomeGuestKeep {
    uint32_t magic;          /* HGA_KEEP_MAGIC */
    uint32_t goOn;           /* uint32_t goOn(const HomeGuestBoot *), inside the image, bit 0 = Thumb; 0 = never kept */
    uint32_t aside;          /* address of the guest's HomeGuestAside, in its write window */
    uint32_t rows;           /* address of 98,304 bytes in its write window: the photo as plain rows; 0 = no photo */
    uint16_t mainOnTop;      /* 0: the guest runs with its main engine on the bottom screen; 1: on the top */
    uint16_t plain;          /* the plain colour (15-bit) at a fresh start */
    HomeGuestPhotoCase photo[2];   /* [0] the game's main picture on the top screen, [1] on the bottom */
    uint32_t lower;          /* HGA_GUEST_F_LOWER: the address of a word in its write window. In it: 0, or the address of 98,304 bytes there, 32-byte aligned, which a
                                guest that stayed lends for the LOWER screen's picture (as `rows`); HGA_DISP_LOWER says that it is in them */
} HomeGuestKeep;
HGA_STATIC_ASSERT(sizeof(HomeGuestPhotoCase) == 88 && sizeof(HomeGuestKeep) == 200, "HomeGuestKeep layout");
/* the photo grows: one step of the pose */
static inline uint32_t hgaGrow(uint32_t pose)
{
    const uint32_t step = (9u * pose + 19u) / 20u;
    return pose <= 64u ? 0u : pose - (step > 64u ? step : 64u);
}
typedef struct HomeGuestAside {
    uint32_t magic;          /* HGA_ASIDE_MAGIC */
    uint32_t session;        /* boot->session of the visit it is put aside in */
    uint32_t photo;          /* its copy of the photo as plain rows, or 0 */
    uint16_t plain;          /* the plain colour for the next call */
    uint16_t pose;           /* 0: the photo has its whole screen. HGA_BOOT_GROWS: Q12, 4096 = at rest as the card: its twelve sprites stand in this pose */
    uint32_t giveStart;      /* blocks the store may use while the game plays: [giveStart, giveEnd) */
    uint32_t giveEnd;
    uint32_t sumAddress;     /* the intact check: sumBytes bytes from here ... */
    uint32_t sumBytes;
    uint32_t sum;            /* ... add up to this, as 32-bit words */
    uint32_t worn;           /* 1: the guest does not want to be kept (its memory is in pieces): the return is as ever, the next visit a fresh start. Else 0 */
} HomeGuestAside;
HGA_STATIC_ASSERT(sizeof(HomeGuestAside) == 40, "HomeGuestAside layout");

/* ------------------------------------------------------------------------ */
/* 6e. Ready before the first tap, motion from its first frame (2.7)          */
/* ------------------------------------------------------------------------ */

/* All of this is given only to a guest whose header says minor 7 or more. (The
 * minor went up because an older guest that is called with HGA_BOOT_PREPARE
 * would not know the flag: it would show itself in the middle of the game's
 * start and wait for a key. An older supervisor refuses a 2.7 guest as it
 * refuses every newer one, so neither half can meet the wrong other half.)
 *
 * THE HIDDEN VISIT (HGA_BOOT_PREPARE). Once in a game session, before anybody
 * asked for Home, the supervisor calls entry() with HGA_BOOT_HARDWARE,
 * HGA_BOOT_KEEP, HGA_BOOT_SCROLL and HGA_BOOT_PREPARE (never with PHOTO, WHITE,
 * KEPT or MUSIC). The guest does its whole start-up, everything that does not
 * depend on the moment, and returns HGA_EXIT_ASIDE: the first tap then finds a
 * kept guest and calls keep->goOn. What it finds, where that differs from 6c:
 *   - the brightness word of each engine at full black (0x8010) or full white
 *     (0x4010), the two not always alike: what that screen shows in the game.
 *     THE GUEST WRITES NEITHER WORD, from entry to its return. No display word
 *     is ever 0 or has bit 7 set (display off and forced blank are white
 *     whatever the brightness word says);
 *   - the screen-exchange bit as keep->mainOnTop says; the guest leaves it;
 *   - boot->gameScroll filled (HGA_BOOT_SCROLL as with a photo: it does not
 *     measure).
 * It makes no sound, writes nothing to the card (reading is served as ever),
 * waits for nothing, and takes no key, no POWER tap and no closed lid as a wish:
 * a tap in this time is answered by the supervisor, as a visit of its own right
 * after this one. Its return is HGA_EXIT_ASIDE's of section 6d with photo 0,
 * without a closing motion; any other return, or none within
 * HGA_HW_PREPARE_FRAMES vertical blanks (the supervisor then ends it from the
 * guest's vertical-blank interrupt, which stays switched on as in every visit),
 * leaves nothing kept, and the first tap starts the guest fresh.
 * boot->session counts this call: the first tap's visit is number 2 then. The
 * clock, the battery, the backlight and the game's picture are old by the time
 * of the tap: goOn reads them again from its own boot block and services.
 *
 * A PICTURE STANDS (HGA_BOOT_STANDS, with HGA_BOOT_PREPARE; only for a guest whose header has
 * HGA_GUEST_F_STANDS). The hidden visit before the game's first instruction: the loader's own picture is seen
 * all the time, by display mode 2 out of video memory block B on the main engine, over the second engine's
 * backdrop. The guest then leaves alone, from entry to its return: both display words, the
 * screen-exchange bit, block B and its mapping word, entry 0 of the second engine's layer palette, and both
 * brightness words as ever. What it would have written there it writes at its next visit.
 *
 * WHITE (HGA_BOOT_WHITE, with HGA_BOOT_PHOTO). From the first frame after the
 * press the supervisor brightens the screen that has no photo, the game's
 * picture on it, to full white, and hands it over white: the engine the guest
 * shows that screen with has its brightness word at 0x4010. Everything else about
 * that engine is as section 6d says (HGA_HW_DISPCNT_ENTRY, the plain colour,
 * under the white). The guest builds its page under the white and brings the
 * word to 0 itself. Without the flag that word is 0 (2.6).
 * WITHOUT HGA_BOOT_PHOTO the flag says that BOTH screens were brought to full white
 * instead of black, and both words are 0x4010 at entry. Whatever section 6c says of full
 * black in such a visit then holds for full white: the guest fades from it and back to it.
 *
 * THE SHRINKING PHOTO (boot->photoShrink). In the case with the photo on the
 * TOP screen (keep->photo[0]), when the plan names the guest's second engine
 * and an oamFirst that is a multiple of 4, the supervisor plays the photo's
 * way to the resting card while it exchanges the memory: one step at each
 * vertical blank, from the first frame the photo stands as sprites.
 *   p starts at 0; a step: hgaShrink(p, HGA_PHOTO_WAITS) (512, 1024, 1280,
 *   1536, ... 2560, 2816), then it stays: nobody knows yet whether a second tap follows. It is as
 *   large there as on the card in quick swap, which takes it as it is; for Home
 *   the guest takes it on to 4096, the resting card, by the same law, while its
 *   page comes. (p above that, called back on the way to the game: down to it.)
 *   x0 = (p + 32) >> 6, x1 = 256 - x0,
 *   y0 = (5 * p + 256) >> 9, y1 = 192 - ((7 * p + 256) >> 9),
 *   w = min(64, (x1 - x0 + 4) / 8 * 2), h = min(64, (y1 - y0 + 3) / 6 * 2),
 *   left = (x0 + x1) / 2 - 2 * w, top = (y0 + y1) / 2 - 3 * h / 2;
 *   zoom table g = (oamFirst + 8) / 4 (31 for 116): 16384 / w, 0, 0, 16384 / h
 *   in the fourth words of the last four of the twelve entries;
 *   piece b, column c = b & 3, row r = b >> 2, top edge t = top + r * h:
 *   word 0 = ((t + h / 2 - 32) & 255) | 0x0D00, or 0x0200 when t >= 192;
 *   word 1 = ((left + c * w + w / 2 - 32) & 511) | 0xC000 | g << 9;
 *   word 2 = the plan's.
 * photoShrink is the p of the pose on the screen when the guest is called. The
 * guest goes on from it, or leaves it there. 0: the photo stands whole as in 2.6, the twelve entries
 * as the plan names them (always so for a photo on the bottom screen). */
#define HGA_PHOTO_WAITS         2816u
/* The photo getting smaller, one refresh on, to HGA_PHOTO_WAITS or from there to
 * the resting card. Its twelve pieces only know sizes 8 dots apart, so many as
 * 256 of p: a new size in every refresh, at one pace. Slowed down towards
 * HGA_PHOTO_WAITS it was there after five refreshes, stood for six until Home
 * was in, and set out once more (the owner, 28 Dec: "a one step stutter"). */
static inline uint32_t hgaShrink(uint32_t pose, uint32_t to)
{
    const uint32_t next = (pose + (to - pose > 1792u ? 512u : 256u)) & ~255u;
    return pose >= to || next >= to ? to : next;
}
#define HGA_HW_PREPARE_FRAMES   300u

/* The main engine's hidden words a hardware guest may write once measured:
 * two layers' scroll pairs, as one list so that the write-watch check, the
 * guest and the supervisor read the same. */
#define HGA_HW_MAIN_WO_COUNT    4u
#define HGA_HW_MAIN_WO          { 0x04000014u, 0x04000016u, 0x04000018u, 0x0400001Au }
                                /* layer 1 scroll x, y; layer 2 scroll x, y */
#define HGA_HW_CAPTURE_WORD     0x04000064u
#define HGA_HW_DISPCNT_ENTRY     0x00010000u
#define HGA_HW_FORCE_FRAMES      60u
#define HGA_HW_REPORT_SCROLL_MEASURED (1u << 0)   /* boot->report.reserved[1] */
#define HGA_HW_REPORT_SCROLL_UNKNOWN  (1u << 1)
/* The upper 16 bits: how many POWER taps the guest has answered itself, as the low 16 bits of keys.powerTaps, written in its vertical blank. A tap it has
 * answered so does not end the visit; one it has not still does after HGA_HW_FORCE_FRAMES. A guest answers only while its main loop comes round. */
#define HGA_HW_REPORT_TAPS(n)         (((uint32_t)(n) & 0xFFFFu) << 16)
/* With a loader that knows games in waiting: from where a POWER tap ended the visit, written before the exit. Another tap within HGA_AGAIN_FRAMES of that
 * one: after HOME it opens the choice (the visit begins with keys.reserved[0] bit 0; before the game's own upper picture is up again it is the same Home,
 * called back by keep->goOn with the photo whole or on its way there: photoShrink); after CHOICE it is swallowed, once. Neither: as ever. */
#define HGA_HW_REPORT_HOME            (1u << 2)
#define HGA_HW_REPORT_CHOICE          (1u << 3)
#define HGA_AGAIN_FRAMES              48u
typedef struct HomeGuestHwReport {
    uint16_t scroll[HGA_HW_MAIN_WO_COUNT];   /* the game's values of HGA_HW_MAIN_WO, in that order */
    uint32_t counters[14];                    /* the guest's own, for the visit's record */
} HomeGuestHwReport;
HGA_STATIC_ASSERT(sizeof(HomeGuestHwReport) == 64, "HomeGuestHwReport is 64 bytes");

/* ------------------------------------------------------------------------ */
/* 6. Display and registers the guest may write                              */
/* ------------------------------------------------------------------------ */

/* The rule: the frame after the press shows the transition (and later its
 * sound); no foreign frame (black, white, flat or torn) at any point; resume
 * ends on the game's own frame. So:
 *
 * At entry both screens retain the paused game's own picture and brightness.
 * Older supervisors signal their initial dim with HGA_DISP_OTHER_DIMMED.
 * Nothing of the guest is visible and no VRAM has changed hands.
 *
 * uint32_t present(const uint16_t *frame) (boot->present, reached with BLX):
 *   frame is 256x192 BGR555 (bit 15 ignored), 98,304 bytes, 32-byte aligned,
 *   entirely inside one boot->lent[] range or the arena; any other pointer
 *   makes present() return 0 without showing anything. present() reads the
 *   frame through the D-cache with a CPU copy, so it is coherent: the guest
 *   need not clean the D-cache before calling it. Called early in a VBlank
 *   (VCOUNT 192-250) it starts at once; otherwise it waits, with the caller's
 *   IRQ state, for the next one. It then masks IRQs for the copy only, re-arms
 *   the paused game's raster DMAs for that VBlank itself (the tail dispatcher
 *   may not see a VBlank the copy holds back), and copies the frame into
 *   fbBank ahead of the beam: no tearing and no dark frame. From that VBlank
 *   on the frame shows on the present() screen (HGA_DISP_ENGINE_A_TOP). The
 *   first call is the takeover: the game's picture stays up until the guest's
 *   first picture replaces it, so that picture must be the first frame of the
 *   guest's transition. It also sets MASTER_BRIGHT A to 0. With gameFrame set,
 *   the takeover waits until the capture is complete (the VBlank before the
 *   second frame after the press). Later calls show new frames the same way.
 *   It restores CPSR and returns the number of frames presented so far.
 *   Call it from SYS mode, never from the IRQ entry. The measured copy times
 *   are in the Stage 1 report; a guest that takes IRQs must allow for its VBlank
 *   IRQ arriving after the copy, below line 192.
 *   A frame shows from the VBlank present() copies it in; a second call in
 *   that same VBlank replaces it before it was ever scanned, so a guest
 *   presents at most once per frame. 2.2: the takeover (the first frame that
 *   replaces the paused game's picture) saves the display bank with the
 *   supervisor's own MPU map, so the saved bank is outside the guest's write
 *   window.
 *
 * The first frame (2.2). The guest's entry transition must move on the frame
 * after the press, and a whole menu cannot have its first picture ready that
 * early (its start-up alone takes several frames). So a guest whose first
 * picture does not depend on the paused game names it in header.firstFrame
 * (a frame in its image), and when the game's picture is not captured
 * (gameFrame 0: no bank, or display mode), the supervisor puts that frame up
 * itself in the press VBlank, before anything slow, with the takeover's
 * rules (ahead of the beam, the game's picture replaced at a VBlank, no dark
 * frame); boot->firstFrameShown says so. The copy may start on any VBlank
 * line (192-262), since it outruns the beam; before it come the admission
 * checks and the entry setup, at 133 MHz (the clock goes up as soon as the
 * request is identified): 6 lines, so a game that answers the request as
 * late as line 256 still gets the first frame on the frame after the press,
 * and a later answer gets it one frame later, never torn (emulator figures;
 * tools/takeover_timing_test.py).
 * The guest is called only once that frame is on the screen. With gameFrame
 * set, nothing changes: the guest's first present() is the takeover, and the
 * game's own picture moves from the second frame after the press.
 * The other screen keeps the paused game's picture (legacy dim indicated by
 * HGA_DISP_OTHER_DIMMED) for the whole
 * session. At exit the guest's last presented frame stays up until the game's
 * own picture replaces it on the next frame (the supervisor restores fbBank
 * behind the beam); the guest does nothing for this.
 *
 * The guest may write, and only these:
 *   - after its first present(), the displayed frame at fbAddress (98,304
 *     bytes) if it avoids tearing itself;
 *   - MASTER_BRIGHT A (0x0400006C) and B (0x0400106C), for fades;
 *   - IE (allowed bits), IF (acknowledge allowed bits), IME;
 *   - TM2CNT/TM3CNT with HGA_BOOT_TIMERS23;
 *   - DISPSTAT's IRQ-enable and VCount bits, keeping the VBlank IRQ enable set
 *     (restored by the guest at exit);
 *   - DIVCNT/DIV_* and SQRTCNT/SQRT_* (the supervisor saves and restores them);
 *   - the ARM9 DMA channels in boot->dmaFree, for copies within the guest's
 *     own memory, immediate mode only, finished before the guest returns (a
 *     channel the game left running is never in dmaFree).
 * Never: BG/OBJ/window/blend/mosaic registers of either engine, DISPCNT,
 * DISPCAPCNT, VRAMCNT, POWCNT, the 3D engine, sound, IPC/FIFO, card, SPI,
 * SCFG, NDMA, OAM and palettes (ABI 2.0 lends none), EXMEMCNT (but for its
 * bit 15 while one row is copied: interrupts off, and back as it was before
 * they are on again: graphics/memoryFirst.h), WRAMCNT,
 * KEYCNT. The display backend (WP4) will widen this list in a minor version. */
typedef uint32_t (*HomeGuestPresent)(const uint16_t *frame);

/* 6a. The paused game's picture (2.1). When the hardware allows it with zero
 * foreign frames, the supervisor captures the frame after the press (display
 * capture of engine A, source A, BEFORE master brightness: the picture as the
 * game drew it, undimmed; 256x192 BGR555) into a VRAM bank it borrows.
 *   - A bank A-D is borrowed only if engine A's picture on that frame does
 *     not depend on it: it feeds no enabled engine-A layer (by address for BG
 *     layers; OBJ when OBJ is on; textures when 3D is on BG0), it is not
 *     mapped to engine B, and engine A shows its graphics (display mode 1).
 *     A bank mapped to the ARM7 can be borrowed (the game's ARM7 code is
 *     paused for the whole session). Its contents and mapping are restored
 *     exactly before the game resumes. gameFrameBank is never fbBank.
 *   - boot->gameFrame is that bank's LCDC address. Row y (512 bytes at
 *     gameFrame + 512*y) is complete once the beam has passed line y of the
 *     captured frame; the whole picture from the next VBlank on (the
 *     capture-enable bit, DISPCAPCNT bit 31, reads 0 then). So row y is
 *     ready when DISPCAPCNT bit 31 reads 0, or when VCOUNT < 192 and
 *     VCOUNT > y (the guest may read DISPCAPCNT, never write it). It stays
 *     valid until the guest returns. Read it with the CPU (uncached VRAM) or
 *     copy it into lent memory; never write it.
 *   - The captured frame is the frame after the press. When the request
 *     reaches the supervisor too late in the press VBlank to arm the capture
 *     (after line 255), the paused picture holds one more frame and the capture takes
 *     the next frame: the game is frozen, so it is the same picture, one
 *     frame later. A game that can have the picture gets it on every press.
 *   - Timing: the VBlank after the captured frame is the one in which the
 *     takeover can show the guest's first frame (the second frame after the
 *     press, normally). A guest that wants the picture in that first frame
 *     follows the capture beam row by row; otherwise the picture first
 *     appears one frame later.
 *   - gameFrame = 0 (gameFrameWhy says why) changes nothing else: the display
 *     rules above hold the same way, with zero foreign frames. */
#define HGA_FRAME_BYTES         (256u * 192u * 2u)
#define HGA_VRAM_LCDC(bank)     (0x06800000u + 0x20000u * (uint32_t)(bank))
#define HGA_MASTER_BRIGHT_A     0x0400006Cu
#define HGA_MASTER_BRIGHT_B     0x0400106Cu
#define HGA_BRIGHT_BLACK        0x8010u     /* bits 14-15 = 2 (down), factor 16 (0x4010 would be full WHITE) */

/* 6b. The other screen (2.3). boot->present2 (called like present(), with
 * BLX, from SYS mode) shows a 256x192 frame on the screen engine B drives -
 * the one present() does not - from the next VBlank. Same rules as present():
 * the frame is 32-byte aligned in the guest's memory, it is copied ahead of
 * the beam, at most one frame a VBlank, IRQs masked only for the copy; it
 * returns the frames shown there so far, or 0 when refused.
 *   - It works only when HGA_DISP_PRESENT2 is set in boot->displayFlags: the
 *     supervisor keeps VRAM bank D for it (present() uses bank D only when no
 *     other bank will do) and engine B is powered.
 *   - Pixels are BGR555 with bit 15 set: engine B shows the frame as its OBJ
 *     layer alone (twelve 64x64 bitmap sprites, bank D mapped as its OBJ
 *     memory); a pixel with bit 15 clear shows engine B's backdrop colour.
 *   - The first call is the takeover of that screen: from its VBlank the
 *     paused game's picture there is replaced by the frame, at
 *     brightness 0 (MASTER_BRIGHT B is the guest's to set afterwards). If bank
 *     D was capturing the game's picture (gameFrameBank 3), the takeover waits
 *     for the capture and boot->gameFrame reads 0 afterwards: copy the capture
 *     first if it is still needed.
 *   - The supervisor saves and restores everything it changes (DISPCNT B,
 *     BLDCNT/BLDALPHA B, OAM B, VRAMCNT D and I, bank D's rows 0-191; the
 *     write-only engine B registers are never written); at exit the guest's
 *     last frame stays up on both screens until the game's own pictures
 *     replace it on the next frame. */

/* ------------------------------------------------------------------------ */
/* 6f. The page at once (2.9)                                                */
/* ------------------------------------------------------------------------ */

/* A guest that comes from the card at every visit (3c) stands more than a second after the tap. The page it opens with
 * is the same at every visit until it writes something that changes it. So it gives the supervisor a picture of that
 * page, and at the next tap the supervisor shows the picture while the guest is still on its way. Only for a guest with
 * HGA_GUEST_F_PAGE, and only if boot->pageKeep is not 0.
 *
 * KEEPING IT. pageKeep(first, rows, dots) writes rows of 256 colours, each with bit 15 set, 512 bytes a row, from row
 * `first` of the page's 192 on; dots is 4-byte aligned, in the guest's own memory. Row 0 comes first, the others follow in
 * their order, 16 at a time or so. pageKeep(192, 0, sum) then says that the page is whole: from now on it is the one that is
 * shown; sum is the page's number (hgaPageNumber), and boot->pageSum at every visit from then on (0: there is no page): a
 * guest whose page has another number by now keeps the new one. pageKeep(0, 0, 0): it is not shown any more. The guest calls that
 * before it writes anything to the card that can change the page. The answer is 0, or not 0: not done, and no page is kept.
 * Interrupts, stack and moment: as for boot->lend.
 *
 * THE PLAIN COLOUR. What both screens have around the photo and under the page while they move is HomeGuestKeep.plain, and that is
 * in the image, which knows no user's theme. pageKeep(HGA_PAGE_PLAIN, 0, 0x8000 | colour) says which it is at the visits
 * from the next one on. The one in use is the second engine's backdrop when the guest is called with HGA_BOOT_PHOTO.
 *
 * IT STANDS (HGA_BOOT_PAGE; always with PHOTO and SCROLL, the photo on the top screen, and never with WHITE). The
 * supervisor has let the page come up from the lower edge over the plain colour the way the guest would have, and calls the
 * guest with it at rest: the main engine shows video memory block B as it is (display mode 2), its brightness word is 0, and
 * the page is the block's first 96 KiB. The guest leaves alone, until its own page is complete behind it: the main engine's
 * display word, block B and its mapping word. Then it puts its own there in one vertical blank, so that nothing
 * is seen to change.
 *
 * WHAT WAS PRESSED MEANWHILE (HGA_PAGE_KEYS). The user acts on what they see. pageKeys[0] is a number of words, and they
 * follow: each says what was held from some vertical blank on, in the bits of HomeGuestKeys.held, without the lid and the
 * pen. The first is what was down at the tap, for the game. The guest goes on with the list from its first vertical blank
 * (hgaPageKeys), and acts on it as soon as its own page stands; what leads back to the game it does at once. Whether B is that
 * depends on the page: HGA_PAGE_BACK in its number says so. */
#define HGA_PAGE_ROWS           192u
#define HGA_PAGE_ROW_BYTES      512u
#define HGA_PAGE_KEYS           31u
#define HGA_PAGE_PLAIN          0x100u      /* (no row) */
typedef uint32_t (*HomeGuestPageKeep)(uint32_t first, uint32_t rows, uint32_t dots);

/* The number of a page: the sum over all its words in their order, from s = 0 on, but for bit 0. That says what B does on it:
 * HGA_PAGE_BACK, it leads back to the program. Never 0. */
#define HGA_PAGE_BACK           1u
static inline uint32_t hgaPageSum(const uint32_t *words, uint32_t n, uint32_t s)
{
    while (n--) s = ((s << 5) | (s >> 27)) * 5u + *words++;
    return s;
}
static inline uint32_t hgaPageNumber(uint32_t sum, uint32_t back)
{
    return (sum > 1u ? sum & ~HGA_PAGE_BACK : 2u) | (back & HGA_PAGE_BACK);
}

/* THE FIRST VISIT. Who starts the program can leave the page for its first visit, made as the guest would make it, before it
 * starts the loader: in the loader's own file HGA_PAGE_FILE the 192 rows from sector HGA_PAGE_FILE_ROWS on, then this head in sector
 * HGA_PAGE_FILE_HEAD. The loader takes it for the program it names and wipes the head: one start, one page. The supervisor
 * shows it only if that is the number of its rows, and says it to the guest as if the guest had kept it. */
#define HGA_PAGE_FILE           "/_nds/nds-bootstrap/ramDump.bin"
#define HGA_PAGE_FILE_ROWS      18712u
#define HGA_PAGE_FILE_HEAD      18904u
#define HGA_PAGE_MAGIC          0x31475048u /* 'HPG1' */
typedef struct HomeGuestPageHead {
    uint32_t magic;          /* HGA_PAGE_MAGIC */
    uint32_t sum;            /* the page's number (hgaPageNumber) */
    uint32_t program[2];     /* gameCode and bannerOffset of the program's header */
    uint32_t plain;          /* 0x8000 | the plain colour; 0: HomeGuestKeep.plain */
    uint32_t reserved[123];  /* zero */
} HomeGuestPageHead;
HGA_STATIC_ASSERT(sizeof(HomeGuestPageHead) == 512, "HomeGuestPageHead is a sector");

/* What is held now, into the list if it is something else than before. A full list keeps its end up to date. */
static inline void hgaPageKeys(uint16_t *list, uint32_t held)
{
    const uint32_t n = list[0];
    held &= 0xFFFFu & ~(HGA_KEY_LID | HGA_KEY_TOUCH);
    if (n && list[n] == held) return;
    if (n < HGA_PAGE_KEYS) list[0] = (uint16_t)(n + 1u);
    list[list[0]] = (uint16_t)held;
}

/* ------------------------------------------------------------------------ */
/* 7. The session MPU and CP15                                               */
/* ------------------------------------------------------------------------ */

/* While the guest runs, the supervisor owns CP15 (saved at entry, restored at
 * exit). The session MPU gives (2.2):
 *   - main RAM 0x02000000-0x02FFFFFF: read-only + executable, cacheable: the
 *     paused game, the arena, the card cache, nds-bootstrap's block, the top
 *     16 KiB (read-write with HGA_BOOT_ARENA_RW, bring-up only);
 *   - boot->write[] (at most three power-of-two blocks: the supervisor's guest
 *     area and lent_lo heap from HGA_SV_RESERVE_BASE, and the span and heap from
 *     HGA_LENT_HI_BASE, up to 0x02FFC000): read-write, cacheable, write buffer
 *     on; the part of lent_hi below 0x02C00000 is also executable (the guest's
 *     cold pages run in its span);
 *   - 0x027FF000-0x027FFFFF: read-write: the NDS BIOS pushes its exception
 *     frame at 0x027FFD80 with the MPU still on (the fault catcher needs it);
 *     the supervisor puts that page back word for word at exit;
 *   - I/O, VRAM, OAM, palettes 0x04000000-0x07FFFFFF: read-write, uncached;
 *   - the BIOS 0xFFFF0000: read-only + executable;
 *   - the top 16 KiB 0x02FFC000-0x02FFFFFF: read-only, above the 4 MiB block
 *     at 0x02C00000 that a big write window uses;
 *   - the uncached mirror 0x0C000000-0x0CFFFFFF: no access for a 2.2 guest
 *     (its key sample comes through the cached alias); a 2.1 guest keeps it
 *     read-only (keysAddress), and its write window stops at 0x02E00000.
 * A store anywhere else aborts before it lands (section 4: the session ends,
 * the game resumes). 2.1 had main RAM read-write, the game's 4 MiB and the top
 * 16 KiB no-access; 2.2 trades the read check there for a write check
 * everywhere (the MPU has eight regions).
 * The guest touches CP15 only for c7 cache maintenance and c7,c0,4 (wait for
 * interrupt). It does not write c1, c2, c3, c5, c6, c9 or c13. */

/* ------------------------------------------------------------------------ */
/* 8. What the supervisor guarantees back to the game (for reference)        */
/* ------------------------------------------------------------------------ */

/* At exit the supervisor restores: the BIOS debug vector and the 32 bytes
 * below it; the gameFrame bank's contents and VRAMCNT; CPSR I, IME=0; every banked register of
 * every mode; the MPU, caches and c13; both DTCM IRQ words; the clock; the
 * divider and square root; DISPSTAT; DMA 0-3; fbBank's contents behind the
 * beam, then at the next VBlank its VRAMCNT, DISPCNT A, DISPCAPCNT, the
 * raster DMAs and MASTER_BRIGHT, so the next frame is the game's own; the four
 * timers and IF bits 0-6; IE and IME; the BIOS exception page. The card cache
 * comes back with the slots inside the write window emptied (their hottest
 * card data moved to the coldest slots outside it first) and every other slot
 * as the game left it; emptied slots refill from SD.
 * Both CPUs get the game back in the same frame (the resume frame, whose
 * VBlank follows the guest's last picture), each on the scanline it paused
 * on: the ARM7 on the line it sent the Home request on, the ARM9 on the line
 * it entered the supervisor. The game continues a whole number of frames
 * later, as if no time had passed. No key pressed in Home reaches the game:
 * after the guest returns, the supervisor waits (the guest's last frame still
 * up) until every key that was not held when the game paused is released (the
 * key that closed Home, the pen), at most 10 seconds. The ARM7 side (nds-bootstrap's key
 * service) likewise stops the game's four ARM7 timers from the request to the
 * resume, turns the sound unit off (SOUNDCNT master enable and volume) for the
 * session and gives back SOUNDCNT, the ARM7 timers and IF bits 0-6, and
 * ce7's SD driver state (the SD service's reads change it); its status
 * sampling (section 3b) reads the clock only between the game's clock
 * transactions and gives RTC_CR back as it found it, and leaves the power
 * chip's bus idle; the request itself changes no register the game can read
 * (the IPC sync interrupt is raised with the sync value unchanged).
 * The Stage 1 oracle diffs the game's state at the supervisor's entry against
 * its state at the supervisor's return; any difference not on the explained
 * list stops the stage. */

#endif /* HOME_GUEST_ABI_H */

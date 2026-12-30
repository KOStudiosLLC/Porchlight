/*
 * home_keeper.h - Home for a program that owns all of main memory (a DSi-mode
 * game, a DSi-only title): its resident part, the "keeper".
 *
 * A DS-mode game leaves 12 MiB free, and Home stands there all the time. Here
 * nothing is free but the end of the loader's own card store, so only this
 * small part stays. It holds both processors with the same exact pause and
 * resume as in DS mode (homeGuestService.c, homeGuestHook.c, sv_phase9.h; one
 * text for both), moves the program's memory out of Home's place, and puts
 * every byte back before the program goes on.
 *
 * Where a page goes: one word repeated is noted, not copied; the rest goes
 * into pages elsewhere that are one word repeated, then to a file on the card.
 *
 * In two steps, so that a tap is answered at once: first the little that the
 * supervisor needs to take the program's picture and to have it move
 * (KprBox.early); all the rest, and Home's image from the card, while it moves.
 *
 * Home's own memory comes from the card at each visit: its image from its own
 * file, its supervisor (the DS-mode one, built with HSV_KEPT) and the records
 * the loader made at the game's start from the end of that same file of ours,
 * where homeKeeperInstall (bootloaderi) put them.
 *
 * The keeper uses nothing of the card engines but what they hand it (KprCe7,
 * HsvCe9Link), and has its own copy of every driver.
 */
#ifndef HOME_KEEPER_H
#define HOME_KEEPER_H

#include <stdbool.h>
#include <stdint.h>

/* ---- its place --------------------------------------------------------------
 * In a DSi-enhanced game the end of the loader's card store (locations.h). In a DSi-only title, which has no such store,
 * the end of the title's own memory: 80 KiB of its 15.5 MiB, taken from the system library's record of what is free
 * before the title has asked for any (kpr9Install). */
#define KPR_ARENA_LO    0x02FFFDA0u              /* that record (SDK 5): lowest free address of the first processor's main memory, */
#define KPR_ARENA_HI    0x02FFFDC4u              /* and its end */
#define KPR_ARENA_END   0x02F80000u              /* as the library sets it */
#define KPR_BASE        0x02F6C000u
#define KPR_A7_BASE     KPR_BASE                 /* the second processor's part: code, data, stack */
#define KPR_A7_BYTES    0x5000u                  /* (with KPR_A9_BYTES also in keeper7.ld, keeper9.ld and the Makefile there) */
#define KPR_A9_BASE     (KPR_BASE + KPR_A7_BYTES) /* the first processor's part */
#define KPR_A9_BYTES    0x7800u
#define KPR_PAGES       (KPR_BASE + 0xC800u)     /* uint16_t[KPR_MAX_PAGES]: where each page of Home's place went */
#define KPR_MAX_PAGES   0x900u                   /* 9 MiB */
#define KPR_BOX         (KPR_BASE + 0xDA00u)     /* KprBox */
#define KPR_LINK        (KPR_BASE + 0xE000u)     /* the link page (home_supervisor.h) */
#define KPR_END         (KPR_BASE + 0xF000u)
/* Behind it, only where the watch stands (home_supervisor.h) or can be lent (KprHeader.vector): the program's line effects during a visit (home_lines.h) */
#define KPR_LINES       KPR_END
#define KPR_LINES_ROWS  (KPR_LINES + 0x1C00u)
#define KPR_LINES_END   KPR_ARENA_END
/* The console's own menu only (KprBox.starts): the page where it puts the header of a program it starts, and behind it the table for the keys of a
 * card with DSi programs. The console's start leaves that in the second processor's own memory, where the card engine is now. The menu is told both
 * places (homeGuestInstall.c, menuStarts and menuKeys). */
#define KPR_KEYS_BYTES  0x1048u
#define KPR_KEYS        (KPR_ARENA_END - 0x1060u)
#define KPR_START       (KPR_KEYS - 0x1000u)
#define KPR_IMAGE_MAX   (KPR_A7_BYTES + KPR_A9_BYTES)
/* The exception pointer (SDK 5) leads into the first processor's part: the watch (home_supervisor.h) stands, and hands on to the handler that was
 * there before it what is not its own. Nobody may put that one back over it: the next word the program writes would end in there. */
#define KPR_WATCHES()   (*(volatile uint32_t*)0x02FFFD9Cu - KPR_A9_BASE < KPR_A9_BYTES)
/* The loader's file homekeeper.bin: both parts (KPR_IMAGE_MAX bytes), then Home's supervisor for a visit inside the hold. At its end the two tables
 * behind the keys of game cards, KPR_KEYS_BYTES each: the DS cards', the DSi cards'. */

/* ---- Home's place in such a program: what is moved out for a visit ---------
 * Not all of it: only the ranges the loader puts into KprBox.early and .late, which are what Home can write to. */
#define KPR_LO_START    0x02400000u
#define KPR_LO_END      0x02600000u
#define KPR_HI_START    0x02800000u
#define KPR_HI_END      0x02F00000u
#define KPR_PAGE        0x1000u

/* ---- what the loader makes once and each visit reads again ------------------
 * The standing records (home_protection.h, home_settings_service.h, home_trace.h) and the supervisor's image, as they
 * stand in the arena; in our file behind the room for KPR_MAX_PAGES pages, the image behind the records. */
#define KPR_STAND_START 0x02ABA000u
#define KPR_STAND_END   0x02AC5000u              /* behind HGT_STORE (home_trace.h) */
#define KPR_STAND_AT    (KPR_MAX_PAGES * 8u)     /* sectors from the file's start */
#define KPR_STAND_SECTORS ((KPR_STAND_END - KPR_STAND_START) / 512u)
#define KPR_SV_AT       (KPR_STAND_AT + KPR_STAND_SECTORS)
#define KPR_PAGE_AT     (KPR_SV_AT + HSV_IMAGE_MAX / 512u)
#define KPR_PAGE_SECTORS (HGA_PAGE_ROWS * HGA_PAGE_ROW_BYTES / 512u)     /* Home's page (homeGuestAbi.h section 6f), a row in each */
#define KPR_PAGE_HEAD_AT (KPR_PAGE_AT + KPR_PAGE_SECTORS)        /* HomeGuestPageHead: the page of the first visit, by who started the program */
#define KPR_FILE_SECTORS (KPR_PAGE_HEAD_AT + 1u)

/* A visit has a link page of its own in its usual place, KPR_LINK's copy from the visit's start: Home's supervisor and the
 * service talk there. The resident part's page only says that the program is held. */
#define KPR_VISIT_LINK  0x02AE8000u

/* What a visit inside the hold returns when Home may not run (sv_main.c): this | why, nothing changed. */
#define HSV_KEPT_REFUSED 0x4B000000u

/* ---- the image: the second processor's part, then the first's at KPR_A7_BYTES */
#define KPR_MAGIC7      0x3752504Bu /* 'KPR7' */
#define KPR_MAGIC9      0x3952504Bu /* 'KPR9' */
typedef struct KprHeader {
    uint32_t magic;
    uint32_t bytes;                 /* loadable bytes from the part's base */
    uint32_t bssStart, bssEnd;      /* zeroed at install */
    uint32_t install;               /* 7: bool (const KprCe7 *): true: it is at work, and the hotkey is Home's;
                                       9: void (const HsvCe9Link *, uint32_t irq): 0 in a title that reads no game card, and then the interrupts
                                       it is just switching on */
    uint32_t arena[3];              /* 9, in a DSi-only title: the end of its memory, KPR_BASE (homeGuestInstall.c, arenaLower) */
    uint32_t handler;               /* the word with the program's own interrupt handler (homebrew: hbPatch.h) */
    uint32_t taken;                 /* 9: int (const uint32_t *bios): what the entry calls at an interrupt, on the stack that ends at
                                       bssEnd; for a program that takes no interrupts (homebrew: brew.s brewWait9) */
    uint32_t other;                 /* 9: a program that shows its picture through the other unit (homebrew: other9.c), 0: none */
    uint32_t below;                 /* 9: what is not the program's begins here already (homebrew: home_brew.h BREW_BASE), 0: at KPR_BASE */
    uint32_t vector;                /* 9: homebrew: the console's exception pointer, for the notes of its line effects (sv_watch.h hsvWatchLend), 0: none */
    uint32_t card;                  /* 9: uint32_t (uint32_t f, uint32_t op, uint32_t at, uint32_t count, uint32_t address), in a visit: sectors of one
                                       of the files (KPR_F_*), 0: done; for homebrew's own part (home_brewsave.h) */
    uint32_t poll;                  /* 9: void (void): what must not wait longer than a screen line meanwhile */
    uint32_t lines, page;           /* 9: bool (uint32_t seq), void (uint32_t word): kept_lines.h kprLinesReady, linesPage, for homebrew's part (lines9.c) */
    uint32_t filed;                 /* 9: homebrew: uint32_t (uint32_t page): it still holds what KPR_FILED says; 0: that is not kept */
    uint32_t waits;                 /* 9: void (**)(void *): what card() calls at each of its waits; 0 (as it is found, and to be left): poll */
} KprHeader;

/* A program that has the start of a large file in Home's place, as it lies on the card (homebrew: a GBA emulator its game, hbPatch.h area9). For each
 * page there, as KprBox's page table counts them: the first of the eight sectors in a row that it was read from, 0: none; and the sum (brewSum) of what
 * came. A page that still has that sum is not written to the card for a visit, and not read either if Home has left it alone. It takes the place of the
 * line effects' notes: only in a program without a watch (vector 0). Written by the program's own card driver (bootloaderi3/dldi/noted.c), read by
 * filed9.c there. */
typedef struct KprFiled { uint32_t sector, sum; } KprFiled;
#define KPR_FILED_COMES 0x80000000u /* in `sector`: the read it is part of is not over yet: as 0 */
#define KPR_FILED       ((KprFiled *)KPR_LINES)
#define E_FILE          0xE000u     /* such a page's entry in KPR_PAGES */
#define E_STAY          0xFFFEu     /* (one that did not move) */

/* What the second processor's card engine hands over, at every vertical blank. */
typedef struct KprCe7 {
    int *saveMutex;                 /* held while a save is written */
    volatile uint8_t *readOngoing;  /* a card read in pieces is under way */
    const int *saveTimer;           /* 0: no save in the last second. No pointer: the program has the memory card for itself
                                       (a DSi-only title with the system library's own driver) */
    const uint16_t *hotkey;
    const void *sdDevice;           /* struct mmcdevice: the card as the loader found it */
    uint32_t *fast;                 /* KPR_FAST_BYTES of the second processor's own memory for the steps that count cycles: the
                                       file system's sector buffers. Nobody is in them while the save lock is ours, but the block read
                                       last still lies there: see blockHeld */
    int (*sdRead)(uint32_t sector, uint32_t sectors, uint8_t *to);         /* its card driver, in fast memory too */
    int (*sdWrite)(uint32_t sector, uint32_t sectors, const uint8_t *from);
    void (*returnPath)(int way);    /* the console's restart into the front end, in three steps (its returnToLoader) */
    void (*returnId)(bool front);
    void (*restart)(void);
    const uint32_t *valueBits;      /* its settings; KPR_HOTKEY_ON: the hotkey may be used */
    const bool *wireless;           /* wireless is in use: the hotkey is the game's */
    uint32_t *fastKeep;             /* a program without a card engine (homebrew, home_brew.h): fast is the program's own memory, whose
                                       contents go here meanwhile, KPR_FAST_BYTES; sdRead and sdWrite are 0, the keeper's own then */
    void (*saveSeen)(void);         /* a game in the slot saves by itself: looks whether it has since the last look (saveTimer). 0: no such engine */
    int *blockHeld;                 /* two words of the file system's: which block of a file lies in each of its two buffers (-1: none). `fast` writes
                                       over them, so they are set to -1. 0: `fast` is no such place */
    bool (*frame)(bool off);        /* homebrew: at each vertical blank, true: the card's controller has just had a command of its own (a save on its way,
                                       home_brewsave.h); off: POWER is held, true: it goes off by itself once a visit has written what is new */
} KprCe7;
#define KPR_HOTKEY_ON   0x200u
#define KPR_WAY_BACK    3           /* returnPath: the plain way back, */
#define KPR_WAY_HOME    4           /* Home's Close or Switch, */
#define KPR_WAY_TITLE   5           /* the loader, for a program that is started in the console's own menu (home_title.h) */
#define KPR_FAST_BYTES  0x400u

/* ---- between the two processors, during a visit ----------------------------- */
#define KPR_CARD_READ   1u
#define KPR_CARD_WRITE  2u          /* not into KPR_F_GUEST */
#define KPR_HOME        3u          /* Home's side is in memory: serve it (homeGuestService.c) until the visit is over */
#define KPR_LEAVE       4u          /* the program can not go on: back to the front end */
#define KPR_CARD_MAX    128u        /* sectors at a time */
typedef struct KprReq {             /* first processor -> second, one cache line */
    uint32_t seq, op, sector, count, address, pad[3];
} KprReq;
typedef struct KprAns {             /* second -> first, one cache line */
    uint32_t done, status;
    uint32_t home;                  /* the KPR_HOME request it has begun to serve (card requests go on meanwhile), */
    uint32_t over;                  /* and the one it is through with */
    uint32_t pad[4];
} KprAns;
/* Where the files lie on the card: pieces of sectors in a row, all in one list; set at install. */
typedef struct KprExtent { uint32_t sector, count; } KprExtent;
typedef struct KprFile { uint16_t first, pieces; uint32_t sectors; } KprFile;
/* A file's entry in its folder: the sector, and what it says there (kprEntry). A visit writes to the files' sectors only if they still are the files':
 * the program may have thrown one away or written it anew, or another card may be in the slot (k9_main.c cardSame). */
typedef struct KprEntry { uint32_t sector, is; } KprEntry;
#define KPR_F_SWAP      0u          /* ours: the program's pages, then the standing records */
#define KPR_F_GUEST     1u
#define KPR_F_SAVE      2u          /* homebrew: the save of an emulator's game (home_brewsave.h); no pieces: none; */
#define KPR_F_BESIDE    3u          /* and where a new one goes first */
#define KPR_F_CARD      4u          /* (KprHeader.card) no file: the card's sectors as they are counted there; only read */
#define KPR_FILES       4u
#define KPR_MAX_EXTENTS 128u
#define KPR_RECORD_WORDS 60u
#define KPR_EARLY       8u
#define KPR_LATE        3u
typedef struct KprRange { uint32_t start, end; } KprRange;
#define KPR_PAGE_TO     (HSV_HW_VIDEO + 0x20000u)   /* where video memory block B is put aside later (sv_main.c hwBankMove) */
/* The second step, for the supervisor (its map, its stack): a piece of a screen line or three, for its waits; and all that
 * is left, before it calls the guest, with poll(with) at least every millisecond meanwhile. That one's answer 0: the card
 * failed, the guest must not run; the program's memory is safe. While the guest runs the same with an address for with:
 * more of its memory, up to there (homeGuestAbi.h section 3c); the answer is how far it is there now, or 0. */
typedef void KprStep(void);
typedef uint32_t KprRest(void (*poll)(void *), void *with);

typedef struct KprBox {
    KprReq req;
    KprAns ans;
    KprFile file[KPR_FILES];
    uint32_t traceNext;             /* HgtStore.next as the last visit left it; 0: none yet */
#define KPR_TRACE_OFF 0xFFFFFFFFu   /* (it left 0: no more records) */
    uint32_t turnA, turnTaken;      /* a program that draws its two screens in turn (sv_turn9.h): to the visit, and from it; turnTaken from the start on */
    KprStep *step;                  /* to the visit */
    KprRest *rest;
    uint32_t starts;                /* the console's own menu: where it reads the header of a program it is about to start (home_title.h); 0: another title */
    uint32_t list, data;            /* the first sectors of the card's list of clusters (FAT) and of cluster 2 */
    KprExtent extent[KPR_MAX_EXTENTS];
    uint32_t record[KPR_RECORD_WORDS];  /* the last visit, for the tests (k9_main.c KR_*) */
    uint32_t page, pageSum;         /* Home's page of an earlier visit is in our file: KPR_PAGE_SECTORS (0: none), and the number it was kept
                                       with (homeGuestAbi.h section 6f) */
    uint32_t pageLeft;              /* in a visit: that many sectors of it are not at KPR_PAGE_TO yet */
    uint32_t pageLook;              /* it was not written in this session: its rows are added up before it is shown */
    /* All that Home can write to, in whole pages (homeGuestInstall.c, keeperNeeds). What is moved out first; [0], [1]: of the guest's image */
    KprRange early[KPR_EARLY];
    KprRange late[KPR_LATE];        /* then: the image's own place and a page behind it, the rest of its memory */
    uint16_t first[KPR_LATE - 1u];  /* of late[1], late[2]: the pages the guest wants at the start (homeGuestAbi.h section 3c); the others when it asks */
    KprEntry entry[KPR_FILES];      /* of the files with pieces; KPR_F_GUEST's not, it is only read */
    uint8_t perShift, wideShift;    /* 1 << these: the sectors of a cluster; the bytes the list has for one */
    uint16_t plain;                 /* 0x8000 | the colour around the photo and under the page (homeGuestAbi.h section 6f); 0: the one in Home's image */
} KprBox;

/* An entry: name, first cluster and size, and in the low four bits which of its sector's sixteen it is. Not the times: reading a file sets one. */
static inline uint32_t kprEntry(const volatile uint32_t *sector, uint32_t n)
{
    const volatile uint32_t *const e = sector + n * 8u;
    const uint32_t is[5] = { e[0], e[1], e[2] & 0x00FFFFFFu, (e[5] & 0xFFFFu) | (e[6] & 0xFFFF0000u), e[7] };
    uint32_t sum = 0x811C9DC5u;
    for (uint32_t i = 0; i < 5u; ++i) { sum = (sum ^ is[i]) * 0x01000193u; sum ^= sum >> 15; }
    return (sum & ~15u) | n;
}

#if defined(__cplusplus)
static_assert(sizeof(void *) != 4u || sizeof(KprBox) <= KPR_LINK - KPR_BOX, "the keeper's box");
#else
_Static_assert(sizeof(void *) != 4u || sizeof(KprBox) <= KPR_LINK - KPR_BOX, "the keeper's box");
_Static_assert(KPR_PAGES + 2u * KPR_MAX_PAGES <= KPR_BOX, "the page table");
_Static_assert(KPR_MAX_PAGES * sizeof(KprFiled) <= KPR_LINES_END - KPR_LINES, "what is on the card already");
_Static_assert((KPR_LO_END - KPR_LO_START + KPR_HI_END - KPR_HI_START) / KPR_PAGE <= KPR_MAX_PAGES, "the page table holds Home's place");
#endif

#endif /* HOME_KEEPER_H */

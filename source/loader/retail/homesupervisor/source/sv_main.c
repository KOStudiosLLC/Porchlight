/*
 * Supervisor v2 ("guest Home"): request handling, quiesce rule, cache
 * lending, CPU/display/clock handoff to a guest image and back.
 *
 * Runs on the ARM9 inside the paused game's IPC-sync IRQ, on the supervisor
 * stack (hsvEnter in sv_start.s). Contract: home_supervisor.h (loader-internal)
 * and homeGuestAbi.h (the guest). Everything the supervisor changes in the
 * game's state is saved here first and put back before hsvEnter returns; the
 * Stage 1 oracle diffs the game's state at hsvOracleEntry against
 * hsvOracleExit.
 */
#define HSG_THUMB                              /* home_guard.h: the mending of a damaged block in the small code */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "home_supervisor.h"
#include "home_hud.h"
#define HSV_EXIT_PLAN_KIND __attribute__((noinline, optimize("Os"), target("thumb")))    /* once a visit, at its end: compares only */
#pragma GCC push_options                     /* (once, at Home's end, and compares only: the image is full) */
#pragma GCC optimize ("Os")
#pragma GCC target ("thumb")
#include "home_switch.h"
#pragma GCC pop_options
#include "home_exit.h"
#include "home_close.h"
#include "home_then.h"
#include "home_settings_map.h"
#include "sv_watch.h"
#include "sv_lines.h"
#include "home_guard.h"
#define STILL_TWO (1u << 7 | 1u << 8)              /* HsvState.stands: blocks H and I */
#if HOME_HOP
#include "home_hop.h"
extern bool hopComes(void);
extern void hopAhead(bool hidden, bool early, const HsvCe9Link *ce9), hopStill(void), hopEnd(void), hopMay(bool may);
extern bool hopLater(void);
static bool hopLeft;                           /* this visit's game lies in its place, its chips are taken, and its Switch follows */
extern uint32_t hopLook(void);
extern bool hopGoes(void), hopKeep(uint32_t rows);
#define HOP_OFF (((volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->a7p.powerOff)      /* POWER is held: the game to its place, then off (ce7, homeGuestService.c) */
#define HOP_T , target("thumb")                /* once a visit and in no hurry: two thirds of the room */
#define HOP_SMALL __attribute__((noinline, optimize("Os"), target("thumb")))
#else
#define HOP_T
#define HOP_SMALL
#endif
#pragma GCC push_options                     /* (once a tap: HW_ONCE) */
#pragma GCC optimize ("Os")
#pragma GCC target ("thumb")
#include "sv_window.h"
#include "sv_closed.h"
#pragma GCC pop_options
#include "sv_cache.h"

#ifndef HOME_HARDWARE
#define HOME_HARDWARE 0      /* 1: the hardware session of interface 2.5 is built in */
#endif
#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

#define R_DISPCNT_A   0x04000000u
#define R_DISPSTAT    0x04000004u
#define R_VCOUNT      0x04000006u
#define R_DISPCAPCNT  0x04000064u
#define R_MBRIGHT_A   0x0400006Cu
#define R_MBRIGHT_B   0x0400106Cu
#define R_DMA_SAD(n)  (0x040000B0u + 12u * (n))
#define R_DMA_DAD(n)  (0x040000B4u + 12u * (n))
#define R_DMA_CNT(n)  (0x040000B8u + 12u * (n))
#define R_TM_L(n)     (0x04000100u + 4u * (n))
#define R_TM_H(n)     (0x04000102u + 4u * (n))
#define R_IME         0x04000208u
#define R_IE          0x04000210u
#define R_IF          0x04000214u
#define R_VRAMCNT(b)  (0x04000240u + (b))   /* banks A-G only (b 0-6): 0x04000247 is WRAMCNT */
#define R_VRAMCNT_I   0x04000249u            /* bank I (H is 0x04000248) */
#define R_DIVCNT      0x04000280u
#define R_DIV_NUMER   0x04000290u
#define R_DIV_DENOM   0x04000298u
#define R_SQRTCNT     0x040002B0u
#define R_SQRT_PARAM  0x040002B8u
#define R_POWCNT1     0x04000304u
#define R_SCFG_ROM9   0x04004000u
#define R_SCFG_CLK    0x04004004u
#define R_SCFG_EXT    0x04004008u
#define R_NDMA_CNT(n) (0x0400411Cu + 0x1Cu * (n))
#define R_DMA_FILL(n) (0x040000E0u + 4u * (n))
#define R_BGCNT_A(n)  (0x04000008u + 2u * (n))
#define R_DISPCNT_B   0x04001000u
#define R_BLDCNT_B    0x04001050u
#define R_BLDALPHA_B  0x04001052u
#define R_OAM_B       0x07000400u
#define R_SUB_OBJ     0x06600000u   /* engine B's OBJ VRAM: bank D when mapped 0x84 */

/* MASTER_BRIGHT: bits 14-15 mode (1 = up/brighter, 2 = down/darker), bits 0-4 factor. */
#define BRIGHT_BLACK      0x8010u
#define ITCM_STUB         0x00007FC0u
#define LCDC(b)           (0x06800000u + 0x20000u * (uint32_t)(b))
#define HW_ENGINE(e) (0x04000000u + 0x1000u * (e))
#define HW_PAL_A ((volatile uint16_t *)0x05000000u)   /* entry 0 of the main engine's layer palette: its backdrop */
#define HW_PAL_B ((volatile uint16_t *)0x05000400u)
#define UNCACHED(a)       ((a) + 0x0A000000u)   /* 0x02xxxxxx -> 0x0Cxxxxxx mirror */
/* Between two looks at a word of the ARM7's. In the hold of a DSi-mode program this side is first at the main memory and the ARM7's code lies there
 * (homeGuestHook.c memoryTake): a wait that reads that memory and nothing else leaves it no turn, and the answer never comes (endDispatch, seen on a
 * console). The other waits look at the display's line too, which is turn enough. */
#ifdef HSV_KEPT
static inline void letArm7Run(void) { for (uint32_t n = 0; n < 64u; ++n) __asm__ volatile (""); }
#else
#define letArm7Run() ((void)0)
#endif

/* ---- asm (sv_start.s) ---------------------------------------------------- */
extern uint32_t hsvCallGuest(uint32_t entry, const HomeGuestBoot *boot, const uint32_t *guestMpu, const uint32_t *svMpu);
extern void hsvMpuLoadTable(const uint32_t *t);
extern void hsvCp15Read(uint32_t *out);
extern void hsvCp15RestoreGame(const uint32_t *saved);
extern void hsvDtcmAt(uint32_t region);
#if HOME_TIMER_PHASE
extern void hsvCp15RestoreGameQuick(const uint32_t *saved);   /* the same, without writing the D-cache back first */
struct HsvState;
/* A guest that draws through present(): only without the hardware session. With it every guest draws for itself (validate refuses another) */
#if HOME_HARDWARE
#define SV_SOFT 0u
#else
#define SV_SOFT 1u
#endif
static void htp9Prepare(struct HsvState *S);
#endif
extern void hsvDcFlushAll(void);
extern void hsvDcInvalidateLine(const volatile void *p);
extern void hsvDcCleanLine(const volatile void *p);
extern void hsvIcInvalidateAll(void);
extern const uint32_t hsvClockStub[], hsvClockStubEnd[];
extern uint32_t hsvCaller[12];
extern void hsvIrqTail(void);
extern void hsvFaultCatch(void);
extern void hsvCopyBlocks(volatile void *dst, const volatile void *src, uint32_t bytes);
extern void hsvSwapBlocks(volatile void *a, volatile void *b, uint32_t bytes);
extern void hsvCopyBlocksOr(volatile void *dst, const volatile void *src, uint32_t bytes, uint32_t orWord);
extern void hsvSaveCopyBlocks(volatile void *bank, const volatile void *src, volatile void *save, uint32_t bytes);
uint32_t hsvPresent(const uint16_t *frame);
uint32_t hsvPresent2(const uint16_t *frame);

uint32_t hsvMain(const HsvCe9Link *ce9);

/* ---- state (first object of the supervisor BSS: HSV_BSS_BASE) ------------ */
typedef struct { uint32_t start, end; } Range;
typedef struct { uint16_t counter, reload, control, pad; } TimerSave;
typedef struct { uint32_t sad, dad, cnt, paused; } DmaSave;

#define HSV_STATE_MAGIC 0x53565348u /* 'HSVS' */
#define HSV_MAX_SLOT_RANGES 32u

/* Refusal reasons (hsvState.refuseReason). */
enum {
    WHY_OK = 0, WHY_PHASE, WHY_INSTALL, WHY_GUEST, WHY_VECTORS, WHY_DTCM,
    WHY_SLOTS, WHY_RESERVE, WHY_LENT_HI, WHY_HEAP, WHY_BANK, WHY_MODE, WHY_DISPLAY, WHY_BIOS,
    WHY_HARDWARE            /* 2.5: the guest asks for a hardware session and this supervisor cannot give one */
};

typedef struct HsvState {
    uint32_t magic, version, bytes;
    /* requests */
    uint32_t calls, declined, deferred, refused, cancelled, sessions;
    uint32_t lastSeq, lastAnswer, refuseReason;
    /* The game's latest MASTER_BRIGHT at commit; feedbackActive remains zero. */
    uint32_t feedbackActive, mbA, mbB;
    /* last session */
    uint32_t entryMode, ime, ie, ifEntry, ifBeforeFix, ifExit;
    uint32_t dispcntA, dispcap, dispstat, powcnt1;
    uint32_t bank, bankRank, vramcntBank, reserved0;
    uint32_t scfgClk, clockFlags;
    uint32_t divcnt, sqrtcnt, numer[2], denom[2], sqrtParam[2];
    uint32_t irqVecGame, irqChkGame;
    uint32_t exitCode, guestFlags, nonResumeExits, arm7LeaveTimeouts, tcmChanged;
    uint32_t cp15Game[17];
    uint32_t cp15AfterGuest[17];
    TimerSave timers[4];
    DmaSave dma[4];
    uint32_t dmaFree;
    uint32_t slotCount;
    Range slots[HSV_MAX_SLOT_RANGES];   /* all card-cache slot memory (0x02 alias), merged */
    uint32_t lentCount;
    Range lent[HGA_LENT_MAX];           /* what the guest got */
    uint32_t heapBytes;
    uint32_t reportFrames, reportDetail;
    uint32_t presented, vblanks;
    /* 2.1 */
    uint32_t dmaFill[4];
    uint32_t biosDebug[8];              /* the game's 0x027FFD80-0x027FFD9F around the guest call */
    uint32_t gfBank, gfWhy, gfArmLine, gfBackupEndLine, gfSessions;
    uint32_t faults, faultPc, faultPsr, faultLr, faultInstr;
    uint32_t prevExitCode, prevFaultPc, prevFaultPsr;
    uint32_t entryLine, exitLine;
    uint32_t copyLinesFirst, copyLinesMax, badFrames, presentRearms, gfWaits;
    /* 2.1, capture wiring */
    uint32_t gfLate, gfBehind, gfA7WaitLines, entryRearms;
    /* 2.1, the resume frame */
    uint32_t exitSignalLine, ifPeriodicCleared;
    uint32_t keysAtPause, keysWaitFrames;
    uint32_t goReadback, leaveSeen;      /* diagnostics: a9.phase read back after GO (| line << 16); a7/a9 at the leave wait */
    /* 2.1, the card cache across a session */
    uint32_t cacheEmptiedEntry, cacheEmptiedExit, cacheKept, writtenTop, cacheAllWhy;
    uint32_t guestCallLine, firstPresentLine;   /* VCOUNT at the guest call; present()'s first call (see HsvPresentState) */
    /* 2.2, the write window and the card cache */
    uint32_t winCount;
    Range win[2];                       /* [0] lo: the guest area (+ lent_lo heap); [1] hi: span + lent_hi heap */
    uint32_t loLog2, hi2Log2;           /* MPU block sizes: lo 16/20/21; hi2 0 (none)/20/21 */
    uint32_t heapBudget;                /* header.heapBudgetBytes */
    uint32_t validAtEntry, validInside, evacMoved, evacStop, evacLines, emptiedInside, keptOutside;
    uint32_t evacEarlyMoved, evacEarlyStop, emptiedSv;
    uint32_t biosRepairs;               /* words of the BIOS exception page put back after the guest */
    uint32_t firstFrameShown, firstFrameLine, firstFrameLines, guestWaitLines;
    uint32_t slotsKeyTable, slotsKeySlots, slotsKeyBlock;   /* the slot ranges above were merged from this table */
    uint32_t requestLine, takeoverStartLine;                 /* hsvMain's first line; where the first frame's copy began */
    /* the card cache's refill after the guest (cacheRefill) */
    uint32_t snapSlots;                 /* slots in the entry snapshot (0: none taken, the refill is off) */
    uint32_t refillReads, refillCopies, refillFailed, refillSkipped, refillSvSlots;
    uint32_t refillWhy;                 /* REFILL_* */
    uint32_t refillFrames, refillLines; /* VBlanks while it ran; its length in lines (to 263 x frames) */
    uint32_t refillAnswerMax;           /* the slowest read, in lines */
    uint32_t refillUnfilled;            /* slots ce9 never filled (descriptor 0 below another): table entry only */
    uint32_t prevRefuse, resolvedExit, saveAge, sessionMutex;
    uint32_t topLog2;                   /* the read-only block that ends main RAM (sv_window.h): 14 to 21 */
    /* the game's own bytes inside the card cache where the session writes (sv_window.h svBridgeHoles): found
     * with the window plan, saved before a session's first write there, put back after the guest */
    uint32_t holeCount, holeSaved;      /* holeSaved: bit i = hole i is saved and waits to be put back */
    Range hole[SV_MAX_HOLES];
    uint8_t holeSave[SV_MAX_HOLES][SV_HOLE_MAX_BYTES];
    /* last, so every earlier field keeps its place for the readers of this block */
    uint32_t recordAckTimeouts;         /* visits whose record the ARM7 did not confirm within HSV_RECORD_ACK_FRAMES */
    /* 2.6, the kept guest (homeGuestAbi.h section 6d) */
    uint32_t storeAll, storeLive;       /* the card store once split: slots [0, storeLive) are the game's (ce9's count),
                                           [storeLive, storeAll) the guest's memory, out of the store; 0 = never split */
    uint32_t keepOffer;                 /* this visit: the guest's header offers goOn (HGA_BOOT_KEEP) */
    uint32_t keptGo;                    /* this visit: keep->goOn is called (HGA_BOOT_KEPT) */
    uint32_t keptState;                 /* KEPT_*: what the last return left */
    uint32_t keptWhy;                   /* KW_*: why the last return was not kept, or the kept guest was dropped */
    uint32_t keptCalls, keptDrops, storeGiven, storeAtTap;   /* storeAtTap: ce9's count when this visit began */
    uint32_t asideCopy[sizeof(HomeGuestAside) / 4u];   /* the guest's record as it returned */
    Range keptWin[2];                   /* the write window the kept guest was started with (right behind asideCopy: home_hop.h HOP_KEPT_WORDS) */
    uint8_t holeKept[SV_MAX_HOLES][SV_HOLE_MAX_BYTES]; /* the kept guest's own bytes in the holes while the game plays */
    /* 2.6, the photo (this visit) */
    uint32_t photoBank;                 /* the block it stood in (0-3), HW_PHOTO_NONE when there is none */
    uint32_t photoCase, photoWhy;       /* the guest's plan used (0 the game's main picture on top, 1 on the bottom); HGA_GF_* */
    uint32_t asideGood;                 /* the guest returned HGA_EXIT_ASIDE with a record that checks */
    uint32_t photoBack;                 /* the return goes the photo's way */
    uint32_t playFrameAt;               /* the game's count of frames when the visit before gave it back (0: none yet) */
    uint32_t scrollWhy;                 /* why the scroll words were not read behind the photo (M_*; 0 = read) */
    uint32_t keptDropWhy;               /* this visit: why the guest kept at the last return was dropped (KW_*; 0 = not dropped) */
    /* the guest's image, looked at before each visit (home_guard.h) */
    uint32_t guard, guardWords;         /* HSG_*: what was found this visit; the words mended, the game's own waiting in guardWord */
    uint32_t guardVisits, guardLines;   /* visits that mended or refused it; the lines this visit's look took */
    HsgWord guardWord[HSG_MAX_WORDS];
    /* 2.7 (homeGuestAbi.h section 6e) */
    uint32_t hidden;                    /* this visit is the hidden one: nobody asked for it */
    uint32_t hiddenTries;               /* what asking for it has cost so far, in frames (HW_HIDDEN_TRIES ends it) */
    uint8_t  blankSeen, firstBlank;     /* the game has taken a vertical blank with the request waiting; this one is its first */
    uint32_t hold[2];                   /* the brightness word that keeps what each of the GAME's engines shows: all black or all white */
    uint32_t motion;                    /* this visit's guest knows WHITE and photoShrink (minor 7) */
    uint32_t sumDue;                    /* the kept guest's sum is still to be looked at (hwKeptSum) */
    /* a game that draws its two screens in turn (turnMoment) */
    uint32_t turnA;                     /* its own main display word while the block it captured into stands for that picture; 0: not such a visit */
    uint32_t turnLast;                  /* the last look: the press << 2 | which screen the main engine has << 1 | which block it captures into */
    uint32_t turnLooks;                 /* looks at this press before the last one */
    uint32_t turnStood;                 /* pictures between the press and the last time both blocks stood in their places */
    uint32_t turnTaken;                 /* the blocks the guest's photo pieces go to (4 bits a case), as the last visit's guest said */
    uint32_t stands;                    /* the hidden visit before the game: the loader's picture is seen all the time (HGA_BOOT_STANDS): the blocks it lies in, a bit each:
                                         * B, and under two finished pictures H and I too (STILL_TWO) */
    uint32_t dtcmVisit;                 /* where the game's data memory answers during a visit (the region register's word) */
    /* the top screen's picture (hwPhotoTap) */
    uint32_t topWay;                    /* TOP_*, this visit */
    uint32_t topDetail;                 /* TOP_NO_WATCH: HWT_*; TOP_UNKNOWN: the words nobody saw written (bits as SVP_BIT, folded to 32) */
    uint32_t topLines;                  /* the lines the painting took */
    int32_t topAll;                     /* the whole top screen is this colour, whatever lies in the game's memory (hwAllOne); -1: not that */
    uint32_t photoFrom;                 /* the block the photo was taken into: another than photoBank when only the pieces' own was free (hwPhotoMove) */
    uint32_t photoNeeds;                /* the game's own picture needs that block (sv_photoobj.h: which way it was freed) */
} HsvState;
/* HsvState.topWay: which way a visit got its picture, or why it has none (record word 107) */
enum { TOP_MAIN = 0, TOP_PAINTED, TOP_UNKNOWN, TOP_NOTHING /* until 25 Dec: */, TOP_ONE_COLOUR /* a screen of one colour had no picture */, TOP_CHANGED, TOP_LINES, TOP_NO_WATCH, TOP_NO_BLOCK, TOP_STATE };

/* HsvState.refillWhy */
enum { REFILL_DONE = 0, REFILL_NO_SNAPSHOT, REFILL_REFUSED, REFILL_NO_ANSWER, REFILL_TIME, REFILL_IO };

/* HsvState.cacheAllWhy (2.1 only; 2.2 empties the window at entry and never at exit) */
enum { CACHE_REPORT = 0, CACHE_ALL_FAULT, CACHE_ALL_UNSAID, CACHE_ALL_OUTSIDE };

/* HsvState.evacStop: why the move of hot card data out of the window stopped (sv_cache.h SV_EVAC_*) */
enum { EVAC_DONE = SV_EVAC_DONE, EVAC_NOTHING_COLDER = SV_EVAC_NOTHING_COLDER, EVAC_COUNT = SV_EVAC_COUNT,
       EVAC_TIME = SV_EVAC_TIME };

HsvState hsvState __attribute__((section(".bss.state")));

static uint32_t guestMpu[13];
#if HOME_HARDWARE
static volatile uint32_t closedGame;  /* supervisor BSS: a fault cannot turn a release back into Resume */
#endif
static uint32_t svMpu[13];

/* The BIOS exception page as the game had it, word for word (2.2): the guest
 * may write that page (the BIOS pushes its exception frame there with the MPU
 * on), and the supervisor puts back every word that differs at exit. */
#define BIOS_PAGE      SV_BIOS_PAGE
#define BIOS_PAGE_WORDS 1024u
static uint32_t biosPage[BIOS_PAGE_WORDS];

#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
/* Diagnostic state remains in supervisor BSS, outside the guest's loans. */
typedef struct { uint32_t generation, session, controls, destination[2], lengths; } AudioMeta;
static struct { AudioMeta meta; uint32_t word[2], flags, savedSound; } audioStart;
static uint32_t audioPrevious[5];
enum { AP_VALID0 = 1u, AP_VALID1 = 2u, AP_CHANGED0 = 4u, AP_CHANGED1 = 8u,
       AP_ZERO0 = 64u, AP_ZERO1 = 128u,
       AP_MASTER_OFF = 256u, AP_REG_DRIFT = 512u, AP_UNAVAILABLE = 1024u,
       AP_COMPLETE = 2048u, AP_FIRST_WORD = 4096u };
#define AP_MAGIC 0x41503931u /* AP91: previous completed Home interval */
#endif

/* ---- small freestanding helpers ------------------------------------------ */
void *memset(void *d, int c, size_t n)
{
    uint8_t *p = d;
    while (n--) *p++ = (uint8_t)c;
    return d;
}

void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *p = d;
    const uint8_t *q = s;
    while (n--) *p++ = *q++;
    return d;
}

static inline uint32_t cpsrRead(void)
{
    uint32_t v;
    __asm__ volatile ("mrs %0, cpsr" : "=r"(v));
    return v;
}

static inline uint32_t linesSince(uint32_t start);
static bool overlaps(uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1) { return a0 < b1 && b0 < a1; }

static HsvLink *hsvLink(void) { return (HsvLink *)HSV_LINK_BASE; }
static const HsvInstall *hsvInstall(void) { return (const HsvInstall *)(HSV_LINK_BASE + HSV_INSTALL_OFFSET); }

#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
static bool audioReadMeta(AudioMeta *out, uint32_t seq)
{
    const volatile HsvLink *u = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
    const volatile uint32_t *m = (const volatile uint32_t *)UNCACHED(
        HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, pad2));
    const uint32_t generation = m[0];
    if (!generation || (generation & 1u)) return false;
    out->generation = generation;
    out->session = m[1]; out->controls = m[2];
    out->destination[0] = m[3]; out->destination[1] = m[4];
    out->lengths = m[5];
    return m[0] == generation && out->session == seq &&
        u->a7.phase == HSV_A7_SERVING && u->a9.phase == HSV_A9_IN_SESSION &&
        u->a7.seq == seq && u->a9.seq == seq;
}

static bool audioRange(const AudioMeta *m, unsigned i)
{
    const uint32_t cnt = (m->controls >> (i * 8u)) & 0xFFu;
    const uint32_t dad = m->destination[i];
    /* LEN is write-only. One word is within the hardware minimum capture
     * length; unchanged (including zero) is always inconclusive. */
    return (cnt & 0x80u) && !(dad & 3u) &&
        dad >= 0x02000000u && dad < 0x02400000u &&
        4u <= 0x02400000u - dad;
}

static uint32_t audioWord(uint32_t dad)
{
    return *(const volatile uint32_t *)UNCACHED(dad);
}

static void audioBegin(uint32_t seq)
{
    memset(&audioStart, 0, sizeof(audioStart));
    if (!audioReadMeta(&audioStart.meta, seq)) {
        audioStart.flags = AP_UNAVAILABLE;
        return;
    }
    const volatile HsvLink *u = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
    audioStart.savedSound = u->a7p.soundcnt;
    if (audioStart.meta.controls & 0x80000000u) {
        audioStart.flags |= AP_UNAVAILABLE;
        return;
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (!audioRange(&audioStart.meta, i)) continue;
        audioStart.word[i] = audioWord(audioStart.meta.destination[i]);
        audioStart.flags |= AP_VALID0 << i;
        if (!audioStart.word[i]) audioStart.flags |= AP_ZERO0 << i;
    }
}

__attribute__((noinline, optimize("Os"))) static void audioFinish(uint32_t seq)
{
    uint32_t flags = audioStart.flags;
    AudioMeta end;
    const bool endOk = audioReadMeta(&end, seq);
    if (!audioStart.meta.generation || !endOk ||
        end.generation == audioStart.meta.generation ||
        (audioStart.meta.controls & 0x80000000u)) {
        flags |= AP_UNAVAILABLE; /* missing/torn/stale sample is not register drift */
    } else if (end.controls != audioStart.meta.controls ||
               end.destination[0] != audioStart.meta.destination[0] ||
               end.destination[1] != audioStart.meta.destination[1]) {
        flags |= AP_REG_DRIFT;
    } else if (end.controls & 0x80000000u) {
        flags |= AP_UNAVAILABLE;
    } else {
        flags |= AP_MASTER_OFF | AP_FIRST_WORD; /* both accepted samples have master disabled */
        for (unsigned i = 0; i < 2; ++i) {
            if (!(flags & (AP_VALID0 << i))) continue;
            if (!audioRange(&end, i)) { flags &= ~(AP_VALID0 << i); flags |= AP_REG_DRIFT; continue; }
            if (audioWord(end.destination[i]) != audioStart.word[i])
                flags |= AP_CHANGED0 << i;
        }
    }
    if (flags & (AP_UNAVAILABLE | AP_REG_DRIFT))
        flags &= ~(AP_VALID0 | AP_VALID1 | AP_CHANGED0 | AP_CHANGED1 |
                   AP_ZERO0 | AP_ZERO1 |
                   AP_MASTER_OFF | AP_FIRST_WORD);
    /* The boot block on this Home was already built. The NEXT one reads this. */
    audioPrevious[0] = 0;
    audioPrevious[1] = seq;
    audioPrevious[2] = (audioStart.savedSound & 0xFFFFu) |
        ((audioStart.meta.controls & 0xFFFFu) << 16);
    audioPrevious[3] = flags | AP_COMPLETE;
    audioPrevious[4] = audioStart.word[0] ^ audioStart.word[1];
    audioPrevious[0] = AP_MAGIC;
}
#endif

/* ARM9-written line: write, write back. Two steps so the ARM7 never sees the
 * sequence number before the answer it belongs to. */
static void answer(HsvState *S, uint32_t seq, uint32_t ans)
{
    HsvLink *L = hsvLink();
    L->a9.answer = ans;
    hsvDcCleanLine(&L->a9);
    L->a9.seq = seq;
    hsvDcCleanLine(&L->a9);
    S->lastAnswer = ans;
}

static void setPhase9(uint32_t phase)
{
    HsvLink *L = hsvLink();
    L->a9.phase = phase;
    hsvDcCleanLine(&L->a9);
}

/* ---- paused display preservation ----------------------------------------- */
/* Admission and deferral do not own a visual frame. Keep the game's actual
 * brightness throughout them; the captured image and the complete guest's
 * first publication own the transition. Snapshot at commit, including a game
 * that legitimately uses 0x8006 (the former feedback sentinel). */
static void feedbackRefresh(HsvState *S)
{
    S->mbA = REG16(R_MBRIGHT_A);
    S->mbB = REG16(R_MBRIGHT_B);
    S->feedbackActive = 0;  /* retained private diagnostic field; no dim is owned */
}

/* ---- the quiesce rule ------------------------------------------------------
 * The ARM7 half (no chunked read in flight, save mutex held) arrives in the
 * request. The ARM9 half: no card read inside cardReadNormal, no asynchronous
 * card read, and the NDMA channels ce9 copies with are idle. */
static bool arm9Quiet(const HsvCe9Link *ce9)
{
    if (*ce9->cardReadBusy != 0) return false;
    if (*ce9->isDma) return false;
    if (REG32(R_NDMA_CNT(0)) & 0x80000000u) return false;
    if (REG32(R_NDMA_CNT(1)) & 0x80000000u) return false;
    return true;
}

/* ---- the card cache across a session (2.2) -------------------------------------
 * Lent memory is the game's card cache. The session can write two kinds of
 * slots: the supervisor's own (its guest area and the two banks it saves,
 * written from the first instructions of a session on) and the guest's write
 * window. Every one of them is emptied (0xFFFFFFFF matches no sector; counter
 * 0 = reused first) before it is written, after the hottest card data among
 * them moved into the coldest slots outside; the MPU keeps the guest's stores
 * inside the window, so every other slot keeps its card data. Nothing reads
 * the cache while Home runs: the game's card reads are quiet at entry
 * (arm9Quiet, the ARM7's quiet flag) and both CPUs stay in Home. */
/* After the guest (2.2): nothing to empty (the window was emptied at entry and
 * the MPU kept every store inside it); the report is a diagnostic. */
static void cacheAfterGuest(HsvState *S, const HsvCe9Link *ce9, uint32_t top)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < ce9->cacheSlots; ++i)
        if (ce9->cacheDescriptor[i] != 0xFFFFFFFFu) kept++;
    S->writtenTop = top;
    S->cacheAllWhy = CACHE_REPORT;
    S->cacheEmptiedExit = 0;
    S->cacheKept = kept;
}

/* The card-cache slots the supervisor itself writes: its guest area (the boot
 * block, present()'s state, the default stacks, the SD mailbox), written from
 * the first instructions of a session on, before anything could be moved out
 * of it. Its 4 slots are emptied, never moved (their bytes are no longer the
 * card data). The saved banks are in the arena (home_supervisor.h). */
static bool slotSvWritten(const HsvState *S, uint32_t a, uint32_t block)
{
    (void)S;
#if HOME_HOP
    if (overlaps(a, a + block, HOP_AHEAD_AT, HOP_AHEAD_END)) return true;
    return overlaps(a, a + block, HGA_SV_RESERVE_BASE, HOP_REC_AT);      /* (and HOP_SPARE_AT) */
#else
    return overlaps(a, a + block, HGA_SV_RESERVE_BASE, HSV_RES_END);
#endif
}

static bool slotSessionWritable(const HsvState *S, uint32_t a, uint32_t block)
{
    for (uint32_t i = 0; i < S->winCount; ++i)
        if (overlaps(a, a + block, S->win[i].start, S->win[i].end)) return true;
    return slotSvWritten(S, a, block);
}

/* Moved out before the guest runs: the window's slots the supervisor has not
 * written (all but the guest area). */
static bool slotMovable(const HsvState *S, uint32_t a, uint32_t block)
{
    return slotSessionWritable(S, a, block) && !slotSvWritten(S, a, block);
}

/* The game's own bytes inside what this session writes (S->hole): kept from before the session's first write
 * to the guest area until after the last use of it. The game is stopped in between. */
static void holesSave(HsvState *S)
{
    S->holeSaved = 0;
    for (uint32_t i = 0; i < S->holeCount; ++i) {
        const Range h = S->hole[i];
        if (!slotSessionWritable(S, h.start, h.end - h.start)) continue;
        const volatile uint8_t *p = (const volatile uint8_t *)h.start;
        for (uint32_t k = 0; k < h.end - h.start; ++k) S->holeSave[i][k] = p[k];
        S->holeSaved |= 1u << i;
    }
}

static void holesRestore(HsvState *S)
{
    for (uint32_t i = 0; i < S->holeCount; ++i) {
        if (!(S->holeSaved & (1u << i))) continue;
        const Range h = S->hole[i];
        volatile uint8_t *p = (volatile uint8_t *)h.start;
        for (uint32_t k = 0; k < h.end - h.start; ++k) p[k] = S->holeSave[i][k];
    }
    S->holeSaved = 0;
}

static bool predWritable(const void *ctx, uint32_t a, uint32_t block) { return slotSessionWritable((const HsvState *)ctx, a, block); }
/* The bootloader allocates the always-outside band first. Don't undo
 * that protection by evicting its early data to rescue a hot block.
 * Allow the rest of the outside slots to take the hottest blocks, even
 * when the cache is full. Only for movement, never for invalidation. */
static bool predEvacExcluded(const void *ctx, uint32_t a, uint32_t block)
{
    return (a >= HGA_SV_RESERVE_BASE + (1u << 21) && a + block <= HGA_GUEST_BASE) ||
           predWritable(ctx, a, block);
}
static bool predMovable(const void *ctx, uint32_t a, uint32_t block) { return slotMovable((const HsvState *)ctx, a, block); }

/* 16 KiB copies between slots, through the 0x0C alias ce9 reads (write buffer
 * on for that alias in the supervisor's map). */
static void slotCopy(uint32_t dst, uint32_t src, uint32_t bytes)
{
    hsvCopyBlocks((volatile void *)dst, (const volatile void *)src, bytes);
}

/* Before the guest runs: the window's hottest card data out, then every slot
 * the session writes emptied. Bounded: at most EVAC_MAX slots (each about 6
 * lines), and time: with the game's picture being captured, the guest draws
 * its first frame from the capture during the frame after the press, so the
 * moves stop at line EVAC_CAPTURE_LAST_LINE of that frame (Stage 1 hello needs
 * about 225 lines from its call to its first present()); otherwise the first
 * frame is already up (the supervisor's own) and they may run to line
 * EVAC_LAST_LINE of that frame. */
#define EVAC_MAX                 32u
#define HSV_RECORD_ACK_FRAMES    300u    /* about five seconds for one sector read, write and read back */
#define EVAC_LAST_LINE           150u
#define EVAC_CAPTURE_LAST_LINE   8u

static uint32_t evacStart, evacLastLine;
static bool evacSeenVisible;

static bool evacInTime(void)
{
    const uint32_t v = REG16(R_VCOUNT);
    if (v < 192u) evacSeenVisible = true;
    if (evacSeenVisible && v >= evacLastLine && v < 192u) return false;
    return linesSince(evacStart) <= 230u;
}

/* All the store's slots: ce9's count, or, once a kept guest's memory has left the store (storeSplit), the
 * count from before. The three tables keep every entry; only ce9's count says where the game's part ends. */
static uint32_t storeSlotsAll(const HsvState *S, const HsvCe9Link *ce9)
{
    return (S->storeAll && S->storeLive == ce9->cacheSlots) ? S->storeAll : ce9->cacheSlots;
}

/* The kept guest's memory out of the game's card store (homeGuestAbi.h section 6d). The three tables are
 * put in a new order, no byte of card data moves: every slot this session writes goes behind the others, in
 * the others' old order, and ce9's count becomes the others' number. Slots that lie wholly in [giveStart,
 * giveEnd) stay with the game (the blocks a guest put aside gives back while the game plays). Every slot that
 * changes sides is empty: emptied at the visit's start (cacheAtEntry) or never filled since. */
__attribute__((noinline, optimize("Os"), target("thumb"))) static void storeSplit(HsvState *S, const HsvCe9Link *ce9, uint32_t giveStart, uint32_t giveEnd)
{
    const uint32_t all = storeSlotsAll(S, ce9), block = ce9->cacheBlockSize;
    uint32_t *d = ce9->cacheDescriptor, *t = ce9->cacheAddressTable;
    int32_t *c = ce9->cacheCounter;
    uint32_t n = 0, given = 0;
    for (uint32_t i = 0; i < all; ++i) {
        const uint32_t a = t[i] - 0x0A000000u;
        if (slotSessionWritable(S, a, block)) {
            if (!(a >= giveStart && a + block <= giveEnd)) continue;
            given++;
        }
        if (i != n) {
            const uint32_t d0 = d[n], t0 = t[n];
            const int32_t c0 = c[n];
            d[n] = d[i]; t[n] = t[i]; c[n] = c[i];
            d[i] = d0; t[i] = t0; c[i] = c0;
        }
        n++;
    }
    for (uint32_t i = n; i < all; ++i) { d[i] = 0xFFFFFFFFu; c[i] = 0; }
    *ce9->cacheSlotsLive = (uint16_t)n;
    ((HsvCe9Link *)ce9)->cacheSlots = n;
    S->storeAll = all;
    S->storeLive = n;
    S->storeGiven = given;
}

#define HW_ONCE __attribute__((noinline, optimize("Os"), target("thumb")))    /* once a tap, nothing in it is in a hurry: two thirds of the room */
__attribute__((noinline, optimize("Os") HOP_T)) static void cacheAtEntry(HsvState *S, const HsvCe9Link *ce9, bool capturing)
{
#ifdef HSV_KEPT
    (void)S; (void)ce9; (void)capturing;     /* what Home gets is empty already, and none of it is the card store's */
    return;
#endif
    uint32_t stop, valid = 0, inside = 0;
    /* the tables as they are now, for the refill after the guest (cacheRefill) */
    S->snapSlots = 0;
    if (ce9->cacheSlots <= HSV_CACHESNAP_SLOTS) {
        uint32_t *d0 = (uint32_t *)HSV_RES_CACHESNAP;
        int32_t *c0 = (int32_t *)(HSV_RES_CACHESNAP + 4u * HSV_CACHESNAP_SLOTS);
        for (uint32_t i = 0; i < ce9->cacheSlots; ++i) {
            d0[i] = ce9->cacheDescriptor[i];
            c0[i] = ce9->cacheCounter[i];
        }
        S->snapSlots = ce9->cacheSlots;
    }
    for (uint32_t i = 0; i < ce9->cacheSlots; ++i) {
        if (ce9->cacheDescriptor[i] == 0xFFFFFFFFu) continue;
        valid++;
        if (slotSessionWritable(S, ce9->cacheAddressTable[i] - 0x0A000000u, ce9->cacheBlockSize)) inside++;
    }
    evacStart = REG16(R_VCOUNT);
    evacSeenVisible = evacStart < 192u;
    evacLastLine = capturing ? EVAC_CAPTURE_LAST_LINE : EVAC_LAST_LINE;
    S->validAtEntry = valid;
    S->validInside = inside;
    S->evacMoved = svCacheMove(ce9->cacheDescriptor, ce9->cacheCounter, ce9->cacheAddressTable, ce9->cacheSlots,
                               ce9->cacheBlockSize, predMovable, predEvacExcluded, S, EVAC_MAX, evacInTime, slotCopy, &stop);
    S->evacStop = stop;
    S->evacLines = linesSince(evacStart);
    S->emptiedInside = svCacheEmpty(ce9->cacheDescriptor, ce9->cacheCounter, ce9->cacheAddressTable, ce9->cacheSlots,
                                    ce9->cacheBlockSize, predWritable, S);
    S->emptiedSv = 0;
    S->evacEarlyMoved = 0;
    S->evacEarlyStop = EVAC_DONE;
    S->cacheEmptiedEntry = S->emptiedInside;
    /* 2.6: a guest that may be kept: its memory leaves the store here, at its first visit, and the blocks it
     * gave back for the play (emptied just above, the hottest moved out first) leave it again */
    S->storeAtTap = ce9->cacheSlots;
    if (S->keepOffer) { storeSplit(S, ce9, 0u, 0u); S->snapSlots = 0; }
    uint32_t kept = 0;
    for (uint32_t i = 0; i < ce9->cacheSlots; ++i) if (ce9->cacheDescriptor[i] != 0xFFFFFFFFu) kept++;
    S->keptOutside = kept;
}

/* ---- lent memory ------------------------------------------------------------
 * Every card-cache slot, from ce9's own address table (0x0C mirror), merged
 * into ranges in the 0x02 alias. The guest gets the parts inside the two
 * big windows, minus the supervisor reservation and the game's DTCM. */
static bool rangeCovers(const Range *r, uint32_t n, uint32_t lo, uint32_t hi)
{
    for (uint32_t i = 0; i < n; ++i)
        if (lo >= r[i].start && hi <= r[i].end) return true;
    return false;
}

/* ---- the write window (2.2): sv_window.h ------------------------------------ */
#define WIN_HI2_BASE  SV_WIN_HI2_BASE
#define WIN_TOP       SV_WIN_TOP

static bool keysCached(const HomeGuestHeader *g) { return svKeysCached(g); }

HW_ONCE static uint32_t windowPlan(HsvState *S, const HomeGuestHeader *g, uint32_t dtcm)
{
    SvWindow w;
    const uint32_t why = svWindowPlan(&w, (const SvRange *)S->slots, S->slotCount, g, dtcm);
    if (why != SV_WHY_OK) return why;
    S->heapBudget = w.heapBudget;
    S->loLog2 = w.loLog2;
    S->hi2Log2 = w.hi2Log2;
    S->topLog2 = w.topLog2;
    S->winCount = w.winCount;
    for (uint32_t i = 0; i < w.winCount; ++i) { S->win[i].start = w.win[i].start; S->win[i].end = w.win[i].end; }
    S->lentCount = w.lentCount;
    for (uint32_t i = 0; i < w.lentCount; ++i) { S->lent[i].start = w.lent[i].start; S->lent[i].end = w.lent[i].end; }
    S->heapBytes = w.heapBytes;
    return WHY_OK;
}

HW_ONCE static uint32_t lentCompute(HsvState *S, const HsvCe9Link *ce9, const HomeGuestHeader *g, uint32_t dtcm)
{
#ifdef HSV_KEPT
    (void)ce9;                               /* the place the resident part has emptied (home_keeper.h) */
    S->slots[0].start = KPR_LO_START; S->slots[0].end = KPR_LO_END;
    S->slots[1].start = HGA_LENT_HI_BASE; S->slots[1].end = KPR_HI_END;
    S->slotCount = 2;
    S->holeCount = 0;
    return windowPlan(S, g, dtcm);
#endif
    /* The slots' addresses never change in a game session (only what they
     * hold): merged once, at the first request, and kept. At 67 MHz the merge
     * takes about 20 lines, which a request answered late in the press VBlank
     * does not have before the first frame must go up (2.2). */
    const uint32_t all = storeSlotsAll(S, ce9);         /* also those taken out of the store for a kept guest */
    if (S->slotsKeyTable == (uint32_t)ce9->cacheAddressTable && S->slotsKeySlots == all &&
        S->slotsKeyBlock == ce9->cacheBlockSize && S->slotCount)
        return windowPlan(S, g, dtcm);
    S->slotsKeyTable = 0;
    S->slotCount = 0;
    S->holeCount = 0;
    if (!all || (ce9->cacheBlockSize != 0x4000u && ce9->cacheBlockSize != 0x8000u)) return WHY_SLOTS;
    for (uint32_t i = 0; i < all; ++i) {
        uint32_t a = ce9->cacheAddressTable[i];
        /* on a cache line (32 bytes): a loader may start part of the table a line or two off the 16 KiB grid
         * to leave the game's own bytes out (svBridgeHoles); every test below is an overlap test */
        if (a < 0x0C000000u || a >= 0x0D000000u || (a & 31u)) return WHY_SLOTS;
        a -= 0x0A000000u;
        const uint32_t e = a + ce9->cacheBlockSize;
        if (S->slotCount && S->slots[S->slotCount - 1].end == a) {   /* the usual case: the table is ascending */
            S->slots[S->slotCount - 1].end = e;
            continue;
        }
        uint32_t k;
        for (k = 0; k < S->slotCount; ++k) {                 /* merge with a neighbour */
            if (S->slots[k].end == a) { S->slots[k].end = e; break; }
            if (S->slots[k].start == e) { S->slots[k].start = a; break; }
        }
        if (k == S->slotCount) {
            if (S->slotCount == HSV_MAX_SLOT_RANGES) return WHY_SLOTS;
            S->slots[S->slotCount].start = a;
            S->slots[S->slotCount].end = e;
            S->slotCount++;
        }
    }
    /* normalise: sort by address and merge touching ranges (the table is
     * normally ascending, but nothing below may depend on that) */
    for (uint32_t i = 1; i < S->slotCount; ++i) {
        const Range x = S->slots[i];
        uint32_t j = i;
        while (j && S->slots[j - 1].start > x.start) { S->slots[j] = S->slots[j - 1]; --j; }
        S->slots[j] = x;
    }
    {
        uint32_t m = 0;
        for (uint32_t i = 0; i < S->slotCount; ++i) {
            if (m && S->slots[i].start <= S->slots[m - 1].end) {
                if (S->slots[i].end > S->slots[m - 1].end) S->slots[m - 1].end = S->slots[i].end;
            } else {
                S->slots[m++] = S->slots[i];
            }
        }
        S->slotCount = m;
    }
    {   /* the game's own bytes where a needed span begins or between two slots: bridged, and kept by the session */
        static const uint32_t anchors[3] = { HGA_SV_RESERVE_BASE, SV_WIN_LO_HEAP, HGA_LENT_HI_BASE };
        S->holeCount = svBridgeHoles((SvRange *)S->slots, &S->slotCount, anchors, 3u, (SvRange *)S->hole);
    }
    /* the supervisor's reservation must be card cache (it is lent with it) */
    if (!rangeCovers(S->slots, S->slotCount, HGA_SV_RESERVE_BASE, HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES))
        return WHY_RESERVE;
    S->slotsKeyTable = (uint32_t)ce9->cacheAddressTable;
    S->slotsKeySlots = all;
    S->slotsKeyBlock = ce9->cacheBlockSize;

    return windowPlan(S, g, dtcm);
}

/* ---- the present() bank ---------------------------------------------------------
 * Rank 0: spare (disabled or LCDC); 1: feeds only engine A, whose picture the
 * VRAM display replaces at the takeover anyway. Never a bank that feeds
 * engine B (the other screen keeps the game's picture all session) or one
 * mapped to the ARM7. */
static int bankChoose(uint32_t *rankOut, int exclude)
{
    int best = -1;
    uint32_t bestRank = 99;
    for (int b = 0; b < 4; ++b) {
        if (b == exclude) continue;
        const uint8_t c = REG8(R_VRAMCNT(b));
        const bool en = c & 0x80;
        const uint32_t mst = (b < 2) ? (c & 3u) : (c & 7u);
        uint32_t rank;
        if (!en || mst == 0) rank = 0;
        else if (b < 2) rank = 1;                           /* A/B: main BG, main OBJ, texture */
        else if (mst == 1 || mst == 3) rank = 1;            /* C/D: main BG, texture */
        else continue;   /* C/D feeding engine B (its picture stays up) or mapped to the ARM7 */
        if (b == 3) rank += 2;                              /* 2.3: bank D is present2's if another will do */
        if (rank < bestRank) { best = b; bestRank = rank; }
    }
    *rankOut = bestRank;
    return best;
}

/* ---- the gameFrame bank (ABI 2.1, section 6a) ---------------------------------
 * A bank can take the capture of the frame after the press only if engine A's
 * picture on that frame does not depend on it: no enabled BG layer reads it
 * (by address), no enabled OBJ, no 3D texture use, not engine B. A bank mapped
 * to the ARM7 qualifies (the game's ARM7 code is paused all session). The same
 * rule is measured by stage1/tools/gameframe_rule.py; keep the two in step.
 * Ranks: 0 unused, 1 LCDC, 2 ARM7, 3 main BG no layer reads, 4 OBJ bank with
 * OBJ off, 5 texture bank with 3D off. */
HW_ONCE static bool bgReads(uint32_t dispcnt, uint32_t n, uint32_t lo, uint32_t hi)
{
    /* 1 text, 2 affine, 3 extended, 4 large bitmap, 0 none */
    static const uint8_t kinds[7][4] = {
        {1,1,1,1}, {1,1,1,2}, {1,1,2,2}, {1,1,1,3}, {1,1,2,3}, {1,1,3,3}, {0,0,4,0} };
    const uint32_t mode = dispcnt & 7u;
    if (mode > 6u) return true;
    if (n == 0 && (dispcnt & 8u)) return false;              /* BG0 is the 3D layer */
    const uint32_t kind = kinds[mode][n];
    if (kind == 0) return false;
    if (kind == 4) return true;
    const uint32_t cnt = REG16(R_BGCNT_A(n));
    const uint32_t chr = ((dispcnt >> 24) & 7u) * 0x10000u + ((cnt >> 2) & 15u) * 0x4000u;
    const uint32_t scr = ((dispcnt >> 27) & 7u) * 0x10000u + ((cnt >> 8) & 31u) * 0x800u;
    const uint32_t size = (cnt >> 14) & 3u, side = 16u << size;
    uint32_t r[4], k = 2;                                      /* {start, length} pairs */
    if (kind == 1) {
        r[0] = chr; r[1] = (cnt & 0x80u) ? 0x10000u : 0x8000u;
        r[2] = scr; r[3] = size == 0 ? 0x800u : size == 3 ? 0x2000u : 0x1000u;
    } else if (kind == 2) {
        r[0] = chr; r[1] = 0x4000u; r[2] = scr; r[3] = side * side / 64u;
    } else if (!(cnt & 0x80u)) {                               /* affine extended */
        r[0] = chr; r[1] = 0x10000u; r[2] = scr; r[3] = side * side / 32u;
    } else {                                                   /* bitmap, base in 16 KiB units */
        static const uint16_t w[4] = { 128, 256, 512, 512 }, h[4] = { 128, 256, 256, 512 };
        r[0] = ((cnt >> 8) & 31u) * 0x4000u;
        r[1] = (uint32_t)w[size] * h[size] * ((cnt & 4u) ? 2u : 1u);
        k = 1;
    }
    for (uint32_t i = 0; i < k; ++i) {                        /* the 512 KiB BG space wraps */
        const uint32_t a = r[2 * i] & 0x7FFFFu, e = a + r[2 * i + 1];
        if (a < hi && e > lo) return true;
        if (e > 0x80000u && e - 0x80000u > lo) return true;
    }
    return false;
}

HW_ONCE static int captureBankChoose(uint32_t *why)
{
    const uint32_t dispcnt = REG32(R_DISPCNT_A);
    /* engine A powered, showing its graphics (display mode 1), not forced blank
     * (a forced-blank frame is white and is never captured) */
    if (!(REG16(R_POWCNT1) & 2u) || ((dispcnt >> 16) & 3u) != 1u || (dispcnt & 0x80u)) {
        *why = HGA_GF_DISPLAY_MODE;
        return -1;
    }
    int best = -1;
    uint32_t bestRank = 99;
    for (int b = 0; b < 4; ++b) {
        const uint8_t c = REG8(R_VRAMCNT(b));
        uint32_t rank;
        if (!(c & 0x80)) {
            rank = 0;
        } else {
            const uint32_t mst = (b < 2) ? (c & 3u) : (c & 7u);
            if (mst == 0) {
                rank = 1;                                      /* LCDC (display mode 1: not displayed) */
            } else if (mst == 1) {
                const uint32_t lo = ((c >> 3) & 3u) * 0x20000u, hi = lo + 0x20000u;
                bool reads = false;
                for (uint32_t n = 0; n < 4 && !reads; ++n)
                    if (dispcnt & (0x100u << n)) reads = bgReads(dispcnt, n, lo, hi);
                if (reads) continue;
                rank = 3;
            } else if (mst == 2 && b < 2) {
                if (dispcnt & 0x1000u) continue;
                rank = 4;
            } else if (mst == 2) {
                rank = 2;                                      /* ARM7 */
            } else if (mst == 3) {
                if ((dispcnt & 8u) && (dispcnt & 0x100u)) continue;
                rank = 5;
            } else {
                continue;                                      /* engine B, or MST 5-7 */
            }
        }
        if (rank < bestRank) { best = b; bestRank = rank; }
    }
    *why = best < 0 ? HGA_GF_NO_BANK : HGA_GF_OK;
    return best;
}

/* Steps that run once or a few times a visit and whose time is that of the copies they call: compiled small, for the
 * packed image has to fit the start-up program that carries it (bootloaderi, a few hundred bytes to its link's end). */
#define HW_SMALL __attribute__((noinline, optimize("Os")))

/* ---- validation (read-only; decides REFUSED before anything changes) ------- */
#if HOME_HARDWARE
static const HomeGuestKeep *hwKeep(const HsvState *S, const HomeGuestHeader *g);
#endif
#define HSV_DTCM_SDK5 0x02FE0000u
HW_ONCE static uint32_t validate(HsvState *S, const HsvCe9Link *ce9)
{
    const HsvInstall *in = hsvInstall();
    if (in->magic != HSV_INSTALL_MAGIC || in->status != HSV_INST_OK) return WHY_INSTALL;

    const HomeGuestHeader *g = (const HomeGuestHeader *)HGA_GUEST_BASE;
    if (g->magic != HGA_GUEST_MAGIC || g->abiMajor != HGA_ABI_MAJOR || g->abiMinor > HGA_ABI_MINOR ||
        g->headerBytes != sizeof(HomeGuestHeader) || g->imageBytes < sizeof(HomeGuestHeader) ||
        g->imageBytes > HGA_GUEST_MAX_BYTES || (g->imageBytes & 3u))
        return WHY_GUEST;
    const bool hw = (g->flags & HGA_GUEST_F_HARDWARE) != 0;
#ifdef HSV_KEPT
    if (!hw) return WHY_GUEST;
#endif
#if !HOME_HARDWARE
    /* A hardware guest never calls present(): entered by a supervisor without the hardware session it would
     * draw over the game's own video memory with nothing put aside. */
    if (hw) return WHY_HARDWARE;
#else
    /* What is put aside lies in the arena above the image and its warm set: both must end below it, and the
     * arena must stay read-only for the guest. */
    if (!hw) return WHY_GUEST;
    if (hw && ((g->flags & HGA_GUEST_F_ARENA_RW) || g->abiMinor < 5u ||
               (in->warmStatus == HSV_WARM_LOADED && in->warmAddress + in->warmBytes > HSV_HW_VIDEO)))
        return WHY_HARDWARE;
#endif
    const uint32_t imgEnd = HGA_GUEST_BASE + g->imageBytes;
    const uint32_t entry = g->entry & ~1u, irq = g->irqEntry & ~1u;
    if (entry < HGA_GUEST_BASE + sizeof(HomeGuestHeader) || entry >= imgEnd) return WHY_GUEST;
    if (g->irqEntry && (irq < HGA_GUEST_BASE + sizeof(HomeGuestHeader) || irq >= imgEnd)) return WHY_GUEST;
    if (g->abiMinor >= 2u && g->firstFrame &&
        ((g->firstFrame & 31u) || g->firstFrame < sizeof(HomeGuestHeader) || g->firstFrame > g->imageBytes ||
         g->imageBytes - g->firstFrame < HGA_FRAME_BYTES))
        return WHY_GUEST;

    const uint32_t *cp15 = S->cp15Game;                      /* the game's, kept by hsvMain before our map */
    if (!(cp15[0] & (1u << 13))) return WHY_VECTORS;         /* BIOS (high) vectors: the IRQ path needs [DTCM+3FFC] */
    /* the fault catcher needs the NDS BIOS: its debug vector is 0x027FFD9C, with
     * the BIOS's stack below it in memory the guest map leaves writable (the DSi
     * BIOS uses 0x02FFFD9C, inside the guest's no-access top 16 KiB). With SCFG
     * hidden, DS-mode titles run on the NDS BIOS (the loader's NTR_BIOS). */
#ifndef HSV_KEPT
    if ((REG32(R_SCFG_EXT) & 0x80000000u) && !(REG8(R_SCFG_ROM9) & 2u)) return WHY_BIOS;
#endif
    if (!(cp15[0] & (1u << 16))) return WHY_DTCM;
    const uint32_t dtcm = S->dtcmVisit & 0xFFFFF000u;
    /* the game's 4 MiB: no access for a 2.1 guest. From 2.2 the session map has all main RAM read-only
     * (homeGuestAbi.h section 7), which is all the BIOS interrupt entry needs of [DTCM+3FFC], exactly as
     * with a DTCM at 0x027C0000 or 0x027E0000: early titles that keep theirs at 0x023C0000 are served. */
    if (g->abiMinor < 2u && dtcm >= 0x02000000u && dtcm < 0x02400000u) return WHY_DTCM;
    if (dtcm >= 0x02FFC000u && dtcm < 0x03000000u) return WHY_DTCM;   /* top 16 KiB: no access for the guest */
    if (dtcm >= HGA_ARENA_BASE && dtcm < HGA_ARENA_END) return WHY_DTCM;
    if (dtcm >= HGA_SV_RESERVE_BASE && dtcm < HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES) return WHY_DTCM;

    /* before the game nobody knows where it will have its DTCM: the place that leaves the smallest window */
    const uint32_t why = lentCompute(S, ce9, g, S->stands ? HSV_DTCM_SDK5 : dtcm);
    if (why) return why;
#if HOME_HARDWARE
    if (hw && g->abiMinor >= 6u && g->keep && !hwKeep(S, g)) return WHY_GUEST;   /* names a HomeGuestKeep that does not check */
#endif

    uint32_t rank;
    if (SV_SOFT && bankChoose(&rank, -1) < 0) return WHY_BANK;            /* a hardware session borrows no bank */
    if ((REG16(R_POWCNT1) & 0x0003u) != 0x0003u) return WHY_DISPLAY;   /* LCDs and engine A powered */
    return WHY_OK;
}

/* ---- timers ---------------------------------------------------------------
 * GBATEK: writing TMxCNT_L sets the reload; reading returns the counter; the
 * reload is copied into the counter when the start bit goes 0->1. So: stop,
 * read the counter, restart at F/1024 and read back the reload, stop. At exit:
 * load the counter through the same 0->1 edge, then the control, then the
 * reload. The sub-prescaler phase of a running timer cannot be kept. */
/* The game's timers are stopped by ce9 at the first instructions of the IPC
 * interrupt that carries the request and started again by ce9 at its last
 * (homeGuestHook.c): the game loses only the BIOS's and its own dispatcher's
 * share of the interrupt. The supervisor never starts a game timer; it copies
 * ce9's record for hsvinfo. */
static void timersNote(HsvState *S)
{
    const volatile HsvTimers9 *T = (const volatile HsvTimers9 *)(HSV_LINK_BASE + HSV_TIMERS9_OFFSET);
    for (unsigned t = 0; t < 4; ++t) {
        S->timers[t].counter = T->counter[t];
        S->timers[t].reload = T->reload[t];
        S->timers[t].control = T->control[t];
    }
}

/* IF bits 3-6 back to their entry values: a game timer IRQ that was pending
 * and got acknowledged is raised again with a one-cycle overflow; one that the
 * guest left pending is acknowledged. IME is 0 and CPSR I is set: nothing is
 * taken. Runs on the stopped timers, before ce9 restores them. */
HOP_SMALL static void timerIfFix(HsvState *S)
{
    S->ifBeforeFix = REG32(R_IF);
    for (unsigned t = 0; t < 4; ++t) {
        const uint32_t bit = 8u << t;
        const bool was = S->ifEntry & bit, now = REG32(R_IF) & bit;
        if (was && !now) {
            REG16(R_TM_H(t)) = 0;
            REG16(R_TM_L(t)) = 0xFFFF;
            REG16(R_TM_H(t)) = 0x00C0;                      /* start, IRQ enable, F/1 */
            for (unsigned i = 0; i < 256 && !(REG32(R_IF) & bit); ++i) {}
            REG16(R_TM_H(t)) = 0;
        } else if (!was && now) {
            REG32(R_IF) = bit;
        }
    }
}

/* ---- DMA 0-3 ----------------------------------------------------------------
 * The paused game's pictures stay on screen until the takeover (engine A) or
 * all session (engine B), so its repeating raster DMAs (VBlank, HBlank, start
 * of display) keep running: the tail dispatcher re-arms them each VBlank, the
 * way the game's own VBlank handler would. At the takeover the ones that feed
 * engine A (or anything but engine B) are paused; at the hand-back they are
 * re-armed at the start of VBlank, as today's Home does for HBlank. Any other
 * enabled channel (one-shot, immediate, main-memory display, card, GBA slot,
 * geometry FIFO) is left alone. Only channels idle at entry are offered to
 * the guest; their registers are put back exactly. */
static bool feedsEngineB(uint32_t dad)
{
    return (dad >= 0x04001000u && dad < 0x04002000u) ||   /* engine B registers */
           (dad >= 0x05000400u && dad < 0x05000800u) ||   /* engine B palettes */
           (dad >= 0x07000400u && dad < 0x07000800u) ||   /* engine B OAM */
           (dad >= 0x06200000u && dad < 0x06400000u) ||   /* engine B BG VRAM */
           (dad >= 0x06600000u && dad < 0x06800000u);     /* engine B OBJ VRAM */
}

HW_ONCE static void dmaSurvey(HsvState *S, volatile HsvPresentState *ps)
{
    uint32_t k = 0;
    S->dmaFree = 0;
    for (unsigned n = 0; n < 4; ++n) {
        DmaSave *d = &S->dma[n];
        d->sad = REG32(R_DMA_SAD(n));
        d->dad = REG32(R_DMA_DAD(n));
        d->cnt = REG32(R_DMA_CNT(n));
        d->paused = 0;
        if (!(d->cnt & 0x80000000u)) { S->dmaFree |= 1u << n; continue; }
        const uint32_t timing = (d->cnt >> 27) & 7u;
        if ((d->cnt & (1u << 25)) && timing >= 1 && timing <= 3 && k < HSV_REARM_MAX) {
            ps->rearm[k].cntHigh = R_DMA_CNT(n) + 2u;
            ps->rearm[k].value = d->cnt >> 16;
            ps->rearm[k].engineB = feedsEngineB(d->dad) ? 1u : 0u;
            ++k;
        }
    }
    for (; k <= HSV_REARM_MAX; ++k) { ps->rearm[k].cntHigh = 0; ps->rearm[k].value = 0; ps->rearm[k].engineB = 0; }
}

/* the guest's channels back exactly (enable stays as it was: off) */
static void dmaRestoreFree(HsvState *S)
{
    for (unsigned n = 0; n < 4; ++n) {
        if (!(S->dmaFree & (1u << n))) continue;
        const DmaSave *d = &S->dma[n];
        REG16(R_DMA_CNT(n) + 2) = (uint16_t)((d->cnt >> 16) & 0x7FFFu);
        REG32(R_DMA_SAD(n)) = d->sad;
        REG32(R_DMA_DAD(n)) = d->dad;
        REG16(R_DMA_CNT(n)) = (uint16_t)d->cnt;
        REG16(R_DMA_CNT(n) + 2) = (uint16_t)(d->cnt >> 16);
    }
}

/* at the start of VBlank: every raster DMA re-armed (off, then the game's value) */
static void dmaRearmAll(volatile HsvPresentState *ps)
{
    for (unsigned k = 0; ps->rearm[k].cntHigh; ++k) {
        volatile uint16_t *h = (volatile uint16_t *)ps->rearm[k].cntHigh;
        *h = (uint16_t)(ps->rearm[k].value & 0x7FFFu);
        *h = (uint16_t)ps->rearm[k].value;
    }
}

/* ---- divider and square root: R/W operands; writing them recomputes ---- */
HOP_SMALL static void mathSave(HsvState *S)
{
    S->divcnt = REG16(R_DIVCNT);
    S->numer[0] = REG32(R_DIV_NUMER);  S->numer[1] = REG32(R_DIV_NUMER + 4);
    S->denom[0] = REG32(R_DIV_DENOM);  S->denom[1] = REG32(R_DIV_DENOM + 4);
    S->sqrtcnt = REG16(R_SQRTCNT);
    S->sqrtParam[0] = REG32(R_SQRT_PARAM); S->sqrtParam[1] = REG32(R_SQRT_PARAM + 4);
    for (unsigned n = 0; n < 4; ++n) S->dmaFill[n] = REG32(R_DMA_FILL(n));
}

static void mathRestore(HsvState *S)
{
    REG16(R_DIVCNT) = (uint16_t)(S->divcnt & 3u);
    REG32(R_DIV_NUMER) = S->numer[0];  REG32(R_DIV_NUMER + 4) = S->numer[1];
    REG32(R_DIV_DENOM) = S->denom[0];  REG32(R_DIV_DENOM + 4) = S->denom[1];
    REG16(R_SQRTCNT) = (uint16_t)(S->sqrtcnt & 1u);
    REG32(R_SQRT_PARAM) = S->sqrtParam[0]; REG32(R_SQRT_PARAM + 4) = S->sqrtParam[1];
    for (unsigned n = 0; n < 4; ++n) REG32(R_DMA_FILL(n)) = S->dmaFill[n];
}

/* ---- display ----------------------------------------------------------------
 * Zero foreign frames: neither screen changes at commit. The guest's first
 * present() takes the present() screen over
 * at a VBlank, copying its frame into the chosen bank ahead of the beam; the
 * hand-back restores the bank behind the beam while the guest's last frame is
 * still up, and switches engine A back at the next VBlank, so the frame after
 * that is the game's own. */
#define PS ((volatile HsvPresentState *)HSV_RES_PRESENT)
#define ROW_WORDS 128u              /* 256 pixels x 2 bytes */
#define BANK_WORDS (0x20000u / 4u)

static inline uint32_t irqMaskSave(void)
{
    uint32_t old, tmp;
    __asm__ volatile ("mrs %0, cpsr\n\torr %1, %0, #0xC0\n\tmsr cpsr_c, %1" : "=r"(old), "=r"(tmp) :: "memory");
    return old;
}

static inline void irqRestore(uint32_t old)
{
    __asm__ volatile ("msr cpsr_c, %0" :: "r"(old) : "memory");
}

/* A present() copy starts only early in a VBlank: from line 192 to this one
 * there are at least 12 lines (0.76 ms) before the beam reaches row 0, while
 * a row copy takes well under one line. */
#define PRESENT_LAST_START_LINE 250u

static bool frameOk(uint32_t f)
{
    const uint32_t e = f + HGA_FRAME_BYTES;
    if (f & 31u) return false;
    if (f >= HGA_ARENA_BASE && e <= HGA_ARENA_END) return true;
    const HsvState *S = &hsvState;
    for (uint32_t i = 0; i < S->lentCount; ++i)
        if (f >= S->lent[i].start && e <= S->lent[i].end) return true;
    return false;
}

/* The paused game's repeating raster DMAs for this VBlank: engine B's all
 * session, the others until the takeover (the tail dispatcher does the same
 * when it sees the VBlank; twice inside one VBlank is harmless). */
static void rearmRaster(volatile HsvPresentState *ps)
{
    const uint32_t sw = ps->switched, swB = ps->switchedB;
    for (unsigned k = 0; ps->rearm[k].cntHigh; ++k) {
        if (!ps->rearm[k].engineB && sw) continue;
        if (ps->rearm[k].engineB && swB) continue;
        volatile uint16_t *h = (volatile uint16_t *)ps->rearm[k].cntHigh;
        *h = (uint16_t)(ps->rearm[k].value & 0x7FFFu);
        *h = (uint16_t)ps->rearm[k].value;
    }
    ps->presentRearms++;
}

static inline uint32_t linesSince(uint32_t start)
{
    const uint32_t v = REG16(R_VCOUNT);
    return v >= start ? v - start : v + 263u - start;
}

/* One copy into the present() bank, IRQs masked, in a VBlank (line v). The
 * first is the takeover: the bank goes to LCDC and engine A to VRAM display
 * at this VBlank, the bank's rows saved and replaced ahead of the beam. In the
 * guest's context the save runs with the supervisor's MPU map (2.2): the saved
 * bank (HSV_RES_VRAM) is outside the guest's write window. */
static uint32_t presentCopy(const uint16_t *frame, uint32_t v, bool guestContext)
{
    volatile HsvPresentState *ps = PS;
    const uint32_t b = ps->bank;
    volatile uint32_t *bank = (volatile uint32_t *)LCDC(b);
    ps->startLine = v;
    rearmRaster(ps);
    if (!ps->switched) {
        ps->gfPending = 0;
        ps->vramcnt = REG8(R_VRAMCNT(b));
        ps->dispcntA = REG32(R_DISPCNT_A);
        if (!ps->dispcapSaved) { ps->dispcap = REG32(R_DISPCAPCNT); ps->dispcapSaved = 1; }
        ps->mbA = REG16(R_MBRIGHT_A);
        REG32(R_DISPCAPCNT) = ps->dispcap & 0x7FFFFFFFu;    /* no capture into the guest's frame */
        REG8(R_VRAMCNT(b)) = 0x80;                          /* LCDC */
        REG32(R_DISPCNT_A) = (ps->dispcntA & ~0x000F0000u) | 0x00020000u | (b << 18);
        uint32_t paused = 0;
        for (unsigned k = 0; ps->rearm[k].cntHigh; ++k) {
            if (ps->rearm[k].engineB) continue;
            volatile uint16_t *h = (volatile uint16_t *)ps->rearm[k].cntHigh;
            *h = (uint16_t)(ps->rearm[k].value & 0x7FFFu);
            paused |= 1u << k;
        }
        ps->pausedA = paused;
        REG16(R_MBRIGHT_A) = 0;
        if (guestContext) hsvMpuLoadTable(svMpu);
        /* ahead of the beam: each block of the game's rows saved, then the guest's */
        hsvSaveCopyBlocks(bank, frame, (volatile void *)HSV_RES_VRAM, 192u * 512u);
        hsvCopyBlocks((volatile void *)(HSV_RES_VRAM + 192u * 512u), bank + 192u * ROW_WORDS, 64u * 512u);
        if (guestContext) hsvMpuLoadTable(guestMpu);
        ps->switched = 1;
        ps->copyLinesFirst = linesSince(v);
    } else {
        hsvCopyBlocks(bank, frame, 192u * 512u);
        const uint32_t n = linesSince(v);
        if (n > ps->copyLinesMax) ps->copyLinesMax = n;
    }
    ps->presented = ps->presented + 1;
    return ps->presented;
}

/* The guest's present(): runs in the guest's context and MPU map, so it
 * writes only VRAM, I/O and the guest area (never the arena; the takeover's
 * save switches maps). It waits with the caller's IRQ state and masks IRQs
 * only for the copy. */
uint32_t hsvPresent(const uint16_t *frame)
{
    volatile HsvPresentState *ps = PS;
    if (!ps->presented && !ps->firstCallLine) ps->firstCallLine = REG16(R_VCOUNT) | 0x80000000u;
    if (!frameOk((uint32_t)frame)) { ps->badFrames++; return 0; }
    uint32_t cpsr, v;
    for (;;) {
        v = REG16(R_VCOUNT);
        if (v < 192u || v > PRESENT_LAST_START_LINE) {
            if (v > PRESENT_LAST_START_LINE) while (REG16(R_VCOUNT) >= 192u) {}
            while (REG16(R_VCOUNT) < 192u) {}
            continue;
        }
        cpsr = irqMaskSave();
        v = REG16(R_VCOUNT);
        if (v < 192u || v > PRESENT_LAST_START_LINE) { irqRestore(cpsr); continue; }
        /* with gameFrame: the takeover waits until the capture is complete */
        if (!ps->switched && ps->gfPending && (REG32(R_DISPCAPCNT) & 0x80000000u)) {
            irqRestore(cpsr);
            if (++ps->gfWaits > 3u) {                              /* never started: give up waiting */
                ps->gfPending = 0;
                ((volatile HomeGuestBoot *)HSV_RES_BOOT)->gameFrameWhy = HGA_GF_INCOMPLETE;
            }
            while (REG16(R_VCOUNT) >= 192u) {}
            continue;
        }
        break;
    }
    const uint32_t n = presentCopy(frame, v, true);
    irqRestore(cpsr);
    return n;
}

/* ---- present2() (2.3): the other screen -----------------------------------------
 * Engine B's picture (the paused game's, dimmed) replaced by the guest's frames:
 * its OBJ layer alone, twelve 64x64 bitmap sprites over a 256x256 2D bitmap in
 * bank D mapped as engine B's OBJ memory (the resident Home's method, proven on
 * hardware). Every register it changes is readable and goes back at the
 * hand-back: DISPCNT B, BLDCNT/BLDALPHA B, VRAMCNT D and I, OAM B (saved), bank
 * D's rows 0-191 (saved in the arena scratch; or, when D is the gameFrame bank,
 * already in the gameFrame save). The takeover switches the registers in a
 * VBlank and saves and replaces the rows ahead of the beam (as present()). */
#define PRESENT2_LAST_START_LINE 250u
#define OAM_B_SPRITES 12u

static bool present2Possible(void)
{
    volatile HsvPresentState *ps = PS;
    if (ps->bank == 3u) return false;                               /* bank D is present()'s */
    if (!(REG16(R_POWCNT1) & 0x0200u)) return false;                /* engine B powered off */
    return true;
}

static uint32_t presentCopyB(const uint16_t *frame, uint32_t v)
{
    volatile HsvPresentState *ps = PS;
    volatile uint32_t *d = (volatile uint32_t *)R_SUB_OBJ;
    if (!ps->switchedB) {
        /* engine B's own raster DMAs stop (one might write OAM B or a palette
         * under the sprites); they run again from the hand-back */
        uint32_t paused = 0;
        for (unsigned k = 0; ps->rearm[k].cntHigh; ++k) {
            if (!ps->rearm[k].engineB) continue;
            volatile uint16_t *h = (volatile uint16_t *)ps->rearm[k].cntHigh;
            *h = (uint16_t)(ps->rearm[k].value & 0x7FFFu);
            paused |= 1u << k;
        }
        ps->pausedB = paused;
        ps->vramcntD = REG8(R_VRAMCNT(3));
        ps->vramcntI = REG8(R_VRAMCNT_I);
        ps->dispcntB = REG32(R_DISPCNT_B);
        ps->bldB = REG16(R_BLDCNT_B) | ((uint32_t)REG16(R_BLDALPHA_B) << 16);
        hsvMpuLoadTable(svMpu);                                     /* the saves are in the arena */
        hsvCopyBlocks((volatile void *)HSV_RES_OAMBSAVE, (const volatile void *)R_OAM_B, 1024u);
        /* bank I leaves engine B's OBJ memory while D is there (both at 0x06600000) */
        if ((ps->vramcntI & 0x83u) == 0x82u) REG8(R_VRAMCNT_I) = 0;
        REG8(R_VRAMCNT(3)) = 0x84;                                  /* engine B OBJ, 0x06600000 */
        volatile uint16_t *oam = (volatile uint16_t *)R_OAM_B;
        for (uint32_t i = 0; i < 128u; ++i) {
            if (i < OAM_B_SPRITES) {
                const uint32_t sx = i & 3u, sy = i >> 2;
                oam[4 * i + 0] = (uint16_t)((sy * 64u) | (3u << 10));             /* y, bitmap sprite, square */
                oam[4 * i + 1] = (uint16_t)((sx * 64u) | (3u << 14));             /* x, 64x64 */
                oam[4 * i + 2] = (uint16_t)((sx * 8u + sy * 64u * 32u / 8u) | (15u << 12));   /* 2D tile, opaque */
            } else {
                oam[4 * i + 0] = 0x0200;                                          /* hidden */
                oam[4 * i + 1] = 0;
                oam[4 * i + 2] = 0;
            }
            oam[4 * i + 3] = 0;                                                   /* (as the resident Home) */
        }
        REG16(R_BLDCNT_B) = 0;
        REG16(R_BLDALPHA_B) = 0;
        REG32(R_DISPCNT_B) = (1u << 16) | (1u << 12) | (1u << 5);   /* graphics, OBJ only, bitmap OBJ 2D 256 */
        REG16(R_MBRIGHT_B) = 0;
        /* bank D's rows: the game's saved and the guest's written, ahead of the beam */
        if (ps->gfBank == 3u) {                                     /* already saved at the capture */
            ps->dSource = 2;
            ((volatile HomeGuestBoot *)HSV_RES_BOOT)->gameFrame = 0;   /* the capture is overwritten */
            hsvCopyBlocks(d, frame, 192u * 512u);
        } else {
            ps->dSource = 1;
            hsvSaveCopyBlocks(d, frame, (volatile void *)HSV_RES_DSAVE, 192u * 512u);
        }
        hsvMpuLoadTable(guestMpu);
        ps->switchedB = 1;
        ps->copyLinesFirstB = linesSince(v);
    } else {
        hsvCopyBlocks(d, frame, 192u * 512u);
        const uint32_t n = linesSince(v);
        if (n > ps->copyLinesMaxB) ps->copyLinesMaxB = n;
    }
    ps->presentedB = ps->presentedB + 1;
    return ps->presentedB;
}

/* The guest's present2(): as present(), for the other screen. 0 when it cannot
 * be taken (bank D is present()'s, engine B is off: boot->displayFlags says so
 * up front) or the frame is not in the guest's memory. */
__attribute__((noinline, optimize("Os"))) uint32_t hsvPresent2(const uint16_t *frame)
{
    volatile HsvPresentState *ps = PS;
    if (!present2Possible()) { ps->refusedB++; return 0; }
    if (!frameOk((uint32_t)frame)) { ps->badFramesB++; return 0; }
    uint32_t cpsr, v;
    for (;;) {
        v = REG16(R_VCOUNT);
        if (v < 192u || v > PRESENT2_LAST_START_LINE) {
            if (v > PRESENT2_LAST_START_LINE) while (REG16(R_VCOUNT) >= 192u) {}
            while (REG16(R_VCOUNT) < 192u) {}
            continue;
        }
        cpsr = irqMaskSave();
        v = REG16(R_VCOUNT);
        if (v < 192u || v > PRESENT2_LAST_START_LINE) { irqRestore(cpsr); continue; }
        /* bank D may be the one capturing the game's picture: wait for the capture */
        if (!ps->switchedB && ps->gfPending && (REG32(R_DISPCAPCNT) & 0x80000000u)) {
            irqRestore(cpsr);
            while (REG16(R_VCOUNT) >= 192u) {}
            continue;
        }
        break;
    }
    const uint32_t n = presentCopyB(frame, v);
    irqRestore(cpsr);
    return n;
}

/* Hand-back of the other screen, row by row while R shows the guest's last
 * frame there (each row after the beam has shown it); the registers go back at
 * R's VBlank (present2HandBackSwitch). */
static void present2RestoreRow(uint32_t row)
{
    volatile HsvPresentState *ps = PS;
    if (!SV_SOFT || !ps->switchedB || row >= 192u || ps->dRow > row) return;
    const uint32_t src = ps->dSource == 2u ? HSV_RES_GFSAVE : HSV_RES_DSAVE;
    hsvCopyBlocks((volatile void *)(R_SUB_OBJ + row * 512u), (const volatile void *)(src + row * 512u), 512u);
    ps->dRow = row + 1u;
}

/* In two steps at the start of R's VBlank, so the ARM7 still leaves on its own
 * line (it waits for GO, which follows the switch): the registers before GO
 * (bank D may be the ARM7's), engine B's OAM (1 KiB, about half a line) after
 * it, still long before the next frame's first line. */
static void present2HandBackSwitch(void)
{
    volatile HsvPresentState *ps = PS;
    if (!SV_SOFT || !ps->switchedB) return;
    for (uint32_t row = ps->dRow; row < 192u; ++row) present2RestoreRow(row);   /* (nothing is scanned now) */
    REG32(R_DISPCNT_B) = ps->dispcntB;
    REG16(R_BLDCNT_B) = (uint16_t)ps->bldB;
    REG16(R_BLDALPHA_B) = (uint16_t)(ps->bldB >> 16);
    REG8(R_VRAMCNT(3)) = (uint8_t)(ps->dSource == 2u ? ps->gfVramcnt : ps->vramcntD);
    REG8(R_VRAMCNT_I) = (uint8_t)ps->vramcntI;
    ps->switchedB = 2;                                  /* the OAM still to go back */
}

static void present2HandBackOam(void)
{
    volatile HsvPresentState *ps = PS;
    if (!SV_SOFT || ps->switchedB != 2u) return;
    hsvCopyBlocks((volatile void *)R_OAM_B, (const volatile void *)HSV_RES_OAMBSAVE, 1024u);
    ps->switchedB = 0;                                  /* engine B's raster DMAs are the game's again */
}

/* The guest's first frame, shown by the supervisor itself (2.2): when the
 * game's picture is not captured, the takeover happens in the press VBlank
 * with header.firstFrame, before anything slow, so the transition moves on
 * the frame after the press even when the game answered late in the VBlank.
 * Any VBlank line will do (192-262): the save-and-copy writes about three rows
 * per line (Stage 1: 75 lines for the 256 rows), the beam one, so from line 262
 * row 0 is still ready before the beam. IRQs are masked (the supervisor runs
 * inside the game's IRQ). */
__attribute__((noinline, optimize("Os"))) static void firstFrameTakeover(HsvState *S, const HomeGuestHeader *g)
{
    while (REG16(R_VCOUNT) < 192u) {}                      /* a request answered on a display line: next VBlank */
    const uint32_t v = REG16(R_VCOUNT);
    S->takeoverStartLine = v;
    presentCopy((const uint16_t *)(HGA_GUEST_BASE + g->firstFrame), v, false);
    S->firstFrameShown = 1;
    S->firstFrameLine = v;
    S->firstFrameLines = PS->copyLinesFirst;
}

/* The gameFrame bank goes back one row per call while the hand-back waits
 * for the beam (a row takes well under a line). Only the rows the capture
 * wrote (0-191) were saved; rows 192-255 of the bank were never touched. The
 * bank's mapping goes back with the last row. */
#define GF_ROWS 192u
static uint32_t gfRow;
static void gfRestoreStep(void)
{
    volatile HsvPresentState *ps = PS;
    if (!SV_SOFT || ps->gfBank > 3u || gfRow >= GF_ROWS) return;
    if (ps->gfBank == 3u && ps->switchedB) {            /* bank D is present2's: its hand-back gives the rows */
        gfRow = GF_ROWS;                                /* and the mapping back (from the capture's save), so */
        return;                                         /* nothing is left to do here (gfRestoreAll ends) */
    }
    hsvCopyBlocks((volatile void *)(LCDC(ps->gfBank) + gfRow * 512u), (const volatile void *)(HSV_RES_GFSAVE + gfRow * 512u), 512u);
    if (++gfRow == GF_ROWS) REG8(R_VRAMCNT(ps->gfBank)) = (uint8_t)ps->gfVramcnt;
}

static void gfRestoreAll(void)
{
    while (SV_SOFT && PS->gfBank <= 3u && gfRow < GF_ROWS) gfRestoreStep();
}

/* The resume frame R: the frame whose VBlank gives the game its CPUs back.
 * Both CPUs resume in R on the lines they were paused on (the ARM7 on the line
 * it sent its request on, 192 or later; the ARM9 on hsvMain's entry line), so
 * the game continues exactly a whole number of frames later. The ARM7 learns
 * it may leave by this line of R (it polls every few microseconds), and its
 * borrowed bank, if any, is back before it is told. */
#define EXIT_SIGNAL_LINE 176u

/* Whether the ARM7 could still see something Home holds after the signal: a
 * bank the game had mapped to the ARM7 (C or D, MST 2) that present() or
 * present2() borrowed, which goes back only at R's VBlank. (The gameFrame bank
 * is back before the signal: gfRestoreAll.) */
static bool arm7SeesBorrowedBank(void)
{
    volatile HsvPresentState *ps = PS;
    if (SV_SOFT && ps->switched && ps->bank >= 2u && (ps->vramcnt & 0x87u) == 0x82u) return true;
    if (SV_SOFT && ps->switchedB) {
        const uint32_t d = ps->dSource == 2u ? ps->gfVramcnt : ps->vramcntD;
        if ((d & 0x87u) == 0x82u) return true;
    }
    return false;
}

/* The signal. When nothing the ARM7 can see is still Home's, GO goes with it:
 * the ARM7 then leaves at the very start of its request line, however long
 * the ARM9's own hand-back takes in R's VBlank (both screens' last rows go
 * back there after the beam; with present2() that is about 0.7 of a line,
 * which made the ARM7 leave after line 192's HBlank had begun: EMULATOR, gate
 * x10 Peach, DISPSTAT 1 -> 3). exitSignalLine bit 16 records an early GO. */
static void clockDown(HsvState *S);

static void exitSignal(HsvState *S)
{
    gfRestoreAll();
    const bool early = !arm7SeesBorrowedBank();
#if HOME_HOP
    if (early) clockDown(S);
    /* The wait for R's first line is here and no longer in handBackNoTakeover: so all this lies in the caches when the line begins. Fetched only then, it kept
     * the bus from the channel that sends a picture that stands (homehop hopLeave) for longer than from one request to the next, and that picture was late as a whole. */
    if (!S->stands) while (REG16(R_VCOUNT) >= 192u) {}
#endif
#if !HOME_HOP                            /* (the note of the line is for the tools alone, and there is no room for both) */
    S->exitSignalLine = REG16(R_VCOUNT) | (early ? 0x10000u : 0u);
    if (early) clockDown(S);             /* the game's clock before the ARM7 can leave (GO's promise) */
#endif
    volatile HsvHud *const sound = (volatile HsvHud *)UNCACHED(HSV_LINK_BASE + HSV_HUD_OFFSET);
    if (sound->soundStep > HSV_SOUND_RISE) sound->soundStep = HSV_SOUND_RISE;   /* the game's sound comes up from its next picture on (the ARM7 is in its key loop) */
    setPhase9(early ? HSV_A9_GO : HSV_A9_EXITING);
}

/* After the guest returned (supervisor map, IRQs masked, still 133 MHz).
 * Leaves engine A showing the guest's last frame for one more frame (R) while
 * the bank gets the game's rows back behind the beam, and returns right after
 * the beam has left row 191: the start of R's VBlank, where the caller
 * switches engine A back. Rows 192-255 are never displayed: they go back
 * during the VBlank before. */
static void displayHandBackRows(HsvState *S)
{
    volatile HsvPresentState *ps = PS;
    volatile uint32_t *bank = (volatile uint32_t *)LCDC(ps->bank);
    const volatile uint32_t *save = (const volatile uint32_t *)HSV_RES_VRAM;
    while (REG16(R_VCOUNT) < 192u) gfRestoreStep();         /* the VBlank after the guest returned */
    rearmRaster(ps);                                        /* the other screen's picture for R */
    hsvCopyBlocks(bank + 192u * ROW_WORDS, save + 192u * ROW_WORDS, 64u * 512u);
#if HOME_TIMER_PHASE
    htp9Prepare(S);                                         /* the exact resume's slow part, a frame ahead */
#endif
    while (REG16(R_VCOUNT) >= 192u) gfRestoreStep();        /* R: it shows the guest's last picture */
    for (uint32_t row = 0; row < 192u; ++row) {
        while (REG16(R_VCOUNT) <= row) gfRestoreStep();     /* the beam has shown this row */
        hsvCopyBlocks(bank + row * ROW_WORDS, save + row * ROW_WORDS, 512u);
        present2RestoreRow(row);                            /* the other screen's too (2.3) */
        if (row == EXIT_SIGNAL_LINE) exitSignal(S);
    }
    while (REG16(R_VCOUNT) < 192u) gfRestoreStep();         /* VBlank: nothing is being scanned */
}

/* No takeover: the paused game's picture (dimmed) is still up. R is this frame
 * if its signal line is still ahead, else the next. */
HW_ONCE static void handBackNoTakeover(HsvState *S)
{
    gfRestoreAll();
    if (S->stands) { exitSignal(S); return; }               /* no game's frame to come back at */
#if HOME_TIMER_PHASE
    htp9Prepare(S);                                         /* the exact resume's slow part, ahead of R's VBlank */
#endif
    if (SV_SOFT && PS->switchedB) {                                    /* 2.3: the other screen is the guest's */
        while (REG16(R_VCOUNT) < 192u) {}                   /* the VBlank after the guest returned */
        rearmRaster(PS);
        while (REG16(R_VCOUNT) >= 192u) {}                  /* R: the guest's last frame there */
        for (uint32_t row = 0; row < 192u; ++row) {
            while (REG16(R_VCOUNT) <= row) {}
            present2RestoreRow(row);
            if (row == EXIT_SIGNAL_LINE) exitSignal(S);
        }
        while (REG16(R_VCOUNT) < 192u) {}
        return;
    }
    if (REG16(R_VCOUNT) >= EXIT_SIGNAL_LINE) {             /* R is the next frame */
        while (REG16(R_VCOUNT) < 192u) {}
        rearmRaster(PS);                                    /* the game's pictures (dimmed) for R */
#if !HOME_HOP
        while (REG16(R_VCOUNT) >= 192u) {}
#endif
    }
    exitSignal(S);
    while (REG16(R_VCOUNT) < 192u) {}
}

/* A key pressed in Home (the one that closed it, a touch) must never reach the
 * game: it resumes only once every key that was not held when it paused is up
 * again (the ARM7 is still sampling). Meanwhile the guest's last frame (or the
 * dimmed game) stays up and the raster DMAs of the pictures still on screen
 * are re-armed each VBlank. Bounded: after 10 seconds the game resumes. */
#define KEYS_SEEN_BY_GAME 0x1FFFu     /* buttons, X, Y and the pen (not the hinge) */
/* ---- the card cache's refill (the coordinator's design input, 2026-09-26) ----
 * The session emptied the window's slots at entry (cacheAtEntry, after the
 * hottest card data among them moved into the coldest slots outside), and the
 * tables as they were before that are in HSV_RES_CACHESNAP. After the guest
 * has returned, before the game's first instruction, every slot goes back to
 * the card data it held at entry (sv_cache.h svCacheRefill): the moved data
 * copied back, everything else read again by ce7 (HsvLinkRomReq: its own ROM
 * read, from the overlays file where ce9 would have read it), the hottest
 * first, then ce9's tables as snapshotted for every slot that holds its data
 * again. The supervisor's own slots (its guest area, live until the resume)
 * stay empty. The guest's last, dimmed frame stays up meanwhile, the raster
 * re-armed at each VBlank as in waitNewKeysUp. A read ce7 refuses stops the
 * refill, as do REFILL_IO_RUN card errors in a row, a read it has not answered
 * in REFILL_ANSWER_FRAMES and a refill past REFILL_MAX_FRAMES: every slot not
 * read by then stays empty, and the game reads it again itself, as it did
 * before the refill existed. */
#define REFILL_ANSWER_FRAMES 30u
/* The lead's ruling (12 Dec): the return to the game takes the same few frames in every game. The reads
 * were the whole difference: a game whose card cache is full (Golden Sun at half a minute; any large game
 * after enough play) had the window's 319 slots read again before its first instruction, 44 frames in the
 * emulator's card model and more on a real card. With 0 no slot is read here: the moved data is copied
 * back, ce9's tables go back for what is held, and the game reads the rest again itself when it wants it,
 * as it did before the refill existed. HOME_REFILL_FRAMES=<n> gives the reads n frames again (600 = the
 * September behaviour, every slot). */
#ifndef HOME_REFILL_FRAMES
#define HOME_REFILL_FRAMES 0
#endif
#define REFILL_MAX_FRAMES    ((uint32_t)(HOME_REFILL_FRAMES))
#define REFILL_IO_RUN        3u

static const HsvCe9Link *refillCe9;
static HsvState *refillS;
static uint32_t refillSeq, refillLast, refillIoRun;
static uint32_t refillUnfilledBits[HSV_CACHESNAP_SLOTS / 32u];

#if HOME_HOP
__attribute__((noinline, target("arm"))) static void drainWriteBuffer(void)
#else
static inline void drainWriteBuffer(void)
#endif
{
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" :: "r"(0u) : "memory");
}

/* Lines since the last look, and at the start of a VBlank the raster for the
 * frame that stays up. True at that VBlank. */
static bool refillTick(void)
{
    const uint32_t v = REG16(R_VCOUNT), last = refillLast;
    refillLast = v;
    refillS->refillLines += v >= last ? v - last : v + 263u - last;
    if (last >= 192u || (v < 192u && v >= last)) return false;
    rearmRaster(PS);
    refillS->refillFrames++;
    return true;
}

static void refillCopy(uint32_t dst, uint32_t src, uint32_t bytes)
{
    hsvCopyBlocks((volatile void *)dst, (const volatile void *)src, bytes);
    refillTick();
}

static uint32_t refillRead(uint32_t slot, uint32_t sector)
{
    if (!REFILL_MAX_FRAMES) { refillS->refillWhy = REFILL_TIME; return SV_READ_STOP; }
    const HsvCe9Link *ce9 = refillCe9;
    HsvState *S = refillS;
    if (S->refillFrames + 1u > REFILL_MAX_FRAMES) { S->refillWhy = REFILL_TIME; return SV_READ_STOP; }
    volatile HsvLinkRomReq *q = (volatile HsvLinkRomReq *)UNCACHED(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romReq));
    const volatile HsvLinkRomAns *a =
        (const volatile HsvLinkRomAns *)UNCACHED(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romAns));
    const bool ovl = sector - ce9->overlaysStart < ce9->overlaysSize;   /* ce9's rule (size 0: none) */
    const uint32_t seq = refillSeq + 1u;
    q->dst = ce9->cacheAddressTable[slot] - 0x0A000000u;               /* the 0x02 alias */
    q->src = sector;
    q->len = ce9->cacheBlockSize | (ovl ? 0x80000000u : 0u);
    q->seq = seq;                                                      /* last */
    drainWriteBuffer();
    refillSeq = seq;
    const uint32_t lines0 = S->refillLines;
    uint32_t frames = 0;
    while (a->done != seq) {
        if (refillTick() && ++frames >= REFILL_ANSWER_FRAMES) { S->refillWhy = REFILL_NO_ANSWER; return SV_READ_STOP; }
    }
    refillTick();
    if (S->refillLines - lines0 > S->refillAnswerMax) S->refillAnswerMax = S->refillLines - lines0;
    const uint32_t st = a->status;
    if (st == HSV_ROM_OK) { refillIoRun = 0; return SV_READ_OK; }
    if (st == HSV_ROM_IO_ERROR) {
        if (++refillIoRun < REFILL_IO_RUN) return SV_READ_FAILED;
        S->refillWhy = REFILL_IO;                           /* the card is failing: leave the rest to the game */
        return SV_READ_STOP;
    }
    S->refillWhy = REFILL_REFUSED;
    return SV_READ_STOP;
}

__attribute__((noinline, optimize("Os") HOP_T)) static void cacheRefill(HsvState *S, const HsvCe9Link *ce9)
{
    S->refillReads = S->refillCopies = S->refillFailed = S->refillSkipped = S->refillSvSlots = 0;
    S->refillFrames = S->refillLines = S->refillAnswerMax = 0;
    const uint32_t n = S->snapSlots;
    if (!n || n != ce9->cacheSlots) { S->refillWhy = REFILL_NO_SNAPSHOT; return; }
    S->refillWhy = REFILL_DONE;
    refillS = S;
    refillLast = REG16(R_VCOUNT);
    refillIoRun = 0;
    /* ce7 may still be finishing an SD read the guest asked for into the window
     * (a guest that faulted inside one): two more of its service loops and it
     * has finished anything it began before the lent memory closed. Nothing is
     * changed before this: giving up here leaves the window as the entry left
     * it (emptied), as before the refill existed. */
    {
        const volatile HsvLink *L7 = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
        const uint32_t loops0 = L7->a7.loops;
        uint32_t frames = 0;
        while (L7->a7.loops - loops0 < 2u) {
            if (refillTick() && ++frames >= REFILL_ANSWER_FRAMES) { S->refillWhy = REFILL_NO_ANSWER; return; }
        }
    }
    uint32_t *d0 = (uint32_t *)HSV_RES_CACHESNAP;
    int32_t *c0 = (int32_t *)(HSV_RES_CACHESNAP + 4u * HSV_CACHESNAP_SLOTS);
    for (uint32_t i = 0; i < n; ++i) {                  /* supervisor slots: invalidate the data, not the age */
        if (d0[i] == SV_SLOT_EMPTY || !slotSvWritten(S, ce9->cacheAddressTable[i] - 0x0A000000u, ce9->cacheBlockSize))
            continue;
        d0[i] = SV_SLOT_EMPTY;
        S->refillSvSlots++;
    }
    /* the slots ce9 never filled: their table entries back, no bytes (sv_cache.h) */
    S->refillUnfilled = svCacheUnfilledOut(ce9->cacheDescriptor, d0, n, refillUnfilledBits);
    /* the guest's lines out of the D-cache first: a dirty one written back
     * later would land on the refilled or copied bytes */
    hsvDcFlushAll();
    volatile HsvLinkRomReq *q = (volatile HsvLinkRomReq *)UNCACHED(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romReq));
    const volatile HsvLinkRomAns *a =
        (const volatile HsvLinkRomAns *)UNCACHED(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romAns));
    refillSeq = a->done;
    q->seq = refillSeq;                                 /* nothing pending */
    q->refill = 1u;
    drainWriteBuffer();
    refillCe9 = ce9;
    uint32_t copies = 0, failed = 0, skipped = 0;
    S->refillReads = svCacheRefill(ce9->cacheDescriptor, ce9->cacheCounter, ce9->cacheAddressTable, n,
                                   ce9->cacheBlockSize, d0, c0, refillCopy, refillRead, &copies, &failed, &skipped);
    q->refill = 0u;
    drainWriteBuffer();
    svCacheUnfilledBack(ce9->cacheDescriptor, d0, n, refillUnfilledBits);
    if (skipped) svCacheKeepOrder(ce9->cacheCounter, c0, n);
    S->refillCopies = copies;
    S->refillFailed = failed;
    S->refillSkipped = skipped;
}

HOP_SMALL static void waitNewKeysUp(HsvState *S)
{
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7);
    const uint32_t atPause = L->a7.keysAtSend;
    /* ARM7 continues publishing once per VBlank while EXITING. The opening
     * Home chord was held at pause, but a second press must be released
     * before the game's own hotkey gate runs again. */
    const volatile HsvLink *u = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
    const uint32_t homeKeys = u->a7x.homeKeys & KEYS_SEEN_BY_GAME;
    const volatile HomeGuestKeys *k = &u->keys;
    uint32_t frames = 0, last = REG16(R_VCOUNT);
    for (;;) {
        const uint32_t s1 = k->seq;
        const uint32_t held = k->held;
        if (!(s1 & 1u) && k->seq == s1 && hsvResumeKeysUp(held, atPause, homeKeys)) break;
        const uint32_t v = REG16(R_VCOUNT);
        if (v >= 192u && last < 192u) {
            rearmRaster(PS);
            if (++frames >= 600u) break;
        }
        last = v;
    }
    S->keysWaitFrames = frames;
    S->keysAtPause = atPause;
}

/* turnMoment: the game's own main display word back, not at the release but where the game goes on (up to a frame
 * later): only its own next step exchanges the screens. */
static void turnBack(HsvState *S)
{
    if (S->turnA) REG32(R_DISPCNT_A) = S->turnA;
    S->turnA = 0;
}

/* After the switch at the start of R's VBlank: the paused game's own line. A
 * game paused in a VBlank (the normal case) resumes in this one; one paused
 * on a display line (its IRQs were off past the VBlank) resumes on that line
 * of the next frame, which is where it was relative to the ARM7's pause. If
 * the line has just gone by, now (never a whole frame late). */
static void resumeAtEntryLine(HsvState *S)
{
    const uint32_t e = S->entryLine;
    uint32_t v;
    if (e >= 192u) {
        while ((v = REG16(R_VCOUNT)) < e && v >= 192u) {}
    } else {
        while (REG16(R_VCOUNT) >= 192u) {}
        while (REG16(R_VCOUNT) < e) {}
    }
    S->exitLine = REG16(R_VCOUNT);
}

#if HOME_TIMER_PHASE
/* The old stop on this side (no free timer pair): the ARM9 leaves at its entry
 * line. When the ARM7's own line of R had passed, its exact resume is in the
 * frame after R (a7x.resumeFrame 1) and this side stays that frame too: it
 * used to leave a whole frame before its ARM7 (library-u5: files 18 and 335
 * never matched the twin again; 11 a frame ahead). The ARM7 publishes its
 * resume within microseconds of GO; an ARM7 on the old stop publishes nothing
 * and costs two lines here. */
static void stayForArm7Frame(HsvState *S)
{
    HsvLink *L = hsvLink();
    const uint32_t seq = S->lastSeq;
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines < 2u;) {
        hsvDcInvalidateLine(&L->a7x);
        if (L->a7x.exitSeq == seq) break;
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; ++lines; }
    }
    if (L->a7x.exitSeq != seq || L->a7x.frames == 0 || L->a7x.resumeFrame != 1) return;
    while (REG16(R_VCOUNT) >= 192u) {}
    while (REG16(R_VCOUNT) < 192u) {}
}
#endif

/* VBlank, HBlank and VCount flags as they were at the pause: a flag the frames
 * in Home raised that was not pending then is acknowledged, so the game never
 * sees an extra interrupt for a frame it did not live through. (One that was
 * pending and got lost comes back from the hardware: the resume is in a
 * VBlank, on the same line.) */
static void ifFixPeriodic(HsvState *S)
{
    const uint32_t clear = REG32(R_IF) & ~S->ifEntry & 7u;
    if (clear) REG32(R_IF) = clear;
    S->ifPeriodicCleared = clear;
}

/* At the start of VBlank: engine A and the bank back as the game had them. */
static void displayHandBackSwitch(void)
{
    volatile HsvPresentState *ps = PS;
    const uint32_t b = ps->bank;
    REG8(R_VRAMCNT(b)) = (uint8_t)ps->vramcnt;
    REG32(R_DISPCNT_A) = ps->dispcntA;
}

#include "sv_phase9.h"

/* ---- the ARM9 clock (runs from ITCM, GBATEK) ------------------------------- */
static void clockSet(uint16_t v)
{
    volatile uint32_t *itcm = (volatile uint32_t *)ITCM_STUB;
    uint32_t save[16];
    const uint32_t words = (uint32_t)(hsvClockStubEnd - hsvClockStub);
    for (unsigned i = 0; i < 16; ++i) save[i] = itcm[i];
    for (unsigned i = 0; i < words; ++i) itcm[i] = hsvClockStub[i];
    ((void (*)(volatile uint16_t *, uint32_t))ITCM_STUB)((volatile uint16_t *)R_SCFG_CLK, v);
    for (unsigned i = 0; i < 16; ++i) itcm[i] = save[i];
}

static void clockUp(HsvState *S)
{
    S->scfgClk = REG16(R_SCFG_CLK);
    S->clockFlags = HGA_BOOT_CLOCK_LOCKED;
    if (!(REG32(R_SCFG_EXT) & 0x80000000u)) return;         /* SCFG locked: stay at 67 MHz */
    if (!(S->cp15Game[0] & (1u << 18))) return;             /* no ITCM to switch from */
    if (!(S->scfgClk & 1u)) clockSet((uint16_t)(S->scfgClk | 1u));
    S->clockFlags = HGA_BOOT_CLOCK_133;
}

static void clockDown(HsvState *S)
{
    if ((S->clockFlags & HGA_BOOT_CLOCK_133) && !(S->scfgClk & 1u) && (REG16(R_SCFG_CLK) & 1u))
        clockSet((uint16_t)S->scfgClk);  /* (once: with an early GO it already went down at the signal) */
}

/* A request that does not become a session: the game's clock, then its CP15
 * (MPU map, control register), as hsvMain found them. */
static void admissionUndo(HsvState *S)
{
    clockDown(S);
    hsvCp15RestoreGame(S->cp15Game);
}

/* ---- MPU maps ----------------------------------------------------------------
 * Word order as hsvMpuLoadTable: regions 0-7, D-cacheable, I-cacheable,
 * write buffer, data permissions, instruction permissions.
 * Permission nibbles: 0 none, 1 privileged RW, 5 privileged read-only. */
#define RGN(base, log2size) ((uint32_t)(base) | ((uint32_t)((log2size) - 1u) << 1) | 1u)

static void dtcmPlace(HsvState *S)
{
    const uint32_t r = S->cp15Game[14];
    S->dtcmVisit = hsvDtcmVisit(r);
    if (S->dtcmVisit != r) hsvDtcmAt(S->dtcmVisit);
}

HW_ONCE static void mapsBuild(HsvState *S, const HomeGuestHeader *g)
{
    const uint32_t dtcm = S->dtcmVisit & 0xFFFFF000u;

    svMpu[0] = RGN(0x04000000u, 26);   /* I/O, VRAM, OAM, palettes: 64 MiB */
    svMpu[1] = RGN(0x02000000u, 24);   /* main RAM: 16 MiB */
    svMpu[2] = RGN(0x0C000000u, 24);   /* main RAM, uncached mirror (the card cache's own alias) */
    svMpu[3] = RGN(0xFFFF0000u, 15);   /* BIOS: 32 KiB */
    svMpu[4] = RGN(0x00000000u, 25);   /* ITCM space (the clock stub): 32 MiB */
    svMpu[5] = RGN(dtcm, 14);          /* the game's DTCM: 16 KiB */
    svMpu[6] = 0;
    svMpu[7] = 0;
    svMpu[8] = 0x02;                   /* D-cache: main RAM */
    svMpu[9] = 0x02;                   /* I-cache: main RAM */
    svMpu[10] = 0x06;                  /* write buffer: main RAM and its mirror (the card-cache moves) */
    svMpu[11] = 0x00115111u;           /* data: 0,1,2,4,5 RW; 3 RO */
    svMpu[12] = 0x00015010u;           /* instructions: 1 (main), 3 (BIOS), 4 (ITCM) */

    /* The guest's map (2.2, sv_window.h): main RAM read-only, the write window
     * and the BIOS exception page read-write (homeGuestAbi.h section 7). */
    {
        SvWindow w;
        w.loLog2 = S->loLog2;
        w.hi2Log2 = S->hi2Log2;
        w.topLog2 = S->topLog2;
        w.win[0].start = S->win[0].start;
        w.win[0].end = S->win[0].end;
        svGuestMpu(guestMpu, &w, g);
    }
}

#if HOME_HARDWARE
static void hwPoll(volatile HsvPresentState *ps);
#endif
#include "sv_music.h"
#include "home_trace.h"

#ifdef HSV_KEPT
/* ---- memory on demand (homeGuestAbi.h section 3c) ---------------------------
 * The resident part empties more of the program's memory, under our map; whenever it waits the guest's interrupts go on, under theirs. */
static uint32_t lendIrq, lends;
static void lendPoll(void *with)
{
    (void)with;
    const uint32_t cpsr = lendIrq;
    hsvMpuLoadTable(guestMpu);
    irqRestore(cpsr);
    irqMaskSave();
    hsvMpuLoadTable(svMpu);
}
static uint32_t hsvLend(uint32_t end)
{
    const uint32_t cpsr = irqMaskSave(), irqWas = lendIrq;
    hsvMpuLoadTable(svMpu);
    void (**const waits)(void *) = (void (**)(void *))((const KprHeader *)KPR_A9_BASE)->waits;
    void (*const waitWas)(void *) = *waits;                    /* (out of an interrupt in the middle of hsvPageKeep: that one goes on after it) */
    lendIrq = cpsr;
    ++lends;
    const uint32_t there = ((KprBox *)KPR_BOX)->rest(lendPoll, (void *)end);
    *waits = waitWas;
    lendIrq = irqWas;
    hsvMpuLoadTable(guestMpu);
    irqRestore(cpsr);
    return there;
}
/* ---- the guest's page is kept (homeGuestAbi.h section 6f) ---------------------- */
static bool hwInWindow(const HsvState *S, uint32_t a, uint32_t bytes);
static uint32_t hsvPageKeep(uint32_t first, uint32_t rows, uint32_t dots)
{
    static uint32_t next;                                      /* the row that is due */
    KprBox *B = (KprBox *)KPR_BOX;
    const KprHeader *h = (const KprHeader *)KPR_A9_BASE;
    const uint32_t cpsr = irqMaskSave();
    uint32_t bad = 1u;
    hsvMpuLoadTable(svMpu);
    if (rows) {
        B->page = 0;                                           /* what is on the card is no page from here on */
        if (!first) next = 0;
        if (first == next && rows <= HGA_PAGE_ROWS - first && hwInWindow(&hsvState, dots, rows * HGA_PAGE_ROW_BYTES)) {
            const uint32_t before = lends;
            lendIrq = cpsr;
            *(void (**)(void *))h->waits = lendPoll;
            bad = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))h->card)(KPR_F_SWAP, KPR_CARD_WRITE, KPR_PAGE_AT + first, rows, dots);
            *(void (**)(void *))h->waits = NULL;
            if (lends != before) bad = 1u;                     /* the answer may be the other request's */
        }
        next = bad ? HGA_PAGE_ROWS + 1u : first + rows;
    } else if (first == HGA_PAGE_PLAIN) {
        B->plain = (uint16_t)dots;
        bad = 0;
    } else {
        bad = first && (first != HGA_PAGE_ROWS || next != HGA_PAGE_ROWS);
        B->page = first && !bad ? KPR_PAGE_SECTORS : 0u;
        B->pageLook = 0;
        B->pageSum = dots;
        next = HGA_PAGE_ROWS + 1u;
    }
    hsvMpuLoadTable(guestMpu);
    irqRestore(cpsr);
    return bad;
}
#endif

/* ---- boot block ----------------------------------------------------------- */
HW_ONCE static HomeGuestBoot *bootBuild(HsvState *S, const HomeGuestHeader *g, const HsvCe9Link *ce9)
{
    HomeGuestBoot *b = (HomeGuestBoot *)HSV_RES_BOOT;
    const HsvInstall *in = hsvInstall();
    memset(b, 0, sizeof(*b));
    b->magic = HGA_BOOT_MAGIC;
    b->abiMajor = HGA_ABI_MAJOR;
    b->abiMinor = HGA_ABI_MINOR;
    b->bytes = sizeof(*b);
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
    for (unsigned i = 0; i < 5; ++i) b->reserved[i] = audioPrevious[i];
#endif
    const bool t23 = (g->flags & HGA_GUEST_F_TIMERS23) != 0;
    b->flags = S->clockFlags | (t23 ? HGA_BOOT_TIMERS23 : 0u) |
               ((g->flags & HGA_GUEST_F_ARENA_RW) ? HGA_BOOT_ARENA_RW : 0u);
#ifdef HOME_SWITCH
    b->flags |= HGA_BOOT_SWITCH | HGA_BOOT_ENDS | HGA_BOOT_BOUND_EXIT | in->homePages;
#endif
    b->session = S->sessions + 1u;
    b->flags |= HGT_FLAG;
#if !HOME_HARDWARE
    memset((void *)HGT_REPORT,0,512);    /* (with the hardware session built in: cleared at the session's first step) */
#endif
    b->reason = HGA_REASON_HOTKEY;
    b->irqAllowed = HGA_IRQ_ALLOWED_BASE | (t23 ? (HGA_IRQ_TIMER2 | HGA_IRQ_TIMER3) : 0u);
    b->dmaFree = S->dmaFree;
    b->lentCount = S->lentCount;
    for (uint32_t i = 0; i < S->lentCount; ++i) { b->lent[i].start = S->lent[i].start; b->lent[i].end = S->lent[i].end; }
    b->displayFlags = ((S->powcnt1 & 0x8000u) ? HGA_DISP_ENGINE_A_TOP : 0u);
    b->fbBank = S->bank;
    b->present = SV_SOFT ? (uint32_t)hsvPresent : 0u;
    b->fbAddress = LCDC(S->bank);
    b->keysAddress = keysCached(g) ? HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, keys)      /* 2.2: cached alias */
                                   : UNCACHED(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, keys));
    b->sdMailbox = HSV_RES_SD;
    b->statusAddress = keysCached(g) ? HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, status) : 0u;  /* 2.2 */
    b->present2 = SV_SOFT && g->abiMinor >= 3u ? (uint32_t)hsvPresent2 : 0u;                                     /* 2.3 */
#ifdef HSV_KEPT
    if (g->flags & HGA_GUEST_F_LENDS) b->lend = (uint32_t)hsvLend;                                               /* 2.8 */
    if (g->flags & HGA_GUEST_F_PAGE) {                                                                           /* 2.9 */
        const KprBox *B = (const KprBox *)KPR_BOX;
        b->pageKeep = (uint32_t)hsvPageKeep;
        b->pageSum = B->page ? B->pageSum : 0u;
    }
#endif
    if (g->abiMinor >= 3u && present2Possible()) b->displayFlags |= HGA_DISP_PRESENT2;
    if (g->abiMinor >= 3u && in->warmStatus == HSV_WARM_LOADED) {                                     /* 2.3 */
        b->warmAddress = in->warmAddress;                   /* the loader's copy, read-only arena memory */
        b->warmBytes = in->warmBytes;
    }
    /* ABI 2.4: the boot block is guest-writable, so retain all authority in
     * supervisor state. A late/unpublished ARM7 sample is conservatively busy. */
    const volatile HsvLink *u = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
    S->sessionMutex = u->a7.phase == HSV_A7_SERVING && u->a7.seq == u->a9.seq;
    const uint32_t save = u->a7x.saveTimerAtPause, timer = save & ~HSV_SAVE_LOST;
    S->saveAge = !S->sessionMutex ? 0u : timer == 0u ? 0xFFFFFFFFu : timer - 1u;
    if (S->saveAge < 60u) b->flags |= HGA_BOOT_SAVE_OPEN;
    if (save & HSV_SAVE_LOST) b->flags |= HGA_BOOT_SAVE_LOST;
    b->exitRecord = HSV_RES_EXIT;
    b->saveAge = S->saveAge;
    b->prevRefuse = S->prevRefuse;
    /* Capture is already armed/backed up. Validate before publishing a usable
     * capability, without delaying ARM7's capture-ownership rendezvous. Read
     * the immutable loader map through the uncached alias on every session. */
    b->settingsRecords = hgsSettingsRecords(S->sessionMutex,
        (const HsvSettingsMap *)UNCACHED(HSV_SETTINGS_MAP_ADDR));
#ifndef HSV_KEPT   /* the keeper's part serves no write (homeGuestService.c, CARD_WRITE) */
    const int listed = ((const HsvProtect *)UNCACHED(HSV_PROTECT_ADDR))->magic == HSV_PROTECT_MAGIC;
    b->sdWrite = (listed ? 0u : HGA_SDW_UNAVAILABLE | HGA_SDW_NO_LIST) |
                 (S->sessionMutex ? HGA_SDW_AFTER_CLOSE | (listed ? HGA_SDW_ON : 0u) : 0u) |
#else
    b->sdWrite = HGA_SDW_UNAVAILABLE | HGA_SDW_NO_LIST |
#endif
                 (S->sessionMutex ? 0u : HGA_SDW_NO_MUTEX);
    memset((void *)HSV_RES_EXIT, 0, sizeof(HomeGuestExit));
    /* Publish only the fixed loader-installed game record. */
    if (in->gameInfo == HSV_GAME_INFO_ADDR) {
        const HomeGuestGameInfo *info = (const HomeGuestGameInfo *)HSV_GAME_INFO_ADDR;
        unsigned ndsEnd = 0, savEnd = 0;
        while (ndsEnd < sizeof(info->ndsPath) && info->ndsPath[ndsEnd]) ++ndsEnd;
        while (savEnd < sizeof(info->savPath) && info->savPath[savEnd]) ++savEnd;
        if (info->magic == HGA_GAME_INFO_MAGIC && info->flags == HGA_GAME_INFO_PATHS &&
            ndsEnd > 0 && ndsEnd < sizeof(info->ndsPath) && savEnd > 0 && savEnd < sizeof(info->savPath))
            b->gameInfo = in->gameInfo;
    }
    const uint32_t gf = PS->gfBank;
    b->gameFrame = gf <= 3u ? LCDC(gf) : 0u;
    b->gameFrameBank = gf <= 3u ? gf : 0xFFFFFFFFu;
    b->gameFrameWhy = gf <= 3u ? HGA_GF_OK : S->gfWhy;
    b->prevExitCode = S->prevExitCode;
    b->prevFaultPc = S->prevFaultPc;
    b->prevFaultPsr = S->prevFaultPsr;
    /* 2.2 */
    b->firstFrameShown = S->firstFrameShown;
    b->heapBudget = S->heapBytes;
    b->writeCount = S->winCount;
    for (uint32_t i = 0; i < S->winCount; ++i) { b->write[i].start = S->win[i].start; b->write[i].end = S->win[i].end; }

    uint32_t valid = in->fixedValid | HGA_FIXED_SCFG7 | HGA_FIXED_WRAM;
    const volatile uint8_t *hdr = ce9->ndsHeader;
    if (hdr) {
        for (unsigned i = 0; i < 4; ++i) b->gameCode[i] = (char)hdr[0x0C + i];
        for (unsigned i = 0; i < sizeof(b->personalData); ++i) b->personalData[i] = hdr[-0x180 + (int)i];
        valid |= HGA_FIXED_GAME | HGA_FIXED_PERSONAL;
    }
    b->fixedValid = valid;
    b->backlightLevel = in->backlightLevel;
    b->mbkWord = in->mbkWord;
    b->arm7ScfgLocked = 1;
    b->dsiWramMirror = 0;
    for (unsigned i = 0; i < sizeof(b->dsiSettings); ++i) b->dsiSettings[i] = in->dsiSettings[i];
    static const char path[] = "sd:/_nds/TWiLightMenu/dsimenu.srldr";
    for (unsigned i = 0; i < sizeof(path); ++i) b->menuPath[i] = path[i];
    return b;
}

/* ---- waits (IRQs masked; VCOUNT counts time) ------------------------------ */
#if !HOME_TIMER_PHASE
static void waitArm7Left(HsvState *S)
{
    HsvLink *L = hsvLink();
    const volatile HsvLink *U = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines < 3u * 263u;) {
        hsvDcInvalidateLine(&L->a7);
        if (L->a7.phase != HSV_A7_SERVING) return;
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; ++lines; }
    }
    S->leaveSeen = U->a7.phase | (U->a9.phase << 8) | ((uint32_t)REG16(R_VCOUNT) << 16);
    S->arm7LeaveTimeouts++;
}
#endif

#if HOME_TIMER_PHASE
/* One pause point (home_supervisor.h, HsvLinkA9x): ce9 paused this side and
 * asked the ARM7 to pause for request seq; its answer (a7x) carries the ARM7
 * half of the quiesce rule. Returns 1 if the ARM7 paused quiet, 0 if it
 * paused busy or has not paused within two frames (then the request is
 * deferred: the ARM7 sends it again). */
static uint32_t arm7Paused(uint32_t seq)
{
    HsvLink *L = hsvLink();
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines < 2u * 263u;) {
        hsvDcInvalidateLine(&L->a7x);
        if (L->a7x.pausedSeq == seq) return L->a7x.quiet ? 1u : 0u;
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; ++lines; }
    }
    return 0u;
}
#endif

/* The ARM7 is in its key service (the game's ARM7 code frozen, IRQs off) once
 * phase is SERVING; it enters it right after it reads our COMMITTED answer.
 * Returns the lines waited, or 0xFFFFFFFF if it did not arrive in time. */
static uint32_t waitArm7Serving(uint32_t maxLines)
{
    HsvLink *L = hsvLink();
    uint16_t last = REG16(R_VCOUNT);
    for (uint32_t lines = 0; lines <= maxLines;) {
        hsvDcInvalidateLine(&L->a7);
        if (L->a7.phase == HSV_A7_SERVING) return lines;
        const uint16_t v = REG16(R_VCOUNT);
        if (v != last) { last = v; ++lines; }
    }
    return 0xFFFFFFFFu;
}

/* ---- the gameFrame capture (ABI 2.1, section 6a) ----------------------------
 * Armed in the VBlank of the press frame, it captures engine A's picture of
 * the frame after the press (source A before master brightness: undimmed) into
 * a bank that picture does not read (captureBankChoose). The bank goes to LCDC,
 * which it must stay for the whole frame. Its rows 0-191 are saved ahead of
 * the capture beam (the beam writes row y during line y of the next frame; the
 * copy starts at least 8 lines before line 0 and moves about twice as fast).
 * Deterministic: when the request came too late in the VBlank to arm it, the
 * paused picture holds one more frame and the capture takes the next one (the picture is
 * frozen, so it is the same picture, one frame later), never a stand-in. */
#define GF_LAST_ARM_LINE 255u
#define GF_CHUNK_ROWS 16u

HW_ONCE static void captureSetup(HsvState *S, volatile HsvPresentState *ps)
{
    uint32_t why = HGA_GF_NO_BANK, rank;
    S->gfArmLine = S->gfBackupEndLine = 0xFFFFFFFFu;
    S->gfA7WaitLines = 0;
    const int y = captureBankChoose(&why);
    if (y < 0) { S->gfWhy = why; return; }
    if (bankChoose(&rank, y) < 0) { S->gfWhy = HGA_GF_NO_BANK; return; }   /* present() needs a bank too */
    const uint8_t c = REG8(R_VRAMCNT(y));
    if ((c & 0x80u) && y >= 2 && (c & 7u) == 2u) {                         /* mapped to the ARM7 */
        const uint32_t w = waitArm7Serving(8u);
        S->gfA7WaitLines = w;
        if (w == 0xFFFFFFFFu) { S->gfWhy = HGA_GF_LATE; return; }
    }
    uint32_t v = REG16(R_VCOUNT);
    if (v < 192u || v > GF_LAST_ARM_LINE) {
        S->gfLate++;
        while (REG16(R_VCOUNT) >= 192u) {}
        while (REG16(R_VCOUNT) < 192u) {}
        dmaRearmAll(ps);                     /* the frozen picture's raster DMAs for the frame we capture */
        S->entryRearms++;
        v = REG16(R_VCOUNT);
    }
    ps->dispcap = REG32(R_DISPCAPCNT);
    ps->dispcapSaved = 1;
    ps->gfVramcnt = c;
    REG8(R_VRAMCNT(y)) = 0x80;                                               /* LCDC */
    REG32(R_DISPCAPCNT) = 0x80300000u | ((uint32_t)y << 16);                /* source A, 256x192, offset 0 */
    S->gfArmLine = v;
    ps->gfBank = (uint32_t)y;
    ps->gfPending = 1;
    S->gfBank = (uint32_t)y;
    S->gfWhy = HGA_GF_OK;
    S->gfSessions++;
}

/* The bank's rows 0-191 into HSV_RES_GFSAVE, ahead of the capture beam. Runs
 * after clockUp (faster at 133 MHz). A chunk the beam has already reached is
 * counted in gfBehind (it must stay 0: those rows would be lost). */
static void captureBackup(HsvState *S)
{
    const uint32_t y = PS->gfBank;
    if (y > 3u) return;
    const uint32_t lead = 263u - S->gfArmLine;     /* lines from the arm line to line 0 of the captured frame */
    for (uint32_t r = 0; r < GF_ROWS; r += GF_CHUNK_ROWS) {
        if (linesSince(S->gfArmLine) + 1u >= lead + r) S->gfBehind++;   /* the beam has reached row r */
        hsvCopyBlocks((volatile void *)(HSV_RES_GFSAVE + r * 512u), (const volatile void *)(LCDC(y) + r * 512u),
                      GF_CHUNK_ROWS * 512u);
    }
    S->gfBackupEndLine = REG16(R_VCOUNT);
}

/* ---- the SD service's view of the session (2.2) --------------------------------
 * The mailbox starts empty (seq 0 both ways) and lent[] goes to the ARM7
 * before the guest runs; count last, so the ARM7 never serves a request
 * against a half-written list. After the guest, count 0: no new request is
 * served (one in flight finishes before the ARM7 leaves its key service,
 * which is before the game runs again). */
HOP_SMALL static void sdOpen(HsvState *S)
{
    volatile HomeGuestSd *sd = (volatile HomeGuestSd *)HSV_RES_SD;
    memset((void *)sd, 0, sizeof(*sd));
    hsvDcCleanLine(&sd->req);
    hsvDcCleanLine(&sd->rep);
    HsvLink *L = hsvLink();
    L->lent.count = 0;
    for (uint32_t i = 0; i < HSV_LINK_LENT_MAX; ++i) {
        const bool used = i < S->lentCount;
        L->lent.r[i].start = used ? S->lent[i].start : 0u;
        L->lent.r[i].end = used ? S->lent[i].end : 0u;
    }
    hsvDcCleanLine(&L->lent);
    L->lent.count = S->lentCount < HSV_LINK_LENT_MAX ? S->lentCount : HSV_LINK_LENT_MAX;
    hsvDcCleanLine(&L->lent);
}

static void sdClose(void)
{
    HsvLink *L = hsvLink();
    L->lent.count = 0;
    hsvDcCleanLine(&L->lent);
}

#ifdef HOME_SWITCH
/* The last thing of all, until the ARM7 has reset the console: the white both screens hold melts into the paper of the next
 * game's scene (home_switch.h) or, after a Close, into the menu's own ground (home_close.h), and the restart holds that. Unlaunch shows what the ARM7's record for it names: its two
 * colours are put there as soon as it is complete, and its sum with them; the ARM7 waits five frames after it. Where Home asks for Settings or the
 * manual (home_then.h) and the console may open them itself, their file takes the menu's place in that record: the ARM7 names the menu, in the same
 * folder, and all it left for the menu is read by them. Or Home names the
 * file itself, as it lies under /_nds/, in the words before the request (home_next.h: this loader, for a game that only the restart can start). */
static __attribute__((noreturn, noinline, optimize("Os"), target("thumb"))) void endHold(const void *record, uint32_t kind)
{
    volatile uint16_t *const rec = (volatile uint16_t *)UNCACHED(0x02000800u);
    volatile uint16_t *const file = rec + 0x38 / 2 + sizeof "sdmc:/_nds/TWiLightMenu/" - 1;
    volatile uint16_t *name = file;
    const char *page = 0;                                                    /* the file that is to stand there, if not the menu's */
    uint16_t two[2];
    uint32_t step = 5u;                                                      /* the guest left them in the two colours (HGA_BOOT_PAPER, hwCollect) */
    if (REG16(R_MBRIGHT_A)) {
        REG16(R_MBRIGHT_A) = REG16(R_MBRIGHT_B) = 0x7FFFu;                   /* or white */
        HW_PAL_A[0] = HW_PAL_B[0] = 0x7FFFu;
        step = 0;
    }
    if (kind == HGA_EXIT_SWITCH ? homeSwitchPaper(record, two) : homeClosePaper(record, two)) {
        const uint32_t low = (REG16(R_POWCNT1) >> 15 & 1u) ^ 1u;             /* the main engine has the lower screen */
        uint16_t ground[2];                                                  /* only a Home that has looked at the file names it (HGA_BOOT_PAGES) */
        const unsigned row = kind == HGA_EXIT_SWITCH && hsvInstall()->homePages && homeThenGround(record, ground) ? homeThen(record, 0, 0) : 0u;
        uint32_t was = 192u;
        if (row == HOME_THEN_SETTINGS) page = "settings.srldr";
        if (row == HOME_THEN_MANUAL) page = "manual.srldr";
        const char *const own = (const char *)((uintptr_t)record - 32u);     /* HomeGuestExit.reserved[1] and on; hsvExitPlan has seen its end */
        if (*own) { page = own; name -= sizeof "TWiLightMenu/" - 1; }
        REG32(HW_ENGINE(0)) = REG32(HW_ENGINE(1)) = 0x10000u;                /* on, without a layer */
        REG16(R_MBRIGHT_A) = REG16(R_MBRIGHT_B) = 0;
        for (;;) {
            letArm7Run();
            const uint32_t v = REG16(R_VCOUNT);
            if (v >= 192u && was < 192u && step < 5u) {
                step++;
                for (uint32_t e = 0; e < 2u; ++e) {
                    const uint32_t to = two[e ^ low]; uint32_t c = 0;
                    for (uint32_t k = 0; k < 15u; k += 5u) c |= (31u - (31u - (to >> k & 31u)) * step / 5u) << k;
                    (e ? HW_PAL_B : HW_PAL_A)[0] = (uint16_t)c;
                }
            }
            was = v;
            if (rec[0x0C / 2] != 0x3F0u || (rec[0x14 / 2] == two[0] && rec[0x16 / 2] == two[1] && !(page && file[0] == 'd'))) continue;
            for (uint32_t pass = 0; pass < 2u; ++pass) {
                uint32_t sum = 0xFFFFu;
                for (uint32_t i = 0; i < 0x3F0u / 2u; ++i) {
                    sum ^= rec[0x10 / 2 + i];
                    for (uint32_t b = 0; b < 16u; ++b) sum = sum >> 1 ^ (sum & 1u ? 0xA001u : 0u);
                }
                if (pass) rec[0x0E / 2] = (uint16_t)sum;
                else if (sum != rec[0x0E / 2]) break;                        /* the ARM7 still writes */
                else {
                    rec[0x14 / 2] = two[0]; rec[0x16 / 2] = two[1];
                    if (page && file[0] == 'd')                              /* dsimenu.srldr */
                        for (uint32_t i = 0; (name[i] = (uint8_t)page[i]) != 0; ++i) {}
                    if (kind != HGA_EXIT_SWITCH)                             /* the ARM7's mark is there: for the menu */
                        homeClosePaperSet((void *)UNCACHED(0x02000000u + HOME_CLOSE_OFFSET), two);
                }
            }
        }
    }
    for (;;) {} /* ARM7 is rebooting; never restore a released game */
}

#if HOME_HARDWARE
/* The end of a guest that had closed the game and stayed (HGA_BOOT_STAYS): a Switch that checks, or that Close, never the game. Its record
 * may be half overwritten by a Switch's: then a bare one (white until the menu). */
static void hwNextVblank(void);
static __attribute__((noinline, optimize("Os") HOP_T)) void endClosed(HsvExitPlan *plan)
{
    if (plan->code != HGA_EXIT_SWITCH && plan->code != HGA_EXIT_CLOSE) {
        HomeGuestExit *r = (HomeGuestExit *)HSV_RES_EXIT;
        if (r->magic != HGA_EXIT_MAGIC || r->code != HGA_EXIT_CLOSE || r->check != hsvExitCheck(r)) memset(r, 0, sizeof *r);
        r->code = HGA_EXIT_CLOSE;
        for (uint32_t i = 0; i < sizeof *r; i += 32u) hsvDcCleanLine((uint8_t *)r + i);
        plan->code = HGA_EXIT_CLOSE;
        plan->refuse = 0;
    }
}
/* ... and what that guest last asked of the card is done first: the ARM7 begins nothing any more once the memory is no longer lent */
HW_ONCE static void endCard(void)
{
    const volatile HomeGuestSd *sd = (const volatile HomeGuestSd *)UNCACHED(HSV_RES_SD);
    for (uint32_t n = 0; sd->req.seq != sd->rep.seq && n < 120u; ++n) hwNextVblank();
}
#endif
/* The guest has stopped and flushed its cache before this fixed exit slot is
 * checked. ARM7 reads that same fixed slot, never a guest-provided pointer,
 * and checks the actual game code again. A
 * refusal falls through to the complete Resume restoration; acceptance never
 * returns to the game and the existing loader-return reset owns the handoff. */
static __attribute__((noinline, optimize("Os") HOP_T)) bool endDispatch(uint32_t kind, uint32_t closed)
{
    HsvLink *L = hsvLink();
    HsvLinkEndAns *ans = (HsvLinkEndAns *)(HSV_LINK_BASE + HSV_END_ANS_OFFSET);
    ans->barrierStatus = 0;
    hsvDcCleanLine(ans);
    L->end.seq = L->a9.seq;
    L->end.kind = kind;
    L->end.holdTop = 0x7FFFu;
    L->end.holdBottom = 0x7FFFu;
    L->end.record = HSV_RES_EXIT + offsetof(HomeGuestExit, launch);
    L->end.backlightsOff = 0;
    L->end.closed = closed;
    hsvDcCleanLine(&L->end);
    setPhase9(HSV_A9_END);
    const volatile HsvLinkEndAns *reply = (const volatile HsvLinkEndAns *)UNCACHED(HSV_LINK_BASE + HSV_END_ANS_OFFSET);
    for (;;) {
        letArm7Run();
        if (reply->seq != L->a9.seq) continue;
        if (reply->barrierStatus == 1u) {
            if (!closed) return false;
            /* The fixed end packet itself was lost. Never re-enter released RAM.
             * The ARM7 still handles the power button while it waits. */
            REG16(R_MBRIGHT_A) = REG16(R_MBRIGHT_B) = 0x4010u;
            for (;;) {}
        }
        if (reply->barrierStatus == 2u) {
            /* Drop our half of the released game's IPC queue as well. */
            REG16(0x04000184u) = (1u << 15) | (1u << 3);
            REG16(0x04000184u) = 0;
            /* Emptying the queue does not clear a latched receive IRQ.
             * A warm boot can inherit it and read an empty FIFO. */
            REG16(0x04000180u) = 0;
            REG32(R_IF) = 7u << 16;
#ifndef HSV_KEPT                                                             /* (a DSi title, homebrew: homekeeper/ has only the restart) */
            if (kind == HGA_EXIT_SWITCH) {                                   /* Home starts it itself, without a restart (home_switch.h) */
                const uint32_t go = homeSwitchGo((const HomeSwitchRequest *)(HSV_RES_EXIT + offsetof(HomeGuestExit, launch)));
                if (go) ((void (*)(void))go)();
            }
#endif
            endHold((const void *)(HSV_RES_EXIT + offsetof(HomeGuestExit, launch)), kind);
        }
    }
}
#endif

/* ---- the BIOS exception page (2.2) ---------------------------------------------
 * Writable by the guest (the NDS BIOS pushes its exception frame at
 * 0x027FFD80 with the MPU still on, and the fault catcher reads it back), so
 * it is kept here word for word and every word that differs is put back after
 * the guest; the debug vector and the BIOS's frame (0x027FFD80-0x027FFD9F) are
 * the supervisor's own and not counted. */
static void biosPageSave(void)
{
    const volatile uint32_t *p = (const volatile uint32_t *)BIOS_PAGE;
    for (uint32_t i = 0; i < BIOS_PAGE_WORDS; ++i) biosPage[i] = p[i];
}

static void biosPageRepair(HsvState *S)
{
    volatile uint32_t *p = (volatile uint32_t *)BIOS_PAGE;
    uint32_t n = 0;
    for (uint32_t i = 0; i < BIOS_PAGE_WORDS; ++i) {
        if (p[i] == biosPage[i]) continue;
        const uint32_t a = BIOS_PAGE + 4u * i;
        if (a < HSV_BIOS_DEBUG_SAVE || a >= HSV_BIOS_DEBUG_SAVE + 32u) n++;
        p[i] = biosPage[i];
    }
    S->biosRepairs = n;
}

/* ---- the session ------------------------------------------------------------ */
#if HOME_HARDWARE
/* ---- the hardware session (homeGuestAbi.h section 6c) -------------------------
 * The paused game's picture goes to black by the two brightness words; its
 * repeating block transfers are stopped; every READABLE word of both 2D
 * engines, the nine block-mapping words, both sprite tables, both palettes
 * and all video memory are copied to HSV_HW_* in the arena (read-only for the
 * guest); the guest then owns the two engines. After the guest everything
 * goes back under the black, a frame passes for the 3D scene, and the game's
 * picture comes up again; from there the return is the one of a session that
 * never took a screen (handBackNoTakeover). Nothing here writes a word that
 * cannot be read back, except the main engine's four scroll words at the
 * return, with the values the guest measured (HomeGuestHwReport). The 3D
 * chip's own words are never touched. */
#include "home_marks.h"
#include "home_hw.h"
#define HW_REC ((volatile uint32_t *)UNCACHED(HGT_REPORT))
/* Screen lines since the pause, from the stopwatch the loader starts there
 * (2,130 of its ticks a line); 0 when this request has none. Valid until the
 * guest is called. */
static uint32_t hwSince(void)
{
#if HOME_TIMER_PHASE
    volatile HsvTimerPhase9 *H = htp9Rec();
#ifdef HSV_KEPT
    if (H->state == HSV_TP9_MEASURED) return h9Read32(R_TM_L(0)) / 2130u;   /* the hold's own, since the tap */
#endif
    if (H->magic == HSV_TIMER_PHASE9_MAGIC && H->mode == HSV_TP_MODE_EXACT && H->state == HSV_TP9_PAUSED)
        return h9Read32(R_TM_L(2)) / 2130u;
#endif
    return 0;
}
/* the end of step T<step> of the tap (home_marks.h; the design's section 4) */
static void hwMark(unsigned step);
/* Once the stopwatch is the session's (the timers are measured and stopped
 * before the guest is called) the only count left is the second processor's:
 * the frames its service loop has seen this session (a line count that
 * wrapped between two rounds; it serves until the release). It misses a frame
 * when one round lasts longer than a frame, as a card write can. Whole
 * frames, so 263 lines each; sixteen bits. */
static uint32_t hwFrames(void)
{
    return ((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->a7p.statusFrames;
}
static void hwMarkLate(unsigned step);   /* T8, T9: T7's stopwatch value plus whole frames since */
HW_ONCE static void hwRet(unsigned step); /* the end of step R<step> of the return */

#define HW_MAGIC        0x31415748u   /* 'HWA1': what is put aside is valid */
#define HW_FADE_STEPS   HSV_HW_FADE_STEPS
#define hwBank          hsvHwBank
#define hwBright        hsvHwBright
#include "home_hw_words.h"

/* The sixteen mark words are kept in W->marks from the fade on and reach the
 * record when the guest has stopped: between the "visit begun" request and
 * then nothing here writes the record, because the second processor writes it
 * to the card and reads it back against memory in that time (a card write
 * can outlast the fade), and Home writes its own words over it when it leaves. */
#define HW_MARKS ((volatile uint32_t *)HWW->marks - HGM_AT)
static void hwMark(unsigned step) { hgmStep(HW_MARKS, HGM_TAP_LINES, step, hwSince()); }
static void hwMarkLate(unsigned step)
{
    const HsvHwWords *W = HWW;
    hgmStep(HW_MARKS, HGM_TAP_LINES, step, W->lines7 + ((hwFrames() - W->frames7) & 0xFFFFu) * 263u);
}
/* The record is sealed after R2: R1 and R2 reach the card with this visit,
 * R3 to R6 are kept here and written into the next visit's record (hwEnter). */
HOP_SMALL static void hwRet(unsigned step)
{
    HsvHwWords *W = HWW;
    if (W->kept != HW_KEPT) return;
    const uint32_t f = hwFrames();
    if (step == 1u) {
        W->framesBack = f;
        for (unsigned i = 0; i < HGM_COUNT; ++i) HW_REC[HGM_AT + i] = W->marks[i];
    }
    uint32_t lines = ((f - W->framesBack) & 0xFFFFu) * 263u;
    if (lines > 0xFFFFu) lines = 0xFFFFu;
    W->retLines[step - 1u] = (uint16_t)lines;
    W->retStep = step;
    hgmStep(HW_REC, HGM_RETURN_LINES, step, lines);
}

/* the start of the next vertical blank (from inside one: the one after) */
static void hwNextVblank(void)
{
    while (REG16(R_VCOUNT) >= 192u) {}
    while (REG16(R_VCOUNT) < 192u) {}
}

/* ---- the kept guest (homeGuestAbi.h section 6d) ----------------------------- */
enum { KEPT_NONE = 0, KEPT_ASIDE = 1 };
#define HW_PHOTO_NONE 0xFFu
enum { KW_OK = 0, KW_NOT_ASIDE, KW_NO_KEEP, KW_RECORD, KW_SESSION, KW_RANGE, KW_CHANGED, KW_SUM };

static bool hwInWindow(const HsvState *S, uint32_t a, uint32_t bytes)
{
    if (a & 3u) return false;
    for (uint32_t i = 0; i < S->winCount; ++i)
        if (a >= S->win[i].start && a <= S->win[i].end && bytes <= S->win[i].end - a) return true;
    return false;
}

/* the guest's own image area (its code and constants are as good a stretch to sum as its data) */
static bool hwInImage(uint32_t a, uint32_t bytes)
{
    return !(a & 3u) && a >= HGA_GUEST_BASE && a <= HGA_GUEST_BASE + HGA_HW_GUEST_MAX_BYTES &&
           bytes <= HGA_GUEST_BASE + HGA_HW_GUEST_MAX_BYTES - a;
}

/* The guest's HomeGuestKeep, checked; NULL when it has none. (validate refuses a guest whose header names
 * one that does not check.) */
HW_ONCE static const HomeGuestKeep *hwKeep(const HsvState *S, const HomeGuestHeader *g)
{
    if (!(g->flags & HGA_GUEST_F_HARDWARE) || g->abiMinor < 6u || !g->keep) return NULL;
    if ((g->keep & 3u) || g->keep < sizeof(HomeGuestHeader) || g->keep > g->imageBytes ||
        g->imageBytes - g->keep < sizeof(HomeGuestKeep)) return NULL;
    const HomeGuestKeep *k = (const HomeGuestKeep *)(HGA_GUEST_BASE + g->keep);
    if (k->magic != HGA_KEEP_MAGIC || k->mainOnTop > 1u) return NULL;
    if (k->rows && !hwInWindow(S, k->rows, HGA_FRAME_BYTES)) return NULL;
    for (unsigned i = 0; i < 2; ++i) {                         /* the two photo plans */
        const HomeGuestPhotoCase *c = &k->photo[i];
        if (!c->pieces) continue;
        if (!k->rows || c->engine != (i ? k->mainOnTop : 1u - k->mainOnTop) || c->oamFirst > 116u || (c->blockWord >> 8) > 8u ||
            (c->pieces & 3u) || c->pieces < 0x06000000u || c->pieces > 0x06800000u - 12u * 0x2000u) return NULL;
    }
    if (k->goOn) {
        const uint32_t e = k->goOn & ~1u;
        if (e < HGA_GUEST_BASE + sizeof(HomeGuestHeader) || e >= HGA_GUEST_BASE + g->imageBytes) return NULL;
        if (!hwInWindow(S, k->aside, sizeof(HomeGuestAside))) return NULL;
    } else if (k->aside && !hwInWindow(S, k->aside, sizeof(HomeGuestAside))) return NULL;
    return k;
}

static uint32_t hwWordSum(uint32_t a, uint32_t bytes)
{
    const volatile uint32_t *p = (const volatile uint32_t *)a;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < bytes / 4u; ++i) sum += p[i];
    return sum;
}

/* Before a visit: does the guest put aside at the last return still stand as it left itself? Its sum (some 30 lines)
 * waits for a 2.7 guest until the photo is being taken (hwKeptSum), so that this is the first frame after the press. */
HW_ONCE static uint32_t hwKeptCheck(HsvState *S, const HomeGuestKeep *k)
{
    if (S->keptState != KEPT_ASIDE || !k || !k->goOn || !S->sessions) return KW_NOT_ASIDE;
    const volatile uint32_t *now = (const volatile uint32_t *)k->aside;
    for (unsigned i = 0; i < sizeof(HomeGuestAside) / 4u; ++i)
        if (now[i] != S->asideCopy[i]) return KW_CHANGED;
    for (unsigned i = 0; i < 2; ++i) {                         /* its memory must be the guest's in this visit too */
        const Range r = S->keptWin[i];
        if (r.end > r.start && !hwInWindow(S, r.start, r.end - r.start)) return KW_RANGE;
    }
    const HomeGuestAside *a = (const HomeGuestAside *)S->asideCopy;
    if (!a->sumBytes) return KW_OK;                            /* 0 bytes: no check, whatever the sum word holds */
    S->sumDue = S->motion && !overlaps(a->sumAddress, a->sumAddress + a->sumBytes, k->rows, k->rows + HGA_FRAME_BYTES);
    return S->sumDue || hwWordSum(a->sumAddress, a->sumBytes) == a->sum ? KW_OK : KW_SUM;
}
static void hwKeptDrop(HsvState *S, uint32_t why)
{
    S->keptGo = 0;
    S->keptDrops++;
    S->keptWhy = S->keptDropWhy = why;
}
static void hwKeptSum(HsvState *S)
{
    const HomeGuestAside *a = (const HomeGuestAside *)S->asideCopy;
    if (S->sumDue && hwWordSum(a->sumAddress, a->sumBytes) != a->sum) { S->keptCalls--; hwKeptDrop(S, KW_SUM); }
    S->sumDue = 0;
}

/* Right after the guest has stopped, its memory still as it left it: was it put aside, and is its record
 * good? Sets S->keptState. */
HW_ONCE static void hwAsideTake(HsvState *S, const HomeGuestKeep *k, const HomeGuestBoot *boot)
{
    S->keptState = KEPT_NONE;
    S->asideGood = S->photoBack = 0;
    if (S->exitCode != HGA_EXIT_ASIDE) { S->keptWhy = KW_NOT_ASIDE; return; }
    if (!k || !k->aside) { S->keptWhy = KW_NO_KEEP; return; }
    const volatile uint32_t *now = (const volatile uint32_t *)k->aside;
    for (unsigned i = 0; i < sizeof(HomeGuestAside) / 4u; ++i) S->asideCopy[i] = now[i];
    const HomeGuestAside *a = (const HomeGuestAside *)S->asideCopy;
    if (a->magic != HGA_ASIDE_MAGIC || a->pose > 4096u || a->worn > 1u) { S->keptWhy = KW_RECORD; return; }
    if (a->session != boot->session) { S->keptWhy = KW_SESSION; return; }
    if (a->sumBytes > HGA_ASIDE_SUM_MAX || (a->sumBytes & 3u) || (a->sumBytes && !hwInWindow(S, a->sumAddress, a->sumBytes) && !hwInImage(a->sumAddress, a->sumBytes)) ||
        (a->photo && !hwInWindow(S, a->photo, HGA_FRAME_BYTES)) ||
        ((a->giveStart | a->giveEnd) &&
         (a->giveStart >= a->giveEnd || !hwInWindow(S, a->giveStart, a->giveEnd - a->giveStart) ||
          overlaps(a->giveStart, a->giveEnd, HGA_SV_RESERVE_BASE, HSV_RES_END)))) { S->keptWhy = KW_RANGE; return; }
    S->asideGood = 1;
    S->photoBack = a->photo && S->photoBank != HW_PHOTO_NONE;  /* the photo's way back, kept or not */
#ifdef HSV_KEPT
    S->keptWhy = KW_NO_KEEP;                 /* the photo's way back; the memory is the program's again */
    return;
#endif
    if (!k->goOn || !S->keepOffer || a->worn) { S->keptWhy = KW_NO_KEEP; return; }
    S->keptState = KEPT_ASIDE;
    S->keptWhy = KW_OK;
    if (!S->keptGo) for (unsigned i = 0; i < 2; ++i) { S->keptWin[i].start = i < S->winCount ? S->win[i].start : 0u; S->keptWin[i].end = i < S->winCount ? S->win[i].end : 0u; }
}

/* The holes (the game's own bytes inside the guest's memory): while the game plays they hold the game's, and
 * the kept guest's bytes of those places wait here. */
HW_ONCE static void holesKeptMove(HsvState *S, bool put)
{
    for (uint32_t i = 0; i < S->holeCount; ++i) {
        if (!(S->holeSaved & (1u << i))) continue;
        const Range h = S->hole[i];
        volatile uint8_t *p = (volatile uint8_t *)h.start;
        for (uint32_t k = 0; k < h.end - h.start; ++k) {
            if (put) p[k] = S->holeKept[i][k];
            else S->holeKept[i][k] = p[k];
        }
    }
}

/* The look at the guest's image (home_guard.h) in pieces of one block, a line or two each, so that it fills every
 * wait of a tap: it takes three frames and more, which the tap once stood still for. */
static struct { uint32_t next, blocks; bool bad; } hwLook;
static bool guardWhole(uint32_t b)
{
    return hsgBlockWhole((const volatile HsvGuard *)HSG_ADDRESS, (const volatile uint32_t *)HGA_GUEST_BASE, hsvInstall()->guestBytes, b);
}
/* The ARM7 looks too, from the image's end downwards (sv_look7.s; ce7 calls it from its service loop as long as
 * romReq.pad lends it). Read and written past the cache: at is this side's word, from (all whole from there on) and
 * bad are the ARM7's. A block it finds changed it only leaves: this side comes to it and mends as ever. */
typedef struct { uint32_t at, from, bad, hold, image, sums, pad[2]; } Look7;   /* hold, this side's: not now, the ARM9 paints */
static Look7 look7Box __attribute__((aligned(32)));
#define LOOK7 ((volatile Look7 *)UNCACHED((uint32_t)&look7Box))
extern void hsvLook7(uint32_t *box);
/* Home's reader of the pen, for ce7's loop as well, beside whatever pad[0] lends (the hop's has it for all of Home) */
HW_ONCE static void penLend(uint32_t what)
{
    ((volatile HsvLinkRomReq *)UNCACHED(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romReq)))->pad[2] = what;
}
static void look7Lend(bool on)
{
    volatile HsvLinkRomReq *q = (volatile HsvLinkRomReq *)UNCACHED(HSV_LINK_BASE + (uint32_t)offsetof(HsvLink, romReq));
    q->pad[1] = (uint32_t)&look7Box;
    q->pad[0] = on ? (uint32_t)hsvLook7 : 0u;
}
static void guardLook(void)
{
#ifdef HSV_KEPT
    ((KprBox *)KPR_BOX)->step();             /* the waits are for the memory still on its way, and for the image itself */
    return;
#endif
    if (hwLook.next >= hwLook.blocks) return;
    LOOK7->at = hwLook.next;                                   /* said first, then read: a block can be done twice, never left out */
    if (hwLook.next >= LOOK7->from) { hwLook.next = hwLook.blocks; return; }
    if (!guardWhole(hwLook.next++)) { hwLook.bad = true; hwLook.next = hwLook.blocks; }
}

/* how: the game's video memory put aside, the guest finds nothing mapped (HW_OUT); put back (HW_BACK); or
 * exchanged with a kept guest's, which waits in the same place while the game plays (HW_SWAP_IN at the
 * call, HW_SWAP_BACK at the return). */
enum { HW_OUT = 0, HW_BACK, HW_SWAP_IN, HW_SWAP_BACK };
static bool hwVoteVain;                                        /* at a press in this game two pictures, each without one of the blocks, were not the same (sv_photo3d.h) */
static const uint32_t hwBankAt[HSV_HW_BANKS] = { 0x00000u, 0x20000u, 0x40000u, 0x60000u, 0x80000u, 0x90000u, 0x94000u, 0x98000u, 0xA0000u };

/* While a screen still shows the game's live picture during a long copy: its line effects start again at each
 * vertical blank (hwRearmLive), as the game's own blank handler would do. */
static bool hwRearmLive, hwInBlank;
/* What moves on the screens while the memory changes hands (homeGuestAbi.h section 6e): one step at each
 * vertical blank, seen by whatever polls. All of it is off outside a tap (a return moves nothing here). */
static struct {
    bool on;                                                   /* a tap is under way: the waits look at the image, the blanks tick */
    /* THE GROUND: the lower screen goes from the game's picture into the plain colour the guest begins on, and comes back out of it, without a
     * white or black picture between: a little light over the picture (or dark, for a dark colour), the colour under the same light, the colour. */
    uint32_t step, from;                                       /* the steps shown (0: the game's picture, not begun), the game's own brightness word */
    uint32_t at;                                               /* the first step that is the colour, under the same light; below it the game's picture. Three more and the light is off */
    uint32_t back;                                             /* the way back: not below this step yet (the picture is not there); else 0 */
    uint16_t ground, backdrop;                                 /* the colour; the main engine's own backdrop while it shows the colour */
    bool main;                                                 /* that screen is the main engine's; else the second one's */
    bool plain[2];                                             /* that engine shows the colour alone (and none of its memory) */
    const HomeGuestPhotoCase *shrink;                          /* the photo shrinks: the plan whose twelve entries carry it; NULL: it does not */
    uint32_t p;                                                /* how far (Q12) */
    uint32_t home;                                             /* the way back: one bit for each block that holds the game's own again */
} hwMotion;
static bool hwDims(uint32_t bright);
#define HW_GROUND_AT    3u                                     /* two steps of the game's picture: its memory is wanted, and on the way back */
#define HW_GROUND_LONG  4u                                     /* three of them: as long as nobody waits for it */
#define HW_GROUND_BACK  5u                                     /* four of them: on the way back the game's picture comes up slowly */
#define HW_GROUND_END   (hwMotion.at + 3u)
/* a picture the game holds all black or white is not to be seen on the way (it may be half made): the colour comes up out of that at once */
static bool hwGroundHid(void) { return hwDims(hwMotion.from) && (hwMotion.from & 31u) >= 16u; }
HW_ONCE static uint16_t hwGroundWord(void)
{
    static const uint8_t over[3][HW_GROUND_BACK + 4u] = { { 0, 6, 11, 11, 7, 3, 0 }, { 0, 4, 8, 12, 11, 7, 3, 0 }, { 0, 2, 6, 10, 14, 11, 7, 3, 0 } };
    const uint32_t i = hwMotion.step, c = hwMotion.ground, up = over[hwMotion.at == HW_GROUND_BACK ? 2 : hwMotion.at == HW_GROUND_LONG][i];
    int32_t f = hwDims(hwMotion.from) ? (int32_t)(hwMotion.from & 31u) : 0;
    if (!i) return (uint16_t)hwMotion.from;
    if (f > 16) f = 16;
    if ((hwMotion.from >> 14) == 2u) f = -f;
    if (hwGroundHid()) f = f * (int32_t)(HW_GROUND_END - i) / (int32_t)HW_GROUND_END;
    else {
        const int32_t to = (c & 31u) + 2u * (c >> 5 & 31u) + (c >> 10 & 31u) >= 62u ? 16 : -16;
        f = i < hwMotion.at ? f + (to - f) * (int32_t)up / 16 : to < 0 ? -(int32_t)up : (int32_t)up / 4;   /* (a light colour is as bright as the picture under its light: more would be white) */
    }
    return (uint16_t)(f < 0 ? 0x8000 | -f : f ? 0x4000 | f : 0);
}
HOP_SMALL static void hwGroundLight(void) { REG16(hwMotion.main ? R_MBRIGHT_A : R_MBRIGHT_B) = hwGroundWord(); }
/* in a vertical blank: that engine shows the colour alone. Its line effects end, and its blend words (they could darken the colour) */
HW_ONCE static void hwPlainNow(volatile HsvPresentState *ps, HsvHwWords *W, unsigned e)
{
    if (hwMotion.plain[e]) return;
    hwMotion.plain[e] = true;
    for (unsigned k = 0; ps->rearm[k].cntHigh; ++k)
        if ((ps->rearm[k].engineB != 0) == (e != 0)) *(volatile uint16_t *)ps->rearm[k].cntHigh = (uint16_t)(ps->rearm[k].value &= 0x7FFFu);
    volatile uint16_t *const own = e ? HW_PAL_B : HW_PAL_A;
    if (e) W->subBackdrop = own[0]; else hwMotion.backdrop = own[0];
    REG32(HW_ENGINE(e)) = HGA_HW_DISPCNT_ENTRY;
    own[0] = hwMotion.ground;
    REG16(HW_ENGINE(e) + 0x50u) = 0;
}
HW_ONCE static void hwGroundStep(volatile HsvPresentState *ps)
{
    ++hwMotion.step;
    if (hwMotion.step >= hwMotion.at || hwGroundHid()) hwPlainNow(ps, HWW, !hwMotion.main);
    hwGroundLight();
}
/* until the lower screen shows none of its engine's memory any more */
static bool hwGroundWaits(void) { return hwMotion.step && hwMotion.step < hwMotion.at && !hwMotion.plain[!hwMotion.main]; }
/* and whether block k can be moved before that (or so many lines after it) */
static bool hwGroundRoom(unsigned k, uint32_t late)
{
    const uint32_t v = REG16(R_VCOUNT);
    return hwGroundWaits() && (hwMotion.at - 1u - hwMotion.step) * 263u + (v < 192u ? 192u : 455u) - v + late >= (hwBank[k].kib * 7u) >> 2;
}
/* the way back, in the blank in which that screen's engine has its picture again: from here on that comes out of the light. late: the visit is nearly over, it waits for the last steps */
static void hwGroundPicture(bool late) { hwMotion.step = hwGroundHid() ? 0u : hwMotion.at - (late ? 2u : 1u); hwMotion.back = 0; hwGroundLight(); }
HW_ONCE static void hwShrinkPose(void)
{
    const HomeGuestPhotoCase *plan = hwMotion.shrink;
    volatile uint16_t *o = (volatile uint16_t *)(0x07000000u + 0x400u * plan->engine) + plan->oamFirst * 4u;
    HsvHwPose pose;
    hsvHwPose(&pose, hwMotion.p, (plan->oamFirst + 8u) >> 2);
    for (unsigned b = 0; b < 12u; ++b) { o[b * 4u + 1u] = pose.word[b][1]; o[b * 4u] = pose.word[b][0]; }
    o[8u * 4u + 3u] = pose.zoomX;
    o[9u * 4u + 3u] = o[10u * 4u + 3u] = 0;
    o[11u * 4u + 3u] = pose.zoomY;
}
static void hwScrollStep(void);
#ifdef HSV_KEPT
/* ---- the guest's page at once (homeGuestAbi.h section 6f) --------------------
 * The resident part reads it beside the memory that is emptied (KprBox.pageLeft), to where block B will be put aside. There the two change
 * places (hwBankMove), and the page comes up from the lower edge over the plain colour, by the guest's own law (hgHwVisit.c): as twelve
 * sprites while it moves, then the block as it is. */
enum { PAGE_NONE, PAGE_COMES, PAGE_IN, PAGE_RISES, PAGE_STANDS };
static struct { uint32_t state, p; } hwPage;
static uint16_t hwPressed[1u + HGA_PAGE_KEYS];                 /* what was pressed since the tap */
static bool hwPageHere(void) { const volatile KprBox *B = (const volatile KprBox *)KPR_BOX; return B->page && !B->pageLeft; }
/* It has come. One that this session did not write, the first visit's: is it what its number says? */
static bool hwPageWhole(volatile HsvPresentState *ps)
{
    KprBox *B = (KprBox *)KPR_BOX;
    if (!hwPageHere()) return false;
    if (!B->pageLook) return true;
    uint32_t sum = 0;
    for (uint32_t o = 0; o < HGA_FRAME_BYTES; o += 0x1000u) {
        sum = hgaPageSum((const uint32_t *)(KPR_PAGE_TO + o), 0x400u, sum);
        guardLook();
        if (ps) hwPoll(ps);
    }
    B->pageLook = 0;
    if (hgaPageNumber(sum, B->pageSum) != B->pageSum) B->page = 0;
    return B->page != 0;
}
/* It is in its block, the main engine's tables are aside, that screen is the plain colour. */
HW_ONCE static void hwPageRise(uint16_t plain)
{
    volatile uint16_t *o = (volatile uint16_t *)0x07000000u;
    for (unsigned i = 0; i < 128u; ++i) o[i * 4u] = 0x0200u;
    for (unsigned b = 0; b < 12u; ++b) {
        o[b * 4u + 1u] = (uint16_t)((b & 3u) * 64u | 0xC000u);
        o[b * 4u + 2u] = (uint16_t)((b >> 2) * 256u | (b & 3u) * 8u | 0xF000u);
    }
    HW_PAL_A[0] = plain;
    /* (of the blocks that could be read as sprites here hwScrollBegin has taken all but the photo's: that one is plain, and its exchange is still to come) */
    REG8(0x04000200u + hwBank[1].reg) = 0x82;                  /* sprite memory at 0x06400000, */
    REG32(HW_ENGINE(0)) = 0x00011020u;                         /* and the sprites cut out of rows of 256 dots; no layer */
    hwMotion.plain[0] = true;                                  /* (the colour's own steps leave this engine alone from here on) */
    hwPage.p = 0;
    hwPage.state = PAGE_RISES;
}
static void hwPageStep(void)
{
    if (hwPage.state == PAGE_NONE) return;
    const volatile HomeGuestKeys *k = &((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->keys;
    const uint32_t seq = k->seq, held = k->held;
    if (!(seq & 1u) && k->samples && k->seq == seq) hgaPageKeys(hwPressed, held);
    if (hwPage.state != PAGE_RISES) return;
    hwPage.p = hsvHwShrinkTo(hwPage.p, 4096u);
    if (hwPage.p >= 4096u) {
        REG8(0x04000200u + hwBank[1].reg) = 0x80;
        REG32(HW_ENGINE(0)) = (2u << 16) | (1u << 18);
        hwPage.state = PAGE_STANDS;
        return;
    }
    const uint32_t down = (192u * (4096u - hwPage.p) + 2048u) >> 12;
    volatile uint16_t *o = (volatile uint16_t *)0x07000000u;
    for (unsigned b = 0; b < 12u; ++b) { const uint32_t to = (b >> 2) * 64u + down; o[b * 4u] = (uint16_t)(to < 192u ? to | 0x0C00u : 0x0200u); }
}
#endif
HW_ONCE static void hwTick(volatile HsvPresentState *ps)       /* in a vertical blank */
{
    if (!hwMotion.on) {
        if (hwMotion.step > hwMotion.back) { --hwMotion.step; hwGroundLight(); }
        if (hwMotion.shrink && hwMotion.p) { hwMotion.p = hgaGrow(hwMotion.p); hwShrinkPose(); }
        return;
    }
#ifdef HSV_KEPT
    hwPageStep();
#endif
    if (hwMotion.step && hwMotion.step < HW_GROUND_END) hwGroundStep(ps);
    if (hwMotion.shrink && hwMotion.p != HGA_PHOTO_WAITS) { hwMotion.p = hsvHwShrinkTo(hwMotion.p, HGA_PHOTO_WAITS); hwShrinkPose(); }
    hwScrollStep();
}
static void hwPoll(volatile HsvPresentState *ps)
{
    const bool b = REG16(R_VCOUNT) >= 192u;
    if (b && !hwInBlank) {
        if (hwRearmLive) dmaRearmAll(ps);
        hwTick(ps);
    }
    hwInBlank = b;
}
#if HOME_HOP
/* A SECOND POWER TAP ON THE WAY BACK. Home says that it was left from its first page (HGA_HW_REPORT_HOME) and which tap was the last it has seen. One
 * more, and as long as the game's own main picture is not up nothing of the game has run and all of Home's still lies aside: what has changed places
 * changes back (hwTurnBack), and Home is called where it stood, told so by keys.reserved[0]. hwMotion.home says what the game has again: one bit
 * a block, and these. Later than that the second processor keeps the tap for a new visit (ce7 homeGuestService.c). */
#define HOME_SUB  (1u << 9)                                    /* the second engine's tables and words, and its picture */
#define HOME_MAIN (1u << 10)                                   /* the main engine's tables */
#define HOME_ROWS (1u << 11)                                   /* the photo lies in its block, and the game's own rows of that where the photo was */
#define HOME_UP   (1u << 12)                                   /* and the main engine shows it whole */
static uint32_t hwTaps;                                        /* bit 16: it may turn; below: the last tap Home has seen */
static uint32_t hwTurns, hwTurnP;                              /* 1: hwTurnBack is at work; the photo's block */
static uint32_t hwCaught;
/* f(S, ps); 0 when it has come to its end, 1 when hwThrow was called in it */
__attribute__((naked, noinline)) static uint32_t hwCatch(HsvState *S, volatile HsvPresentState *ps, void (*f)(HsvState *, volatile HsvPresentState *), uint32_t *at)
{
    (void)S; (void)ps; (void)f; (void)at;
    __asm__ volatile ("push {r3-r11, lr}\n\tstr sp, [r3]\n\tblx r2\n\tmov r0, #0\n\tpop {r3-r11, pc}");
}
__attribute__((naked, noinline)) static void hwThrow(uint32_t sp)
{
    (void)sp;
    __asm__ volatile ("mov sp, r0\n\tmov r0, #1\n\tpop {r3-r11, pc}");
}
HW_ONCE static void hwTurnLook(void)
{
    if (hwTaps && (hwTaps ^ ((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->keys.powerTaps) & 0xFFFFu) hwThrow(hwCaught);
}
#endif
static void hwBlank(volatile HsvPresentState *ps)             /* the start of the next vertical blank */
{
    if (hwMotion.on) {                                         /* a tap: no wait is idle, the look at the image goes on in it */
        hwPoll(ps);
        while (REG16(R_VCOUNT) >= 192u) guardLook();
        while (REG16(R_VCOUNT) < 192u) guardLook();
    } else {
        hwNextVblank();
    }
    hwInBlank = true;
    if (hwRearmLive) dmaRearmAll(ps);
    hwTick(ps);
#if HOME_HOP
    hwTurnLook();
#endif
}
static uint32_t hwOutOnly;                                     /* while the photo's block is exchanged: its place aside from here on, HGA_FRAME_BYTES, only goes
                                                                * out: the photo's pieces lie over what a kept guest left there (0: none) */
static void hwMove(volatile HsvPresentState *ps, uint32_t aside, uint32_t live, uint32_t bytes, unsigned how)
{
    for (uint32_t o = 0; o < bytes; o += 0x4000u) {
        const uint32_t n = bytes - o < 0x4000u ? bytes - o : 0x4000u;
        if (how == HW_BACK)     hsvCopyBlocks((volatile void *)(live + o), (const volatile void *)(aside + o), n);
        else if (how == HW_OUT || aside + o - hwOutOnly < HGA_FRAME_BYTES) hsvCopyBlocks((volatile void *)(aside + o), (const volatile void *)(live + o), n);
        else                    hsvSwapBlocks((volatile void *)(aside + o), (volatile void *)(live + o), n);
        if (ps) hwPoll(ps);
    }
}
/* one block; returns the lines it took */
static uint32_t hwBankMove(volatile HsvPresentState *ps, unsigned k, unsigned how)
{
    const uint32_t l0 = REG16(R_VCOUNT);
#if HOME_HOP
    hwTurnLook();
    REG8(0x04000200u + hwBank[k].reg) = 0x80;
    if ((hwMotion.home >> k & 1u) == hwTurns) {
        hwMove(ps, HSV_HW_VIDEO + hwBankAt[k], 0x06800000u + hwBankAt[k], (uint32_t)hwBank[k].kib << 10, how);
        if (how == HW_SWAP_BACK || how == HW_BACK || hwTurns) hwMotion.home ^= 1u << k;      /* (turned round: each once, whoever comes to it first) */
    } else if (!hwTurns) return 0;
#else
    uint32_t at = hwBankAt[k], bytes = (uint32_t)hwBank[k].kib << 10;
    REG8(0x04000200u + hwBank[k].reg) = 0x80;                  /* the block plain, whoever had it */
    if (hwMotion.home >> k & 1u) return 0;
#ifdef HSV_KEPT
    if (k == 1u && hwPage.state == PAGE_COMES && how == HW_OUT) {
        while (((const volatile KprBox *)KPR_BOX)->pageLeft) { guardLook(); if (ps) hwPoll(ps); }     /* (nothing may come in after this) */
        hwPage.state = hwPageWhole(ps) ? PAGE_IN : PAGE_NONE;
        if (hwPage.state == PAGE_IN) {                         /* it waits where the block goes: they change places */
            hwMove(ps, HSV_HW_VIDEO + at, 0x06800000u + at, HGA_FRAME_BYTES, HW_SWAP_IN);
            at += HGA_FRAME_BYTES;
            bytes -= HGA_FRAME_BYTES;
        }
    }
#endif
    hwMove(ps, HSV_HW_VIDEO + at, 0x06800000u + at, bytes, how);
#endif
    if (how == HW_OUT || how == HW_SWAP_IN) REG8(0x04000200u + hwBank[k].reg) = 0;   /* the guest finds nothing mapped */
    return linesSince(l0);
}
static uint32_t hwCopyBanks(volatile HsvPresentState *ps, unsigned how, uint32_t skip)   /* skip: one bit a block (the first look's: block B, which is on the screen) */
{
    uint32_t lines = 0;
    for (unsigned k = 0; k < 9; ++k) if (!(skip & (1u << k))) lines += hwBankMove(ps, k, how);
    return lines;
}

/* ---- the photo (homeGuestAbi.h section 6d) ---------------------------------- */
/* Does block k feed the second engine's picture? (C, D as its layer or sprite memory; H; I) */
static bool hwSubFeeds(unsigned k, uint8_t c)
{
    if (!(c & 0x80u)) return false;
    const uint32_t mst = c & 7u;
    if (k == 2u || k == 3u) return mst == 4u;
    if (k == 7u) return mst == 1u || mst == 2u;
    if (k == 8u) return mst >= 1u && mst <= 3u;
    return false;
}

/* Block C or D where the second engine has it, to be read while that screen still shows it; 0: another block answers there too */
static uint32_t hwSubSees(const HsvHwWords *W, unsigned k)
{
    const uint8_t h = W->vramcnt[7] & 0x87u, i = W->vramcnt[8] & 0x87u;
    if (k == 2u) return h == 0x81u || i == 0x81u ? 0u : 0x06200000u;
    return i == 0x82u ? 0u : 0x06600000u;
}
/* The readable words of both engines, as hwLeave puts them back. */
HW_ONCE static void hwWordsRead(HsvHwWords *W)
{
    W->powcnt1 = REG16(R_POWCNT1);
    W->dispcap = REG32(R_DISPCAPCNT);
    for (unsigned e = 0; e < 2; ++e) {
        const uint32_t b = HW_ENGINE(e);
        W->dispcnt[e] = REG32(b);
        for (unsigned n = 0; n < 4; ++n) W->bgcnt[e][n] = REG16(b + 0x08u + 2u * n);
        W->winin[e] = REG16(b + 0x48u);
        W->winout[e] = REG16(b + 0x4Au);
        W->bldcnt[e] = REG16(b + 0x50u);
        W->bldalpha[e] = REG16(b + 0x52u);
    }
    for (unsigned k = 0; k < 9; ++k) W->vramcnt[k] = REG8(0x04000200u + hwBank[k].reg);
}
HW_ONCE static void hwEngineClear(unsigned e)                 /* layers' control, windows and blend words 0 */
{
    const uint32_t b = HW_ENGINE(e);
    for (unsigned n = 0; n < 4; ++n) REG16(b + 0x08u + 2u * n) = 0;
    REG16(b + 0x48u) = 0;
    REG16(b + 0x4Au) = 0;
    REG16(b + 0x50u) = 0;
    REG16(b + 0x52u) = 0;
}
HW_ONCE static void hwEngineBack(const HsvHwWords *W, unsigned e)
{
    const uint32_t b = HW_ENGINE(e);
    for (unsigned n = 0; n < 4; ++n) REG16(b + 0x08u + 2u * n) = W->bgcnt[e][n];
    REG16(b + 0x48u) = W->winin[e];
    REG16(b + 0x4Au) = W->winout[e];
    REG16(b + 0x50u) = W->bldcnt[e];
    REG16(b + 0x52u) = W->bldalpha[e];
}

/* The guest's image as it was installed (home_guard.h): a game's own write can have hit it while it waited. The
 * game's picture stays up meanwhile, its line effects running. False: it cannot be mended, the guest must not run. */
typedef struct { volatile HsvPresentState *ps; uint32_t last, lines; } GuardPoll;
static __attribute__((noinline, optimize("Os"))) void guardPoll(void *ctx)
{
    GuardPoll *p = (GuardPoll *)ctx;
    const uint32_t v = REG16(R_VCOUNT);
    p->lines += v >= p->last ? v - p->last : v + 263u - p->last;
    p->last = v;
    hwPoll(p->ps);
}
static __attribute__((noinline, optimize("Os") HOP_T)) bool guardMend(HsvState *S, volatile HsvPresentState *ps)
{
    GuardPoll p = { ps, REG16(R_VCOUNT), 0u };
    const bool live = hwRearmLive;
    if (HWW->magic != HW_MAGIC) { hwRearmLive = true; hwInBlank = p.last >= 192u; }   /* nothing is put aside yet: the game's picture is live */
    S->guard = hsgMend((const volatile HsvGuard *)HSG_ADDRESS, (volatile uint32_t *)HGA_GUEST_BASE, hsvInstall()->guestBytes,
                       S->guardWord, &S->guardWords, guardPoll, &p);
    hwRearmLive = live;
    S->guardLines = p.lines;
    if (S->guard == HSG_MENDED) { hsvDcFlushAll(); hsvIcInvalidateAll(); }
    if (S->guard >= HSG_MENDED) S->guardVisits++;
    return S->guard != HSG_DAMAGED;
}
/* Before a visit: the blocks with what this program itself goes by (the header, the plans) at once, the rest in the
 * waits of the tap. False: not even those can be mended, nothing begins. */
HW_ONCE static bool guardBegin(HsvState *S, volatile HsvPresentState *ps, const HomeGuestHeader *g)
{
    S->guard = HSG_WHOLE;
    S->guardWords = S->guardLines = 0;
    hwLook.bad = false;
    hwLook.next = 1u;
    hwLook.blocks = S->stands ? 0u : hsgBlocks(hsvInstall()->guestBytes);   /* (0: the loader has just put it there, and no game ran since) */
#ifdef HSV_KEPT
    (void)ps; (void)g;
    hwLook.blocks = 0u;                      /* it came from the card a moment ago */
    return true;
#endif
    if (guardWhole(0u) && (!g->keep || (guardWhole(g->keep / (HSG_BLOCK_WORDS * 4u)) &&
                                        guardWhole((g->keep + sizeof(HomeGuestKeep) - 1u) / (HSG_BLOCK_WORDS * 4u))))) {
        const uint32_t whole = hsvInstall()->guestBytes / (HSG_BLOCK_WORDS * 4u);     /* the ARM7 does whole blocks only */
        if (!hwLook.blocks) return true;
        if (whole == hwLook.blocks || guardWhole(whole)) {
            hsvDcFlushAll();                                   /* first: what the game wrote is in the memory before the ARM7 reads it */
            LOOK7->at = 1u;
            LOOK7->from = whole;
            LOOK7->bad = LOOK7->hold = 0;
            LOOK7->image = HGA_GUEST_BASE;
            LOOK7->sums = HSG_ADDRESS + (uint32_t)offsetof(HsvGuard, sum);
            look7Lend(true);
            return true;
        }
    }
    hwLook.next = hwLook.blocks;
    return guardMend(S, ps);
}
/* ... and what is left of it, before the guest is called. S->guard: HSG_DAMAGED, it must not run. */
HW_SMALL static void guardEnd(HsvState *S, volatile HsvPresentState *ps)
{
    while (hwLook.next < hwLook.blocks) { guardLook(); hwPoll(ps); }
    if (!S->stands) look7Lend(false);        /* (before the game it is not lent: the word is the loader's, homeGuestEarly.c) */
    if (hwLook.bad) { hwLook.bad = false; guardMend(S, ps); }
}
/* the game's own words back, after the last use of the image */
static __attribute__((noinline, optimize("Os"))) void guardGame(HsvState *S)
{
    volatile uint32_t *image = (volatile uint32_t *)HGA_GUEST_BASE;
    for (uint32_t i = 0; i < S->guardWords; ++i) {
        image[S->guardWord[i].index] = S->guardWord[i].game;
        hsvDcCleanLine(&image[S->guardWord[i].index]);
    }
    S->guardWords = 0;
}

/* The game's repeating transfers: W->rearm keeps the whole list for the return; ps->rearm is what is started
 * again at each blank. which: 0 none run on (all stopped), 1 only those that feed the second engine, 2 all, 3 all but those. */
HW_ONCE static void hwRearmSet(volatile HsvPresentState *ps, HsvHwWords *W, unsigned which, bool stop)
{
    unsigned n = 0;
    for (unsigned k = 0; k <= HSV_REARM_MAX; ++k) { ps->rearm[k].cntHigh = 0; ps->rearm[k].value = 0; ps->rearm[k].engineB = 0; }
    for (unsigned k = 0; k <= HSV_REARM_MAX && W->rearm[k].cntHigh; ++k) {
        if (which == 2u || (which == 1u && W->rearm[k].engineB) || (which == 3u && !W->rearm[k].engineB)) {
            ps->rearm[n].cntHigh = W->rearm[k].cntHigh;
            ps->rearm[n].value = W->rearm[k].value;
            ps->rearm[n].engineB = W->rearm[k].engineB;
            n++;
        } else if (stop) {
            *(volatile uint16_t *)W->rearm[k].cntHigh = (uint16_t)(W->rearm[k].value & 0x7FFFu);
        }
    }
    hsvLinesArm((HsvRearm *)ps->rearm);
    hwRearmLive = ps->rearm[0].cntHigh != 0;
}

/* The block the photo is taken into: one the game's MAIN picture does not depend on in the frame it is taken
 * (captureBankChoose's rule); late in the row one that feeds the second engine, whose screen then goes to the
 * plain colour a frame early; last of all q, the block the guest's pieces go to (hwPhotoMove). -1: none (*why). */
/* the game has asked for a capture of the frame that begins now, into this block. A visit takes that request back and the way back asks
 * for it again, with the game's own picture: it is made once, in the first frame the game's picture is there again */
static bool hwCatches(const HsvHwWords *W, unsigned p) { return (W->dispcap & 0x80000000u) && ((W->dispcap >> 16) & 3u) == p; }
/* the main engine shows a whole block as it stands (display mode 2), and which: that block is its picture already */
static bool hwShowsBlock(const HsvHwWords *W, unsigned *z)
{
    *z = (W->dispcnt[0] >> 18) & 3u;
    return (W->dispcnt[0] & 0x00030080u) == 0x00020000u && (W->vramcnt[*z] & 0x87u) == 0x80u;
}
HW_ONCE static int hwPhotoBank(const HsvHwWords *W, unsigned q, uint32_t *why, bool all)
{
    const uint32_t dispcnt = W->dispcnt[0];
    if (hsvState.turnA) {                                      /* the picture is in a block of the game's already (turnMoment) */
        *why = HGA_GF_OK;
        return (int)((W->dispcap >> 16) & 3u);
    }
    *why = HGA_GF_DISPLAY_MODE;
    unsigned shown;
    if ((W->powcnt1 & 1u) && !all && hwShowsBlock(W, &shown)) {        /* (also one the game's capture is about to fill anew: that is off for the visit, and asked for again when the block is shown again) */
        *why = HGA_GF_OK;
        return (int)shown;
    }
    if ((W->powcnt1 & 0x0203u) != 0x0203u || (!all && (((dispcnt >> 16) & 3u) != 1u || (dispcnt & 0x80u)))) return -1;
    int best = -1;
    uint32_t bestRank = 99;
    for (int b = 0; b < 4; ++b) {
        if ((hwCatches(W, (unsigned)b) && (W->dispcap & 0x003C0000u) != 0x00300000u)) continue;   /* (a whole one there: hwLeavePhoto) */
        const uint8_t c = W->vramcnt[b];
        uint32_t rank;
        if (!(c & 0x80)) {
            rank = 0;
        } else {
            const uint32_t mst = (b < 2) ? (c & 3u) : (c & 7u);
            if (mst == 0) {
                rank = 1;
            } else if (mst == 1) {
                const uint32_t lo = ((c >> 3) & 3u) * 0x20000u, hi = lo + 0x20000u;
                bool reads = false;
                for (uint32_t n = 0; n < 4 && !reads; ++n)
                    if (dispcnt & (0x100u << n)) reads = bgReads(dispcnt, n, lo, hi);
                if (reads) continue;
                rank = 3;
            } else if (mst == 2 && b < 2) {
                if (dispcnt & 0x1000u) continue;
                rank = 4;
            } else if (mst == 2) {
                rank = 2;                                      /* the second processor's (it is paused) */
            } else if (mst == 3) {
                if ((dispcnt & 8u) && (dispcnt & 0x100u)) continue;
                rank = 5;
            } else if (mst == 4) {
                rank = 6;                                      /* the second screen's */
            } else {
                continue;
            }
        }
        if ((unsigned)b == q) rank += 32u;                     /* the last choice: the photo has to leave it again (hwPhotoMove) */
        if (rank < bestRank) { best = b; bestRank = rank; }
    }
    *why = best < 0 ? HGA_GF_NO_BANK : HGA_GF_OK;
    return best;
}

/* The photo's rows cut into the guest's twelve 64x64 pieces (piece b: column b & 3, row b >> 2). */
static void hwPhotoPieces(volatile HsvPresentState *ps, uint32_t dst, uint32_t rows)
{
    for (uint32_t b = 0; b < 12u; ++b) {
        for (uint32_t y = 0; y < 64u; ++y)
            hsvCopyBlocks((volatile void *)(dst + b * 0x2000u + y * 128u),
                          (const volatile void *)(rows + ((b >> 2) * 64u + y) * 512u + (b & 3u) * 128u), 128u);
        hwPoll(ps);
    }
}
/* the plain colour: the kept guest's own, or for a new start the theme's as the menu told the loader, or the image's, which knows no theme (hwKeptSum can still change which) */
static uint16_t hwPlain(const HsvState *S)
{
#ifdef HSV_KEPT
    const uint16_t own = ((const KprBox *)KPR_BOX)->plain;     /* its image comes from the card at every visit: what it said there */
    if (own) return own & 0x7FFFu;
#endif
    const HomeGuestHeader *g = (const HomeGuestHeader *)HGA_GUEST_BASE;
    const uint16_t said = hsvInstall()->plain;
    return S->keptGo ? (uint16_t)((const HomeGuestAside *)S->asideCopy)->plain : said ? said & 0x7FFFu : (uint16_t)((const HomeGuestKeep *)(HGA_GUEST_BASE + g->keep))->plain;
}
/* Engine e shows the colour alone (or nothing of its tables): sprite table and palettes change places with what is aside. The colour, entry 0, is on
 * the screen while they do: it comes in as itself, and the game's own backdrop goes into what is aside. */
HW_ONCE static void hwTablesOut(unsigned e, unsigned how, uint16_t backdrop)
{
    volatile uint16_t *const mine = (volatile uint16_t *)(HSV_HW_PALETTE + 0x400u * e);
    hwMove(NULL, HSV_HW_OAM + 0x400u * e, 0x07000000u + 0x400u * e, 0x400u, how);
    mine[0] = hwMotion.ground;
    hwMove(NULL, (uint32_t)mine, 0x05000000u + 0x400u * e, 0x400u, how);
    mine[0] = backdrop;
}
HW_ONCE static void hwSubTables(HsvHwWords *W, unsigned how, uint16_t plain)
{
    hwTablesOut(1, how, W->subBackdrop);
    HW_PAL_B[0] = plain;
    hwEngineClear(1);
}
/* ... both, with its blocks but `skip`; a screen still on its way to the colour gets there first */
HW_ONCE static uint32_t hwSubOut(volatile HsvPresentState *ps, HsvHwWords *W, unsigned how, uint16_t plain, unsigned skip)
{
    uint32_t lines = 0;
    do hwBlank(ps); while (hwGroundWaits());
    hwPlainNow(ps, W, 1);
    hwSubTables(W, how, plain);
    for (unsigned k = 0; k < 9; ++k)
        if (k != skip && hwSubFeeds(k, W->vramcnt[k])) lines += hwBankMove(ps, k, how);
    return lines;
}
/* the painter's side (hwPaintTap): what the game has where it runs (HsvTop.begin) */
static const HsvTop *hsvTopTable(void) { return (const HsvTop *)((const volatile HsvImageHeader *)HSV_BASE)->top; }
static uint32_t hwPaintKeep[HSV_PAINT_KEEP / 4u] __attribute__((section(".keep"), aligned(32)));
/* The way back for the second screen: its blocks (but `skip`), then in one vertical blank its sprite table,
 * palettes, mapping and words: it shows the game's picture from the frame that follows. */
HW_ONCE static uint32_t hwSubBack(HsvState *S, volatile HsvPresentState *ps, HsvHwWords *W, unsigned how, unsigned skip, bool mainLive)
{
    uint32_t lines = 0;
    for (unsigned k = 0; k < 9 && !mainLive; ++k)              /* (mainLive: they are back already) */
        if (k != skip && hwSubFeeds(k, W->vramcnt[k])) lines += hwBankMove(ps, k, how);
    if (S->topWay == TOP_PAINTED && S->topAll < 0 && hsvTopTable()->state->hot)   /* its line effects go on, until the game does (hwRearmSet) */
        hsvLinesHold(NULL, NULL, NULL, (uint8_t *)(void *)hwPaintKeep, sizeof hwPaintKeep, S->dmaFree);
    hwBlank(ps);
#if HOME_HOP
    hwMotion.home |= HOME_SUB;
#endif
    hwMove(NULL, HSV_HW_OAM + 0x400u, 0x07000400u, 0x400u, how);
    hwMove(NULL, HSV_HW_PALETTE + 0x400u, 0x05000400u, 0x400u, how);
    for (unsigned k = 0; k < 9; ++k)
        if (hwSubFeeds(k, W->vramcnt[k])) REG8(0x04000200u + hwBank[k].reg) = W->vramcnt[k];
    hwEngineBack(W, 1);
    REG32(HW_ENGINE(1)) = W->dispcnt[1];
    if (S->topWay == TOP_PAINTED) REG16(R_MBRIGHT_B) = (uint16_t)S->mbB;
    else hwGroundPicture(mainLive);
    hwRearmSet(ps, W, mainLive ? 2u : 1u, false);
    dmaRearmAll(ps);
    return lines;
}

/* THE TAP WITH A PHOTO. True: the game's main picture stands on its screen as the guest's twelve sprites, the
 * other screen shows the plain colour, all video memory is aside (or exchanged with a kept guest's), and the
 * words are the guest's entry state. False: nothing was changed (S->photoWhy), the plain fade follows. */
/* ---- the game's four scroll words, read behind the photo --------------------
 * The words are write-only and the game changes them between visits, so they are
 * read at every tap; with the photo standing nothing is black, so the guest cannot
 * do it where it is not seen. Here it is not seen: the main engine's screen shows
 * the photo whole from its block (display mode 2), and the capture takes what the
 * engine's layers make all the same. The pattern of hwstandin_measure.h on layer 1,
 * then on layer 2, each captured once (128 x 128 dots) and read.
 * Borrowed and put back as they were: block E's first 8,256 bytes and its bytes
 * 0x4000-0x5FFF (the pattern's tiles and map: E is the main engine's or the 3D
 * unit's in every mapping), 32 KiB of block A or B (the capture; never the second
 * screen's, never the second processor's), 129 palette entries, layer words 1 and
 * 2, the blend word. Blocks the second screen or the second processor use are not
 * touched: that screen is live. Returns 0, or why not (M_*, layer 2's << 4).
 * [emulator only so far: that the capture takes the layers while the screen shows
 * a block is not yet seen on a console; if it does not, this fails and the visit
 * has no photo.] */
#include "../../homeguest/hwstandin/source/hwstandin_measure.h"
static uint8_t hwScratch[0x2040u + 0x2000u + 0x8000u + 0x400u /* the painter's sprite table */] __attribute__((aligned(32)));
static uint16_t hwScratchPal[129];
static bool hwOthers(unsigned k, uint8_t c)                    /* the second screen's or the second processor's */
{
    return hwSubFeeds(k, c) || ((k == 2u || k == 3u) && (c & 0x87u) == 0x82u);
}
/* In three parts, so that nothing waits for the two frames it takes: hwScrollBegin lays the pattern and asks for the
 * first capture, hwScrollStep (at each vertical blank) reads one and asks for the next, hwScrollEnd puts what was
 * borrowed back. show: the main engine's display word meanwhile, no layer in it. In between only block E, block y,
 * the main engine's palette and its words are taken; every other block of the game's can be moved. */
static struct { uint32_t layer, frames, why, y, show; uint16_t bg1, bg2, bld; } hwScroll = { .layer = 0 };   /* layer: 1, 2 = its capture is asked for; 0 none */
static void hwScrollAsk(void)
{
    REG32(HW_ENGINE(0)) = hwScroll.show | (0x100u << hwScroll.layer);
    REG32(R_DISPCAPCNT) = 0x80000000u | (hwScroll.y << 16);    /* the frame that begins next, into Y */
    hwScroll.frames = 0;
}
static void hwScrollStep(void)
{
    if (!hwScroll.layer) return;
    while (REG16(R_VCOUNT) == 192u) {}
    uint32_t detail = 0, w;
    if (!(REG32(R_DISPCAPCNT) & 0x80000000u))
        w = hwMeasureRead((const volatile uint16_t *)(0x06800000u + hwBankAt[hwScroll.y]), &HWW->scroll[2u * hwScroll.layer - 2u],
                          &HWW->scroll[2u * hwScroll.layer - 1u], &detail);
    else if (++hwScroll.frames < 3u) return;
    else w = M_NO_CAPTURE;
    hwScroll.why |= w << (4u * (hwScroll.layer - 1u));
    if (w || hwScroll.layer == 2u) { hwScroll.layer = 0; REG32(R_DISPCAPCNT) = 0; REG32(HW_ENGINE(0)) = hwScroll.show; }
    else { hwScroll.layer = 2u; hwScrollAsk(); }
}
HW_ONCE static void hwScrollBegin(volatile HsvPresentState *ps, const HsvHwWords *W, unsigned p, uint32_t show)
{
    const unsigned y = p == 0u ? 1u : 0u;
    const uint32_t lcdcE = 0x06800000u + hwBankAt[4], lcdcY = 0x06800000u + hwBankAt[y];
    const uint16_t layerWord = (3u << 14) | (8u << 8) | (1u << 7);   /* 512 x 512, map at 0x4000, tiles at 0, 256 colours */
    for (unsigned k = 0; k < 7; ++k)
        if (k != p && !hwOthers(k, W->vramcnt[k])) REG8(0x04000200u + hwBank[k].reg) = 0;
    REG8(0x04000200u + hwBank[4].reg) = 0x80;
    REG8(0x04000200u + hwBank[y].reg) = 0x80;
    hsvCopyBlocks((volatile void *)hwScratch, (const volatile void *)lcdcE, 0x2040u);
    hsvCopyBlocks((volatile void *)(hwScratch + 0x2040u), (const volatile void *)(lcdcE + 0x4000u), 0x2000u);
    volatile uint32_t *tiles = (volatile uint32_t *)lcdcE;
    for (uint32_t t = 0; t <= 128u; ++t)
        for (uint32_t i = 0; i < 16u; ++i) tiles[t * 16u + i] = t * 0x01010101u;
    volatile uint16_t *map = (volatile uint16_t *)(lcdcE + 0x4000u);
    for (uint32_t cy = 0; cy < 64u; ++cy)
        for (uint32_t cx = 0; cx < 64u; ++cx)
            map[((cy >> 5) * 2u + (cx >> 5)) * 1024u + (cy & 31u) * 32u + (cx & 31u)] = (uint16_t)hwMeasureCell(cx, cy);
    for (uint32_t n = 0; n <= 128u; ++n) { hwScratchPal[n] = HW_PAL_A[n]; HW_PAL_A[n] = (uint16_t)n; }
    hwScroll.bg1 = REG16(0x0400000Au);
    hwScroll.bg2 = REG16(0x0400000Cu);
    hwScroll.bld = REG16(0x04000050u);
    REG16(0x0400000Au) = layerWord;
    REG16(0x0400000Cu) = layerWord;
    REG16(0x04000050u) = 0;
    REG8(0x04000200u + hwBank[4].reg) = 0x81;                  /* E: the main engine's layer memory at 0x06000000 */
    hwScroll.y = y;
    hwScroll.show = show;
    hwScroll.why = 0;
    hwScroll.layer = 1u;
    while (REG16(R_VCOUNT) >= 261u) {}                         /* (never so near the first line that the beam could be there first) */
    hwScrollAsk();                                             /* asked first (in the blank: the frame that begins now): its block's 128 rows go aside ahead of the beam, more than one a line */
    hsvCopyBlocks((volatile void *)(hwScratch + 0x4040u), (const volatile void *)lcdcY, 0x8000u);
    hwPoll(ps);
}
HW_ONCE static uint32_t hwScrollEnd(volatile HsvPresentState *ps)
{
    const uint32_t lcdcE = 0x06800000u + hwBankAt[4], lcdcY = 0x06800000u + hwBankAt[hwScroll.y];
    while (hwScroll.layer) hwBlank(ps);
    REG16(0x0400000Au) = hwScroll.bg1;
    REG16(0x0400000Cu) = hwScroll.bg2;
    REG16(0x04000050u) = hwScroll.bld;
    for (uint32_t n = 1; n <= 128u; ++n) HW_PAL_A[n] = hwScratchPal[n];   /* (0, the backdrop, may be on the screen as the plain colour: hwMainOut has it) */
    REG8(0x04000200u + hwBank[4].reg) = 0x80;
    hsvCopyBlocks((volatile void *)lcdcE, (const volatile void *)hwScratch, 0x2040u);
    hsvCopyBlocks((volatile void *)(lcdcE + 0x4000u), (const volatile void *)(hwScratch + 0x2040u), 0x2000u);
    hsvCopyBlocks((volatile void *)lcdcY, (const volatile void *)(hwScratch + 0x4040u), 0x8000u);
    REG8(0x04000200u + hwBank[4].reg) = 0;
    REG8(0x04000200u + hwBank[hwScroll.y].reg) = 0;
    hwPoll(ps);
    return hwScroll.why;
}

/* no photo after all: the game's picture and the photo's block as they were */
HW_ONCE static void hwPhotoUndo(HsvState *S, volatile HsvPresentState *ps, HsvHwWords *W, unsigned p, uint32_t rb)
{
    REG32(HW_ENGINE(0)) = W->dispcnt[0];
    REG16(R_MBRIGHT_A) = (uint16_t)S->mbA;
    REG32(R_DISPCAPCNT) = W->dispcap;
    if (rb) hsvCopyBlocks((volatile void *)(0x06800000u + hwBankAt[p]), (const volatile void *)rb, HGA_FRAME_BYTES);   /* (0: they are back already) */
    REG8(0x04000200u + hwBank[p].reg) = W->vramcnt[p];
    if (hwMotion.plain[1]) { HW_PAL_B[0] = W->subBackdrop; REG16(HW_ENGINE(1) + 0x50u) = W->bldcnt[1]; REG32(HW_ENGINE(1)) = W->dispcnt[1]; }
    REG16(R_MBRIGHT_B) = (uint16_t)S->mbB;
    hwMotion.step = 0;
    hwMotion.plain[1] = false;
    hwRearmSet(ps, W, 2u, false);
    hwRearmLive = false;
    W->dmaStopped = W->dmaOther = 0;
}

/* the reading's end: the values, or (never seen on a console) none, and the visit says so */
HW_SMALL static void hwScrollTake(HsvState *S, volatile HsvPresentState *ps, HsvHwWords *W)
{
    S->scrollWhy = hwScrollEnd(ps);
    W->flags |= HW_F_SV_SCROLL;
    if (!S->scrollWhy) { W->flags |= HW_F_MEASURED; return; }
    for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) W->scroll[i] = 0;
    W->flags |= HW_F_UNKNOWN;
    W->notExact++;
}
/* the main engine's memory: its tables, its blocks but those in `skip` (one bit a block, and one for the tables) */
#define HW_TABLES (1u << 9)
HW_ONCE static uint32_t hwMainOut(volatile HsvPresentState *ps, const HsvHwWords *W, unsigned how, uint32_t skip)
{
    uint32_t lines = 0;
    if (!(skip & HW_TABLES)) {
        hwEngineClear(0);
        hwTablesOut(0, how, hwScratchPal[0]);
    }
    for (unsigned k = 0; k < 9; ++k)
        if (!(skip & (1u << k)) && !hwSubFeeds(k, W->vramcnt[k])) lines += hwBankMove(ps, k, how);
    return lines;
}
/* the guest's twelve entries for the photo, every other sprite of that table hidden */
HW_SMALL static void hwPhotoSprites(const HomeGuestPhotoCase *plan)
{
    volatile uint16_t *oam = (volatile uint16_t *)(0x07000000u + 0x400u * plan->engine);
    for (unsigned i = 0; i < 128u; ++i) oam[i * 4u] = 0x0200u;
    for (unsigned i = 0; i < 12u; ++i) {
        volatile uint16_t *o = oam + (plan->oamFirst + i) * 4u;
        o[1] = plan->oam[i][1];
        o[2] = plan->oam[i][2];
        o[0] = plan->oam[i][0];
    }
}

/* a request answered before this line of its vertical blank is photographed in the very frame that follows */
#define HW_ARM_LINE 256u
/* Only q was free: the photo stands in it, whole on the main engine's screen, and has to go to a block of that engine's, which nothing
 * shows any more. That block's first 96 KiB change places with q's own in the guest's rows; then the two blocks' rows change places,
 * each when the beam is past it, and the frame after that shows the other block. Returns it; q is as the game had it. */
static int hwPhotoOther(const HsvHwWords *W, unsigned q)
{
    for (unsigned b = 0; b < 4u; ++b) {
        const uint8_t c = W->vramcnt[b];
        if (b != q && !hwSubFeeds(b, c) && !(b >= 2u && (c & 0x87u) == 0x82u)) return (int)b;
    }
    return -1;
}
/* 192 rows of a block the main engine's screen shows change places with others, each when the beam is past it; ends in the blank after that frame */
HW_SMALL static void hwPhotoBehind(volatile HsvPresentState *ps, uint32_t shown, uint32_t other)
{
    hwBlank(ps);
    while (REG16(R_VCOUNT) >= 192u) {}                         /* the frame that shows them once more */
    for (uint32_t y = 0; y < 192u; y += 8u) {                  /* (small steps: textures are whole again before the 3D unit begins, HW_3D_LINE) */
        while (REG16(R_VCOUNT) < y + 8u) hwPoll(ps);
        hsvSwapBlocks((volatile void *)(other + y * 512u), (volatile void *)(shown + y * 512u), 0x1000u);
    }
    if (REG16(R_VCOUNT) < 192u) hwBlank(ps); else hwPoll(ps);
}
/* the photo from the block that shows it into another, whose rows take its place; from the next frame on that one shows it */
HW_ONCE static void hwPhotoRows(volatile HsvPresentState *ps, unsigned from, unsigned to)
{
    REG8(0x04000200u + hwBank[to].reg) = 0x80;
    hwPhotoBehind(ps, 0x06800000u + hwBankAt[from], 0x06800000u + hwBankAt[to]);
    REG32(HW_ENGINE(0)) = (2u << 16) | ((uint32_t)to << 18);
}
HW_ONCE static unsigned hwPhotoMove(volatile HsvPresentState *ps, const HsvHwWords *W, unsigned q, uint32_t rb)
{
    const unsigned r = (unsigned)hwPhotoOther(W, q);
    REG8(0x04000200u + hwBank[r].reg) = 0x80;
    hwMove(ps, rb, 0x06800000u + hwBankAt[r], HGA_FRAME_BYTES, HW_SWAP_IN);
    hwPhotoRows(ps, q, r);
    REG8(0x04000200u + hwBank[q].reg) = W->vramcnt[q];
    return r;
}
#include "sv_photo3d.h"
#include "sv_photoobj.h"
#include "sv_photoband.h"
/* One colour from edge to edge whatever lies in the game's memory: the screen is switched off (white), held blank (white, its brightness worked
 * in), shows a block that is not there to be shown (black, its brightness worked in), or its brightness is all the way up or down. That is what the game shows, and so it is
 * the held picture too, without a look at anything of the game's. Returns the colour; -1: the picture has to be made. */
static int32_t hwAllOne(const HsvHwWords *W, unsigned e, uint32_t bright)
{
    const uint32_t d = W->dispcnt[e], mode = (d >> 16) & (e ? 1u : 3u), up = (bright >> 14) == 1u, f = (bright & 31u) < 16u ? bright & 31u : 16u;
    if (!mode) return 0x7FFF;
    if (hwDims(bright) && f == 16u) return up ? 0x7FFF : 0;
    if (mode == 2u && (W->vramcnt[(d >> 18) & 3u] & 0x87u) != 0x80u) return up ? (int32_t)((((63u * f) >> 4) >> 1) * 0x421u) : 0;
    if (mode != 1u || !(d & 0x80u)) return -1;
    return up || !hwDims(bright) ? 0x7FFF : (int32_t)(((63u - ((63u * f + 15u) >> 4)) >> 1) * 0x421u);
}
static void hwAllFill(uint32_t rows, uint32_t colour)
{
    volatile uint32_t *w = (volatile uint32_t *)rows;
    for (uint32_t i = 0; i < HGA_FRAME_BYTES / 4u; ++i) w[i] = colour * 0x10001u | 0x80008000u;
}
/* The main engine on the top screen: its picture of the frame that begins now, captured. Returns the block it stands
 * in, whole on that engine's screen; -1: none, the game's pictures are as they were. */
HW_ONCE static int hwPhotoShoot(HsvState *S, volatile HsvPresentState *ps, HsvHwWords *W, unsigned q, uint32_t rb)
{
    uint32_t why;
    const bool all = S->topAll >= 0;
    int bank = hwPhotoBank(W, q, &why, all);
    unsigned x = 4;                                            /* below 4: only textures everywhere, and it is taken without this block as well (sv_photo3d.h) */
    unsigned obj = 0;                                          /* OBJ_*: all four are needed, and there is a way all the same (sv_photoobj.h, sv_photoband.h, hwTexLook) */
    uint8_t full[4];
    if (all) {                                                 /* nothing of the game's is seen: any block will do. Its rows are back in it before the game's words are, whatever those show or capture (photoNeeds) */
        if (bank < 0 && why == HGA_GF_NO_BANK && (bank = hwPhotoOther(W, q)) >= 0) why = HGA_GF_OK;
        obj = OBJ_EMPTY;
    } else if (bank < 0 && why == HGA_GF_NO_BANK && S->motion) {
        if ((bank = hwRoomPick(W)) >= 0) obj = OBJ_ROOM;
        else if ((bank = hwTexLook(ps, W, q, full)) >= 0) obj = OBJ_EMPTY;
        else if (hwVoteVain && (bank = hwBandPick(W, q, full)) >= 0) obj = OBJ_BANDS;
        else if ((bank = hwVotePick(W, q, &x, full)) >= 0) {}
        else if ((bank = hwBandPick(W, q, full)) >= 0) obj = OBJ_BANDS;
        else if ((bank = hwPairPick(W, q, &x)) >= 0) obj = OBJ_PAIR;
        S->topDetail = obj == OBJ_BANDS ? OBJ_BANDS | (uint32_t)bank << 8 | hwBandRows() << 16 : obj ? obj | (uint32_t)hwObj.kinds << 8 | (uint32_t)hwObj.n << 16 : bank < 0 ? 0x80u | hwObj.why : 4u | (uint32_t)bank << 8 | x << 10 | (uint32_t)full[x] << 16 | (uint32_t)full[bank] << 24;
    }
    S->photoWhy = why;
    if (bank < 0) { hwRearmLive = false; return -1; }
    if ((unsigned)bank == q && (!S->motion || hwPhotoOther(W, q) < 0)) { S->photoWhy = HGA_GF_NO_BANK; hwRearmLive = false; return -1; }
    unsigned p = (unsigned)bank;
    uint32_t lcdcP = 0x06800000u + hwBankAt[p];
    hwRearmLive = true;
    hwInBlank = true;
    bool solid = true, aside = false;
    hwMotion.from = S->mbB;
    if (!hwSubFeeds(p, W->vramcnt[p]) && (!hwSubFeeds(q, W->vramcnt[q]) || hwSubSees(W, q))) hwMotion.at = HW_GROUND_LONG;
    if (S->motion) hwGroundStep(ps);                           /* from the first frame after the press */
    if (hwSubFeeds(p, W->vramcnt[p])) {                        /* the other screen's picture is made of this block: it is gone as soon as that is taken */
        if (S->motion && hwSubSees(W, p)) {                    /* one frame more of it, its second step; the block's own rows go aside meanwhile, from where that engine has them (alone: two blocks at one place read as a mixture) */
            hwGroundStep(ps);
            hsvCopyBlocks((volatile void *)rb, (const volatile void *)(p == 2u ? 0x06200000u : 0x06600000u), HGA_FRAME_BYTES);
            hwKeptSum(S);
            aside = true;
            hwBlank(ps);
        }
        hwPlainNow(ps, W, 1);
    }
    if (obj == OBJ_ROOM) hwRoomIn(ps, W);
    if (obj == OBJ_PAIR) REG32(HW_ENGINE(0)) = W->dispcnt[0] & ~0x1000u;   /* the first picture is the one without the sprites */
    if (x < 4u) hwVoteFirst(ps, W, q, x);
    if (all) {                                                 /* nothing to take: P's own rows aside, the colour into it */
        if (((W->dispcnt[0] >> 16) & 3u) == 2u && S->topAll != 0x7FFF) REG16(R_MBRIGHT_A) = HGA_HW_BRIGHT_BLACK;   /* the block it shows may be P, and from here on P is there to be shown */
        REG8(0x04000200u + hwBank[p].reg) = 0x80;
        REG32(R_DISPCAPCNT) = W->dispcap & 0x7FFFFFFFu;
        if (!aside) { hsvCopyBlocks((volatile void *)rb, (const volatile void *)lcdcP, HGA_FRAME_BYTES); hwKeptSum(S); }
        hwAllFill(lcdcP, (uint32_t)S->topAll);
        if (!aside || REG16(R_VCOUNT) < 192u || REG16(R_VCOUNT) > 255u) hwBlank(ps);
        REG16(R_MBRIGHT_A) = 0;
        goto up;
    }
    /* the photo: the main engine's picture of the frame that begins now, into P; P's own first 96 KiB go to
     * the guest's rows ahead of the capture's beam */
shoot:;
    uint32_t no = obj == OBJ_BANDS ? hwBandsTake(ps, W, p, hwVoteKeep(q), rb) : 0u;
    if (!no) REG8(0x04000200u + hwBank[p].reg) = 0x80;
    unsigned shown;
    const bool own = S->turnA || hwShowsBlock(W, &shown);      /* that block is on the screen itself */
    const bool dim = hwDims(S->mbA) && !no, behind = x < 4u || dim || (aside && !no && obj != OBJ_BANDS);   /* (aside: this picture has nothing else to do, and the next blank is free for the reading) */
    if (obj != OBJ_BANDS) REG32(R_DISPCAPCNT) = own ? W->dispcap & 0x7FFFFFFFu : 0x80300010u | ((uint32_t)p << 16);
    if (obj == OBJ_PAIR) hwPairSecond(W, p, hwVoteKeep(q), rb);
    else if (obj == OBJ_BANDS) hwKeptSum(S);
    else if (!aside) {
        hsvCopyBlocks((volatile void *)rb, (const volatile void *)lcdcP, HGA_FRAME_BYTES);
        hwKeptSum(S);
    }
    bool same = !no;
    /* (behind the beam: the game's brightness on that screen worked in, every dot solid. A block has five bits a colour, the 3D unit six) */
    if (behind) same = hwPhotoDots(ps, lcdcP, x < 4u ? hwVoteKeep(q) : 0u, rb, obj == OBJ_PAIR ? OBJ_NONE : 0u, S->mbA, !own && (W->dispcnt[0] & 8u) ? 1u : 0u);
    else if (obj != OBJ_BANDS) hwBlank(ps);                    /* V1: taken */
    for (uint32_t n = 0; (REG32(R_DISPCAPCNT) & 0x80000000u) && n < 100000u; ++n) {}
    const bool never = (REG32(R_DISPCAPCNT) & 0x80000000u) != 0;
    if (obj == OBJ_PAIR) hwKeptSum(S);
    if (!same && !obj && !never) {                             /* the picture needs one of the two blocks, which are whole again: in bands */
        REG8(0x04000200u + hwBank[p].reg) = W->vramcnt[p];
        const uint32_t v = REG16(R_VCOUNT);
        if (v < 192u || v > HW_3D_LINE) hwBlank(ps);
        x = 4u;
        hwVoteVain = true;
        if ((bank = hwBandPick(W, q, full)) >= 0) {
            obj = OBJ_BANDS;
            p = (unsigned)bank;
            lcdcP = 0x06800000u + hwBankAt[p];
            S->topDetail = OBJ_BANDS | p << 8 | hwBandRows() << 16 | 1u << 24;
            goto shoot;
        }
        rb = 0;                                                /* (its rows are back) */
        aside = false;
    }
    if (never || !same) {                                      /* it never finished, or it is not whole: everything back, no photo */
        if (obj == OBJ_ROOM || obj == OBJ_PAIR) hwObjBack(W);
        const bool back = obj == OBJ_PAIR || (obj == OBJ_BANDS && !no);
        if (back && dim) REG16(R_MBRIGHT_A) = 0;               /* (the brightness is in the dots by now) */
        if (back) hwPhotoBehind(ps, lcdcP, rb);                /* (its own rows first: the screen shows the block until then) */
        if (no) S->topDetail = 0x80u | OBJ_BANDS | no << 8 | (uint32_t)p << 16;
        hwPhotoUndo(S, ps, W, p, back || no ? 0u : rb);
        S->photoWhy = never ? HGA_GF_INCOMPLETE : HGA_GF_NO_BANK;
        return -1;
    }
    if (dim) REG16(R_MBRIGHT_A) = 0;
    solid = behind;
up:                                                            /* the photo whole on the main engine's screen: from here none of that engine's memory is seen */
    REG32(HW_ENGINE(0)) = (2u << 16) | ((uint32_t)p << 18);
    REG32(R_DISPCAPCNT) = 0;
    if (obj == OBJ_ROOM || obj == OBJ_PAIR) hwObjBack(W);
    hwRearmSet(ps, W, hwMotion.plain[1] ? 0u : 1u, true);      /* only the second screen's line effects go on */
    hwMark(4);
    for (uint32_t o = solid ? HGA_FRAME_BYTES : 0u; o < HGA_FRAME_BYTES; o += 0x4000u) {   /* every dot solid */
        hsvCopyBlocksOr((volatile void *)(lcdcP + o), (const volatile void *)(lcdcP + o), 0x4000u, 0x80008000u);
        hwPoll(ps);
    }
    S->photoNeeds = obj;
    S->photoFrom = p;                                          /* (on the way back it goes through there again) */
    return (int)(p == q ? hwPhotoMove(ps, W, q, rb) : p);
}

/* The main engine on the LOWER screen: the top one is the second engine's, which nothing can capture. So its picture is
 * painted (sv_paint.h) from the memory it stands in and from the notes of its write-only words (sv_watch.h), while it
 * stays up and the lower screen goes to white; then the painting takes its place on the main engine, dot for dot the
 * same, and from there on this is a visit like any other. Any word the picture needs and nobody has seen written, any
 * change on the way down the picture: no photo, and the guest shows the game's box. S->topWay says which it was. */
static SvPaint hwPaint;
/* what it works with is in the scroll reading's memory, whose turn comes later: the extended palettes, that engine's
 * sprite table */
#define HW_PAINT_OAM (hwScratch + 0xA000u)
HSV_STATIC_ASSERT(sizeof(hwScratch) >= 0xA400u, "the painter's memory");
/* and behind it, then in hwPaintKeep, the lists that do the game's line effects while it stands (sv_lines.h) */
#define HW_LINES_ROOM  (hwScratch + 0xA400u)
#define HW_LINES_BYTES (sizeof(hwScratch) - 0xA400u)
/* *spare: the block is not the main engine's, so it can be painted into while the lower screen is still seen */
HW_ONCE static uint32_t hwPaintAble(HsvState *S, volatile HsvPresentState *ps, const HsvHwWords *W, unsigned q, unsigned *block, bool *spare)
{
    SvPaint *in = &hwPaint;
    if (!S->motion || (W->powcnt1 & 0x0203u) != 0x0203u) return TOP_STATE;
    const HsvTop *top = hsvTopTable();
    if (S->topAll >= 0) goto block;                            /* nothing to paint, so nothing to know */
    S->topDetail = top ? top->stands(S->cp15Game) : HWT_OFF;
    if (S->topDetail) return TOP_NO_WATCH;
    const bool byLine = top->state->hot != 0;                  /* the game changes words at each line's end itself (sv_lines.h) */
    if (byLine && (S->topDetail = S->requestLine < 192u ? HSL_NOT_BLANK : hsvLinesTake(top->state)) != 0) return TOP_LINES;
    for (unsigned k = 0; k <= HSV_REARM_MAX && ps->rearm[k].cntHigh; ++k) if (ps->rearm[k].engineB && !top->lined(ps->rearm[k].cntHigh)) return TOP_LINES;
    in->dispcnt = W->dispcnt[1];
    for (unsigned n = 0; n < 4; ++n) in->bgcnt[n] = W->bgcnt[1][n];
    in->winin = W->winin[1];
    in->winout = W->winout[1];
    in->bldcnt = W->bldcnt[1];
    in->bldalpha = W->bldalpha[1];
    hsvCopyBlocks(HW_PAINT_OAM, (const volatile void *)0x07000400u, 0x400u);
    in->oam = (const uint16_t *)(const void *)HW_PAINT_OAM;
    in->bg = (const volatile uint8_t *)0x06200000u;
    in->obj = (const volatile uint8_t *)0x06600000u;
    in->bgExt = (uint16_t *)(void *)hwScratch;
    in->objExt = (uint16_t *)(void *)(hwScratch + 0x8000u);
    HsvLinesNeed need = { 0, 0, 0 };
    uint64_t unknown = 0;
    in->pal = NULL;
    if (!byLine) need.need = top->needs(in, &need.why);
    else if ((S->topDetail = hsvLinesHold(in, top, &need, HW_LINES_ROOM, HW_LINES_BYTES, S->dmaFree)) != 0) return TOP_LINES;
    if (need.why) return TOP_STATE;
    if (top->state->moved) return TOP_CHANGED;
    top->words(in, need.need, &unknown);
    if ((unknown |= need.unknown) != 0) { S->topDetail = (uint32_t)(unknown ^ (unknown >> 32)); return TOP_UNKNOWN; }
    if (((in->dispcnt & 0x40000000u) && (in->dispcnt & 0xF00u) && (W->vramcnt[7] & 0x87u) != 0x82u) ||
        ((in->dispcnt & 0x80000000u) && (in->dispcnt & 0x1000u) && (W->vramcnt[8] & 0x87u) != 0x83u)) return TOP_STATE;
block:;                                                        /* for the painting: none of the top screen's, not the pieces' own */
    unsigned best = 4u, rank = 9u;
    for (unsigned b = 0; b < 4u; ++b) {
        const uint8_t c = W->vramcnt[b];
        if (b == q || hwSubFeeds(b, c) || (S->turnA && b == ((W->dispcap >> 16) & 3u))) continue;
        const unsigned r = !(c & 0x80u) ? 0u : (c & 7u) == 0u ? 1u : (c & 7u) == 2u ? 2u : 3u;
        if (r < rank) { best = b; rank = r; }
    }
    *block = best;
    *spare = rank == 0u || rank == 2u || (rank == 1u && ((W->dispcnt[0] >> 16) & 3u) != 2u);
    return best < 4u ? TOP_PAINTED : TOP_NO_BLOCK;
}
/* THE LOWER SCREEN'S PICTURE beside it (homeGuestAbi.h HGA_DISP_LOWER): the main engine's of the first frame after the press, captured into the block the painting
 * goes to while the block's own rows go out ahead of the capture's beam (hwPhotoShoot); then a few rows are taken out of it before each few that are painted there.
 * No frame is waited for. Returns the guest's rows for it; 0: it is not taken. */
static uint32_t hwLower;                                       /* this visit's; 0: none */
HW_ONCE static uint32_t hwLowerBegin(const HsvState *S, const HsvHwWords *W, unsigned p)
{
    const HomeGuestHeader *g = (const HomeGuestHeader *)HGA_GUEST_BASE;
    const uint32_t v = REG16(R_VCOUNT) - 192u, d = W->dispcnt[0];
    if (!(g->flags & HGA_GUEST_F_LOWER) || !S->keptGo || (d & 0x00030080u) != 0x00010000u || v > 58u || hwDims(S->mbA) || (W->vramcnt[p] & 0x87u) == 0x82u) return 0;
    const uint32_t to = REG32(((const HomeGuestKeep *)(HGA_GUEST_BASE + g->keep))->lower);      /* (a guest that stayed is one of ours, whole: guardLook) */
    if (!to || !hwInWindow(S, to, HGA_FRAME_BYTES)) return 0;
    REG32(R_DISPCAPCNT) = 0x80300010u | (p << 16);
    return to;
}
HW_ONCE static void hwLowerRows(volatile HsvPresentState *ps, uint32_t from, uint32_t y, uint32_t n)
{
    if (!hwLower) return;
    hsvCopyBlocksOr((volatile void *)(hwLower + 512u * y), (const volatile void *)(from + 512u * y), 512u * n, 0x80008000u);
    hwPoll(ps);
}
#ifndef HSV_KEPT
/* and of a game whose main engine is above (homeGuestAbi.h HomeGuestLower), when Home asks */
static __attribute__((noinline)) uint32_t irqOff(void) { return irqMaskSave(); }
static __attribute__((noinline)) void irqAs(uint32_t was) { irqRestore(was); }
HW_ONCE static uint32_t hsvLower(uint32_t to, uint32_t from)
{
    const HsvState *S = &hsvState;
    const uint32_t was = irqOff();
    hsvMpuLoadTable(svMpu);
    from = hsvTopTable()->aside(&hwPaint, to, from, S->dtcmVisit & 0xFFFFF000u, hwPaintKeep, hwScratch) ? from + HGA_LOWER_ROWS : 0u;
    hsvDcFlushAll();
    hsvMpuLoadTable(guestMpu);
    irqAs(was);
    return from;
}
#endif
HW_ONCE static int hwPaintTap(HsvState *S, volatile HsvPresentState *ps, HsvHwWords *W, unsigned q, uint32_t rb)
{
    unsigned p = 0;
    bool spare = false;
    S->topWay = hwPaintAble(S, ps, W, q, &p, &spare);
    if (S->topWay != TOP_PAINTED) return -1;
    REG32(R_DISPCAPCNT) = W->dispcap & 0x7FFFFFFFu;            /* (hwCatches) */
    const bool all = S->topAll >= 0;
    const uint32_t ext = all ? 0u : hwPaint.dispcnt & (((hwPaint.dispcnt & 0xF00u) ? 0x40000000u : 0u) | ((hwPaint.dispcnt & 0x1000u) ? 0x80000000u : 0u));
    hwRearmLive = true;
    hwInBlank = true;
    const HsvTop *top = hsvTopTable();
    const bool byLine = !all && top->state->hot != 0;
    if (byLine) {                                              /* (hsvLinesHold has just made the lists: from the first frame on) */
        if (REG16(R_VCOUNT) < 192u) hwNextVblank();
        hsvLinesArm((HsvRearm *)ps->rearm);
        dmaRearmAll(ps);
    }
    hwMotion.main = true;                                      /* the lower screen's way, from the first frame after the press */
    if (spare) hwMotion.at = HW_GROUND_LONG;
    hwMotion.from = S->mbA;
    hwGroundStep(ps);
    if (ext) {                                                 /* its extended palettes can be read only while it has not got them */
        const uint32_t v = REG16(R_VCOUNT);
        if (v < 192u || v > 222u) hwBlank(ps);
        if (ext & 0x40000000u) {
            REG8(0x04000200u + hwBank[7].reg) = 0x80;
            hsvCopyBlocks(hwScratch, (const volatile void *)(0x06800000u + hwBankAt[7]), 0x8000u);
            REG8(0x04000200u + hwBank[7].reg) = W->vramcnt[7];
        }
        if (ext & 0x80000000u) {
            REG8(0x04000200u + hwBank[8].reg) = 0x80;
            hsvCopyBlocks(hwScratch + 0x8000u, (const volatile void *)(0x06800000u + hwBankAt[8]), 0x2000u);
            REG8(0x04000200u + hwBank[8].reg) = W->vramcnt[8];
        }
    }
    const uint32_t f0 = hwSince(), lcdcP = 0x06800000u + hwBankAt[p], to = spare ? lcdcP : rb;
    if (spare) {
        REG8(0x04000200u + hwBank[p].reg) = 0x80;
        hwLower = hwLowerBegin(S, W, p);
        hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_OUT);
    }
    if (all) {
        while (REG32(R_DISPCAPCNT) & 0x80000000u) {}           /* (painting is four times as slow as the beam and begins behind it; this is not) */
        hwLowerRows(ps, lcdcP, 0, 192u);
        hwAllFill(to, (uint32_t)S->topAll);
    } else {
        const uint32_t dtcm = S->dtcmVisit & 0xFFFFF000u;
        LOOK7->hold = 1u;                                      /* the ARM7's reading would cost the painting one line in fifteen */
        top->begin(&hwPaint, dtcm, hwPaintKeep);
        for (uint32_t y = 0, n = byLine ? 1u : 4u; y < 192u; y += n) {      /* (some 15 lines of the screen each: no blank is missed) */
            hwLowerRows(ps, lcdcP, y, n);
            if (byLine) hsvLinesRow(&hwPaint, y);
            top->lines(&hwPaint, (uint16_t *)(to + 512u * y), y, y + n);
            hwPoll(ps);
        }
        top->end(dtcm, hwPaintKeep);
        LOOK7->hold = 0;
    }
    S->topLines = hwSince() - f0;
    hwKeptSum(S);
    if (!all && hwDims(S->mbB)) hwPhotoBake(ps, to, S->mbB);
    if (spare && !hwGroundWaits()) hwBlank(ps);
    while (hwGroundWaits()) hwBlank(ps);                       /* the lower screen shows the colour alone: no block of the main engine's is seen */
    if (!spare) {
        REG8(0x04000200u + hwBank[p].reg) = 0x80;
        hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_SWAP_IN);
        hwBlank(ps);
    }                                                          /* in one blank: the painting on top, the second engine with the colour below */
    REG32(HW_ENGINE(0)) = (2u << 16) | ((uint32_t)p << 18);
    HW_PAL_A[0] = hwMotion.backdrop;
    hsvLinesEnd((HsvRearm *)ps->rearm);
    hwPlainNow(ps, W, 1);
    hwRearmSet(ps, W, 0u, true);
    hwMotion.main = false;
    hwGroundLight();
    REG16(R_MBRIGHT_A) = 0;
    REG16(R_POWCNT1) = (uint16_t)(REG16(R_POWCNT1) | 0x8000u);
    hwMark(4);
    return (int)p;
}

HW_ONCE static bool hwPhotoTap(HsvState *S, volatile HsvPresentState *ps, const HomeGuestKeep *keep)
{
    HsvHwWords *W = HWW;
    if (!keep || !keep->rows) return false;
    hwRearmLive = false;
    const uint32_t at = REG16(R_VCOUNT);
    if (at < 192u || at >= HW_ARM_LINE) hwNextVblank();        /* V0 */
    dmaRearmAll(ps);                                           /* the frame that is photographed has its line effects */
    hwWordsRead(W);
    const bool below = !(W->powcnt1 & 0x8000u);                /* the exchange bit: 1 = the main engine on the top screen */
    const HomeGuestPhotoCase *plan = &keep->photo[0];          /* the held game's picture is the TOP screen's, always */
    if (!plan->pieces) return false;
    S->topAll = !S->motion || (S->turnA && !below) ? -1 : hwAllOne(W, below, below ? S->mbB : S->mbA);
    const unsigned q = (plan->blockWord >> 8) & 15u;
    for (unsigned k = 0; k <= HSV_REARM_MAX; ++k) {
        W->rearm[k].cntHigh = ps->rearm[k].cntHigh;
        W->rearm[k].value = ps->rearm[k].value;
        W->rearm[k].engineB = ps->rearm[k].engineB;
    }
    for (unsigned k = 0; W->rearm[k].cntHigh; ++k) W->dmaStopped++;
    for (unsigned n = 0; n < 4; ++n)
        if (REG32(R_DMA_CNT(n)) & 0x80000000u) W->dmaOther |= 1u << n;
    const uint32_t rb = keep->rows;
    const int bank = below ? hwPaintTap(S, ps, W, q, rb) : hwPhotoShoot(S, ps, W, q, rb);
    if (bank < 0) { W->dmaStopped = W->dmaOther = 0; return false; }
    if (!hwMotion.step) hwMotion.step = HW_GROUND_END;         /* (2.6: no way, the colour) */
    const unsigned p = (unsigned)bank;
    const uint32_t lcdcP = 0x06800000u + hwBankAt[p], whole = (2u << 16) | ((uint32_t)p << 18);
    const uint16_t plain = hwPlain(S);
    const unsigned how = S->keptGo ? HW_SWAP_IN : HW_OUT;
    S->photoBank = p;
    if (below) S->photoFrom = p;
    S->photoCase = 0;
    S->photoWhy = HGA_GF_OK;
    /* behind it: the game's four scroll words (two frames) */
    hwScrollBegin(ps, W, p, whole);

    uint32_t lines = 0;
    const bool flip = plan->engine == 1u;
    /* 2.7: the photo's sprites are the second engine's and their block is none the reading borrows. Then that
     * engine comes first: its block and the pieces while the scroll words are read, so that the photo is on its way
     * a few frames after the press; everything else changes hands while it moves. */
    const bool early = S->motion && flip && (q == 2u || q == 3u);
    if (early) {
        uint32_t moved = (1u << p) | (1u << q);
        /* The lower screen shows the game's picture as long as it can. Where the photo's block is not that picture's, all is laid
         * in it before, and the picture goes in the blank in which the photo comes; else the block is read out where it is seen,
         * and written once it is not. */
        const bool seen = hwSubFeeds(q, W->vramcnt[q]) && !hwMotion.plain[1];
        const uint32_t in = plan->pieces & 0x1FFFFu, lcdcQ = 0x06800000u + hwBankAt[q], asideQ = HSV_HW_VIDEO + hwBankAt[q], from = seen && !(in & 0x3FFFu) ? hwSubSees(W, q) : 0u;
        const bool laid = !seen;
        if (!(in & 0x3FFFu)) hwOutOnly = asideQ + in;           /* (whole steps of hwMove's) */
        if (laid) {
            lines += hwBankMove(ps, q, how);
            REG8(0x04000200u + hwBank[q].reg) = 0x80;
            hwPhotoPieces(ps, lcdcQ + in, lcdcP);
            hwMark(5);
        } else if (from) {
            hwMove(ps, asideQ + in, from + in, HGA_FRAME_BYTES, HW_OUT);
        }
        for (unsigned k = 0; k < 9u; ++k) {                    /* until that screen has let go of its memory: blocks nobody waits for */
            if ((moved & (1u << k)) || k == 4u || k == hwScroll.y || hwSubFeeds(k, W->vramcnt[k]) || !hwGroundRoom(k, laid ? 0u : 60u)) continue;
#ifdef HSV_KEPT
            if (k == 1u && hwPage.state == PAGE_COMES && !hwPageHere()) continue;   /* its page is still on the way */
#endif
            lines += hwBankMove(ps, k, how);
            moved |= 1u << k;
        }
        if (!laid) {
            while (hwGroundWaits()) hwBlank(ps);
            hwPlainNow(ps, W, 1);
            hwSubTables(W, how, plain);
            for (unsigned k = 0; k < 9u; ++k)
                if (k != p && hwSubFeeds(k, W->vramcnt[k])) REG8(0x04000200u + hwBank[k].reg) = 0;
            if (from) {
                REG8(0x04000200u + hwBank[q].reg) = 0x80;
                hwMove(ps, asideQ, lcdcQ, in, how);
                hwMove(ps, asideQ + in + HGA_FRAME_BYTES, lcdcQ + in + HGA_FRAME_BYTES, 0x20000u - HGA_FRAME_BYTES - in, how);
            } else lines += hwBankMove(ps, q, how);
            REG8(0x04000200u + hwBank[q].reg) = 0x80;
            hwPhotoPieces(ps, lcdcQ + in, lcdcP);
            hwMark(5);
            REG8(0x04000200u + hwBank[q].reg) = (uint8_t)plan->blockWord;
            hwPhotoSprites(plan);
        }
        hwOutOnly = 0;
        while (hwScroll.layer || hwGroundWaits()) hwBlank(ps);
        if (!laid && !(plan->oamFirst & 3u)) hwMotion.shrink = plan;
        /* VS: the photo is the guest's sprites from this frame, on its first step */
        const uint32_t v = REG16(R_VCOUNT);
        if (v < 192u || v >= 240u) hwBlank(ps);
        else if (hwMotion.shrink) { hwMotion.p = hsvHwShrinkTo(0u, HGA_PHOTO_WAITS); hwShrinkPose(); }   /* (the reading ended at this very blank) */
        if (laid) {
            hwPlainNow(ps, W, 1);
            hwSubTables(W, how, plain);
            for (unsigned k = 0; k < 9u; ++k)
                if (k != p && hwSubFeeds(k, W->vramcnt[k])) REG8(0x04000200u + hwBank[k].reg) = 0;
            REG8(0x04000200u + hwBank[q].reg) = (uint8_t)plan->blockWord;
            hwPhotoSprites(plan);
            if (!(plan->oamFirst & 3u)) { hwMotion.shrink = plan; hwMotion.p = hsvHwShrinkTo(0u, HGA_PHOTO_WAITS); hwShrinkPose(); }
        }
        REG32(HW_ENGINE(1)) = plan->dispcnt;
        REG32(HW_ENGINE(0)) = HGA_HW_DISPCNT_ENTRY;
        REG16(R_POWCNT1) = (uint16_t)((REG16(R_POWCNT1) & ~0x8000u) | (keep->mainOnTop ? 0x8000u : 0u));
        HW_PAL_A[0] = plain;                                   /* the lower screen is the main engine's from here on: the same colour */
        REG16(HW_ENGINE(0) + 0x50u) = 0;
        hwMotion.main = true;
        hwGroundLight();
        REG16(R_MBRIGHT_B) = 0;
        hwMark(6);
        hwScroll.bld = 0;                                      /* (that engine shows the colour: the game's blend word would tint it; it is in W) */
        hwScrollTake(S, ps, W);
#ifdef HSV_KEPT
        if (hwPage.state != PAGE_NONE && p != 1u) {            /* the page next: it is what everybody looks at */
            hwMainOut(ps, W, how, 0x1FFu);
            if (!(moved & 2u)) lines += hwBankMove(ps, 1u, how);
            moved |= HW_TABLES | 2u;
            if (hwPage.state == PAGE_IN) hwPageRise(plain);
        }
#endif
        for (unsigned k = 0; k < 9u; ++k)
            if (!(moved & (1u << k)) && hwSubFeeds(k, W->vramcnt[k])) lines += hwBankMove(ps, k, how);
        lines += hwMainOut(ps, W, how, moved);
        HW_PAL_A[0] = plain;
    } else {
        hwScrollTake(S, ps, W);
        lines += hwMainOut(ps, W, how, 1u << p);
        hwMark(5);
        /* the second screen first when the photo's sprites are its engine's, or their block is */
        const bool subFirst = flip || (q < 9u && hwSubFeeds(q, W->vramcnt[q]));
        if (subFirst) lines += hwSubOut(ps, W, how, plain, p);
        if (q < 9u) REG8(0x04000200u + hwBank[q].reg) = (uint8_t)plan->blockWord;
        hwPhotoPieces(ps, plan->pieces, lcdcP);
        hwPhotoSprites(plan);
        HW_PAL_A[0] = plain;
        hwPoll(ps);
        hwBlank(ps);                                           /* VS: the photo is the guest's sprites from this frame */
        if (flip) {
            REG32(HW_ENGINE(1)) = plan->dispcnt;
            REG32(HW_ENGINE(0)) = HGA_HW_DISPCNT_ENTRY;
            REG16(R_MBRIGHT_B) = 0;
        } else {
            REG32(HW_ENGINE(0)) = plan->dispcnt;
        }
        REG16(R_POWCNT1) = (uint16_t)((REG16(R_POWCNT1) & ~0x8000u) | (keep->mainOnTop ? 0x8000u : 0u));
        REG16(R_MBRIGHT_A) = 0;
        hwMotion.main = flip;
        hwGroundLight();
        hwMark(6);
        if (!subFirst) lines += hwSubOut(ps, W, how, plain, p);
    }
    while (hwMotion.step && hwMotion.step < HW_GROUND_END) hwBlank(ps);   /* (long over) */
    /* the photo's block last: the photo to the guest's rows, the game's first 96 KiB back into it, then aside */
    hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_SWAP_IN);
    lines += hwBankMove(ps, p, how);
#ifdef HSV_KEPT
    if (early && hwPage.state == PAGE_IN) hwPageRise(plain);   /* (the photo was in its block until now) */
#endif
    hwRearmLive = false;
    W->linesOut = lines > 0xFFFFu ? 0xFFFFu : lines;
    return true;
}

HW_ONCE static void hwEnter(HsvState *S, volatile HsvPresentState *ps, const HomeGuestKeep *keep)
{
    HsvHwWords *W = HWW;
    /* this game's earlier visit; else its first one since it started, whatever lies here (main memory
     * can outlive the way back to the menu and into the next game) */
    const bool kept = W->kept == HW_KEPT && S->sessions != 0u;
    const uint32_t prev = kept ? W->linesBack : 0u;
    const uint32_t visits = kept ? W->visits : 0u, notExact = kept ? W->notExact : 0u;
    /* the return of the visit before: its record was sealed after R2, so the
     * rest of it is written with this visit (home_marks.h) */
    volatile uint32_t *rec = HW_REC;
    if (kept && W->retStep) {
        for (unsigned i = 0; i < 6; ++i) rec[HGM_AT + HGM_PREV_RETURN + (i >> 1)] |= (uint32_t)W->retLines[i] << (16u * (i & 1u));
        rec[HGM_AT + HGM_STEPS] |= (W->retStep & 15u) << HGM_PREV_STEP_SHIFT;
    }
    memset(W, 0, sizeof(*W));
    W->kept = HW_KEPT;
    W->visits = visits + 1u;
    W->notExact = notExact;
    W->linesBackPrev = prev;

    /* "Visit begun" on the card before the screens are black, on every second
     * visit (the others keep their timings clean): the second processor writes
     * the record as it stands while the picture fades, and nothing waits for it. */
    const bool begun = (W->visits & 1u) != 0 && !S->stands;    /* (before the game the loader has written it: HGT_EARLY) */
    HsvLink *link = hsvLink();
    if (begun) rec[HGM_AT + HGM_STEPS] |= HGM_F_BEGUN_ON_CARD;
    for (unsigned i = 0; i < HGM_COUNT; ++i) W->marks[i] = rec[HGM_AT + i];   /* the record is not written again before the guest has stopped */
    if (begun) {
        link->a9.pad[3] = S->lastSeq;
        hsvDcCleanLine(&link->a9);
    }
    S->photoBank = HW_PHOTO_NONE;
    S->photoWhy = HGA_GF_NO_BANK;
    hwMotion.on = true;
    hwMotion.step = hwMotion.back = hwMotion.p = hwMotion.home = 0;
    hwMotion.at = HW_GROUND_AT;
    hwMotion.main = hwMotion.plain[0] = hwMotion.plain[1] = false;
    hwMotion.ground = hwPlain(S);
    hwMotion.shrink = NULL;
    S->topWay = S->topDetail = S->topLines = S->photoNeeds = 0;
    S->topAll = -1;
    hwLower = 0;
    if (!S->hidden && hwPhotoTap(S, ps, keep)) goto aside;     /* 2.6: no black; everything is aside already */
    hwRearmLive = false;
    hwKeptSum(S);
    hwMotion.step = 0;                                         /* (no photo after all: hwPhotoUndo has both screens as the game had them) */
    /* the game's picture to black, its line effects running on: each step at
     * the start of a vertical blank, for the frame that follows */
    if (S->hidden) {                                           /* 2.7: nothing is seen, now or later: both screens hold what they show */
        if (!S->stands) hwBlank(ps);
        REG16(R_MBRIGHT_A) = (uint16_t)S->hold[0];
        REG16(R_MBRIGHT_B) = (uint16_t)S->hold[1];
    } else {
        for (uint32_t k = 1, n = HW_FADE_STEPS; k <= n; ++k) {
            hwBlank(ps);
            if (k < n) dmaRearmAll(ps);
            REG16(R_MBRIGHT_A) = hwBright(S->mbA, k);
            REG16(R_MBRIGHT_B) = hwBright(S->mbB, k);
        }
    }
    /* black from here on. The repeating transfers stop (their registers stay
     * the game's); the interrupt tail finds an empty list while the guest runs */
    for (unsigned k = 0; k <= HSV_REARM_MAX; ++k) {
        W->rearm[k].cntHigh = ps->rearm[k].cntHigh;
        W->rearm[k].value = ps->rearm[k].value;
        W->rearm[k].engineB = ps->rearm[k].engineB;
    }
    for (unsigned k = 0; W->rearm[k].cntHigh; ++k) {
        *(volatile uint16_t *)W->rearm[k].cntHigh = (uint16_t)(W->rearm[k].value & 0x7FFFu);
        W->dmaStopped++;
    }
    for (unsigned k = 0; k <= HSV_REARM_MAX; ++k) { ps->rearm[k].cntHigh = 0; ps->rearm[k].value = 0; ps->rearm[k].engineB = 0; }
    for (unsigned n = 0; n < 4; ++n)
        if (REG32(R_DMA_CNT(n)) & 0x80000000u) W->dmaOther |= 1u << n;
    hwMark(4);                                                 /* transfers stopped (after the fade, so that the */
    hwMark(5);                                                 /* game's line effects last as long as its picture) */

    /* the readable words */
    W->powcnt1 = REG16(R_POWCNT1);
    if (!(W->powcnt1 & 0x0200u)) {                             /* its tables can only be reached with it on */
        W->flags |= HW_F_ENGINE_B;
        REG16(R_POWCNT1) = (uint16_t)(W->powcnt1 | 0x0200u);
    }
    W->dispcap = REG32(R_DISPCAPCNT);
    if (W->dispcap & 0x80000000u) W->flags |= HW_F_CAPTURE;
    for (unsigned e = 0; e < 2; ++e) {
        const uint32_t b = HW_ENGINE(e);
        W->dispcnt[e] = REG32(b);
        for (unsigned n = 0; n < 4; ++n) W->bgcnt[e][n] = REG16(b + 0x08u + 2u * n);
        W->winin[e] = REG16(b + 0x48u);
        W->winout[e] = REG16(b + 0x4Au);
        W->bldcnt[e] = REG16(b + 0x50u);
        W->bldalpha[e] = REG16(b + 0x52u);
    }
    for (unsigned k = 0; k < 9; ++k) W->vramcnt[k] = REG8(0x04000200u + hwBank[k].reg);
    /* both sprite tables and both palettes: the game's aside; a kept guest's own come back in the same step */
    if (S->keptGo) {
        hsvSwapBlocks((volatile void *)HSV_HW_OAM, (volatile void *)0x07000000u, 0x800u);
        hsvSwapBlocks((volatile void *)HSV_HW_PALETTE, (volatile void *)0x05000000u, 0x800u);
    } else {
        hsvCopyBlocks((volatile void *)HSV_HW_OAM, (const volatile void *)0x07000000u, 0x800u);
        hsvCopyBlocks((volatile void *)HSV_HW_PALETTE, (const volatile void *)0x05000000u, 0x800u);
    }

#if HOME_HOP
    /* A game comes out of its place under two finished pictures (waitscene.h WAIT_STILL): the second engine's stands as well, untouched. Only layer 3's word tells it from
     * the beads' paper, and only the loader's own word says so early that a game comes (hopAhead asks for it later). */
    if (S->stands && ((const volatile HopFiles *)UNCACHED(HSV_LINK_BASE + HOP_FILES_AT))->go && W->dispcnt[1] == HOP_STILL_SUB && W->bgcnt[1][3] == HOP_STILL_BG3) S->stands |= STILL_TWO;
#endif
    /* the guest's start: display on with no layer, behind the black */
    REG32(R_DISPCAPCNT) = 0;
    for (unsigned e = 0; e < 2; ++e) {
        const uint32_t b = HW_ENGINE(e);
        if (e && (S->stands & STILL_TWO)) break;
        if (!S->stands || e) REG32(b) = HGA_HW_DISPCNT_ENTRY;
        for (unsigned n = 0; n < 4; ++n) REG16(b + 0x08u + 2u * n) = 0;
        REG16(b + 0x48u) = 0;
        REG16(b + 0x4Au) = 0;
        REG16(b + 0x50u) = 0;
        REG16(b + 0x52u) = 0;
    }
    if (S->hidden && !S->stands && ((W->powcnt1 >> 15) & 1u) != keep->mainOnTop) {   /* the exchange bit is the guest's, each screen keeps its colour */
        REG16(R_POWCNT1) = (uint16_t)(REG16(R_POWCNT1) ^ 0x8000u);
        REG16(R_MBRIGHT_A) = (uint16_t)S->hold[1];
        REG16(R_MBRIGHT_B) = (uint16_t)S->hold[0];
    }
    hwMark(6);
    const unsigned how = S->keptGo ? HW_SWAP_IN : HW_OUT;
    if (S->stands) {
        W->linesOut = hwCopyBanks(ps, how, S->stands);
        W->flags |= HW_F_SV_SCROLL;                            /* there are none to keep: before a game they are cleared */
    } else {
        /* the game's scroll words behind the hold or the white, as behind a photo, while the memory changes hands (a guest that
         * reads them itself does so afterwards: two frames more until it is seen). The two blocks the reading borrows go last */
        const uint32_t borrowed = (1u << 0) | (1u << 4);
        hwScrollBegin(ps, W, HW_PHOTO_NONE, HGA_HW_DISPCNT_ENTRY);
        const uint32_t lines = hwCopyBanks(ps, how, borrowed);
        hwScrollTake(S, ps, W);
        HW_PAL_A[0] = hwScratchPal[0];
        W->linesOut = lines + hwCopyBanks(ps, how, ~borrowed);
        if (S->scrollWhy && !S->hidden) {                      /* not read: nothing is said, the guest reads them itself */
            W->flags &= ~(HW_F_SV_SCROLL | HW_F_UNKNOWN);
            W->notExact--;
        }
    }
aside:
    W->magic = HW_MAGIC;
    hwPoll(ps);                                                /* the blank before is over: the next one counts as new */
    hwMark(7);
    W->lines7 = hwSince();
    W->frames7 = hwFrames();
    /* the request for "visit begun" ends here, before any memory is lent (the
     * second processor takes it only while nothing is lent); its answer is
     * read when the record is sealed, so a slow card write still counts */
    if (begun) {
        link->a9.pad[3] = 0;
        hsvDcCleanLine(&link->a9);
    }
}

#ifdef HOME_SWITCH
/* One vertical blank with interrupts masked. Reuse the exit validator, with
 * the actual session number and save lock, before making the decision final.
 * Keep the original lent list for the cache and heap. Add the new range only
 * to the card service and boot record. Each list is published count last. */
HW_ONCE static void closedOpen(void)
{
    const HsvState *S = &hsvState;
    const HomeGuestExit *r = (const HomeGuestExit *)HSV_RES_EXIT;
    if (!svClosedAccept(r, S->hidden, S->sessionMutex, S->saveAge, S->sessions + 1u)) return;

    hsvMpuLoadTable(svMpu);
    closedGame = 1;
    PS->hwClosed = 1;
    HomeGuestBoot *b = (HomeGuestBoot *)HSV_RES_BOOT;
    HsvLink *L = hsvLink();
    const uint32_t n = S->lentCount, end = svClosedEnd(S->dtcmVisit);
    const bool grant = end && n && n < HSV_LINK_LENT_MAX && n < HGA_LENT_MAX &&
                       L->lent.count == n && b->lentCount == n && svClosedMpu(guestMpu);
    if (grant) {
        L->lent.r[n].start = HGA_CLOSED_BASE;
        L->lent.r[n].end = end;
        hsvDcCleanLine(&L->lent);
        L->lent.count = n + 1u;
        hsvDcCleanLine(&L->lent);
        b->lent[n].start = HGA_CLOSED_BASE;
        b->lent[n].end = end;
        b->lentCount = n + 1u;
    }
    hsvMpuLoadTable(guestMpu);
    if (grant) b->flags |= HGA_BOOT_OPENED;     /* the only signal to start writing */
}
#endif

/* The forced return (homeGuestAbi.h section 6c). Called by the tail dispatcher
 * at each vertical blank the guest of a hardware session takes: IRQ mode, the
 * guest's map (except inside closedOpen), so it writes only HsvPresentState and reads the key
 * sample as the guest does (the cached alias, its line dropped first).
 * Returns non-zero when the session must end now. */
uint32_t hsvHwForce(void);
HW_ONCE uint32_t hsvHwForce(void)        /* (once a refresh; nothing in it is in a hurry) */
{
    volatile HsvPresentState *ps = PS;
    /* Frames, not calls: a guest whose handler answers one cause an entry can come here twice in one
     * blank. The second processor counts the frames of the session; should it ever stand still, ten
     * times as many calls end the visit all the same. */
    const volatile uint16_t *frames = (const volatile uint16_t *)(HSV_LINK_BASE + offsetof(HsvLink, a7p) + offsetof(HsvA7Private, statusFrames));
    hsvDcInvalidateLine((void *)frames);
    const uint32_t f = *frames;
#if HOME_HOP
    const volatile uint32_t *off = &((const volatile HsvLink *)HSV_LINK_BASE)->a7p.powerOff;      /* (not HOP_OFF: under the guest's map that address is nobody's) */
    hsvDcInvalidateLine((void *)off);
    if (*off) { ps->hwForced = 1; ps->hwForce = 0; return 1; }
#endif
    if (ps->hwForce & 4u) {                                    /* 2.7, the hidden visit: a tap is noted for afterwards, only time ends it */
        const volatile HsvLink *L = (const volatile HsvLink *)HSV_LINK_BASE;
        hsvDcInvalidateLine((void *)&L->keys);
        hsvDcInvalidateLine((void *)&L->a7x.homeKeys);
        const uint32_t home = L->a7x.homeKeys & 0x1FFFu;
        if (L->keys.powerTaps != ps->hwTaps0 || (home && (L->keys.held & home) == home)) ps->hwAsked = 3;
        if (((f - ps->hwAskAt) & 0xFFFFu) < HGA_HW_PREPARE_FRAMES && ++ps->hwAskFrames < 10u * HGA_HW_PREPARE_FRAMES) return 0;
        ps->hwForced = 3;
        ps->hwForce = 0;
        return 1;
    }
#ifdef HOME_SWITCH
    if (ps->hwForce & 8u) {                                    /* the guest stays after a Close: noted once its record is whole */
        const HomeGuestExit *r = (const HomeGuestExit *)HSV_RES_EXIT;
        if (!closedGame && r->magic == HGA_EXIT_MAGIC && r->code == HGA_EXIT_CLOSE) closedOpen();
        if (closedGame) return 0;
    }
#endif
#if HOME_HOP || HSV_KEPT
    /* A tap that Home has taken for itself (the next game in the row) does not count: it says how many taps it has answered (HGA_HW_REPORT_TAPS).
     * In a visit inside the hold, too: there it was not heard, and a second tap that Home had answered with quick swap ended it a second later. */
    if (ps->hwAsked == 1u) {
        const uint32_t n = ((const volatile HomeGuestBoot *)HSV_RES_BOOT)->report.reserved[1] >> 16;
        if (n && ((n - ps->hwTaps0) & 0xFFFFu) - 1u < 0x7FFFu) { ps->hwTaps0 = (ps->hwTaps0 & ~0xFFFFu) + n + (n < (ps->hwTaps0 & 0xFFFFu) ? 0x10000u : 0u); ps->hwAsked = ps->hwAskFrames = 0; }
    }
#endif
    if (ps->hwAsked) {
        ++ps->hwAskFrames;
        if (((f - ps->hwAskAt) & 0xFFFFu) < HGA_HW_FORCE_FRAMES && ps->hwAskFrames < 10u * HGA_HW_FORCE_FRAMES) return 0;
        ps->hwForced = ps->hwAsked;
        ps->hwForce = 0;
        return 1;
    }
    const volatile HomeGuestKeys *k = (const volatile HomeGuestKeys *)(HSV_LINK_BASE + offsetof(HsvLink, keys));
    hsvDcInvalidateLine((void *)k);
    const uint32_t s1 = k->seq, held = k->held, taps = k->powerTaps;
    if ((s1 & 1u) || k->seq != s1) return 0;                   /* being written: the next blank reads it */
    if (taps != ps->hwTaps0) ps->hwAsked = 1;
    else if ((held & HGA_KEY_LID) && !(ps->hwForce & 2u)) ps->hwAsked = 2;   /* bit 1: the guest sleeps on the lid itself */
    if (ps->hwAsked) ps->hwAskAt = f;
    return 0;
}

/* The guest's report block, if it lies in memory the guest could write. */
HOP_SMALL static const void *guestWords(const HsvState *S, uint32_t a, uint32_t bytes)
{
    if (!(a & 3u))
        for (uint32_t i = 0; i < S->winCount; ++i)
            if (a >= S->win[i].start && a + bytes <= S->win[i].end) return (const void *)a;
    return NULL;
}
HOP_SMALL static const HomeGuestHwReport *hwReport(HsvState *S, const HomeGuestBoot *boot)
{
    const uint32_t a = boot->report.reserved[0];
    if (!a) return NULL;
    const HomeGuestHwReport *const r = guestWords(S, a, sizeof(HomeGuestHwReport));
    if (!r) HWW->flags |= HW_F_REPORT_BAD;
    return r;
}

/* Right after the guest has stopped, however it stopped, and before the card
 * cache takes the lent memory back (the guest's report lies in it): both
 * screens black by the supervisor's own write, and what the guest said. */
HW_ONCE static void hwCollect(HsvState *S, const HomeGuestBoot *boot)
{
    HsvHwWords *W = HWW;
    if (W->magic != HW_MAGIC) return;
    if (REG16(R_MBRIGHT_A) == HGA_HW_BRIGHT_BLACK && REG16(R_MBRIGHT_B) == HGA_HW_BRIGHT_BLACK) W->flags |= HW_F_BLACK;
    if (S->hidden) {                                           /* 2.7: as they were held, whatever the guest did */
        const unsigned x = ((W->powcnt1 ^ REG16(R_POWCNT1)) >> 15) & 1u;
        REG16(R_MBRIGHT_A) = (uint16_t)S->hold[x];
        REG16(R_MBRIGHT_B) = (uint16_t)S->hold[x ^ 1u];
    } else if ((S->exitCode == HGA_EXIT_CLOSE || S->exitCode == HGA_EXIT_SWITCH) &&
               REG16(R_MBRIGHT_A) == REG16(R_MBRIGHT_B) && !(REG16(R_MBRIGHT_A) & ~HSV_HW_WHITE)) {
        /* white stays white into the next start (endDispatch), and so do the plain colours (0, HGA_BOOT_PAPER);
         * refused, hwLeave makes it black */
#if HOME_HOP
    } else if (hopGoes()) {                                    /* and with a hop, up to the other game's pictures (hopHere) */
#endif
    } else if (!S->photoBack) {                                /* 2.6: with the photo the guest's last frame stands */
        REG16(R_MBRIGHT_A) = HGA_HW_BRIGHT_BLACK;
        REG16(R_MBRIGHT_B) = HGA_HW_BRIGHT_BLACK;
    }
    W->dispcntGuest[0] = REG32(HW_ENGINE(0));
    W->dispcntGuest[1] = REG32(HW_ENGINE(1));
    const HomeGuestHwReport *r = hwReport(S, boot);
    W->said = boot->report.reserved[1];
    const uint32_t *const look = guestWords(S, boot->levels, 12u);      /* the theme may be another one since the game started */
    if (look && HOME_LEVELS_AT[-2] == HOME_LEVELS_MARK && HOME_LEVELS_AT[-1] == HOME_LEVELS_VERSION) for (unsigned i = 0; i < 3u; ++i) HOME_LEVELS_AT[i] = look[i];
#if HOP_TURN_TEST                              /* for a Home that does not yet say from where it was left, and by which tap: the first */
    if (S->exitCode == HGA_EXIT_ASIDE && ((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->keys.powerTaps) W->said |= HGA_HW_REPORT_HOME | (W->said >> 16 ? 0u : 1u << 16);
#endif
    if (r) {
        if (!(W->flags & HW_F_SV_SCROLL))
            for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) W->scroll[i] = r->scroll[i];
        for (unsigned i = 0; i < 14; ++i) W->counters[i] = r->counters[i];
        if (W->said & HGA_HW_REPORT_SCROLL_MEASURED) W->flags |= HW_F_MEASURED;
    }
    if (!S->stands && !(W->flags & (HW_F_MEASURED | HW_F_UNKNOWN)) && (W->said & (HGA_HW_REPORT_SCROLL_MEASURED | HGA_HW_REPORT_SCROLL_UNKNOWN))) {
        W->flags |= HW_F_UNKNOWN;                              /* written, and the game's values are not known */
        W->notExact++;
    }
}

/* The way back to the game's picture, from what hwCollect kept: asks nothing
 * of the guest and reads none of its memory. Ends at the start of a vertical
 * blank with the game's picture up as it was at the pause, its line effects
 * running, the game still held. */
HW_ONCE static void hwLeave(HsvState *S, volatile HsvPresentState *ps)
{
    HsvHwWords *W = HWW;
    if (W->magic != HW_MAGIC) return;
#if HOME_HOP
    if (((const volatile HsvHud *)UNCACHED(HSV_LINK_BASE + HSV_HUD_OFFSET))->rise && ((const volatile HopCode *)UNCACHED(HOP_CODE_AT))->magic == HOP_CODE_MAGIC && ((const volatile HopCode *)UNCACHED(HOP_CODE_AT))->leave(ps, &S->ie)) { clockDown(S); return; }      /* a game that has just come from the card, under Home's last pictures (homehop hopLeave). The clock: in this blank, not while a picture is sent */
#endif
    if (S->hidden && !S->stands) {                             /* 2.7: still held, and each engine on the game's screen again */
        hwNextVblank();
        REG16(R_POWCNT1) = (uint16_t)(W->powcnt1 | 0x0200u);
    }
    REG16(R_MBRIGHT_A) = S->hidden ? (uint16_t)S->hold[0] : HGA_HW_BRIGHT_BLACK;
    REG16(R_MBRIGHT_B) = S->hidden ? (uint16_t)S->hold[1] : HGA_HW_BRIGHT_BLACK;

    /* the main engine's four scroll words: the game's values back, or 0 */
    static const uint32_t wo[HGA_HW_MAIN_WO_COUNT] = HGA_HW_MAIN_WO;
    if (W->flags & HW_F_MEASURED) {
        for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) REG16(wo[i]) = W->scroll[i];
    } else if (W->flags & HW_F_UNKNOWN) {
        for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) REG16(wo[i]) = 0;
    }

    /* everything back under the black: both engines dark first, then memory,
     * the mapping, the words */
    if (!S->stands) REG32(HW_ENGINE(0)) = HGA_HW_DISPCNT_ENTRY;
    if (!(S->stands & STILL_TWO)) REG32(HW_ENGINE(1)) = HGA_HW_DISPCNT_ENTRY;
    REG32(R_DISPCAPCNT) = 0;
    REG16(R_POWCNT1) = (uint16_t)(W->powcnt1 | 0x0200u);
    if (S->keptState == KEPT_ASIDE) {                          /* the guest's own wait where the game's did */
        W->linesBack = hwCopyBanks(NULL, HW_SWAP_BACK, S->stands);
        hsvSwapBlocks((volatile void *)HSV_HW_OAM, (volatile void *)0x07000000u, 0x800u);
        hsvSwapBlocks((volatile void *)HSV_HW_PALETTE, (volatile void *)0x05000000u, 0x800u);
    } else {
        W->linesBack = hwCopyBanks(NULL, HW_BACK, S->stands);
        hsvCopyBlocks((volatile void *)0x07000000u, (const volatile void *)HSV_HW_OAM, 0x800u);
        hsvCopyBlocks((volatile void *)0x05000000u, (const volatile void *)HSV_HW_PALETTE, 0x800u);
    }
    for (unsigned k = 0; k < 9; ++k) REG8(0x04000200u + hwBank[k].reg) = W->vramcnt[k];
    for (unsigned e = 0; e < 2; ++e) {
        const uint32_t b = HW_ENGINE(e);
        for (unsigned n = 0; n < 4; ++n) REG16(b + 0x08u + 2u * n) = W->bgcnt[e][n];
        REG16(b + 0x48u) = W->winin[e];
        REG16(b + 0x4Au) = W->winout[e];
        REG16(b + 0x50u) = W->bldcnt[e];
        REG16(b + 0x52u) = W->bldalpha[e];
    }
    REG32(R_DISPCAPCNT) = W->dispcap;
    REG32(HW_ENGINE(1)) = W->dispcnt[1];
    REG32(HW_ENGINE(0)) = W->dispcnt[0];
    REG16(R_POWCNT1) = W->powcnt1;
    for (unsigned k = 0; k <= HSV_REARM_MAX; ++k) {
        ps->rearm[k].cntHigh = W->rearm[k].cntHigh;
        ps->rearm[k].value = W->rearm[k].value;
        ps->rearm[k].engineB = W->rearm[k].engineB;
    }
    W->magic = 0;
    hwRet(3);                                                  /* video memory and the words are back */
    if (S->stands) { hwRet(5); return; }                       /* the picture stood all the time: nothing to wait for */

    /* The 3D picture a frame shows is drawn during the frame before, from the
     * video memory as it is then: one whole frame with everything in place
     * and the screens still black, then the game's picture comes up. */
    const bool dark = S->mbA == HGA_HW_BRIGHT_BLACK && S->mbB == HGA_HW_BRIGHT_BLACK;      /* the game's own words: nothing comes up (a game out of the card: home_hud.h rise) */
    if (!dark) hwNextVblank();
    hwNextVblank();
    hwRet(4);                                                  /* one whole frame for the 3D picture */
    for (uint32_t i = S->hidden || dark ? 1u : HW_FADE_STEPS; i-- > 0;) {   /* (hidden: the game's own words at once) */
        dmaRearmAll(ps);
        REG16(R_MBRIGHT_A) = hwBright(S->mbA, i);
        REG16(R_MBRIGHT_B) = hwBright(S->mbB, i);
        hwNextVblank();
    }
    dmaRearmAll(ps);                                           /* for the frame that begins now (the key wait starts its own at the next) */
    hwRet(5);                                                  /* the game's picture is up */
}

/* THE WAY BACK WITH THE PHOTO (homeGuestAbi.h section 6d): the guest's last frame shows the photo as its
 * sprites and the plain colour. The photo goes up whole on the game's main screen, the second screen's memory
 * comes back first and shows the game again, then the main engine's, a frame for the 3D picture, and the
 * game's own main picture follows the photo with no other frame between. Ends as hwLeave does. */
HW_ONCE static void hwLeavePhoto(HsvState *S, volatile HsvPresentState *ps)
{
    const bool painted = S->topWay == TOP_PAINTED;             /* (hwPaintTap: the game's top screen is the second engine's) */
    HsvHwWords *W = HWW;
    if (W->magic != HW_MAGIC) return;
    const HomeGuestAside *a = (const HomeGuestAside *)S->asideCopy;
    const HomeGuestKeep *kept = (const HomeGuestKeep *)(HGA_GUEST_BASE + ((const HomeGuestHeader *)HGA_GUEST_BASE)->keep);
    const HomeGuestPhotoCase *plan = kept->photo;
    const unsigned how = S->keptState == KEPT_ASIDE ? HW_SWAP_BACK : HW_BACK, q = (plan->blockWord >> 8) & 15u;
    unsigned p = S->photoBank, from = S->photoFrom;
    const uint32_t rb = a->photo;
    bool pSub = !painted && hwSubFeeds(from, W->vramcnt[from]);   /* (p is another block than `from` only when the game's main picture needs p: hwPhotoMove) */
    unsigned shown;
    bool needs = S->photoNeeds != 0;                           /* the game's picture is not whole without that block: its own rows go back behind the photo's last picture */
    const bool shows = !painted && !S->turnA && hwShowsBlock(W, &shown);
    if (pSub && !shows && !S->turnA) {                         /* the lower screen would wait for that block until the photo is gone: the photo takes one of the main engine's */
        const int b = hwPhotoOther(W, q);
        if (b >= 0 && !hwCatches(W, (unsigned)b)) { p = from = (unsigned)b; pSub = false; needs = true; }
    }
    uint32_t lcdcP = 0x06800000u + hwBankAt[p];
    const bool own = shows && from == p && !needs;             /* own: the photo's block is the game's picture itself: it goes up as it is, under the game's own brightness */
    const bool caught = !painted && hwCatches(W, from);           /* the game's own capture fills those 96 KiB anew while its picture is made: nothing goes back there */
    static const uint32_t wo[HGA_HW_MAIN_WO_COUNT] = HGA_HW_MAIN_WO;
    hwRearmLive = false;
    hwInBlank = REG16(R_VCOUNT) >= 192u;                       /* the lower screen's way back out of the colour (hwTick) */
    hwMotion.ground = a->plain;
    hwMotion.from = painted ? S->mbA : S->mbB;
    hwMotion.at = HW_GROUND_BACK;
    hwMotion.step = HW_GROUND_END;
    hwMotion.back = hwGroundHid() ? 1u : HW_GROUND_END;        /* (the plain colour until the picture is there: how long that takes nobody knows here) */
    hwMotion.home = 0;
    hwMotion.p = a->pose;                                      /* the photo still grows: from here on in this processor's vertical blanks */
    hwMotion.shrink = a->pose ? plan : NULL;
    /* the photo's block first (the guest's last frame does not show it): the game's back in it, then the photo
     * whole in its first 96 KiB, the game's own 96 KiB waiting in the guest's rows */
#if HOME_HOP
    hwTurnP = p;
    hwTaps = S->keptState == KEPT_ASIDE && (W->said & HGA_HW_REPORT_HOME) && from == p && !S->turnA && plan->engine == 1u && kept->rows == rb ? 1u << 16 | W->said >> 16 : 0u;
    uint32_t lines = hwBankMove(ps, p, how);
    if (!own) { hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_SWAP_IN); hwMotion.home |= HOME_ROWS; }
#else
    uint32_t lines = hwBankMove(ps, p, how), home = 1u << p;
    if (!own) hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_SWAP_IN);
#endif
    if (hwMotion.shrink) {                                     /* meanwhile every block neither screen shows: the lower one shows the colour alone, the upper one the photo's sprites */
        REG32(HW_ENGINE(1)) &= ~0xEF00u;
        for (unsigned n = 0; n < 18u && hwMotion.p; ++n) {     /* (the second screen's first: it is lit first) */
            const unsigned k = n % 9u;
#if HOME_HOP
            if ((hwMotion.home >> k & 1u) || k == q || (n < 9u && !hwSubFeeds(k, W->vramcnt[k]))) continue;
            lines += hwBankMove(ps, k, how);
#else
            if ((home >> k & 1u) || k == q || (n < 9u && !hwSubFeeds(k, W->vramcnt[k]))) continue;
            lines += hwBankMove(ps, k, how);
            home |= 1u << k;
#endif
        }
        while (hwMotion.p) hwBlank(ps);
        hwMotion.shrink = NULL;
    }
#if !HOME_HOP
    hwMotion.home = home;
#endif
    hwNextVblank();                                            /* R1: the photo whole, on the game's own screen */
    REG32(R_DISPCAPCNT) = 0;
    REG32(HW_ENGINE(0)) = (2u << 16) | ((uint32_t)p << 18);
    REG32(HW_ENGINE(1)) = HGA_HW_DISPCNT_ENTRY;
    HW_PAL_B[0] = a->plain;
    REG16(R_MBRIGHT_A) = own ? (uint16_t)S->mbA : 0u;
    hwInBlank = true;
    hwMotion.main = false;
    hwGroundLight();                                           /* (not 0: out of a black or white the way may be at its end already, and nothing would dim it again) */
    REG16(R_POWCNT1) = (uint16_t)((REG16(R_POWCNT1) & ~0x8000u) | (painted ? 0x8000u : W->powcnt1 & 0x8000u));
    /* nothing of the guest's stays mapped: a block of its own left as sprite or layer memory would be read
     * together with the game's as soon as a screen shows the game again (first run: its sprites, garbled) */
    for (unsigned k = 0; k < 9; ++k)
        if (k != p) REG8(0x04000200u + hwBank[k].reg) = 0;
#if HOME_HOP
    hwMotion.home |= HOME_UP;
#endif
    /* the second screen (unless the photo's block is one it needs: then after that block is whole again) */
    if (!pSub) lines += hwSubBack(S, ps, W, how, p, false);
    if (painted) {                                             /* in that same blank: the game's own picture for the photo, the lower screen as white as it was */
        REG16(R_POWCNT1) = (uint16_t)(REG16(R_POWCNT1) & ~0x8000u);
        HW_PAL_A[0] = a->plain;
        REG16(HW_ENGINE(0) + 0x50u) = 0;
        hwMotion.main = true;
        hwGroundLight();
        REG32(HW_ENGINE(0)) = HGA_HW_DISPCNT_ENTRY;
        for (uint32_t o = 0; o < HGA_FRAME_BYTES; o += 0x4000u) {   /* the block is the main engine's: whole again before its picture is made */
            hsvSwapBlocks((volatile void *)(rb + o), (volatile void *)(lcdcP + o), 0x4000u);
            hwPoll(ps);
        }
        REG8(0x04000200u + hwBank[p].reg) = W->vramcnt[p];
#if HOME_HOP
        hwMotion.home &= ~(HOME_ROWS | HOME_UP);
#endif
    }
    /* the main engine's memory, its words, the four scroll words */
    const uint16_t backdrop = *(volatile uint16_t *)HSV_HW_PALETTE;
    if (painted) *(volatile uint16_t *)HSV_HW_PALETTE = a->plain;   /* (the lower screen shows it: the game's own with its picture) */
    hwMove(ps, HSV_HW_OAM, 0x07000000u, 0x400u, how);
    hwMove(ps, HSV_HW_PALETTE, 0x05000000u, 0x400u, how);
#if HOME_HOP
    hwMotion.home |= HOME_MAIN;
#endif
    for (unsigned k = 0; k < 9; ++k) {
        const bool feeds = hwSubFeeds(k, W->vramcnt[k]);
        if (k == p || (feeds && !pSub)) continue;              /* (pSub: the second screen's own too, while the photo stands; mapped by hwSubBack) */
        lines += hwBankMove(ps, k, how);
        if (!feeds) REG8(0x04000200u + hwBank[k].reg) = W->vramcnt[k];
    }
    if (from != p) {                                           /* the photo back into the block it was taken into, and p is the game's again */
        hwPhotoRows(ps, p, from);
        hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_SWAP_IN);
        REG8(0x04000200u + hwBank[p].reg) = W->vramcnt[p];
        p = from;
        lcdcP = 0x06800000u + hwBankAt[p];
    }
    hwEngineBack(W, 0);
    if (painted) REG16(HW_ENGINE(0) + 0x50u) = 0;              /* (its blend words could darken the colour) */
    if (W->flags & HW_F_MEASURED) {
        for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) REG16(wo[i]) = W->scroll[i];
    } else if (W->flags & HW_F_UNKNOWN) {
        for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) REG16(wo[i]) = 0;
    }
    hwRet(3);
#if HOME_HOP
    if (needs || (shows && !own)) hwTaps = 0;                  /* (the rows change places while they are seen) */
#endif
    if (needs || (shows && !own)) hwPhotoBehind(ps, lcdcP, rb);   /* the block the game shows itself: its own rows behind the photo's, before that engine has its words back */
    else {
        hwBlank(ps);                                           /* one whole frame for the 3D picture */
        hwBlank(ps);
    }
    hwRet(4);
#if HOME_HOP
    hwTaps = 0;
#endif
    /* the game's own main picture follows the photo */
    if (needs) REG8(0x04000200u + hwBank[p].reg) = W->vramcnt[p];
    REG32(R_DISPCAPCNT) = W->dispcap;
    REG32(HW_ENGINE(0)) = W->dispcnt[0];
    if (painted) {
        HW_PAL_A[0] = backdrop;
        REG16(HW_ENGINE(0) + 0x50u) = W->bldcnt[0];
        hwGroundPicture(true);
    } else REG16(R_MBRIGHT_A) = (uint16_t)S->mbA;
    hwRearmSet(ps, W, pSub ? 1u : 2u, false);
    if (pSub) {                                                /* the second screen's own are not started before it is live */
        unsigned n = 0;
        for (unsigned k = 0; k <= HSV_REARM_MAX; ++k) { ps->rearm[k].cntHigh = 0; ps->rearm[k].value = 0; ps->rearm[k].engineB = 0; }
        for (unsigned k = 0; k <= HSV_REARM_MAX && W->rearm[k].cntHigh; ++k)
            if (!W->rearm[k].engineB) { ps->rearm[n].cntHigh = W->rearm[k].cntHigh; ps->rearm[n].value = W->rearm[k].value; n++; }
        hwRearmLive = n != 0;
    }
    dmaRearmAll(ps);
    /* the photo's block: its own first 96 KiB back, behind the game's picture */
    for (uint32_t o = painted || shows || caught || needs ? HGA_FRAME_BYTES : 0u; o < HGA_FRAME_BYTES; o += 0x4000u) {
        hsvSwapBlocks((volatile void *)(rb + o), (volatile void *)(lcdcP + o), 0x4000u);
        hwPoll(ps);
    }
    REG8(0x04000200u + hwBank[p].reg) = W->vramcnt[p];
    /* p itself is the game's again since the first line here: moved once more it would be the kept guest's (an
     * exchange, not a copy), in the game's second screen until the next visit and the game's in the guest's page */
    if (pSub) lines += hwSubBack(S, ps, W, how, p, true);
    hwRearmSet(ps, W, 2u, false);
    REG16(R_POWCNT1) = W->powcnt1;
    W->linesBack = lines > 0xFFFFu ? 0xFFFFu : lines;
    W->magic = 0;
    do hwBlank(ps); while (hwMotion.step);                     /* (its line effects for the frame that begins then) */
    hwRearmLive = false;
    hwRet(5);
}
#endif

#if HOME_HOP
/* hwLeavePhoto was left in the middle (hwTurnLook): Home as it stood when it ended, the photo as its sprites. Before the photo was up whole nobody has seen
 * anything change: the same blocks once more. Later the lower screen goes into the colour first, as at a tap (and with the main engine there the photo takes the
 * place of the game's own upper picture, dot for dot the same), then the tables and blocks change places, and in one blank the sprites take the photo's. */
HW_ONCE static void hwTurnBack(volatile HsvPresentState *ps, const HomeGuestKeep *keep)
{
    HsvHwWords *W = HWW;
    const HomeGuestPhotoCase *plan = &keep->photo[0];
    const unsigned p = hwTurnP, q = (plan->blockWord >> 8) & 15u;
    const uint32_t rb = keep->rows, lcdcP = 0x06800000u + hwBankAt[p], seen = hwMotion.home & (HOME_SUB | HOME_UP);
    hwTaps = 0;
    hwTurns = 1u;
    if (seen) {
        hwMotion.on = true;
        hwMotion.plain[0] = true;
        hwMotion.plain[1] = !(seen & HOME_SUB);
        if (!(seen & HOME_UP)) {
            REG8(0x04000200u + hwBank[p].reg) = 0x80;
            hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_SWAP_IN);
            hwMotion.home |= HOME_ROWS;
            hwBlank(ps);
            REG32(HW_ENGINE(0)) = (2u << 16) | ((uint32_t)p << 18);
            hsvLinesEnd((HsvRearm *)ps->rearm);
            hwPlainNow(ps, W, 1);
            hwMotion.main = false;
            hwMotion.step = HW_GROUND_END;
            hwGroundLight();
            REG16(R_MBRIGHT_A) = 0;
            REG16(R_POWCNT1) = (uint16_t)(REG16(R_POWCNT1) | 0x8000u);
        } else if (!hwMotion.step) hwMotion.step = 1u;
        if (hwMotion.home & HOME_MAIN) hwMainOut(ps, W, HW_SWAP_IN, 1u << p);
        if (seen & HOME_SUB) hwSubOut(ps, W, HW_SWAP_IN, hwMotion.ground, p);
    }
    for (unsigned k = 0; k < 9u; ++k) if (k != p && (hwMotion.home >> k & 1u)) hwBankMove(ps, k, HW_SWAP_IN);   /* (not the sprites' own, while they are seen) */
    if (seen) {
        while (hwMotion.step < HW_GROUND_END) hwBlank(ps);
        hwPhotoSprites(plan);
        HW_PAL_A[0] = hwMotion.ground;
        REG8(0x04000200u + hwBank[q].reg) = (uint8_t)plan->blockWord;
        hwPoll(ps);
        hwBlank(ps);                                           /* the photo is Home's sprites from this frame on */
        REG32(HW_ENGINE(0)) = HGA_HW_DISPCNT_ENTRY;
        REG16(R_MBRIGHT_B) = 0;
        REG16(R_POWCNT1) = (uint16_t)(REG16(R_POWCNT1) & ~0x8000u);
        hwMotion.main = true;
        hwGroundLight();
    }
    REG32(HW_ENGINE(1)) = plan->dispcnt;
    if (hwMotion.home & HOME_ROWS) hwMove(ps, rb, lcdcP, HGA_FRAME_BYTES, HW_SWAP_IN);
    hwBankMove(ps, p, HW_SWAP_IN);
    hwMotion.home = hwTurns = 0;
    hwRearmLive = false;
}
#endif

#ifdef HSV_KEPT
static void keptPoll(void *ps) { hwPoll(ps); }
#endif

#if HOME_HOP
_Static_assert(offsetof(HsvState, keptWin) + sizeof(Range) * 2u - offsetof(HsvState, asideCopy) == 4u * HOP_KEPT_WORDS && KEPT_ASIDE == 1, "what goes over a hop with a kept Home");
/* A TRIAL (sv_hop.c, home_hop.h): true when a game has come from the card in here: S and all the rest are that game's, in the visit in
 * which it was written, and its way back to the game follows. The card store holds nothing of it; a Home that has put itself aside is this game's now. */
HOP_SMALL static uint32_t hopHere(HsvState *S, const HsvCe9Link *ce9, uint32_t code)
{
    const HopCode *hop = (const HopCode *)HOP_CODE_AT;
    uint32_t mode;
    const bool goes = hopGoes();
    if (SV_SOFT || !ce9->cacheSlots || !hopLook() || !(mode = hop->wants(code))) {
        if (goes) REG16(R_MBRIGHT_A) = REG16(R_MBRIGHT_B) = HGA_HW_BRIGHT_BLACK;        /* (hwCollect left them) */
        hopEnd();
        return 0;
    }
    const uint32_t *kept = S->keptState == KEPT_ASIDE ? S->asideCopy : NULL;
    S->keptState = KEPT_NONE;
    S->photoBack = 0;
    mathSave(S);
    /* (its 4 MB have come by now, two seconds; this page is the other game's soon) */
    if (hopComes()) ((volatile HopBox *)UNCACHED(HOP_BOX_AT))->asked |= ((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->keys.powerTaps;
    const uint32_t how = hop->go(mode, S->dtcmVisit, kept);           /* (2: `mode` is what it was when that game left) */
    if (!how) { hopEnd(); mathRestore(S); hopLeft = mode == HOP_MODE_LEAVE; return 0; }
    hsvDtcmAt(S->dtcmVisit);
    hsvMpuLoadTable(svMpu);
    S->keptState = hop->come(S->dtcmVisit, &S->mbA, ce9, (uint32_t (*)[4])S->dma, S->asideCopy);
    /* Its own display status: until here the word stands as the game that left had it. One left in a moment without the blank's interrupt (the maker's
     * library switches it off for some lines while it changes a handler) gave that to the next, which then never saw another picture begin: it stood still, its music went on (seen on a DSi, 29 Dec 2026). */
    REG16(R_DISPSTAT) = (uint16_t)S->dispstat;
    const uint32_t asked = ((const volatile HopBox *)UNCACHED(HOP_BOX_AT))->asked;
    hopEnd();
    mathRestore(S);
    volatile HsvTimerPhase9 *H = htp9Rec();                    /* its timers as numbers (HsvTimers9): ce9 starts them, the old way */
    H->state = HSV_TP9_NONE;
    H->mode = HSV_TP_MODE_LEGACY;
    ((volatile HsvTimers9 *)(HSV_LINK_BASE + HSV_TIMERS9_OFFSET))->frozen = 1;      /* also those it left with on their exact phase: else its clock and its alarm stand for ever */
    return how != 2u && mode == HOP_MODE_LEAVE ? 0u : asked ? 2u : 1u;
}
#endif
#if HOME_HOP
HW_ONCE                                       /* (once a visit, and the room is wanted) */
#else
__attribute__((noinline, optimize("Os")))
#endif
static void session(HsvState *S, const HsvCe9Link *ce9)
{
    const HomeGuestHeader *g = (const HomeGuestHeader *)HGA_GUEST_BASE;
    volatile HsvPresentState *ps = PS;

    /* freeze: the controller's IRQs and the game's timers; the pictures stay */
    feedbackRefresh(S);
    S->ime = REG32(R_IME);
    REG32(R_IME) = 0;
    S->ie = REG32(R_IE);
    S->ifEntry = REG32(R_IF);
#if HOME_PREPARE
    /* the picture just shown, from the block the game captured it into: from here on that word counts as the game's */
    if (S->turnA) REG32(HW_ENGINE(0)) = (2u << 16) | (((REG32(R_DISPCAPCNT) >> 16) & 3u) << 18);
    /* the hidden visit's colour at once: before a first blank's visit the game has layers on, and getting everything
     * aside takes a picture or two (hwEnter writes it again) */
    if (S->hidden) {
        REG16(R_MBRIGHT_A) = (uint16_t)S->hold[0];
        REG16(R_MBRIGHT_B) = (uint16_t)S->hold[1];
    }
#endif

    /* CP15: the game's was kept by hsvMain before the supervisor map went in
     * (reading it here would record our own map as the game's); the maps are
     * built again now that validate() planned the guest's write window */
    mapsBuild(S, g);
    hsvMpuLoadTable(svMpu);

    holesSave(S);                        /* the game's own bytes in the guest area, before its first write */
#if HOME_HOP
    bool turned = false;                 /* a second tap on the way back has turned round (hwTurnBack): no instruction of the game's has run, and all is as at Home's call before */
again:
#else
    const bool turned = false;
#endif
#if HOME_HARDWARE
    /* 2.6: is a guest kept in memory, and does it still stand? Then this visit goes on in it. */
    const HomeGuestKeep *keep = hwKeep(S, g);
    S->turnTaken = keep ? ((keep->photo[0].blockWord >> 8) & 15u) | 0xF0u : 0u;   /* (main engine below: the picture is painted, no block is captured into) */
    S->keepOffer = keep && keep->goOn;
    S->keptGo = 0;
    S->keptDropWhy = 0;
    S->sumDue = 0;
    S->motion = g->abiMinor >= 7u;
    if (S->keptState == KEPT_ASIDE) {
        if (!turned) holesKeptMove(S, true);
        const uint32_t w = hwKeptCheck(S, keep);
        if (w == KW_OK) { S->keptGo = 1; S->keptCalls++; }
        else hwKeptDrop(S, w);
    }
    S->keptState = KEPT_NONE;
#endif

    /* present()/dispatcher state, in the guest area */
    uint32_t rank;
    memset((void *)ps, 0, sizeof(*ps));
    ps->gfBank = 0xFFFFFFFFu;
    gfRow = 0;
    ps->guestIrq = g->irqEntry;
#if HOME_HARDWARE
    /* the visit's record from the first step on (not from the boot block's build): a visit that stops
     * half-way says where. Through the uncached alias; nothing writes it through the cache before the guest. */
    {
        volatile uint32_t *rec = HW_REC;
        for (unsigned i = 0; i < 128; ++i) rec[i] = 0;
        if (ce9->ndsHeader) for (unsigned j = 0; j < 4; ++j) rec[3] |= (uint32_t)ce9->ndsHeader[12 + j] << (8 * j);
        rec[4] = S->sessions + 1u;
        hgmStep(rec, HGM_TAP_LINES, 10, S->requestLine);   /* the tenth half: the line of the request */
        hgmStep(rec, HGM_TAP_LINES, 3, hwSince());          /* admitted (straight into the record: nobody else writes it yet) */
    }
#endif
    if (!turned) dmaSurvey(S, ps);
    /* In the press VBlank, the paused game's raster DMAs restart for the frame
     * after the press (its own picture, the one the capture takes): a
     * game that re-arms them from its main loop has not done it yet. Doing it
     * again after the game's own VBlank handler did is harmless. */
    if (REG16(R_VCOUNT) >= 192u) { dmaRearmAll(ps); S->entryRearms++; }

    /* the capture of the frame after the press (before anything slow); the
     * present() bank (never the capture bank); then (at 133 MHz since
     * hsvMain's admission) either the capture bank's rows saved ahead of the
     * capture beam, or, when the game's picture is not captured, the guest's
     * first frame put up now (2.2) */
    const bool hw = !SV_SOFT;
    S->firstFrameShown = 0;
    S->firstFrameLine = S->firstFrameLines = 0;
    if (!hw) {
        captureSetup(S, ps);
        ps->bank = (uint32_t)bankChoose(&rank, ps->gfBank <= 3u ? (int)ps->gfBank : -1);
        S->bank = ps->bank;
        S->bankRank = rank;
        if (ps->gfBank <= 3u) captureBackup(S);
        else if (g->abiMinor >= 2u && g->firstFrame) firstFrameTakeover(S, g);
    }
#if HOME_HARDWARE
    else {
        /* no capture, no bank, no first frame: the guest draws for itself */
        rank = 0;
        S->bank = S->bankRank = 0;
        S->gfWhy = HGA_GF_DISPLAY_MODE;
        /* 2.6: a guest that takes a photo gets it as rows in its own memory, which is card-store memory until
         * the store has let go of it: so the store's step comes first for it (the game's picture stays up) */
        if (keep && keep->rows) cacheAtEntry(S, ce9, false);
#ifdef HSV_KEPT
        hwPage.state = keep && keep->rows && (g->flags & HGA_GUEST_F_PAGE) && ((const KprBox *)KPR_BOX)->page ? PAGE_COMES : PAGE_NONE;
        hwPressed[0] = 0;
#endif
        if (turned) {}
        else if (guardBegin(S, ps, g)) hwEnter(S, ps, keep);
        else {                                                 /* no visit: nothing is put aside, the game goes on; */
            S->photoBank = HW_PHOTO_NONE;                      /* and nothing an earlier one left counts as aside */
            HWW->magic = HWW->kept = HWW->flags = 0;
        }
    }
#endif

    /* the card cache (2.2): the hottest card data out of the slots this
     * session can write, then those slots emptied */
#if HOME_HARDWARE
    if (!(hw && keep && keep->rows))
#endif
    cacheAtEntry(S, ce9, ps->gfBank <= 3u);

    mathSave(S);
    S->dispstat = REG16(R_DISPSTAT);
    S->powcnt1 = REG16(R_POWCNT1);
    HomeGuestBoot *boot = bootBuild(S, g, ce9);
    if (hw) {                            /* homeGuestAbi.h section 6c */
        /* (the very rule by which the ARM7 takes a Close; it stands still while the game is held) */
#ifdef HOME_SWITCH
        if (S->sessionMutex && S->saveAge == 0xFFFFFFFFu && !S->hidden) boot->flags |= HGA_BOOT_STAYS;
#endif
        boot->flags |= HGA_BOOT_GROWS;
        boot->flags |= HGA_BOOT_HARDWARE | HGA_BOOT_PAPER | ((g->flags & HGA_GUEST_F_LID_SLEEP) ? HGA_BOOT_LID_SLEEP : 0u) |
                       (S->keepOffer ? HGA_BOOT_KEEP : 0u) | (S->keptGo ? HGA_BOOT_KEPT : 0u);
        boot->present = boot->present2 = 0;
        boot->fbAddress = 0;
        boot->displayFlags &= ~HGA_DISP_PRESENT2;
        boot->gameFrameWhy = S->photoWhy;
        if (S->photoBank != HW_PHOTO_NONE) {                   /* 2.6: the photo stands as the guest's sprites */
            boot->flags |= HGA_BOOT_PHOTO;
            boot->gameFrameBank = S->photoCase;
            boot->gameFrame = keep->photo[S->photoCase].pieces;
            if (hwLower) boot->displayFlags |= HGA_DISP_LOWER;
#ifndef HSV_KEPT
            if ((HWW->powcnt1 & 0x8000u) && !hwDims(S->mbB) && hsvTopTable()) { boot->lower = (uint32_t)hsvLower; boot->displayFlags |= HGA_DISP_PAINTS; }
#endif
        }
        if (S->hidden) boot->flags |= HGA_BOOT_PREPARE | (S->stands ? HGA_BOOT_STANDS : 0u);   /* 2.7 */
        if (HWW->flags & HW_F_SV_SCROLL) {                     /* the supervisor has read them: always with a photo and before a game */
            boot->flags |= HGA_BOOT_SCROLL;
            for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) boot->gameScroll[i] = HWW->scroll[i];
        }
    }

    const uint32_t dtcm = S->dtcmVisit & 0xFFFFF000u;
    volatile uint32_t *vec = (volatile uint32_t *)(dtcm + 0x3FFCu);
    volatile uint32_t *chk = (volatile uint32_t *)(dtcm + 0x3FF8u);
    S->irqVecGame = *vec;
    S->irqChkGame = *chk;
    REG32(R_IE) = 0;
    if (g->irqEntry) *vec = (uint32_t)hsvIrqTail;
    S->guestFlags = g->flags;

    /* the fault catcher: the NDS BIOS debug vector, only while the guest runs;
     * the page it is in, as the game had it (2.2) */
    volatile uint32_t *dbg = (volatile uint32_t *)HSV_BIOS_DEBUG_SAVE;
    for (unsigned i = 0; i < 8; ++i) S->biosDebug[i] = dbg[i];
    biosPageSave();
    dbg[7] = (uint32_t)hsvFaultCatch;                        /* 0x027FFD9C */

    /* the SD service (2.2) */
    sdOpen(S);

    /* the guest is called only once the first frame the supervisor put up is
     * on the screen (a present() in the same VBlank would replace it unseen) */
    if (S->firstFrameShown) {
        const uint32_t w = REG16(R_VCOUNT);
        while (REG16(R_VCOUNT) >= 192u) {}
        S->guestWaitLines = linesSince(w);
    } else {
        S->guestWaitLines = 0;
    }

#if HOME_HARDWARE
    if (hw) guardEnd(S, ps);             /* the rest of the look at the image, while the photo goes on */
#if HOME_HOP
    if (!SV_SOFT && ce9->cacheSlots) hopAhead(S->hidden, S->hidden | S->stands, S->keepOffer ? ce9 : NULL);   /* (from here on the look has given the second processor's word back) */
    if (!S->hidden) hopMay(S->sessionMutex && S->saveAge >= 60u);
#endif
#ifdef HSV_KEPT
    if (!((KprBox *)KPR_BOX)->rest(keptPoll, (void *)ps)) S->guard = HSG_DAMAGED;   /* what is left of that (home_keeper.h) */
#endif
#endif
#if HOME_TIMER_PHASE && !defined(HSV_KEPT)
    htp9Measure(S);                      /* the ARM9's running timers at the pause instant, then stopped */
#endif
#if HOME_HARDWARE
    if (hw) hwPoll(ps);
#endif
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
    audioBegin(S->lastSeq);
#endif
    musicMeasure(S);
    const bool music = (g->flags & HGA_GUEST_F_MUSIC) && !S->hidden && musicOpen(S, boot);
#if HOME_HARDWARE
    closedGame = 0;
    if (hw) {                            /* the forced return counts POWER taps from here */
        hwMarkLate(8);                   /* (its sound path is open, or refused) */
        const volatile HomeGuestKeys *k = &((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->keys;
        ps->hwTaps0 = k->powerTaps;
        ps->hwAsked = ps->hwAskFrames = ps->hwForced = ps->hwClosed = 0;
        ps->hwForce = S->hidden ? 4u : ((g->flags & HGA_GUEST_F_LID_SLEEP) ? 3u : 1u) | (boot->flags & HGA_BOOT_STAYS ? 8u : 0u);
        ps->hwAskAt = ((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->a7p.statusFrames;
        /* no display interrupt from before is pending when the guest switches its own on: its first
         * vertical-blank interrupt is a vertical blank. (The game's flags are put right at the release,
         * as after any session.) */
        REG32(R_IF) = 7u;
        hwMarkLate(9);                   /* the guest is called */
        hwPoll(ps);                      /* 2.7: the photo's last step here; the guest shows the next */
#ifdef HSV_KEPT
        while (hwPage.state == PAGE_RISES) hwBlank(ps);
        if (hwPage.state == PAGE_STANDS) {                     /* 2.9 */
            boot->flags |= HGA_BOOT_PAGE;
            for (unsigned i = 0; i <= HGA_PAGE_KEYS; ++i) boot->pageKeys[i] = hwPressed[i];
        }
#endif
        boot->photoShrink = hwMotion.shrink ? (uint16_t)hwMotion.p : 0u;
        hwMotion.on = false;
        hwMotion.shrink = NULL;
    }
#endif
    S->guestCallLine = REG16(R_VCOUNT);
#if HOME_HARDWARE
    if (hw && S->guard == HSG_DAMAGED) S->exitCode = HGA_EXIT_DAMAGED;
#if HOME_HOP
    /* The game that was started comes out of its place: Home gets ready meanwhile, as before any game, and stays over the hop. Not under two finished
     * pictures (0still.bin): the second one lies where Home draws. */
    else if ((S->stands & STILL_TWO) || HOP_OFF) S->exitCode = HGA_EXIT_RESUME;
#endif
    else {
        const uint32_t pen = g->pen7;                          /* its reader of the pen: from here until it is back */
        if (!S->stands && !S->hidden && pen - HGA_GUEST_BASE < g->imageBytes) penLend(pen);
        S->exitCode = hsvCallGuest(S->keptGo ? keep->goOn : g->entry, boot, guestMpu, svMpu);
        penLend(0);                                            /* (more than a picture before the image is the game's again, or another's) */
    }
#else
    S->exitCode = hsvCallGuest(g->entry, boot, guestMpu, svMpu);
#endif
    ps->hwForce = 0;
#if HOME_HOP
    /* POWER is held. Once another game has been chosen the change goes on, for the running one is on its way to the card: the hop switches off (ce7 hopAsksOff). */
    const bool ends = HOP_OFF != 0 && !hopGoes(), waits = ends && !S->hidden && !hopComes() && !closedGame && S->sessionMutex && S->saveAge >= 60u &&
                       hopKeep(keep && S->photoBank != HW_PHOTO_NONE && hwInWindow(S, keep->rows - 0x8000u, 0x8000u + HGA_FRAME_BYTES) ? keep->rows : 0u);
    hopStill();
#endif
#if HOME_HARDWARE
    const bool closed = closedGame != 0;                     /* HGA_BOOT_STAYS: the game is not to come back, however this ended */
    const uint32_t ended = S->exitCode;                        /* (what the visit's record says) */
    if (closed && ended != HGA_EXIT_SWITCH && ended != HGA_EXIT_CLOSE) {
        REG16(R_MBRIGHT_A) = REG16(R_MBRIGHT_B) = HSV_HW_WHITE;   /* it was stopped with its picture up: from white into the menu's ground (endHold) */
        S->exitCode = HGA_EXIT_CLOSE;
    }
    if (hw) hwRet(1);                    /* the guest returned (or was stopped) */
#else
    const bool closed = false;
#endif
    if (music) musicClose();
#if HOME_TIMER_PHASE && !defined(HSV_KEPT)
    htp9AfterGuest();                    /* TM2/TM3 are the game's again */
#endif
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
    audioFinish(S->lastSeq);
#endif

#if HOME_HARDWARE && defined(HOME_SWITCH)
    if (closed) endCard();
#endif
    sdClose();
#if HOME_HARDWARE
    if (hw) { hwRet(2); hwAsideTake(S, keep, boot); hwCollect(S, boot); }   /* its sound and card service are closed */
#endif
    // The guest has stopped. Seal a single fixed-size observation before
    // any cache refill, hand-back deadline or confirmed reset can begin.
    if (S->sessionMutex && S->lastSeq) {
        volatile uint32_t *rec = (volatile uint32_t *)UNCACHED(HGT_REPORT);
        const volatile HsvLink *view = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
        HsvLink *link = hsvLink();
        rec[3] = 0;
        if (ce9->ndsHeader) for (unsigned j=0;j<4;j++)
            rec[3] |= (uint32_t)ce9->ndsHeader[12+j] << (8*j);
        rec[4] = S->sessions+1;
#if HOME_HARDWARE
        rec[5] = ended;
#else
        rec[5] = S->exitCode;
#endif
        rec[6] = boot->flags;
        rec[7] = boot->displayFlags;
        rec[8] = boot->gameFrameWhy;
        rec[9] = S->saveAge;
        rec[77] = musicStatus;
#if HOME_SOUND_TEST
        /* The supervisor's test words, in six words that only the test
         * program leaves free. Its own counts are in words 16 to 76 already
         * (the map change at its return cleaned the data cache). */
        for (unsigned i=0;i<MT_COUNT;i++) rec[80+i]=musicTest[i];
#endif
        for (unsigned i=0;i<MC_COUNT;i++) rec[86+i]=musicLog[i];
        rec[106]=boot->gameFrameBank;
        rec[107]=boot->fbBank;
        rec[108]=boot->report.heapHighWater;
        rec[109]=boot->report.allocFailures;
        rec[110]=0x00270003u;
        rec[111]=musicFinalCursor;
        /* the bulk copy rates of this visit: card-cache blocks moved at entry
         * and the lines that took, the block size, and present()'s first and
         * slowest whole-picture copies in lines */
        rec[114]=S->evacMoved;
        rec[115]=S->evacLines;
        rec[116]=ps->copyLinesFirst;
        rec[117]=ps->copyLinesMax;
        rec[118]=ce9->cacheBlockSize;
        rec[119]=musicResetLog;
#if HOME_HARDWARE
        if (hw) {                        /* (such a guest has no present(): its words) the top screen's picture: TOP_*, the watch, the lines painted */
            HsvWatch *w = hsvTopTable() ? hsvTopTable()->state : NULL;
            rec[107] = S->topWay | (S->topLines > 0xFFFFu ? 0xFFFFu : S->topLines) << 16;
            rec[116] = S->topDetail;
            rec[106] = w ? hsvLinesStacks(w) : 0u;   /* the deepest use of its stacks */
            if (w) {
                rec[107] |= w->on << 4 | w->why << 5 | (w->stands > 7u ? 7u : w->stands) << 9 | (w->tries > 15u ? 15u : w->tries) << 12;
                rec[117] = (w->count > 0xFFFFFFu ? 0xFFFFFFu : w->count) | (w->lost > 15u ? 15u : w->lost) << 24 | (w->undone > 15u ? 15u : w->undone) << 28;
            }
        }
#endif
        rec[120]=S->recordAckTimeouts | (uint32_t)((const volatile HsvHud *)UNCACHED(HSV_LINK_BASE + HSV_HUD_OFFSET))->soundDown << 24;   /* (home_hud.h) */   /* earlier visits of this game: this record was sealed first */
        /* the ARM9's interrupt flags as the paused game left them and as they
         * stand now, before any Close or Switch is accepted (bit 16 sync,
         * 17 send queue empty, 18 receive queue) */
        rec[121]=S->ifEntry;
        rec[122]=REG32(R_IF);
#if HOME_HARDWARE
        if (hw) {
            /* words 16 to 29: the guest's own counters; 32 to 45: the hand-over (the copy back is not
             * done yet: the high half of word 34 is the earlier visit's) */
            const HsvHwWords *W = HWW;
            for (unsigned i = 0; i < 14; ++i) rec[16 + i] = W->counters[i];
            rec[32] = 0x31415748u;
            rec[33] = W->flags | ((W->said & 0xFFu) << 8) | (W->dmaStopped << 16) | (W->dmaOther << 20);
            rec[34] = W->linesOut | (W->linesBackPrev << 16);
            rec[35] = (uint32_t)W->scroll[0] | ((uint32_t)W->scroll[1] << 16);
            rec[36] = (uint32_t)W->scroll[2] | ((uint32_t)W->scroll[3] << 16);
            rec[37] = W->dispcnt[0];
            rec[38] = W->dispcnt[1];
            rec[39] = (uint32_t)W->vramcnt[0] | ((uint32_t)W->vramcnt[1] << 8) | ((uint32_t)W->vramcnt[2] << 16) | ((uint32_t)W->vramcnt[3] << 24);
            rec[40] = (uint32_t)W->vramcnt[4] | ((uint32_t)W->vramcnt[5] << 8) | ((uint32_t)W->vramcnt[6] << 16) | ((uint32_t)W->vramcnt[7] << 24);
            rec[41] = (uint32_t)W->vramcnt[8] | ((uint32_t)W->powcnt1 << 16);
            rec[42] = W->dispcntGuest[0];
            rec[43] = W->dispcntGuest[1];
            rec[44] = W->visits | (W->notExact << 16);
            rec[45] = ps->hwAsked | (ps->hwAskFrames << 8) | (ps->hwForced << 24);
            /* 2.6, the kept guest: the card store's split as this visit found it (the blocks the game had / all
             * of them; 0 = never split), and why a guest was not kept or was dropped (KW_*), the calls that went
             * on in a kept guest, the kept guests dropped */
            rec[46] = S->storeAll ? (S->storeAtTap & 0xFFFFu) | (S->storeAll << 16) : 0u;
            /* in play before this tap (HOME_PLAY_COUNTS=1): the card reads the store did not hold, the longest of
             * them, and the frames they were counted over: the game's own count of frames, which every game's
             * system keeps 0x1C4 below its header copy and which stands still while the game is held */
            bool played = false;
            if (ce9->playCounts && ce9->ndsHeader) {
                const uint32_t frame = *(const volatile uint32_t *)UNCACHED((uint32_t)ce9->ndsHeader - 0x1C4u);   /* the second processor writes it */
                rec[HGM_AT + HGM_PLAY_READS] = ce9->playCounts[0];
                rec[HGM_AT + HGM_PLAY_LONGEST] = ce9->playCounts[1];
                rec[HGM_AT + HGM_PLAY_FRAMES] = frame - S->playFrameAt;
                ce9->playCounts[0] = 0;
                ce9->playCounts[1] = 0;
                S->playFrameAt = frame;
                played = true;
            }
            /* bits 24-31, the photo: 24-26 its block + 1 (0 none), 27 the plan, 28 the photo's way back, 29-31 why none (HGA_GF_*) */
            rec[47] = (S->keptWhy & 0xFu) | ((S->keptDropWhy & 0xFu) << 4) | ((S->keptCalls & 0xFFu) << 8) | ((S->keptDrops & 0xFFu) << 16) |
                      ((S->photoBank != HW_PHOTO_NONE ? S->photoBank + 1u : 0u) << 24) | ((S->photoCase & 1u) << 27) |
                      ((S->photoBack & 1u) << 28) | ((S->photoWhy & 7u) << 29);
            uint32_t steps = rec[HGM_AT + HGM_STEPS];
            if (steps & HGM_F_BEGUN_ON_CARD) {
                steps = (steps & ~HGM_F_BEGUN_ON_CARD) | HGM_F_BEGUN_ASKED;
                /* written and read back by the second processor (it answers only then) */
                if (((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->romAns.pad[4] == S->lastSeq)
                    steps |= HGM_F_BEGUN_SEEN;
            }
            if (S->exitCode & 0x80000000u) steps |= HGM_F_FORCED;   /* a fault or the forced return */
            if (played) steps |= HGM_F_PLAY_COUNTS;
            if (S->keptGo) steps |= HGM_F_KEPT;
            if (S->keptState == KEPT_ASIDE) steps |= HGM_F_ASIDE;
            if (S->photoBank != HW_PHOTO_NONE) steps |= HGM_F_PHOTO;
            if (S->hidden) steps |= HGM_F_HIDDEN | (ps->hwAsked ? HGM_F_TAPPED : 0u);
            if (S->guard == HSG_MENDED) steps |= HGM_F_MENDED;
            if (S->guard == HSG_DAMAGED) steps |= HGM_F_DAMAGED;
            rec[HGM_AT + HGM_STEPS] = steps;
        }
#endif
        link->a9.pad[1]=S->lastSeq;
        hsvDcCleanLine(&link->a9);
        /* The ARM7 writes the record between two rounds of its service loop.
         * Give it HSV_RECORD_ACK_FRAMES whole frames, then go on exactly as
         * if it had left its serving state: it serves one request at a time,
         * so whatever is asked of it next simply follows the write. */
        uint32_t ackLast=REG16(R_VCOUNT), ackFrames=0;
        while (view->romAns.pad[1]!=S->lastSeq && view->a7.phase==HSV_A7_SERVING &&
               view->a7.seq==S->lastSeq) {
            const uint32_t v=REG16(R_VCOUNT);
            if (v<ackLast && ++ackFrames>=HSV_RECORD_ACK_FRAMES) { S->recordAckTimeouts++; break; }
            ackLast=v;
        }
        link->a9.pad[1]=0;
        hsvDcCleanLine(&link->a9);
    }
    for (unsigned i = 0; i < 8; ++i) dbg[i] = S->biosDebug[i];
    biosPageRepair(S);
    if (S->exitCode == HGA_EXIT_FAULT) {
        const volatile HsvFaultRecord *f = (const volatile HsvFaultRecord *)HSV_RES_FAULT;
        const uint32_t exc = f->excCpsr & 0x1Fu, thumb = f->spsr & 0x20u;
        S->faults++;
        S->faultLr = f->excLr;
        S->faultPc = exc == 0x17u ? f->excLr - 8u : f->excLr - (thumb ? 2u : 4u);   /* data abort / undefined */
        S->faultPsr = exc | ((f->spsr & 0x1Fu) << 8) | (thumb ? (1u << 13) : 0u);
    }
    S->prevExitCode = S->exitCode;
    S->prevFaultPc = S->exitCode == HGA_EXIT_FAULT ? S->faultPc : 0u;
    S->prevFaultPsr = S->exitCode == HGA_EXIT_FAULT ? S->faultPsr : 0u;

    /* back: supervisor map, calling mode, CPSR I/F set, IME 0 */
    REG32(R_IE) = 0;
    hsvCp15Read(S->cp15AfterGuest);
    if (S->cp15AfterGuest[14] != S->dtcmVisit || S->cp15AfterGuest[15] != S->cp15Game[15]) S->tcmChanged++;
    if (S->exitCode != HGA_EXIT_RESUME && S->exitCode != HGA_EXIT_ASIDE) S->nonResumeExits++;
    S->reportFrames = boot->report.framesShown;
    S->reportDetail = boot->report.exitDetail;
    S->presented = ps->presented;
    S->vblanks = ps->vblanks;
    S->copyLinesFirst = ps->copyLinesFirst;            /* present()'s figures: HSV_RES_* is lent memory, */
    S->copyLinesMax = ps->copyLinesMax;                /* which the game's card cache reuses after the session */
    S->badFrames = ps->badFrames;
    S->presentRearms = ps->presentRearms;
    S->gfWaits = ps->gfWaits;
    S->firstPresentLine = ps->firstCallLine;
    cacheAfterGuest(S, ce9, boot->report.writtenTop);
    *vec = S->irqVecGame;
    *chk = S->irqChkGame;
    mathRestore(S);
    REG16(R_DISPSTAT) = (uint16_t)S->dispstat;
    if (!closed) dmaRestoreFree(S);      /* never re-arm transfers into released RAM */

    /* Dispatch from a fixed record slot and trusted context, never authority
     * supplied by the guest's boot block. Only Close and Switch may
     * reach the ARM7 barrier. Never trust the guest to supply its own session. */
    char runningCode[4];
    for (unsigned i = 0; i < 4; ++i) runningCode[i] = ce9->ndsHeader ? (char)ce9->ndsHeader[0x0C + i] : 0;
    bool ready = false;
#ifdef HOME_SWITCH
    ready = S->exitCode == HGA_EXIT_CLOSE || S->exitCode == HGA_EXIT_SWITCH;
#endif
    /* 2.6: HGA_EXIT_ASIDE is a return to the game (what it keeps was settled by hwAsideTake) */
    HsvExitPlan plan = hsvExitPlan(S->exitCode == HGA_EXIT_ASIDE || S->hidden ? HGA_EXIT_RESUME : S->exitCode, (const HomeGuestExit *)HSV_RES_EXIT,
                                 ready, S->sessionMutex, S->saveAge,
                                 ce9->ndsHeader ? runningCode : NULL, S->sessions + 1u);
#if HOME_HARDWARE && defined(HOME_SWITCH)
    if (closed) endClosed(&plan);
#endif
#if HOME_HOP
    /* A held POWER: no other game comes any more. (came: all of this is there again when this one comes back.) */
    const uint32_t came = waits || !ends ? hopHere(S, ce9, waits ? HGA_EXIT_SWITCH : plan.code) : 0u;      /* 2: and POWER was pressed on its way here: Home is to come */
    if (ends && !came) { HOP_OFF = 2; setPhase9(HSV_A9_KEPT); for (;;) {} }           /* the second processor switches the console off */
    if (came) { plan.code = HGA_EXIT_RESUME; plan.refuse = 0; S->exitCode = HGA_EXIT_RESUME; }
#endif
    switch (plan.code) {
        case HGA_EXIT_RESUME: break;
#ifdef HOME_SWITCH
        case HGA_EXIT_CLOSE:
        case HGA_EXIT_SWITCH:
#ifndef HOP_TEST_REFUSE
#define HOP_TEST_REFUSE 0
#endif
            if (HOP_TEST_REFUSE || !endDispatch(plan.code, closed)) {
#if HOME_HOP
                if (hopLeft) ((const HopCode *)HOP_CODE_AT)->back();
#endif
                plan.code = HGA_EXIT_RESUME;
                plan.refuse = HGA_XR_SWITCH;
            }
            break;
#endif
        default: plan.code = HGA_EXIT_RESUME; plan.refuse = HGA_XR_UNSUPPORTED; break;
    }
    S->prevRefuse = plan.refuse;
    S->resolvedExit = plan.code;
    /* Refill only a resolved resume, including refused exits and faults. */
#ifndef HSV_KEPT
    if (plan.code == HGA_EXIT_RESUME) cacheRefill(S, ce9);
#endif
#if HOME_HARDWARE
    /* the blocks a guest put aside gives back to the game's card store while the game plays */
    if (hw && S->keptState == KEPT_ASIDE) {
        const HomeGuestAside *a = (const HomeGuestAside *)S->asideCopy;
        if (a->giveEnd) storeSplit(S, ce9, a->giveStart, a->giveEnd);
    }
    /* A hardware session that goes back to the game: the game's picture up again (the card cache's work
     * above ran behind the black); from here on this is a session that never took a screen. */
#if HOME_HOP
    if (hw && plan.code == HGA_EXIT_RESUME && S->photoBack && hwCatch(S, ps, hwLeavePhoto, &hwCaught)) {
        volatile HsvLink *l = (volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
        const uint32_t taps = l->keys.powerTaps;
        hwTurnBack(ps, keep);
        l->keys.powerTaps -= taps;           /* Home counts from its visit's start: these two are answered, a third since is not */
        volatile HsvLinkRomAns *a = &l->romAns;
        l->keys.reserved[0] = 1u;            /* open the choice */
        if (a->pad[1] == S->lastSeq) a->pad[1] = a->pad[2] = a->pad[3] = 0;   /* its route is back and its record written: both once more */
        S->sessions++;
        turned = true;
        goto again;
    }
    if (hw && plan.code == HGA_EXIT_RESUME && !S->photoBack) hwLeave(S, ps);
#else
    if (hw && plan.code == HGA_EXIT_RESUME) { if (S->photoBack) hwLeavePhoto(S, ps); else hwLeave(S, ps); }
#endif
#endif
    if (!S->hidden) waitNewKeysUp(S);    /* (the hidden visit was given no key) */
#if HOME_HARDWARE
    if (hw && plan.code == HGA_EXIT_RESUME) hwRet(6);          /* the keys are up: the release follows */
#endif

#ifdef HSV_KEPT
    /* the program's picture is up; its memory comes back next, and the resident part lets it go on */
    S->sessions++;
#if HOME_HARDWARE
    {   /* What another tap on POWER means now, for the resident part (its powerArmed and the three after it, as one word). Right after the tap that led out
         * of Home it is the second of two, and Home is to open the choice (homeGuestAbi.h HGA_HW_REPORT_HOME), as over a DS game; it may have come already.
         * After any other end it is nobody's for 12 pictures. */
        volatile HsvLink *const L = hsvLink(); const uint32_t said = hw && !S->hidden ? HWW->said : 0u;
        L->a9.pad[2] = said & HGA_HW_REPORT_HOME ? (uint32_t)(HGA_AGAIN_FRAMES - 12u) << 24 | 1u << 16 | (L->keys.powerTaps != said >> 16 ? HSV_POWER_AGAIN << 8 : 0u) | HSV_POWER_AGAIN | 1u
                                                 : 12u << 24 | (uint32_t)L->a7p.powerAllowed << 16 | (L->a7p.powerArmed & 1u);
    }
#endif
    clockDown(S);
    setPhase9(HSV_A9_KEPT);
    hsvCp15RestoreGame(S->cp15Game);
    return;
#endif
#if HOME_HARDWARE
    /* 2.7, after a hidden visit: 2, and 1 more when somebody asked for Home meanwhile (the second processor asks again
     * when it leaves, also for a Power tap it counted since). Before the hand-back: its early GO (exitSignal) already
     * lets the second processor leave, and the phase carries this word out with it. */
#if HOME_HOP
    /* and after one that was seen: from where it was left, by which tap (HGA_HW_REPORT_*) */
    hsvLink()->a9.pad[2] = came == 2u ? 3u : S->hidden ? 2u + (ps->hwAsked != 0) : hw && (HWW->said & (HGA_HW_REPORT_HOME | HGA_HW_REPORT_CHOICE)) ? HWW->said & ~3u : 0u;
#else
    hsvLink()->a9.pad[2] = S->hidden ? 2u + (ps->hwAsked != 0) : 0u;
#endif
#endif

    /* the guest's last frame stays up one more frame (R) while the bank is
     * restored; the ARM7 is told during R that it may leave on its line */
    if (SV_SOFT && ps->switched) displayHandBackRows(S);
    else handBackNoTakeover(S);

    /* start of R's VBlank: the next frame is the game's own */
    if (SV_SOFT && ps->switched) displayHandBackSwitch();
    present2HandBackSwitch();
    if (ps->dispcapSaved) REG32(R_DISPCAPCNT) = ps->dispcap;
    gfRestoreAll();
#if HOME_HARDWARE
    if (hsvLinesEnd((HsvRearm *)ps->rearm)) dmaRestoreFree(S);
#endif
    dmaRearmAll(ps);
    REG16(R_MBRIGHT_A) = (uint16_t)S->mbA;
    REG16(R_MBRIGHT_B) = (uint16_t)S->mbB;
    S->feedbackActive = 0;
    clockDown(S);
    setPhase9(HSV_A9_GO);                /* all the ARM7 can see is the game's: it may leave */
    S->goReadback = ((const volatile HsvLink *)UNCACHED(HSV_LINK_BASE))->a9.phase | ((uint32_t)REG16(R_VCOUNT) << 16);
    present2HandBackOam();               /* 2.3: engine B's OAM, still in R's VBlank */
#if HOME_HARDWARE
    if (S->keptState == KEPT_ASIDE) holesKeptMove(S, false);   /* a kept guest's bytes of those places wait in S */
#endif
    holesRestore(S);                     /* the guest area is not read again: the game's own bytes back */
#if HOME_HARDWARE
    guardGame(S);                        /* nor is the image */
#endif
#if HOME_TIMER_PHASE
    if (htp9Rec()->state == HSV_TP9_MEASURED) {
        /* the ARM9's timers on their exact phase: the D-cache is written back
         * first (the slow part of the CP15 hand-back), the MPU map and the
         * control register after the start edges */
        S->sessions++;
        HsvLink *L9 = hsvLink();
        L9->a9.sessions = S->sessions;
        hsvDcCleanLine(&L9->a9);
        htp9Prepare(S);                  /* normally done a frame ahead (the hand-back); here if not */
        htp9Resume(S);                   /* the game's CP15, IE and IME first, then the start edges */
        S->exitLine = REG16(R_VCOUNT);
        return;
    }
#endif
    hsvCp15RestoreGame(S->cp15Game);

#if HOME_TIMER_PHASE
    /* The ARM7 paused a little after the ARM9 (one pause point), so it
     * resumes a little after it too, on its own: GO stays set until it has
     * seen it (the next commit sets IN_SESSION). */
#else
    /* the ARM7 leaves its key service on its request line of R */
    waitArm7Left(S);
    setPhase9(HSV_A9_IDLE);
#endif

#if HOME_TIMER_PHASE
    if (!S->stands) stayForArm7Frame(S);
#endif
    /* the game's own line, its interrupt flags and its clock as at the pause */
    if (!S->stands) resumeAtEntryLine(S);
    turnBack(S);
    ifFixPeriodic(S);
    timerIfFix(S);                       /* on the stopped timers; ce9 starts them last thing */
    S->sessions++;
    HsvLink *L = hsvLink();
    L->a9.sessions = S->sessions;
    hsvDcCleanLine(&L->a9);
    S->ifExit = REG32(R_IF);
    REG32(R_IE) = S->ie;
    REG32(R_IME) = S->ime;
}

/* hsvSeal's loop (sv_start.s copies it into ITCM: nothing outside this function may be called or read by it). */
__attribute__((section(".text.hsvSealCore"), used)) uint32_t hsvSealCore(uint32_t *scratch)
{
    const uint32_t *image = (const uint32_t *)HGA_GUEST_BASE;
    return hsgSeal((HsvGuard *)HSG_ADDRESS, image, ((const HomeGuestHeader *)image)->imageBytes, scratch);
}

/* ---- the hidden visit (homeGuestAbi.h section 6e) ------------------------------
 * The bootloader leaves a request pending that nobody asked for (HsvA7Private.pmMode says which a request is). It is
 * taken at the first vertical blank in which BOTH screens show nothing but black or white, as they do again and again
 * while a game starts: the visit then holds just that, and no picture of the game's is ever covered. A tap before it
 * makes the same request a real one; so does a game that never comes to such a moment in the time allowed.
 * And at the first vertical blank a game takes at all: it switched its layers on a few lines ago, the launch's white is
 * what the screens have shown until now, and white is what they go on showing. Some games (Pac'n Roll, Jump Super
 * Stars) have no other: black they show only with their layers on, which the registers cannot tell from a picture. */
#if HOME_PREPARE
#define HW_HIDDEN_FRAMES 1800u          /* so long it waits for such a moment */
#define HW_HIDDEN_TRIES  120u           /* so often it may ask: a deferral counts 1, a refusal 15 */
#define HW_FIRST_FRAMES  30u            /* a first blank later than this: the game may have shown something without one */
HW_SMALL static uint32_t plainWord(unsigned e)   /* what this engine's screen shows, as a brightness word; 0: a picture */
{
    const uint32_t b = HW_ENGINE(e), cnt = REG32(b), bright = REG16(e ? R_MBRIGHT_B : R_MBRIGHT_A);
    const uint32_t mode = (bright >> 14) & 3u, shows = (cnt >> 16) & 3u;
    if (!shows || (shows == 1u && (cnt & 0x80u))) return HSV_HW_WHITE;    /* display off, forced blank: white whatever the brightness */
    if ((bright & 31u) >= 16u && (mode == 1u || mode == 2u)) return mode == 1u ? HSV_HW_WHITE : HGA_HW_BRIGHT_BLACK;
    if (shows != 1u || (cnt & 0x1F00u) || (REG16(b + 0x50u) & 0x80u)) return 0;
    const uint32_t backdrop = (e ? HW_PAL_B : HW_PAL_A)[0] & 0x7FFFu;      /* no layer: the backdrop alone */
    if (backdrop == 0u && (mode != 1u || !(bright & 31u))) return HGA_HW_BRIGHT_BLACK;
    if (backdrop == 0x7FFFu && (mode != 2u || !(bright & 31u))) return HSV_HW_WHITE;
    return 0;
}
HW_SMALL static bool hiddenMoment(HsvState *S)
{
    if (S->stands) { S->hold[0] = S->hold[1] = 0; return true; }   /* called at the very moment, by the scene whose picture it is */
    if ((REG16(R_POWCNT1) & 0x0203u) != 0x0203u) return false;
    S->hold[0] = plainWord(0);
    S->hold[1] = plainWord(1);
    if (S->firstBlank && !(S->hold[0] && S->hold[1])) S->hold[0] = S->hold[1] = HSV_HW_WHITE;
    return S->hold[0] && S->hold[1];
}
static bool asked(void)
{
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7p.pmMode);
    return (L->a7p.pmMode & HSV_PM_ASKED) != 0;
}
static bool hiddenOver(const HsvState *S)
{
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7x);
    return S->sessions || S->hiddenTries >= HW_HIDDEN_TRIES || L->a7x.waitFrames >= HW_HIDDEN_FRAMES;
}
/* A game that changes its top picture line by line itself (sv_lines.h) (sv_turn9.h) */
HW_SMALL static bool byLines(void) { const HsvTop *top = hsvTopTable(); return top && top->state->hot && !(REG16(R_POWCNT1) & 0x8000u); }
#include "sv_turn9.h"
static uint32_t pressMet;                                      /* the press (its number, the same through every deferral) that was looked at here, or that a read has waited for (letIn) */
#endif
/* Asked by ce9 at each interrupt a request waits, before anything is stopped (under the game's memory map). */
uint32_t hsvWanted(uint32_t back)
{
#if HOME_PREPARE
    HsvState *S = &hsvState;
    S->turnA = 0;
    if (asked()) {
        pressMet = hsvLink()->a7.seq - hsvLink()->a7.retries;  /* (ce9 has just read that line anew) */
        return pauseMoment(S, back);
    }
    if (REG16(R_VCOUNT) < 192u) return 0u;
    const bool over = hiddenOver(S);                           /* (reads the ARM7's line anew) */
    S->firstBlank = !S->blankSeen && hsvLink()->a7x.waitFrames < HW_FIRST_FRAMES;
    S->blankSeen = 1;
    return over || hiddenMoment(S);                            /* over: hsvMain ends the request */
#else
    (void)back;
    return 1u;
#endif
}

/* Before a card read (ce9, homeReadStart; the game's own memory map, stack and interrupts). A press is taken at the start of a vertical
 * blank, and never while a read is under way: a game that loads reads nearly all the time, and Home came by luck, up to eight pictures
 * late. So a read that is about to begin while a press waits lets that blank come first, one picture at the most. The interrupt itself
 * takes the press, as ever: Home opens in here, and the game's read begins when it has closed.
 * The game stands meanwhile and its sound does not. So it is done once for a press, and only when reads are what kept it out: a blank has
 * gone by and hsvWanted was not asked. Asked and put off, the press waits for something the game must do first (turnMoment: the exchange
 * of its screens), which it can not while it stands here. */
#define HW_READ_BLANKS 1u               /* so many blanks went by before a read waits */
HW_ONCE static bool pressWaits(void)
{
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7);
    return L->a7.phase == HSV_A7_REQUEST && asked();
}
HW_ONCE static void letIn(void)
{
    HsvLink *L = hsvLink();
    if (!pressWaits() || !(REG32(R_IME) & REG32(R_IE) & 1u) || !(REG16(R_DISPSTAT) & 8u)) return;     /* (the blank interrupts nothing) */
    hsvDcInvalidateLine(&L->a7x);
    const uint32_t press = L->a7.seq - L->a7.retries;
    if (press == pressMet || L->a7x.waitFrames < HW_READ_BLANKS) return;
    pressMet = press;
    while (REG16(R_VCOUNT) >= 192u && pressWaits()) {}         /* (this blank: the ARM7 may have yet to count it) */
    hsvDcInvalidateLine(&L->a7x);
    const uint32_t blanks = L->a7x.waitFrames;
    /* until it has counted the next, not until a line of that is seen here: the game's own blank handler may take all of it */
    while (pressWaits() && L->a7x.waitFrames == blanks) hsvDcInvalidateLine(&L->a7x);
}
HW_SMALL void hsvRead(uint32_t bits, uint32_t *entry)
{
    uint32_t psr;
    __asm__ volatile ("mrs %0, cpsr" : "=r"(psr));
    if ((psr & 0x9Fu) == 0x1Fu) letIn();                       /* (else it takes no interrupt) */
    const uint32_t watch = ((const HsvImageHeader *)HSV_BASE)->watch;
    if (watch) ((void (*)(uint32_t, uint32_t *))watch)(bits, entry);
}

/* ---- entry from hsvEnter ---------------------------------------------------- */
#ifdef HSV_KEPT
/* Called by the resident part (homekeeper/source9/k9_main.c): the request is committed, both processors are held, the
 * clocks are measured and stopped, this image and Home's stand in memory the program does not have now. Returns the way
 * the visit ended (HGA_EXIT_*), or HSV_KEPT_REFUSED | why with nothing changed. */
uint32_t hsvMain(const HsvCe9Link *ce9)
{
    HsvState *S = &hsvState;
    S->magic = HSV_STATE_MAGIC;
    S->version = 1;
    S->bytes = sizeof(*S);
    S->requestLine = S->entryLine = REG16(R_VCOUNT);
    S->entryMode = hsvCaller[10] & 0x1Fu;
    S->lastSeq = hsvLink()->a9.seq;
    S->sessions = hsvLink()->a9.sessions;
    hsvCp15Read(S->cp15Game);
    dtcmPlace(S);
    mapsBuild(S, (const HomeGuestHeader *)HGA_GUEST_BASE);
    hsvMpuLoadTable(svMpu);
    clockUp(S);
    volatile KprBox *box = (volatile KprBox *)KPR_BOX;
    S->turnA = box->turnA;
    const uint32_t why = validate(S, ce9);
    if (why) {
        S->refuseReason = why;
        admissionUndo(S);
        setPhase9(HSV_A9_KEPT);
        return HSV_KEPT_REFUSED | why;
    }
    session(S, ce9);
    box->turnTaken = S->turnTaken;
    return S->exitCode;
}
#else
HW_ONCE uint32_t hsvMain(const HsvCe9Link *ce9)
{
    const uint32_t line0 = REG16(R_VCOUNT);                  /* the paused game's line (its resume line) */
    HsvState *S = &hsvState;
    S->requestLine = line0;
    if (S->magic != HSV_STATE_MAGIC) {
        S->magic = HSV_STATE_MAGIC;
        S->version = 1;
        S->bytes = sizeof(*S);
    }
    S->calls++;
    const uint32_t mode = hsvCaller[10] & 0x1Fu;
    if (mode == 0x10u || !ce9 || ce9->version != HSV_CE9_LINK_VERSION) { S->declined++; return HSV_RET_DECLINED; }

    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7);
    const uint32_t magic = L->a7.magic, seq = L->a7.seq, phase = L->a7.phase, quiet = L->a7.quiet;
    if (magic != HSV_LINK_MAGIC || seq == S->lastSeq) { S->declined++; return HSV_RET_DECLINED; }
    S->lastSeq = seq;
#if HOME_PREPARE
    S->stands = ce9->stands == HSV_STANDS ? 1u << 1 : 0u;                   /* (the link page, not cached before the game) */
    ((HsvCe9Link *)ce9)->stands = 0;
#endif

    /* The game's clock was stopped by ce9 first thing in this interrupt, for
     * every request of ours: a deferral or a refusal costs the game well under
     * a millisecond of timer time, and a session freezes it for exactly the
     * time Home is open. */
    timersNote(S);

#if HOME_TIMER_PHASE
    /* The ARM7 has already resumed on a negative reply. Give the game
     * this interrupt back before rebuilding the MPU map or switching
     * clocks. Only a matching, published reply is conclusive here.
     * An outstanding reply still gets the usual bounded wait below. */
    if (phase == HSV_A7_REQUEST && L->a9x.pauseSeq == seq) {
        hsvDcInvalidateLine(&L->a7x);
        if (L->a7x.pausedSeq == seq && !L->a7x.quiet) {
            S->deferred++;
            S->hiddenTries++;
            answer(S, seq, HSV_ANS_DEFERRED);
            return HSV_RET_HANDLED;
        }
    }
#endif

    /* 2.2: everything from here to the first frame runs at 133 MHz. A request
     * answered late in the press VBlank has only the rest of that VBlank
     * before the frame after the press starts (7 lines from line 256), and
     * the admission checks and the entry setup took 9 lines at 67 MHz (s2f,
     * emulator: Peach, request at line 256, first frame one frame late).
     * The clock switch runs a stub from ITCM, which the game's MPU map may not
     * let us execute (s2h: the first Home request never came back), so the
     * supervisor's map goes in first. Every way out before the session gives
     * the game its clock and its CP15 back (admissionUndo). */
    hsvCp15Read(S->cp15Game);                                /* the game's CP15, before anything of ours */
    dtcmPlace(S);
    mapsBuild(S, (const HomeGuestHeader *)HGA_GUEST_BASE);   /* the guest part is rebuilt in session() */
    hsvMpuLoadTable(svMpu);                                  /* the clock stub runs from ITCM: our map */
    clockUp(S);

    if (phase == HSV_A7_CANCEL) {
        S->cancelled++;
        admissionUndo(S);
        answer(S, seq, HSV_ANS_CANCELLED);
        return HSV_RET_HANDLED;
    }
    if (phase != HSV_A7_REQUEST) {
        S->refused++;
        S->refuseReason = WHY_PHASE;
        admissionUndo(S);
        answer(S, seq, HSV_ANS_REFUSED);
        return HSV_RET_HANDLED;
    }

    S->hidden = 0;
#if HOME_TIMER_PHASE
    /* the ARM7 half of the rule comes with its pause (it was not paused when it sent the request). Asked once: a pause
     * that came only during a second wait would let a request nobody made through as a visit that is seen. */
    const uint32_t quiet7 = L->a9x.pauseSeq == seq ? arm7Paused(seq) : 0u;
#endif
#if HOME_PREPARE
    if (quiet7 && !asked()) {                                /* (paused: a tap can no longer make it a real one) */
        S->hidden = 1;
        if (hiddenOver(S)) {
            S->cancelled++;
            admissionUndo(S);
            answer(S, seq, HSV_ANS_CANCELLED);
            return HSV_RET_HANDLED;
        }
    }
#endif
    const uint32_t why = validate(S, ce9);
    if (why) {
        S->refused++;
        S->hiddenTries += 15u;
        S->refuseReason = why;
        admissionUndo(S);
        answer(S, seq, HSV_ANS_REFUSED);
        return HSV_RET_HANDLED;
    }
#if HOME_TIMER_PHASE
    (void)quiet;
    if (!quiet7 || !arm9Quiet(ce9)                           /* a card read is in flight: next VBlank */
#if HOME_HOP
     || (!SV_SOFT && !S->hidden && !S->stands && hopLater())
#endif
     ) {
#else
    if (!quiet || !arm9Quiet(ce9)) {                         /* a card read is in flight: next VBlank */
#endif
        S->deferred++;
        S->hiddenTries++;
        admissionUndo(S);
        answer(S, seq, HSV_ANS_DEFERRED);
        return HSV_RET_HANDLED;
    }
#if HOME_PREPARE
    if (S->hidden) {
        const HomeGuestHeader *g = (const HomeGuestHeader *)HGA_GUEST_BASE;
        const HomeGuestKeep *keep = hwKeep(S, g);
        const bool can = g->abiMinor >= 7u && keep && keep->goOn && (!S->stands || (g->flags & HGA_GUEST_F_STANDS));
        if (!can || !hiddenMoment(S)) {                      /* a guest that cannot: never; a picture by now: later */
            S->hiddenTries++;
            admissionUndo(S);
            answer(S, seq, can ? HSV_ANS_DEFERRED : HSV_ANS_CANCELLED);
            return HSV_RET_HANDLED;
        }
    }
#endif

    S->entryMode = mode;
    S->entryLine = line0;
#if HOME_HARDWARE
    if (!S->stands) look7Lend(false);    /* ce7 calls nothing in this session that the game, or a visit before, left there (before the game: the loader's own) */
    penLend(0);
#endif
    setPhase9(HSV_A9_IN_SESSION);
    answer(S, seq, HSV_ANS_COMMITTED);
    if (!S->hidden) hsvLinesTaken();
    session(S, ce9);
    (void)cpsrRead;
    return HSV_RET_HANDLED;
}
#endif

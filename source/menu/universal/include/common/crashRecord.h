#pragma once
/* Crash records (lane G6, 2026-09-26): when the menu crashes on the DSi, keep a
   record of it, and let the next boot read it.

   This header is the whole format and every rule about it: the record kept in
   RAM by the exception handler, its seal, the text file the next boot writes,
   and which file a new record goes into. It uses nothing but <stdint.h>/<stddef.h> and a
   caller-supplied buffer, so the host tests compile THIS file (not a copy) and
   the firmware glue only moves bytes between it, RAM and the card.

   Why RAM first and the card only on the next boot
   -------------------------------------------------
   The exception handler never touches the card. On this menu an SD access goes
   through the ARM7 mailbox (universal/include/common/sdMailbox.h), stdio and
   the FAT code allocate from the heap and keep a write-back cache, and the
   crash may have happened in the middle of any of those - so a write from the
   handler could hang, or write a half-updated FAT back to the card. This
   project has an SD-corruption history; a crash record must never add to it.

   So the handler fills a CrashRecordRam in a reserved piece of main RAM that no
   image, heap or loader buffer uses (CRASH_RECORD_RAM_ADDR, DSi mode with its
   16 MB only), seals it (magic, version, size, CRC-32) and cleans the data
   cache over it; that needs no heap, no card and no interrupts. The guru screen
   is still shown. After a POWER-tap reset the next boot finds the seal intact,
   writes the text file with ordinary stdio from the main thread (after the
   file-operation recovery, like every other writer), and breaks the seal. A
   torn, stale or foreign block fails the seal and is ignored.

   Files: <sd|fat>:/_nds/TWiLightMenu/crash/crash-<n>.txt, n = 0..7. A record's
   sequence number (1, 2, 3...) is on its second line; record s goes into file
   s % 8, so the card keeps the newest 8 and a new one replaces the oldest. The
   names are fixed, so a reader can name every one of them. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CRASH_RECORD_MAGIC        0x48535243u   /* "CRSH" */
#define CRASH_RECORD_VERSION      1u
#define CRASH_RECORD_FILES        8u
#define CRASH_RECORD_STACK_WORDS  32u
#define CRASH_RECORD_TRACE_LINES  8u
#define CRASH_RECORD_TRACE_LEN    96u
#define CRASH_RECORD_BUILD_LEN    24u
#define CRASH_RECORD_MAX_ATTEMPTS 3u            /* boots that may try to write one record */
#define CRASH_RECORD_TEXT_MAX     4096u         /* the longest text file, with room to spare */
#define CRASH_RECORD_HEADER       "TWiLight Menu crash record 1"

/* 4 KiB of main RAM, DSi mode (16 MB) only. Outside the ARM9 image and heap
   (Calico ds9.ld: ARM9 main RAM ends at 0x02F80000), above the BIOS copy the
   title's ARM7 makes at 0x02F80020..0x02F88000 and below the loader's
   ramdisk template at 0x02FB0000 (nds_bootstrap_loader.c) and the ARM7's own
   main RAM at 0x02FCC000 (Calico ds7.ld). On a 4 MB console this address
   mirrors into the ARM7's memory, so nothing here is used there. */
#define CRASH_RECORD_RAM_ADDR     0x02FAF000u
#define CRASH_RECORD_RAM_BYTES    0x1000u

enum CrashKind {
    CRASH_KIND_NONE      = 0,
    CRASH_KIND_ABORT     = 1,   /* data or prefetch abort (the CPU's abort mode, 0x17) */
    CRASH_KIND_UNDEFINED = 2,   /* undefined instruction (mode 0x1B), __builtin_trap too */
    CRASH_KIND_STOPPED   = 3,   /* the program ended itself (abort, std::terminate): codeAddress = who called */
    CRASH_KIND_NO_MEMORY = 4,   /* a memory request that had to succeed was refused: codeAddress = who asked,
                                   faultAddress = the bytes asked for */
    CRASH_KIND_LAST      = 4
};

typedef struct CrashRecordRam {
    uint32_t magic;
    uint16_t version;
    uint16_t size;                  /* sizeof(CrashRecordRam) */
    uint32_t kind;                  /* enum CrashKind */
    uint32_t attempts;              /* boots that have tried to write it */
    uint32_t r[16];
    uint32_t cpsr, spsr, excptCpsr, cp15cr;
    uint32_t codeAddress;           /* the instruction that faulted */
    uint32_t faultAddress;          /* the address it touched (abort), else codeAddress */
    uint32_t stackAddress;          /* sp at the crash */
    uint32_t stackWords;            /* 0 when sp did not point at RAM */
    uint32_t stack[CRASH_RECORD_STACK_WORDS];
    uint32_t uptimeMs;              /* since the menu started */
    uint32_t buildId;               /* FNV-1a of the build's __DATE__ " " __TIME__ */
    char     build[CRASH_RECORD_BUILD_LEN];
    uint32_t traceCount;
    char     trace[CRASH_RECORD_TRACE_LINES][CRASH_RECORD_TRACE_LEN];
    uint32_t refusedCount;          /* memory requests refused since the menu started (0: none) */
    uint32_t refusedBytes;          /* the newest of them: the bytes asked for */
    uint32_t refusedAgoMs;          /* and how long before this record it was refused */
    uint32_t crc;                   /* CRC-32 of every byte before this field */
} CrashRecordRam;

/* Fits the reserved block, and the CRC covers everything but itself. */
typedef char crash_record_fits_[(sizeof(CrashRecordRam) <= CRASH_RECORD_RAM_BYTES) ? 1 : -1];

/* ---- the seal ------------------------------------------------------------ */

/* Bitwise CRC-32 (IEEE, reflected): no table, so nothing to initialise and
   nothing extra in RAM - it runs inside the exception handler. */
static inline uint32_t crashRecordCrc32(const void *data, uint32_t n) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t c = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static inline uint32_t crashRecordSealedBytes(void) {
    return (uint32_t)offsetof(CrashRecordRam, crc);
}

static inline void crashRecordSeal(CrashRecordRam *rec) {
    rec->magic = CRASH_RECORD_MAGIC;
    rec->version = (uint16_t)CRASH_RECORD_VERSION;
    rec->size = (uint16_t)sizeof(CrashRecordRam);
    rec->crc = crashRecordCrc32(rec, crashRecordSealedBytes());
}

static inline int crashRecordValid(const CrashRecordRam *rec) {
    if (!rec || rec->magic != CRASH_RECORD_MAGIC) return 0;
    if (rec->version != CRASH_RECORD_VERSION || rec->size != sizeof(CrashRecordRam)) return 0;
    if (rec->crc != crashRecordCrc32(rec, crashRecordSealedBytes())) return 0;
    if (rec->kind == CRASH_KIND_NONE || rec->kind > CRASH_KIND_LAST) return 0;
    if (rec->stackWords > CRASH_RECORD_STACK_WORDS || rec->traceCount > CRASH_RECORD_TRACE_LINES) return 0;
    return 1;
}

/* Breaks the seal (the record has been written, or given up on). */
static inline void crashRecordClear(CrashRecordRam *rec) {
    rec->magic = 0;
    rec->crc = 0;
}

static inline const char *crashRecordKindName(uint32_t kind) {
    return kind == CRASH_KIND_ABORT ? "abort" : kind == CRASH_KIND_UNDEFINED ? "undefined instruction"
         : kind == CRASH_KIND_STOPPED ? "stopped" : kind == CRASH_KIND_NO_MEMORY ? "out of memory" : "unknown";
}

/* Whether the handler may read `words` words at sp: word-aligned and wholly
   inside main RAM (DTCM and the stacks sit at 0x02FF0000, inside it) or ITCM. */
static inline int crashRecordStackReadable(uint32_t sp, uint32_t words) {
    const uint32_t bytes = words * 4u;
    if (sp & 3u) return 0;
    if (sp >= 0x02000000u && sp <= 0x03000000u - bytes) return 1;
    if (sp >= 0x01FF8000u && sp <= 0x02000000u - bytes) return 1;
    return 0;
}

/* ---- the text file ------------------------------------------------------- */

/* A tiny appender: no printf, so the same code runs on the host and needs no
   locale or heap on the console. */
typedef struct CrashText { char *out; uint32_t max, len; int overflow; } CrashText;

static inline void crashTextChar_(CrashText *t, char c) {
    if (t->len + 1 < t->max) t->out[t->len++] = c; else t->overflow = 1;
}
static inline void crashTextStr_(CrashText *t, const char *s) { while (s && *s) crashTextChar_(t, *s++); }
static inline void crashTextHex_(CrashText *t, uint32_t v) {
    static const char kHex[] = "0123456789ABCDEF";
    for (int s = 28; s >= 0; s -= 4) crashTextChar_(t, kHex[(v >> s) & 0xFu]);
}
static inline void crashTextDec_(CrashText *t, uint32_t v) {
    char buf[10]; int n = 0;
    do { buf[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) crashTextChar_(t, buf[--n]);
}
/* Printable ASCII only: a trace line can hold anything, a record line cannot. */
static inline void crashTextSafe_(CrashText *t, const char *s, uint32_t max) {
    for (uint32_t i = 0; i < max && s[i]; ++i) {
        const char c = s[i];
        if (c == '\r' || c == '\n') continue;
        crashTextChar_(t, (c >= 0x20 && c < 0x7F) ? c : '?');
    }
}

/* Writes the record as text (LF line ends) into out[max]. Returns its length,
   or 0 if it did not fit. Lines: the header, "seq N", "kind ...", "build ...",
   "uptime_ms N", "pc X", "addr X", the status registers, r0..r15 in pairs, the
   stack dump, "memory ..." (only when a memory request was refused since the
   start), the trace, "end". */
static inline uint32_t crashRecordFormat(const CrashRecordRam *rec, uint32_t seq, char *out, uint32_t max) {
    static const char *const kReg[16] = {"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
                                         "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc"};
    CrashText t = {out, max, 0, 0};
    if (!out || max == 0) return 0;
    crashTextStr_(&t, CRASH_RECORD_HEADER "\nseq "); crashTextDec_(&t, seq);
    crashTextStr_(&t, "\nkind "); crashTextStr_(&t, crashRecordKindName(rec->kind));
    crashTextStr_(&t, "\nbuild "); crashTextHex_(&t, rec->buildId); crashTextChar_(&t, ' ');
    crashTextSafe_(&t, rec->build, CRASH_RECORD_BUILD_LEN);
    crashTextStr_(&t, "\nuptime_ms "); crashTextDec_(&t, rec->uptimeMs);
    crashTextStr_(&t, "\npc "); crashTextHex_(&t, rec->codeAddress);
    crashTextStr_(&t, "\naddr "); crashTextHex_(&t, rec->faultAddress);
    crashTextStr_(&t, "\ncpsr "); crashTextHex_(&t, rec->cpsr);
    crashTextStr_(&t, " spsr "); crashTextHex_(&t, rec->spsr);
    crashTextStr_(&t, " mode "); crashTextHex_(&t, rec->excptCpsr);
    crashTextStr_(&t, " cp15 "); crashTextHex_(&t, rec->cp15cr);
    for (int i = 0; i < 8; ++i) {
        crashTextChar_(&t, '\n'); crashTextStr_(&t, kReg[i]); crashTextChar_(&t, ' '); crashTextHex_(&t, rec->r[i]);
        crashTextStr_(&t, "  "); crashTextStr_(&t, kReg[i + 8]); crashTextChar_(&t, ' '); crashTextHex_(&t, rec->r[i + 8]);
    }
    crashTextStr_(&t, "\nstack "); crashTextHex_(&t, rec->stackAddress);
    crashTextChar_(&t, ' '); crashTextDec_(&t, rec->stackWords); crashTextStr_(&t, " words");
    for (uint32_t i = 0; i < rec->stackWords && i < CRASH_RECORD_STACK_WORDS; ++i) {
        if (i % 4u == 0) { crashTextChar_(&t, '\n'); crashTextHex_(&t, rec->stackAddress + i * 4u); crashTextChar_(&t, ':'); }
        crashTextChar_(&t, ' '); crashTextHex_(&t, rec->stack[i]);
    }
    if (rec->refusedCount) {
        crashTextStr_(&t, "\nmemory refused "); crashTextDec_(&t, rec->refusedCount);
        crashTextStr_(&t, " last "); crashTextDec_(&t, rec->refusedBytes);
        crashTextStr_(&t, " bytes "); crashTextDec_(&t, rec->refusedAgoMs); crashTextStr_(&t, " ms before");
    }
    const uint32_t lines = rec->traceCount <= CRASH_RECORD_TRACE_LINES ? rec->traceCount : CRASH_RECORD_TRACE_LINES;
    crashTextStr_(&t, "\ntrace "); crashTextDec_(&t, lines);
    for (uint32_t i = 0; i < lines; ++i) {
        crashTextStr_(&t, "\n| "); crashTextSafe_(&t, rec->trace[i], CRASH_RECORD_TRACE_LEN);
    }
    crashTextStr_(&t, "\nend\n");
    if (t.overflow) return 0;
    out[t.len] = 0;
    return t.len;
}

/* The sequence number of a record file, from its first bytes: exactly the
   header line, then "seq N" with N >= 1. 0 for anything else. */
static inline uint32_t crashRecordParseSeq(const char *head, uint32_t n) {
    static const char kHead[] = CRASH_RECORD_HEADER "\nseq ";
    const uint32_t k = (uint32_t)sizeof(kHead) - 1u;
    if (!head || n <= k) return 0;
    for (uint32_t i = 0; i < k; ++i) if (head[i] != kHead[i]) return 0;
    uint32_t v = 0, digits = 0;
    for (uint32_t i = k; i < n && head[i] >= '0' && head[i] <= '9'; ++i) {
        if (++digits > 9) return 0;
        v = v * 10u + (uint32_t)(head[i] - '0');
    }
    if (!digits || k + digits >= n || head[k + digits] != '\n') return 0;
    return v;
}

/* seqs[i] is file i's sequence number, 0 when it is missing or not a record. */
static inline uint32_t crashRecordNewest(const uint32_t seqs[CRASH_RECORD_FILES]) {
    uint32_t best = 0;
    for (uint32_t i = 0; i < CRASH_RECORD_FILES; ++i) if (seqs[i] > best) best = seqs[i];
    return best;
}

/* Where the next record goes: one past the newest, into file seq % 8 (which
   holds seq - 8, the oldest of the eight, once there are eight). */
static inline uint32_t crashRecordNextSeq(const uint32_t seqs[CRASH_RECORD_FILES]) {
    return crashRecordNewest(seqs) + 1u;
}
static inline uint32_t crashRecordFileFor(uint32_t seq) { return seq % CRASH_RECORD_FILES; }

/* "crash-<n>.txt" into out (at least 12 bytes). */
static inline void crashRecordFileName(uint32_t file, char out[16]) {
    const char *p = "crash-";
    int i = 0;
    while (*p) out[i++] = *p++;
    out[i++] = (char)('0' + (file % CRASH_RECORD_FILES));
    p = ".txt";
    while (*p) out[i++] = *p++;
    out[i] = 0;
}

/* ---- the next boot ------------------------------------------------------- */

/* The card, as the next boot's collect step sees it. The firmware glue backs
   these with stdio on the main thread; the host tests with a fake card. */
typedef struct CrashRecordOps {
    void *ctx;
    /* 1 if the crash folder exists; with create, make it first if it does not. */
    int (*folderReady)(void *ctx, int create);
    /* Up to n bytes from the start of crash-<file>.txt; -1 if it does not exist. */
    int (*readHead)(void *ctx, uint32_t file, char *buf, uint32_t n);
    /* Replace crash-<file>.txt with text[n]; 1 only if all of it was written and closed. */
    int (*writeFile)(void *ctx, uint32_t file, const char *text, uint32_t n);
} CrashRecordOps;

typedef struct CrashCollect {
    uint32_t newestSeq;    /* newest record on the card afterwards (0: none) */
    uint32_t writtenSeq;   /* the record this boot wrote (0: none) */
    uint32_t writtenFile;  /* its file number */
    int      gaveUp;       /* a sealed record was dropped after CRASH_RECORD_MAX_ATTEMPTS boots */
} CrashCollect;

/* Once per boot, after the card is up and before anything else writes to it.
   rec is the reserved RAM block; text[textMax] a scratch buffer
   (CRASH_RECORD_TEXT_MAX). The caller cleans the data cache over rec after it.
   Without a sealed record this only reads (and only if the folder exists). */
static inline CrashCollect crashRecordCollect(CrashRecordRam *rec, const CrashRecordOps *ops,
                                              char *text, uint32_t textMax) {
    CrashCollect res = {0, 0, 0, 0};
    const int have = crashRecordValid(rec);
    if (have && rec->attempts >= CRASH_RECORD_MAX_ATTEMPTS) {
        crashRecordClear(rec);
        res.gaveUp = 1;
    }
    const int want = have && !res.gaveUp;
    if (want) {           /* counted before anything can fail, so a boot that dies here still counts */
        ++rec->attempts;
        crashRecordSeal(rec);
    }
    if (!ops->folderReady(ops->ctx, want)) return res;
    uint32_t seqs[CRASH_RECORD_FILES];
    for (uint32_t i = 0; i < CRASH_RECORD_FILES; ++i) {
        char head[64];
        const int got = ops->readHead(ops->ctx, i, head, (uint32_t)sizeof head);
        seqs[i] = got > 0 ? crashRecordParseSeq(head, (uint32_t)got) : 0;
    }
    res.newestSeq = crashRecordNewest(seqs);
    if (!want) return res;
    const uint32_t seq = crashRecordNextSeq(seqs);
    const uint32_t file = crashRecordFileFor(seq);
    const uint32_t n = crashRecordFormat(rec, seq, text, textMax);
    if (n && ops->writeFile(ops->ctx, file, text, n)) {
        crashRecordClear(rec);
        res.newestSeq = seq;
        res.writtenSeq = seq;
        res.writtenFile = file;
    }
    return res;
}

/* FNV-1a (card builds set
   SOURCE_DATE_EPOCH, so every file sees the same __DATE__ and __TIME__). */
static inline uint32_t crashRecordFnv1a(const char *s) {
    uint32_t h = 2166136261u;
    while (s && *s) h = (h ^ (uint32_t)(unsigned char)*s++) * 16777619u;
    return h;
}

#ifdef __cplusplus
}
#endif

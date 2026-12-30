#ifdef HOME_SERVED_READ
#include "home_served_read.h"
#include <string.h>

#ifdef HOME_THEMED_HOST_TEST
void *homeThemedHostAddress(uint32_t address);
#define HSR_PTR(type, address) ((type *)homeThemedHostAddress(address))
#else
#define HSR_PTR(type, address) ((type *)(uintptr_t)(address))
#endif

#define MENU_COMMAND 0x554E454Du
#define HOLD_LIMIT 60u   /* frames a hand-off waits for a read in flight */

/* The record lives in the in-game menu image, which the ARM9 reaches through
 * its data cache; the ARM7 reads and writes RAM. Clean what we wrote before
 * posting, invalidate before reading what the ARM7 wrote (CP15 by address). */
#if defined(ARM9) && !defined(HOME_THEMED_HOST_TEST)
__attribute__((target("arm"), noinline)) static void cacheClean(uint32_t a, uint32_t n) {
    for (uint32_t p = a & ~31u; p < a + n; p += 32u) __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(p) : "memory");
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
}
__attribute__((target("arm"), noinline)) static void cacheInvalidate(uint32_t a, uint32_t n) {
    for (uint32_t p = a & ~31u; p < a + n; p += 32u) __asm__ volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(p) : "memory");
}
#else
static void cacheClean(uint32_t a, uint32_t n) { (void)a; (void)n; }
static void cacheInvalidate(uint32_t a, uint32_t n) { (void)a; (void)n; }
#endif

static struct {
    uint32_t io, cmd;
    const uint8_t *shc; uint32_t shcBytes;
    uint32_t stringOffset, indexOffset, entryCount;
    int enabled, pending, stopping;
    uint32_t sequence, polls, hold;
    uint32_t step, index, offset, requested;
    int headerDue, tailDue, pathDue;
    uint32_t pathOffset, pathBytes, pathIndex;
    int entryVerified;
    uint32_t wanted; int wantedValid;
} S;

static HomeServedReadTelemetry *tel(void) { return HSR_PTR(HomeServedReadTelemetry, HOME_SERVED_READ_BASE); }
static volatile HomeCatalogueIo *rec(void) { return HSR_PTR(volatile HomeCatalogueIo, S.io); }
static volatile uint32_t *command(void) { return HSR_PTR(volatile uint32_t, S.cmd); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

void hsrBegin(uint32_t ioRecord, uint32_t commandWord, const uint8_t *packShc, uint32_t packShcBytes) {
    memset(&S, 0, sizeof(S));
    HomeServedReadTelemetry *t = tel();
    if (t->magic != HOME_SERVED_READ_MAGIC || t->version != 1u || t->bytes != sizeof(*t)) {
        memset(t, 0, sizeof(*t));
        t->magic = HOME_SERVED_READ_MAGIC; t->version = 1u; t->bytes = sizeof(*t);
    }
    if (!ioRecord || !commandWord || !packShc || packShcBytes < 64u) return;
    S.io = ioRecord; S.cmd = commandWord; S.shc = packShc; S.shcBytes = packShcBytes;
    cacheInvalidate(S.io, sizeof(HomeCatalogueIo));
    const volatile HomeCatalogueIo *io = rec();
    if (io->magic != HOME_CATALOGUE_IO_MAGIC || io->version != HOME_CATALOGUE_IO_VERSION || io->bytes != sizeof(HomeCatalogueIo)) return;
    S.indexOffset = le32(packShc + 16); S.entryCount = le32(packShc + 12); S.stringOffset = le32(packShc + 24);
    t->fileBytes = io->fileBytes;
    ++t->homeEntries;
    S.enabled = 1; S.headerDue = 1; S.tailDue = 1;
}

void hsrWant(uint32_t catalogueIndex) {
    if (!S.enabled || S.stopping || catalogueIndex >= S.entryCount) return;
    ++tel()->navigations;
    S.wanted = catalogueIndex; S.wantedValid = 1;
}

static void post(uint32_t step, uint32_t index, uint32_t offset, uint32_t requested) {
    if (*command() != MENU_COMMAND) { ++tel()->busySkips; return; }
    volatile HomeCatalogueIo *io = rec();
    cacheInvalidate(S.io, sizeof(HomeCatalogueIo));
    uint32_t seq = io->completedSequence + 1u;
    if (!seq) seq = 1u;
    io->offset = offset; io->requested = (uint16_t)requested; io->sequence = seq;
    cacheClean(S.io, sizeof(HomeCatalogueIo));
    S.sequence = seq; S.step = step; S.index = index; S.offset = offset; S.requested = requested;
    S.pending = 1; S.polls = 0;
    ++tel()->posted;
    *command() = HOME_CATALOGUE_IO_COMMAND;
}

/* The served bytes must equal the pack's copy of the same file, byte for byte,
 * and an EOF must stop exactly where the file does. */
static int matches(const uint8_t *data, uint32_t count, uint32_t status) {
    const uint32_t fileBytes = tel()->fileBytes;
    if (status == HOME_CATALOGUE_IO_OK && count != S.requested) return 0;
    if (status == HOME_CATALOGUE_IO_EOF && (S.offset > fileBytes || count != fileBytes - S.offset)) return 0;
    if (S.offset > S.shcBytes || count > S.shcBytes - S.offset) return 0;
    return memcmp(data, S.shc + S.offset, count) == 0;
}

static void complete(void) {
    HomeServedReadTelemetry *t = tel();
    cacheInvalidate(S.io, sizeof(HomeCatalogueIo));
    const volatile HomeCatalogueIo *io = rec();
    if (io->completedSequence != S.sequence) return;          /* not ours yet */
    S.pending = 0;
    ++t->completed;
    if (S.polls > t->maxPendingPolls) t->maxPendingPolls = S.polls;
    const uint32_t status = io->status, count = io->transferred;
    uint8_t data[HOME_CATALOGUE_IO_CAPACITY];
    const int broken = status < HOME_CATALOGUE_IO_OK || status > HOME_CATALOGUE_IO_READ_ERROR || count > S.requested
        || (status == HOME_CATALOGUE_IO_OK && count != S.requested)
        || (status != HOME_CATALOGUE_IO_OK && status != HOME_CATALOGUE_IO_EOF && count);
    if (broken) { ++t->protocolErrors; S.enabled = 0; }
    else ++t->statusCount[status];
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < count && !broken; ++i) { data[i] = io->response[i]; hash = (hash ^ data[i]) * 16777619u; }
    const int ok = !broken && (status == HOME_CATALOGUE_IO_OK || status == HOME_CATALOGUE_IO_EOF);
    const int match = ok && matches(data, count, status);
    if (ok) { if (match) ++t->verified; else ++t->mismatches; }
    t->lastStep = S.step; t->lastIndex = S.index; t->lastOffset = S.offset; t->lastRequested = S.requested;
    t->lastTransferred = broken ? 0 : count; t->lastStatus = status; t->lastHash = hash; t->lastMatch = (uint32_t)match;
    if (!ok) { S.enabled = 0; return; }                          /* unavailable or failing: stop asking this entry */
    if (S.step == HSR_STEP_ENTRY) {
        S.entryVerified = match;
        if (match && count == 24u) {                              /* locate the path from the served entry itself */
            S.pathOffset = S.stringOffset + le32(data);
            const uint32_t n = le16(data + 8);
            S.pathBytes = n < HOME_CATALOGUE_IO_CAPACITY ? n : HOME_CATALOGUE_IO_CAPACITY;
            S.pathIndex = S.index; S.pathDue = S.pathBytes != 0;
        }
    } else if (S.step == HSR_STEP_PATH && match && S.entryVerified) {
        ++t->titlesVerified;
    }
}

void hsrPoll(void) {
    if (!S.io) return;
    if (S.pending) {
        if (*command() == MENU_COMMAND) complete();
        if (S.pending) { ++S.polls; return; }
    }
    if (!S.enabled || S.stopping) return;
    const uint32_t fileBytes = tel()->fileBytes;
    if (S.headerDue) { S.headerDue = 0; post(HSR_STEP_HEADER, 0, 0, 64u); return; }
    if (S.tailDue) {
        S.tailDue = 0;
        if (fileBytes >= 32u) post(HSR_STEP_TAIL, 0, fileBytes - 32u, HOME_CATALOGUE_IO_CAPACITY);
        return;
    }
    if (S.pathDue) { S.pathDue = 0; post(HSR_STEP_PATH, S.pathIndex, S.pathOffset, S.pathBytes); return; }
    if (S.wantedValid) {
        S.wantedValid = 0; S.entryVerified = 0;
        post(HSR_STEP_ENTRY, S.wanted, S.indexOffset + S.wanted * 24u, 24u);
    }
}

int hsrHoldForAction(void) {
    S.stopping = 1;                                               /* no new requests once a hand-off is chosen */
    if (!S.pending) return 0;
    hsrPoll();
    if (!S.pending) return 0;
    ++tel()->heldForAction;
    if (++S.hold <= HOLD_LIMIT) return 1;
    ++tel()->abandoned;                                           /* the ARM7 still owns the record; hand off anyway */
    S.pending = 0;
    return 0;
}
#endif

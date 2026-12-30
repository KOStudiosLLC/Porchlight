// Crash records, the menu's side (lane G6): the exception handler's RAM
// record and the next boot's file. Format and rules:
// universal/include/common/crashRecord.h (host-tested:
// tools/host-tests/crash_record_test.py).
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "common/crashRecord.h"
#include "my_gurumeditation.h"
#include "navCatalogue.h"   // navLogCrashTail
#include "navCrashRecord.h"
#ifndef HOME_GUEST
#include "navNoMemory.h"
#endif
#if CRASH_TEST_KEYS
#include "navInput.h"   // navInputCrashTestHeld
#endif
#include "navTrace.h"

#ifndef CRASH_TEST_KEYS
#define CRASH_TEST_KEYS 0
#endif

namespace {

bool g_armed = false;
uint32_t g_newestSeq = 0;
bool g_fresh = false;

CrashRecordRam *slot_() { return reinterpret_cast<CrashRecordRam *>(CRASH_RECORD_RAM_ADDR); }

const char kBuild[] = __DATE__ " " __TIME__;

// ---- the card, for crashRecordCollect (main thread, next boot) -------------
struct Card { const char *dir; };

void path_(const Card *c, uint32_t file, char *out, size_t n) {
    char name[16];
    crashRecordFileName(file, name);
    snprintf(out, n, "%s/%s", c->dir, name);
}

int folderReady_(void *ctx, int create) {
    const Card *c = static_cast<const Card *>(ctx);
    struct stat st;
    if (stat(c->dir, &st) == 0) return S_ISDIR(st.st_mode) ? 1 : 0;
    if (!create) return 0;
    return mkdir(c->dir, 0777) == 0 ? 1 : 0;
}

int readHead_(void *ctx, uint32_t file, char *buf, uint32_t n) {
    char path[64];
    path_(static_cast<const Card *>(ctx), file, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    const size_t got = fread(buf, 1, n, f);
    fclose(f);
    return static_cast<int>(got);
}

int writeFile_(void *ctx, uint32_t file, const char *text, uint32_t n) {
    char path[64];
    path_(static_cast<const Card *>(ctx), file, path, sizeof path);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const bool wrote = fwrite(text, 1, n, f) == n;
    const bool closed = fclose(f) == 0;
    return wrote && closed ? 1 : 0;
}

} // namespace

extern "C" {

void crashRecordArm(void) {
#if defined(HOME_GUEST) || defined(STAGE0_FRAMEPROBE)
    g_armed = false;   // the guest's memory is the paused game's: keep nothing
#else
    // SCFG_EXT bits 14-15: the main RAM the ARM9 sees (2 = 16 MB, 3 = 32 MB).
    // A locked SCFG reads 0, so a console that cannot say keeps nothing.
    g_armed = isDSiMode() && ((REG_SCFG_EXT >> 14) & 3u) >= 2u;
#endif
#if CRASH_TEST_KEYS
    // Debug builds only: L+R+SELECT+DOWN held at boot (read by the input layer).
    const unsigned keys = navInputCrashTestHeld();
    const unsigned combo = KEY_L | KEY_R | KEY_SELECT | KEY_DOWN;
    if ((keys & combo) == combo) __builtin_trap();
#endif
}

// Called by the exception handler (my_gurumeditation.c) after the guru screen
// is drawn. RAM only: no card, no heap, no interrupts, no library call but the
// cache clean. Reads the stack only where it is RAM (crashRecordStackReadable).
int crashRecordCapture(const ExcptContext *ctx, u32 kind, u32 codeAddress, u32 faultAddress) {
    if (!g_armed || !ctx) return 0;
    CrashRecordRam *rec = slot_();
    uint8_t *raw = reinterpret_cast<uint8_t *>(rec);
    for (uint32_t i = 0; i < sizeof(CrashRecordRam); ++i) raw[i] = 0;
    rec->kind = (kind != CRASH_KIND_NONE && kind <= CRASH_KIND_LAST) ? kind : CRASH_KIND_UNDEFINED;
    for (int i = 0; i < 16; ++i) rec->r[i] = ctx->r[i];
    rec->cpsr = ctx->cpsr;
    rec->spsr = ctx->spsr;
    rec->excptCpsr = ctx->excpt_cpsr;
    rec->cp15cr = ctx->cp15cr;
    rec->codeAddress = codeAddress;
    rec->faultAddress = faultAddress;
    rec->stackAddress = ctx->r[13];
    if (crashRecordStackReadable(ctx->r[13], CRASH_RECORD_STACK_WORDS)) {
        const volatile uint32_t *sp = reinterpret_cast<const volatile uint32_t *>(ctx->r[13]);
        for (uint32_t i = 0; i < CRASH_RECORD_STACK_WORDS; ++i) rec->stack[i] = sp[i];
        rec->stackWords = CRASH_RECORD_STACK_WORDS;
    }
    rec->uptimeMs = static_cast<uint32_t>(navMonotonicMs());
#ifndef HOME_GUEST
    uint32_t refusedBytes = 0, refusedAt = 0;
    rec->refusedCount = navRefusedMemory(&refusedBytes, &refusedAt);   // short of memory before this? (navNoMemory.cpp)
    rec->refusedBytes = refusedBytes;
    rec->refusedAgoMs = rec->refusedCount ? rec->uptimeMs - refusedAt : 0;
#endif
    rec->buildId = crashRecordFnv1a(kBuild);
    for (uint32_t i = 0; i + 1 < CRASH_RECORD_BUILD_LEN && kBuild[i]; ++i) rec->build[i] = kBuild[i];
    rec->traceCount = navLogCrashTail(rec->trace, CRASH_RECORD_TRACE_LINES);
    crashRecordSeal(rec);
    DC_FlushRange(rec, sizeof(CrashRecordRam));   // into RAM itself: a reset does not write the cache back
    return 1;
}

void crashRecordBootCollect(int runFromSD) {
    g_newestSeq = 0;
    g_fresh = false;
    if (!g_armed) return;   // never even read the block on a console where it is not ours
    CrashRecordRam *rec = slot_();
    DC_InvalidateRange(rec, sizeof(CrashRecordRam));
    Card card = { runFromSD ? "sd:/_nds/TWiLightMenu/crash" : "fat:/_nds/TWiLightMenu/crash" };
    const CrashRecordOps ops = { &card, folderReady_, readHead_, writeFile_ };
    char *text = crashRecordValid(rec) ? static_cast<char *>(malloc(CRASH_RECORD_TEXT_MAX)) : nullptr;
    char none[1];
    const CrashCollect res = crashRecordCollect(rec, &ops, text ? text : none, text ? CRASH_RECORD_TEXT_MAX : 1);
    free(text);
    DC_FlushRange(rec, sizeof(CrashRecordRam));
    g_newestSeq = res.newestSeq;
    g_fresh = res.writtenSeq != 0;
    // No log line here: navLog() would read the settings before main does.
    // The file itself is the evidence.
}

uint32_t crashRecordNewestSeq(void) { return g_newestSeq; }
int crashRecordFresh(void) { return g_fresh ? 1 : 0; }

} // extern "C"

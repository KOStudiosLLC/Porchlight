// When the menu cannot go on (board row dsi-menu-out-of-memory-restart).
//
// Before this file a refused `new` threw std::bad_alloc. The menu is built
// without exceptions, so nothing could catch it: std::terminate, abort, and the
// program ended with a black screen and no crash record. One long cheat list
// was enough (cheat.cpp).
//
// Now there is one way out for every such end, navStop():
//   - `new` and `new[]` are the menu's own. A refused request stops here with
//     the size asked and who asked; nothing is thrown. The nothrow forms return
//     null as before, for the callers that can do without the memory.
//   - abort() is the menu's own too, so whatever else ends the program on
//     purpose (std::terminate, a pure virtual call, the library's own
//     length checks) arrives here as well.
//   - before that a refused `new` gets the piece kept back for it
//     (navSpareMemory): the many small requests of a page - its words, its
//     rows - come from there, and the menu goes on. What a page asks for in one
//     large piece is asked for politely where it is needed, not here.
//   - every refused request, also the ones a caller copes with, is counted
//     (--wrap=_malloc_r), so a crash record can say that memory was short even
//     when the crash itself is a read through a null pointer.
// navStop() keeps a crash record (RAM only, navCrashRecord.cpp), shows two
// plain lines and restarts on A. From its first instruction nothing of the menu
// runs on this processor again: no frame handler, no timer, no other thread.
// (Called from inside an interrupt it still shows the lines and keeps the
// record, but the sound-off and restart requests cannot leave: POWER is the
// way out there.)
// It uses no heap: there may be none left. And it does not trust the stack it
// was called on: the report runs from the top of the main stack. (Opening the
// cheat list leaves 2,544 of the main stack's 13,792 bytes; printing the two
// lines from there ran over the stack's end into the interrupt table and the
// scheduler's state, which lie right below it.)
//
// Not in the Home guest: its memory is the paused game's and it keeps nothing.
#ifndef HOME_GUEST
#include <nds.h>
#include <nds/arm9/console.h>
#include <nds/arm9/exceptions.h>
#include <stdio.h>
#include <stdlib.h>
#include <new>
#include <reent.h>

#include "common/crashRecord.h"
#include "common/legacyFifoCompat.h"
#include "navFolderSwitch.h"
#include "navNoMemory.h"
#include "navTestFault.h"
#include "navTrace.h"
#include "navCatalogue.h"
#include "graphics/themePackIo.h"
#include "graphics/themeLook.h"
#include "graphics/tilePageMenu.h"

extern volatile u32 vblankCount;
extern "C" int crashRecordCapture(const ExcptContext *ctx, u32 kind, u32 codeAddress, u32 faultAddress);
#if NAV_FOLDER_POP
namespace NavFolderPop { bool givesWay(); }     // navFolderPop.h (its colours and those of the themes have the same names)
#endif

namespace {

volatile bool g_stopped = false;
IrqState g_held;
struct { u32 count, bytes, atMs; } g_refused;

constexpr std::size_t SpareBytes = 96 * 1024;   // the largest single one: a folder's list growing past 512 entries, 70 KB
void *g_spare = nullptr;
Thread *g_menu = nullptr;                       // the menu's own thread

// What is only there to be quicker goes before anything is refused: the piece laid aside during a change of theme, and a theme's copy
// that was read or made ahead. Not from an interrupt or another thread: those two belong to the menu's own.
bool givesWay_(bool mayWait) {
    if (!g_menu || threadGetSelf() != g_menu || (armGetCpsr() & (ARM_PSR_MODE_MASK | ARM_PSR_I)) != ARM_PSR_MODE_SYS || !REG_IME) return false;
#if NAV_FOLDER_POP
    if (NavFolderPop::givesWay()) return true;
#endif
#ifdef WIDE_TILES
    if (tilePageGivesWay() || themeLookGivesWay(mayWait)) return true;
#endif
    return navStoreGivesWay() || themePackGivesWay(mayWait);
}

// One frame, read from the screen's line counter: no interrupt, no system
// call and no thread switch is needed for it (this may run inside an interrupt).
void frame_() {
    while (REG_VCOUNT != 192) {}
    while (REG_VCOUNT == 192) {}
}

bool aDown_() { return (REG_KEYINPUT & KEY_A) == 0; }

// Every button, X and Y with them (the other processor writes those two into memory, no interrupt here), and no longer
// than launchWaitForKeysUp() waits: three seconds.
void allUp_() {
    for (int i = 0; i < 180 && (keysCurrent() & (KEY_A | KEY_B | KEY_SELECT | KEY_START | KEY_RIGHT | KEY_LEFT | KEY_UP | KEY_DOWN | KEY_R | KEY_L | KEY_X | KEY_Y)); ++i) frame_();
}

} // namespace

extern "C" {
extern char __sp_usr[];   // the top of the main stack (Makefile IRQSTACK, Calico's ds9.ld)

// The report itself, on the fresh stack. `sp` is the stack it was called on.
[[noreturn]] __attribute__((used, noinline)) void navStopReport(u32 kind, u32 by, u32 value, u32 sp) {
    ExcptContext ctx = {};
    ctx.r[0] = value;
    ctx.r[13] = sp;
    ctx.r[14] = by;
    ctx.r[15] = by;
    crashRecordCapture(&ctx, kind, by, value);

    // A word to the second processor needs this one's interrupts for the link
    // between them (a request sent with all of them held never arrived). From
    // here only those two are switched on: nothing of the menu can run again.
    irqDisable(IRQ_ALL & ~(IRQ_FIFO_EMPTY | IRQ_FIFO_NOT_EMPTY));
    irqUnlock(g_held);
    fifoSendValue32(FIFO_USER_02, 0x4F444E53);   // 'SNDO': every sound channel off
    frame_();
    irqLock();

#ifdef START_PICTURE
    startPictureOff();
#endif
    REG_MASTER_BRIGHT = (2 << 14) | 16;           // the other screen: black
    consoleDemoInit();
    REG_BLDCNT_SUB = 0;
    REG_MASTER_BRIGHT_SUB = 0;
    BG_PALETTE_SUB[0] = 0;
    BG_PALETTE_SUB[255] = RGB15(31, 31, 31);
    iprintf(kind == CRASH_KIND_NO_MEMORY ? "\x1b[10;1HPorchlight ran out of memory."
                                         : "\x1b[10;4HPorchlight has stopped.");
    iprintf("\x1b[13;2HPress A to restart your DSi.");
#ifdef THEME_TRIAL
    iprintf("\x1b[16;2H%lu bytes, asked at %08lx", (unsigned long)value, (unsigned long)by);
#endif

    // A pressed and let go, counted from a moment with A up: a key that was
    // down when it happened does not restart, and none is held into the start.
    while (aDown_()) frame_();
    while (!aDown_()) frame_();
    while (aDown_()) frame_();
    allUp_();
    irqUnlock(g_held);
    fifoSendValue32(FIFO_USER_02, 1);
    for (;;) frame_();
}

// sp -> r3, the main stack's top -> sp, then the report. Never returns.
[[noreturn]] __attribute__((naked, noinline, target("arm"))) void navStopOnMainStack(u32 kind, u32 by, u32 value) {
    __asm__("mov r3, sp\n"
            "ldr sp, =__sp_usr\n"
            "ldr r12, =navStopReport\n"
            "bx r12\n"
            ".ltorg\n");
}
} // extern "C"

namespace {

[[noreturn]] __attribute__((noinline)) void navStop(u32 kind, u32 by, u32 value) {
    const IrqState held = irqLock();
    if (g_stopped) for (;;) frame_();   // the report itself failed: stay where it got to
    g_stopped = true;
    g_held = held;
    navStopOnMainStack(kind, by, value);
}

#if NAV_TEST_FAULT == 6 || NAV_TEST_FAULT == 7 || NAV_TEST_FAULT == 8
// Test builds only: the request for Mario Kart DS's cheat list (1,100 entries
// of 68 bytes) is refused.
bool testRefuse_(std::size_t n) {
    if (n != 74800) return false;
#if NAV_TEST_FAULT == 7
    static void *volatile last;  // kept, so the compiler cannot drop the requests
    while ((last = malloc(4096)) != nullptr) {}     // and not one byte is left for the report
    while ((last = malloc(16)) != nullptr) {}
#elif NAV_TEST_FAULT == 8
    abort();
#endif
    return true;
}
#else
inline bool testRefuse_(std::size_t) { return false; }
#endif

#if NAV_TEST_FAULT == 9
// Test builds only: refusals to order, and what came of them, for a reader of the saved memory.
struct { u32 least, most, from, left; } g_rules[8];
int g_ruleCount = -1;
volatile bool g_ruleOff = false;   // volatile: the compiler knows malloc() and drops a switch set only for it
u32 g_given = 0;   // what the piece given back still holds: requests that cannot be refused get that much, whatever the rules say
extern "C" { struct { u32 bytes, by, at; } navTestRefused[64]; u32 navTestRefusedCount = 0, navTestSpares = 0; }
void testNote_(u32 bytes, u32 by) {
    navTestRefused[navTestRefusedCount++ % 64] = {bytes, by, vblankCount};
}
bool testRule_(std::size_t n) {
    if (g_ruleOff) return false;
    for (int i = 0; i < g_ruleCount; ++i) {
        auto &r = g_rules[i];
        if (n < r.least || n > r.most || vblankCount < r.from || !r.left) continue;
        --r.left;
        return true;
    }
    return false;
}
void testRead_() {
    if (g_ruleCount >= 0) return;
    int count = 0;
    if (FILE *f = fopen("sd:/_nds/refuse.txt", "r")) {
        char line[64];
        while (count < 8 && fgets(line, sizeof(line), f)) {
            auto &r = g_rules[count];
            if (sscanf(line, "%lu %lu %lu %lu", &r.least, &r.most, &r.from, &r.left) == 4) ++count;
        }
        fclose(f);
    }
    g_ruleCount = count;
}
void testSpareUsed_(std::size_t n, void *by) {
    g_ruleOff = by != nullptr;
    if (by) { ++navTestSpares; g_given = SpareBytes; testNote_(n | 1u << 31, reinterpret_cast<u32>(by) & ~1u); }
}
bool testGiven_(std::size_t n) {   // out of what is left of that piece?
    if (g_spare || n > g_given || !testRule_(n)) return false;
    return true;
}
struct { void *p; u32 n; } g_lent[32];   // what was handed out of it, until it comes back
void testLent_(void *p, u32 n) {
    for (auto &l : g_lent) if (p && !l.p) { l = {p, n}; g_given -= n; return; }
}
void testBack_(void *p) {
    for (auto &l : g_lent) if (p && l.p == p) { g_given += l.n; l.p = nullptr; return; }
}
#else
inline void testSpareUsed_(std::size_t, void *) {}
#endif

__attribute__((always_inline)) inline void *must_(std::size_t n, void *by) {
#if NAV_TEST_FAULT == 9
    const bool lent = testGiven_(n);
    if (lent) g_ruleOff = true;
#endif
    void *p = testRefuse_(n) ? nullptr : malloc(n ? n : 1);
#if NAV_TEST_FAULT == 9
    g_ruleOff = false;
    if (lent) testLent_(p, n);
#endif
    if (__builtin_expect(p == nullptr, 0) && givesWay_(true)) p = malloc(n ? n : 1);
    if (__builtin_expect(p == nullptr, 0) && g_spare) {
        void *const spare = g_spare;
        g_spare = nullptr;
        free(spare);
        testSpareUsed_(n, by);
        p = malloc(n ? n : 1);
        testSpareUsed_(0, nullptr);
#if NAV_TEST_FAULT == 9
        testLent_(p, n);
#endif
    }
    if (__builtin_expect(p == nullptr, 0)) navStop(CRASH_KIND_NO_MEMORY, reinterpret_cast<u32>(by) & ~1u, n);
    return p;
}

} // namespace

// Each is its own function (never one calling the other), so "who asked" is the caller of `new`.
__attribute__((no_icf)) void *operator new(std::size_t n) { return must_(n, __builtin_return_address(0)); }
__attribute__((no_icf)) void *operator new[](std::size_t n) { return must_(n, __builtin_return_address(0)); }
void *operator new(std::size_t n, const std::nothrow_t &) noexcept { return malloc(n ? n : 1); }
void *operator new[](std::size_t n, const std::nothrow_t &) noexcept { return malloc(n ? n : 1); }
#if NAV_TEST_FAULT == 9
void operator delete(void *p) noexcept { testBack_(p); free(p); }
void operator delete[](void *p) noexcept { testBack_(p); free(p); }
void operator delete(void *p, std::size_t) noexcept { testBack_(p); free(p); }
void operator delete[](void *p, std::size_t) noexcept { testBack_(p); free(p); }
#endif

extern "C" {

void abort(void) { navStop(CRASH_KIND_STOPPED, reinterpret_cast<u32>(__builtin_return_address(0)) & ~1u, 0); }

void *__real__malloc_r(struct _reent *, size_t);
void *__wrap__malloc_r(struct _reent *r, size_t n) {
#if NAV_TEST_FAULT == 9
    void *p = testRule_(n) ? nullptr : __real__malloc_r(r, n);
    if (!p) testNote_(n, 0);
#else
    void *p = __real__malloc_r(r, n);
#endif
    while (__builtin_expect(p == nullptr, 0) && givesWay_(false)) p = __real__malloc_r(r, n);
    if (__builtin_expect(p == nullptr, 0)) {
        ++g_refused.count;
        g_refused.bytes = n;
        g_refused.atMs = static_cast<u32>(navMonotonicMs());
    }
    return p;
}

void navSpareMemory(void) {
#if NAV_TEST_FAULT == 9
    testRead_();
#endif
    g_menu = threadGetSelf();
    static u32 tried = 0;
    if (g_spare || !isDSiMode()) return;   // a DS's 4 MB have no such piece to lay aside
    if (tried && static_cast<u32>(vblankCount) - tried < 60) return;
    tried = vblankCount | 1;
#if NAV_TEST_FAULT == 9
    g_spare = malloc(SpareBytes);   // its rules hold here too
#else
    g_spare = __real__malloc_r(_REENT, SpareBytes);   // not counted when refused: a crash record speaks of what somebody needed
#endif
}

uint32_t navRefusedMemory(uint32_t *bytes, uint32_t *atMs) {
    if (g_refused.count) { *bytes = g_refused.bytes; *atMs = g_refused.atMs; }
    return g_refused.count;
}

} // extern "C"
#endif // !HOME_GUEST

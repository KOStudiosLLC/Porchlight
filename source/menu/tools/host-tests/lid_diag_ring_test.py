#!/usr/bin/env python3
"""The lid ring (navLidDiag.h/.cpp): lid, sleep, wake and power-management records
are never lost to the general diagnostic queue's overflow.

the test DSi's v59e36 log had no lid lines at all: "diag queue dropped=258 truncated=4
retained=32; events_after_last_checkpoint_may_be_missing" - the general queue
(navLog, navCatalogue.cpp, 32 lines, newest kept) had overflowed across the lid.

This compiles on the host, under ASan/UBSan:
  - the REAL navLidDiag.cpp and navLidDiag.h, whole;
  - the REAL general queue: navCatalogue.cpp from its buffers through navLog(),
    and navLogNextSequence();
  - the REAL flush: navCatalogue.cpp's navLogService(), its gates included, with
    only its 600-VB statistics block taken out (ring/cache/span statistics, which
    touch neither queue); the card is a host file, and fclose() can be made to fail;
and runs, with NAV_TRACE on:
  1 a lid cycle (close, black, 400 VB shut, open) under 700 general lines: every
    lid record is in the file, in order, numbered in between the general lines,
    while the general queue reports its drops; the shut samples are capped at 5;
  2 three cycles with no flush between (24 records, 16 slots): every close,
    black and open is kept, the shut samples go first, and the losses are counted;
  3 a write that fails (fclose): the records stay and go out once on the next;
  4 lid records alone (the general queue empty, the 600-VB stats wait pending)
    are written at the next safe flush;
  5 Calico's power-management handler (the ARM9's PmEvent_OnSleep/OnWakeup/
    OnReset) only counts; the main thread's next pass logs the counts once;
  6 with NAV_TRACE off: no handler registered, nothing recorded, nothing written;
  and with it on, the first record says whether sleep mode lets customSleep run.
Negative controls (each must be caught by the named check): lid records sent
through the general queue; the ring evicting oldest-first; the flush gate without
the ring; records forgotten on a failed write; the shut-sample cap removed.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from lid_harness import function, between, mutate  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
INC = ROOT / 'romsel_dsimenutheme/arm9/include'
UNI = ROOT / 'universal/include'

SHIMS = {
    'nds/ndstypes.h': (ROOT / 'tools/host-tests/shim/nds/ndstypes.h').read_text(),
    'nds.h': '#pragma once\n#include "nds/ndstypes.h"\n'
             'extern u32 REG_POWERCNT, REG_DISPCNT, REG_DISPCNT_SUB, REG_IME;\n'
             'extern u16 REG_MASTER_BRIGHT, REG_MASTER_BRIGHT_SUB;\n'
             'enum { KEY_LID = 1 << 13 };\nu32 keysHeld(void);\n',
    # The pinned SDK's pm.h types (calico/nds/pm.h), the calls navLidDiag.cpp makes.
    'calico/nds/pm.h': '#pragma once\n'
             'typedef enum PmEvent { PmEvent_OnSleep = 0, PmEvent_OnWakeup = 1, PmEvent_OnReset = 2 } PmEvent;\n'
             'typedef void (*PmEventFn)(void *user, PmEvent event);\n'
             'typedef struct PmEventCookie PmEventCookie;\n'
             'struct PmEventCookie { PmEventCookie *next; PmEventFn handler; void *user; };\n'
             'void pmAddEventHandler(PmEventCookie *cookie, PmEventFn handler, void *user);\n'
             'bool pmIsSleepAllowed(void);\nvoid pmSetSleepAllowed(bool allowed);\n',
    'common/twlmenusettings.h': '#pragma once\n'
             'struct TestSettings { int navTrace = 1; int logging = 0; bool sleepMode = true; };\n'
             'TestSettings &ms();\n',
}


def parts(mut=None):
    mut = mut or {}

    def src(rel):
        text = (SRC / rel).read_text()
        for old, new in mut.get(rel, []):
            text = mutate(text, old, new)
        return text

    cat = src('navCatalogue.cpp')
    p = {'diag_cpp': src('navLidDiag.cpp'), 'diag_h': src('navLidDiag.h')}
    p['queue'] = between(cat, '#define NAVLOG_LINES 32', function(cat, 'void navLog(const char *fmt, ...) {'))
    p['seq'] = function(cat, 'u32 navLogNextSequence(void) {')
    svc = function(cat, 'void navLogService(bool idle) {')
    stats = between(svc, '\tif ((vblankCount - lastLogVb) >= 600) {', '\t\tlastLogVb = vblankCount;\n\t}\n')
    p['service'] = svc.replace(stats, '')
    return p


TEST = r'''
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "nds.h"
#include "calico/nds/pm.h"
#include "common/twlmenusettings.h"
#include "navLidDiag.h"
#define CHECK(name, cond) do { if (!(cond)) { printf("FAILED %s (line %d)\n", name, __LINE__); exit(1); } } while (0)

// ---- the console around the code ---------------------------------------------------
volatile u32 vblankCount = 1000;
u32 REG_POWERCNT = 0x820F, REG_DISPCNT = 0x00011F00, REG_DISPCNT_SUB = 0x00010F00, REG_IME = 1;
u16 REG_MASTER_BRIGHT = 0, REG_MASTER_BRIGHT_SUB = 0;
static u32 held = 0;
u32 keysHeld(void) { return held; }
static TestSettings settings;
TestSettings &ms() { return settings; }
static bool traceOn = true;
bool navTrace(void) { return traceOn; }
u32 navTicks(void) { return vblankCount * 560190u; }
u64 navMonotonicMs(void) { return (u64)vblankCount * 1000u / 60u; }
bool gamePreviewOwnsTopScreen(void) { return true; }
bool gamePreviewBusy(void) { return false; }
bool gamePreviewLidHolding() { return false; }
static PmEventFn pmHandler = nullptr; static void *pmUser = nullptr; static int pmRegistrations = 0;
void pmAddEventHandler(PmEventCookie *c, PmEventFn h, void *u) { c->handler = h; c->user = u; pmHandler = h; pmUser = u; ++pmRegistrations; }
bool pmIsSleepAllowed(void) { return false; }
void pmSetSleepAllowed(bool) {}
// navLogService()'s other gates: all quiet.
bool cardRunBusy() { return false; }
bool gameSfxPriming() { return false; }
bool navInputPending() { return false; }
static bool budget = false;
bool navCardBudgetTaken() { return budget; }
void navTakeCardBudget() { budget = true; }
void previewLogCapOnce() {}
struct Sys { bool isRunFromSD() { return true; } } sysObj;
Sys &sys() { return sysObj; }
void navTraceLogBegin(void *) {}
void navTraceLogEnd(void *) {}
static int ioFailures = 0;
void navTraceLogResult(bool ok) { if (!ok) ++ioFailures; }
// The card: preview.log is a host file; the next fclose() can be made to fail.
static std::string cardPath; static bool failClose = false;
static FILE *testFopen(const char *, const char *mode) { return fopen(cardPath.c_str(), mode); }
static int testFclose(FILE *f) { const int r = fclose(f); if (failClose) { failClose = false; return EOF; } return r; }

// ---- the general queue: navCatalogue.cpp, verbatim ------------------------------------
namespace {
%%QUEUE%%
}
void navLogNote(const char *text) { if (text && text[0]) navLog("%s", text); }
%%SEQ%%
#define fopen testFopen
#define fclose testFclose
%%SERVICE%%
#undef fopen
#undef fclose

// ---- reading the card back -----------------------------------------------------------
static std::vector<std::string> card() {
    std::vector<std::string> out; FILE *f = fopen(cardPath.c_str(), "rb"); if (!f) return out;
    char line[512]; while (fgets(line, sizeof line, f)) { std::string s(line); while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); out.push_back(s); }
    fclose(f); return out;
}
static void wipeCard() { FILE *f = fopen(cardPath.c_str(), "wb"); if (f) fclose(f); }
static std::vector<std::string> lidLines(const std::vector<std::string> &c) { std::vector<std::string> o; for (auto &s : c) if (s.rfind("[lid=", 0) == 0) o.push_back(s); return o; }
static bool has(const std::string &s, const char *t) { return s.find(t) != std::string::npos; }
static unsigned long field(const std::string &s, const char *key) { const size_t at = s.find(key); return at == std::string::npos ? ~0ul : strtoul(s.c_str() + at + strlen(key), nullptr, 10); }
static const std::string *find(const std::vector<std::string> &c, const char *t) { for (auto &s : c) if (has(s, t)) return &s; return nullptr; }
static void flush() { budget = false; lastWriteVb = vblankCount - 1000; logHasWritten = true; navLogService(true); }
static int general = 0;
static void chatter(int n) { for (int i = 0; i < n; ++i) navLog("nav: general line %d", general++); }
static void lidCycle(int shutVb, int chatterPerVb) {
    held = KEY_LID;
    navLidDiag(NavLidDiagClose); chatter(20);
    for (int i = 0; i < 30; ++i) { ++vblankCount; chatter(chatterPerVb); }
    navLidDiag(NavLidDiagBlack);
    for (int i = 0; i < shutVb; ++i) { ++vblankCount; navLidDiag(NavLidDiagShut); chatter(chatterPerVb); }
    held = 0;
    navLidDiag(NavLidDiagOpen); chatter(20);
}

int main(int argc, char **argv) {
    cardPath = argv[1];
    const std::string mode = argv[2];
    if (mode == "off") {
        traceOn = false; settings.navTrace = 0; settings.logging = 0;
        navLidDiagInit();
        CHECK("trace off: nothing registered", pmRegistrations == 0);
        lidCycle(400, 1); navLidDiagFrame();
        CHECK("trace off: nothing recorded", !navLidDiagPending());
        wipeCard(); flush();
        CHECK("trace off: nothing written", lidLines(card()).empty());
        printf("off ok\n"); return 0;
    }
    navLidDiagInit();
    CHECK("the power-management handler registered once, with NAV_TRACE on", pmRegistrations == 1 && pmHandler);
    navLidDiagInit();
    CHECK("the power-management handler registered once, with NAV_TRACE on", pmRegistrations == 1);
    wipeCard(); flush();
    { auto l = lidLines(card());
      CHECK("the first record says whether customSleep can run", l.size() == 1 && has(l[0], "] lid diag on sleepmode=1 sleepok=0 ")); }

    // 1: one lid cycle under 700+ general lines.
    wipeCard();
    chatter(100);
    lidCycle(400, 1);
    chatter(100);
    flush();
    auto c = card(); auto lid = lidLines(c);
    const std::string *q = find(c, "diag queue dropped=");
    CHECK("the general queue overflowed (the v59e36 condition)", q && field(*q, "dropped=") > 200);
    CHECK("lid records survive a general-queue overflow", lid.size() >= 2 && has(lid.front(), "] lid close ") && has(lid.back(), "] lid open "));
    { int shutRecs = 0; for (auto &s : lid) shutRecs += has(s, "] lid shut ");
      CHECK("shut samples capped at 5", shutRecs == 5 && !lid.empty() && has(lid.back(), " samples=5+2 ")); }
    CHECK("lid records survive a general-queue overflow", lid.size() == 8);
    const char *order[8] = {"] lid close rtc=", "] lid black after=30VB ", "] lid shut n=1 for=60VB ", "] lid shut n=2 for=120VB ",
                            "] lid shut n=3 for=180VB ", "] lid shut n=4 for=240VB ", "] lid shut n=5 for=300VB ", "] lid open shut=430VB "};
    for (int i = 0; i < 8; ++i) CHECK("lid records survive a general-queue overflow", has(lid[i], order[i]));
    CHECK("each record carries the ARM9 state", has(lid[0], " sleepok=0 powcnt=820F mb=0000/0000 disp=00011F00/00010F00 preview=1/0/0 pm=0/0/0"));
    CHECK("each record carries the ARM9 state", has(lid[7], " ms=716"));
    unsigned long prev = 0;
    for (auto &s : lid) { const unsigned long e = field(s, "event="); CHECK("lid records numbered in the general sequence, in order", e != ~0ul && e > prev); prev = e; }
    CHECK("lid records numbered in the general sequence, in order", field(lid[0], "event=") > 100 && field(lid[7], "event=") < (unsigned long)general);
    CHECK("the ring's summary line", find(c, "lid ring: records=8 total=9 evicted_shut=0 evicted_key=0 truncated=0"));
    CHECK("the lid lines come before the queue's drop line", find(c, "lid ring:") < q);
    CHECK("written records are forgotten", !navLidDiagPending());
    wipeCard(); chatter(1); flush();
    CHECK("written records are forgotten", lidLines(card()).empty());

    // 2: three cycles, no flush between them: 24 records into 16 slots.
    wipeCard();
    for (int k = 0; k < 3; ++k) { lidCycle(400, 0); vblankCount += 5; }
    flush();
    lid = lidLines(card());
    int closes = 0, blacks = 0, opens = 0, shuts = 0;
    for (auto &s : lid) { closes += has(s, "] lid close "); blacks += has(s, "] lid black "); opens += has(s, "] lid open "); shuts += has(s, "] lid shut "); }
    CHECK("every close/black/open kept across 3 unflushed cycles", closes == 3 && blacks == 3 && opens == 3);
    CHECK("every close/black/open kept across 3 unflushed cycles", shuts == 7 && lid.size() == 16);
    CHECK("the ring's losses are counted", find(card(), "lid ring: records=16 total=33 evicted_shut=8 evicted_key=0"));
    CHECK("every close/black/open kept across 3 unflushed cycles", has(lid[0], "] lid close ") && has(lid[15], "] lid open "));

    // 3: a write that fails keeps the records, and the next one writes them once.
    wipeCard();
    lidCycle(100, 0);
    failClose = true; flush();
    CHECK("a failed write keeps the lid records", ioFailures == 1 && navLidDiagPending());
    wipeCard(); flush();
    lid = lidLines(card());
    CHECK("a failed write keeps the lid records", lid.size() == 5 && has(lid[0], "] lid close ") && has(lid[4], "] lid open "));
    CHECK("a failed write keeps the lid records", !navLidDiagPending());

    // 4: lid records alone, the general queue empty and its 600-VB wait pending.
    wipeCard(); chatter(1); flush(); wipeCard();
    lastLogVb = vblankCount;
    vblankCount += 61;
    held = KEY_LID; navLidDiag(NavLidDiagClose); held = 0; navLidDiag(NavLidDiagOpen);
    CHECK("lid records alone are written at the next safe flush", logCount == 0);
    flush();
    CHECK("lid records alone are written at the next safe flush", lidLines(card()).size() == 2);

    // 5: the power-management handler counts; the main thread logs the counts once.
    wipeCard();
    const u32 sleptAt = vblankCount;
    pmHandler(pmUser, PmEvent_OnSleep);
    vblankCount += 7;
    pmHandler(pmUser, PmEvent_OnWakeup);
    CHECK("the pm handler only counts", !navLidDiagPending());
    navLidDiagFrame(); navLidDiagFrame();
    char want[96]; snprintf(want, sizeof want, "] pm event sleep=1 wake=1 reset=0 last=1 at vb=%lu ", (unsigned long)(sleptAt + 7));
    flush(); lid = lidLines(card());
    CHECK("pm handler counted and logged from the main loop", lid.size() == 1 && has(lid[0], want));
    wipeCard(); held = KEY_LID; navLidDiag(NavLidDiagClose); held = 0; flush(); lid = lidLines(card());
    CHECK("pm handler counted and logged from the main loop", lid.size() == 1 && has(lid[0], " pm=1/1/0"));

    printf("on ok: %d general lines, lid records kept through a %lu-line overflow\n", general, field(*q, "dropped="));
    return 0;
}
'''


def build_and_run(p, label='lid-diag'):
    with tempfile.TemporaryDirectory(prefix=label + '-') as d:
        d = Path(d)
        for name, body in SHIMS.items():
            f = d / 'shim' / name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(body)
        # The (possibly mutated) sources under test, found before the tree's own.
        (d / 'src').mkdir()
        (d / 'src/navLidDiag.h').write_text(p['diag_h'])
        (d / 'src/navLidDiag.cpp').write_text(p['diag_cpp'])
        test = d / 'test.cpp'
        test.write_text(TEST.replace('%%QUEUE%%', p['queue']).replace('%%SEQ%%', p['seq']).replace('%%SERVICE%%', p['service']))
        inc = ['-I', str(d / 'src'), '-I', str(d / 'shim'), '-I', str(SRC), '-I', str(INC), '-I', str(UNI)]
        san = ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
        exe = d / 'test'
        r = subprocess.run(['clang++', '-std=c++17', *san, '-Wall', '-Wno-unused-function', '-Wno-unused-variable', *inc,
                            str(test), str(d / 'src/navLidDiag.cpp'), '-o', str(exe)], capture_output=True, text=True)
        if r.returncode:
            return False, 'build failed:\n' + r.stderr
        out, ok = '', True
        for mode in ('on', 'off'):
            r = subprocess.run([str(exe), str(d / 'preview.log'), mode], capture_output=True, text=True)
            out += r.stdout + r.stderr
            if r.returncode:
                ok = False
                break
        return ok, out


ok, out = build_and_run(parts())
if not ok:
    sys.exit('FAIL: the lid ring\n' + out)
report = [l for l in out.splitlines() if l.startswith('on ok')][0]

D, H, C = 'navLidDiag.cpp', 'navLidDiag.h', 'navCatalogue.cpp'
controls = [
    ('lid records sent through the general queue', ('the first record says whether customSleep can run',
                                                     'lid records survive a general-queue overflow'),
     {D: [('u32 navLogNextSequence(void);', 'u32 navLogNextSequence(void);\nvoid navLogNote(const char *text);'),
          ('\tring.push(kind, navLogNextSequence(), vblankCount, navTicks(), text);\n',
           '\t(void)kind; navLogNote(text);\n')]}),
    ('the ring evicting oldest-first', 'every close/black/open kept across 3 unflushed cycles',
     {H: [('if (rec[i].kind == Shut) { victim = i; break; }', 'if (false) { victim = i; break; }')]}),
    ('the flush gate without the ring', 'lid records alone are written at the next safe flush',
     {C: [('if (!logCount && !navLidDiagPending() && (vblankCount - lastLogVb) < 600) return;',
           'if (!logCount && (vblankCount - lastLogVb) < 600) return;')]}),
    ('records forgotten on a failed write', 'a failed write keeps the lid records',
     {C: [('if(success){logCount=logHead=0;logDropped=logTruncated=0;navLidDiagWritten(lidWritten);}',
           'navLidDiagWritten(lidWritten);if(success){logCount=logHead=0;logDropped=logTruncated=0;}')]}),
    ('the shut-sample cap removed', 'shut samples capped at 5',
     {D: [('if (shutSamples >= kShutSamplesMax) { ++shutSkipped; return; }', 'if (false) { ++shutSkipped; return; }')]}),
]
for name, check, mut in controls:
    ok, out = build_and_run(parts(mut), label='lid-diag-nc')
    checks = check if isinstance(check, tuple) else (check,)
    if ok or not any(('FAILED ' + c + ' ') in out for c in checks):
        sys.exit('FAIL: negative control "%s" was not caught by "%s":\n%s' % (name, check, out[-2000:]))
print('PASS: %s; 3 unflushed cycles keep every close/black/open; a failed write keeps them; lid records alone flush; '
      'the pm handler only counts and the main loop logs it; NAV_TRACE off registers and records nothing; '
      '%d negative controls caught (general queue, oldest-first eviction, flush gate, failed write, sample cap) (ASan/UBSan)'
      % (report[len('on ok: '):], len(controls)))

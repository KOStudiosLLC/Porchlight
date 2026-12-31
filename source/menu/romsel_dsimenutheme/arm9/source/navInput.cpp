#include "navEarly.h"
#include "graphics/tilePageMenu.h"
bool navTransitionTurnAhead(int travelDirection); unsigned navTransitionAhead();   // navTransition.h, which needs gl2d
extern "C" void hgServiceKeysForget(void);   // homeGuestRuntime.h
#include "common/brightnessReport.h"
#include <nds.h>
#include "stage0/frameProbe.h" // Stage 0c probe: no-op outside the probe build
#include "navThings.h"
#include "navInput.h"
#include "navArbiterWiring.h"
#include "navSelectSheetView.h"
#include "navConsoleEvents.h"
#include "common/legacyFifoCompat.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "navTrace.h"
#include "graphics/navFooter.h"
#include "navCatalogue.h"
#include <cstdio>

// The arbiter reads the pad in this SDK's own bits (calico's libnds: the lid is
// the hinge at bit 12, the pen bit 14), and a page it decides is its shoulder's
// bit, which is also the D-pad queue's Prev/Next.
static_assert(NavArb::KA == KEY_A && NavArb::KB == KEY_B && NavArb::KSelect == KEY_SELECT &&
              NavArb::KStart == KEY_START && NavArb::KRight == KEY_RIGHT && NavArb::KLeft == KEY_LEFT &&
              NavArb::KUp == KEY_UP && NavArb::KDown == KEY_DOWN && NavArb::KR == KEY_R && NavArb::KL == KEY_L &&
              NavArb::KX == KEY_X && NavArb::KY == KEY_Y && NavArb::KLid == KEY_LID && NavArb::KTouch == KEY_TOUCH,
              "navInputArbiter.h's key bits must be this SDK's KEY_* bits");
static_assert(NavDpad::Prev == KEY_L && NavDpad::Next == KEY_R, "a decided page is its shoulder's bit");

extern volatile u32 vblankCount;
// The input arbiter, run with every read of the pad (navArbiterWiring.h).
static NavArbiterWiring wiring;
static NavDpad dpad;
static volatile bool active = false;
static NavReaderButtons reader;
static volatile bool readerActive = false;
// A lift-and-carry's buttons. Disarmed (sample() does nothing) outside a carry.
static NavKeyLatch carryButtons;
// A modal's edge keys (Details, the open case). Disarmed outside the modal.
static NavKeyLatch modalButtons;

// Same samples used by the input consumers, in VBlank and at main-loop takes.
// A missing edge proves nothing if the trace overflowed; sub-sample taps can
// remain unseen. No formatting, allocation, or SD I/O occurs in the IRQ.
static const unsigned NavKeyRawMask = 0x3FFF;   // include the ARM7-relayed lid bit
static NavKeyRawRing keyRawRing;
static unsigned int keyRawPrev = 0;
static unsigned sampleKeysForTrace();
// Every sampler's read of the pad: the arbiter first (navArbiterWiring.h).
static unsigned readPad();
static unsigned judge(unsigned keys, uint32_t events = 0);
static NavKeyDecide keyDecideRing;

// The catcher's decision hook. Installed only while the trace is on; a null
// decider (trace off) makes every noteDecision() a single null check.
struct KeyTraceDecider : public NavKeyCatcher::Decider {
    void decide(NavKeyCatcher::DecideCode code, unsigned key, unsigned char late) const override {
        keyDecideRing.push((unsigned char)code, (unsigned char)key, late, vblankCount);
    }
};
static KeyTraceDecider keyTraceDecider;

static const char *keyDecideName(NavKeyCatcher::DecideCode code, unsigned char late) {
    switch (code) {
        case NavKeyCatcher::Banked:              return late ? "banked_late" : "banked";
        case NavKeyCatcher::Delivered:           return "delivered";
        case NavKeyCatcher::DiscardedViewBound:  return "discarded_view_bound";
        case NavKeyCatcher::DiscardedViewChange: return "discarded_view_change";
        case NavKeyCatcher::DroppedOverflow:     return "dropped_slots_full";
        case NavKeyCatcher::HandedOver:          return "handed_over_modal";
        case NavKeyCatcher::IgnoredOff:          return "ignored_off";
        case NavKeyCatcher::IgnoredSuspended:    return "handed_over_suspended";
        case NavKeyCatcher::MergedIntoBanked:    return "merged_into_banked";
    }
    return "unknown";
}

// Main loop only. Never call from the ISR. Popping runs inside
// enterCriticalSection() (which masks the vblank IRQ - see the rings in
// navInput.h for why the drain must own the IRQ), kept to the bare minimum:
// a bounded number of RAM-to-RAM copies. The navLogNote calls run OUTSIDE
// the critical section, house style (every other navLogNote call site is
// outside one too): the notes feed the RAM log queue only (navLog,
// navCatalogue.cpp:102); the card write is navLogService's, main-thread
// only (navCatalogue.cpp:1017-1063). No-op when the trace is off.
void navKeyTraceDrain(void) {
    if (!navTrace()) return;
    NavKeyRawRing::Entry raws[NavKeyRawRing::Capacity];
    NavKeyDecide::Entry decs[NavKeyDecide::Capacity];
    unsigned nRaw = 0, nDec = 0;
    const int irq = enterCriticalSection();
    NavKeyRawRing::Entry e;
    while (nRaw < NavKeyRawRing::Capacity && keyRawRing.pop(e)) raws[nRaw++] = e;
    NavKeyDecide::Entry d;
    while (nDec < NavKeyDecide::Capacity && keyDecideRing.pop(d)) decs[nDec++] = d;
    const unsigned rawOverflow = keyRawRing.overflowCount();
    const unsigned decOverflow = keyDecideRing.overflowCount();
    leaveCriticalSection(irq);
    for (unsigned i = 0; i < nRaw; ++i) {
        char note[96];
        snprintf(note, sizeof(note), "keyraw vb=%lu down=%04X up=%04X raw=%04X state=%u",
                 (unsigned long)raws[i].vb, raws[i].down, raws[i].up, raws[i].raw, raws[i].state);
        navLogNote(note);
    }
    static unsigned lastRawOverflow = 0;
    if (rawOverflow != lastRawOverflow) {
        char note[96];
        snprintf(note, sizeof(note), "keyraw ring overflow +%lu (total %lu): edges were seen but not logged",
                 (unsigned long)(rawOverflow - lastRawOverflow), (unsigned long)rawOverflow);
        navLogNote(note);
        lastRawOverflow = rawOverflow;
    }
    static unsigned lastDecOverflow = 0;
    if (decOverflow != lastDecOverflow) {
        char note[96];
        snprintf(note, sizeof(note), "keydec ring overflow +%u total=%u", decOverflow-lastDecOverflow, decOverflow);
        navLogNote(note);
        lastDecOverflow = decOverflow;
    }
    for (unsigned i = 0; i < nDec; ++i) {
        char note[96];
        snprintf(note, sizeof(note), "keydec vb=%lu code=%u %s key=%02X",
                 (unsigned long)decs[i].vb, decs[i].code,
                 keyDecideName((NavKeyCatcher::DecideCode)decs[i].code, decs[i].late), decs[i].key);
        navLogNote(note);
    }
}

// The cover and manual reader owns the pad: SELECT is its modifier only for the
// console's brightness chord, so a SELECT tap there opens nothing of Details'.
void navReaderInputBegin(int page, int pages, bool plain) {
    const int irq = enterCriticalSection();
    wiring.own(NavArb::CtxReader, sampleKeysForTrace(), vblankCount);
    reader.reset(page,pages,readPad(),plain); readerActive=true; leaveCriticalSection(irq);
}
void navReaderInputEnd() { const int irq=enterCriticalSection(); readerActive=false; leaveCriticalSection(irq); }
unsigned navReaderInputHeld() { return reader.previous; }
unsigned navReaderInputPoll(int &target, unsigned wanted) {
    const int irq=enterCriticalSection(); reader.sample(readPad()); target=reader.target;
    const unsigned down=reader.take(wanted); leaveCriticalSection(irq); return down;
}
NavReaderMoves navReaderInputMoves() {
    const int irq=enterCriticalSection(); reader.sample(readPad()); const NavReaderMoves m=reader.moves(); leaveCriticalSection(irq); return m;
}

static volatile bool cancelActive=false, cancelRequested=false, cancelHeld=false;
static void sampleCancel(unsigned keys) {
    const bool held=keys&KEY_B;
    if(held&&!cancelHeld) cancelRequested=true;
    cancelHeld=held;
}
void navCancelInputBegin() {
    const int irq=enterCriticalSection();cancelHeld=readPad()&KEY_B;
    cancelRequested=false;cancelActive=true;leaveCriticalSection(irq);
}
void navCancelInputEnd() {
    const int irq=enterCriticalSection();cancelActive=false;leaveCriticalSection(irq);
}
bool navCancelInputActive() { return cancelActive; }
bool navCancelInputCalls() { return cancelActive && cancelRequested; }
bool navCancelInputRequested() {
    const int irq=enterCriticalSection();sampleCancel(readPad());
    const bool result=cancelRequested;leaveCriticalSection(irq);return result;
}

// V57k: one catcher replaces the V43 Back latch and the V49 idle latch. See
// navInput.h for the rule it implements and for why both of those types are
// still declared there.
//
// A is view-bound: it activates the tile under the cursor, so an edge banked
// while a page is being replaced is discarded rather than applied to a page the
// player has not seen. B is not: it leaves the screen the player is on, and it
// crosses a view change by design - that is what V43 was for.
static NavKeyCatcher catcher;
// The pen on a word in a sheet's bar is that word's button, for as long as it stays down: every rule for a button holds for it.
// Only a pen that comes down on a sheet that stands. Interrupts are off here (the VBlank, or a critical section).
static unsigned penAsKey(unsigned keys) {
    static bool down = true;
    static unsigned key = 0;
    if (!(keys & KEY_TOUCH)) { down = false; key = 0; }
    else if (!down) { down = true; touchPosition at; touchRead(&at); key = navFooterSheetTouch(at.px, at.py); }
    return keys | key;
}
static unsigned sampleKeysForTrace() {
    // The one raw key read; the Stage 0c probe build ORs in its scripted keys here.
    const unsigned keys = penAsKey(STAGE0_RAW_KEYS(keysCurrent()));
    if (navTrace()) {
        const unsigned raw = keys & NavKeyRawMask;
        keyRawRing.pushEdge(raw, vblankCount, keyRawPrev, catcher.state);
        const unsigned edges = raw & ~keyRawPrev & (KEY_A | KEY_B);
        if (!catcher.armed()) {
            for (unsigned bit = KEY_A; bit <= KEY_B; bit <<= 1)
                if (edges & bit) keyDecideRing.push(catcher.state == NavKeyCatcher::Off
                    ? NavKeyCatcher::IgnoredOff : NavKeyCatcher::IgnoredSuspended, bit, 0, vblankCount);
        }
        keyRawPrev = raw;
    }
    return keys;
}

// X, Y and START joined A and B on 2026-09-23: the browse loop read them from
// keysDown() once per pass, so a short press that began and ended inside a long
// pass (the theme music's once-a-second card refill) was seen by nobody - the
// rig lost 2/60 four-frame Y taps on Browse (the pastel theme), the class the
// lost-press lane fixed for Details. Like A they are view-bound: a press made
// while a page is being replaced never acts on the new page. SELECT and the
// keys held under it never reach the catcher (judge() masks what the arbiter
// claimed), so SELECT+X stays the arbiter's.
static const unsigned NavCatcherMask = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START;
static const unsigned NavCatcherViewBound = KEY_A | KEY_X | KEY_Y | KEY_START;

unsigned navKeyCatcherKeys() { return NavCatcherMask; }

void navKeyCatcherViewBuilding() {
    const int irq=enterCriticalSection();
    catcher.viewBuilding(NavCatcherMask,NavCatcherViewBound,readPad(),vblankCount);
    leaveCriticalSection(irq);
}
void navKeyCatcherViewReady() {
    const int irq=enterCriticalSection();catcher.viewReady(readPad(),vblankCount);leaveCriticalSection(irq);
}
void navKeyCatcherViewChanging(unsigned through) {
    const int irq=enterCriticalSection();
    const unsigned before=catcher.discarded;
    catcher.viewChanging(readPad(),vblankCount,through);
    const unsigned after=catcher.discarded;
    leaveCriticalSection(irq);
    if (after!=before && navTrace()) {
        char note[80];
        snprintf(note,sizeof(note),"nav: key discarded at view change n=%u",after);
        navLogNote(note);
    }
}
void navKeyCatcherSuspend() {
    const int irq=enterCriticalSection();catcher.suspend(readPad(),vblankCount);leaveCriticalSection(irq);
}
// A loop that scans the pad itself is taking it (every one says so here, on the
// way in), and a launch is handing the console over: the arbiter hands the pad
// on too, so no shortcut of Browse's - a page, the lock - acts there. Until each
// loop names its own context (PLAN step 7) they share the dialog context.
//
// The arrows' queue stops here too, not at the press that led here: an arrow behind a button that opened
// nothing is still the row's. The row's next pass starts it afresh.
unsigned navKeyCatcherResync(bool readsArrows) {
    const int irq=enterCriticalSection();
#ifdef HOME_GUEST
    hgServiceKeysForget();   // pressed on the picture of Home's page: never an answer to a question nobody has seen yet
#endif
    const unsigned keys=sampleKeysForTrace();
    wiring.own(NavArb::CtxDialog,keys,vblankCount);
    const unsigned after=catcher.resync(judge(keys));
    if (!readsArrows) active=false;
    leaveCriticalSection(irq);
    return after;
}
void navKeyCatcherEnd() {
    const int irq=enterCriticalSection();
    wiring.own(NavArb::CtxCommitted,sampleKeysForTrace(),vblankCount);
    catcher.end();
    active=false;
    leaveCriticalSection(irq);
}
unsigned navKeyCatcherTake(bool &late) {
    // One critical section for take-and-resample, for the same reason V49's
    // cycle() needed one: split in two there is a window in which a press is
    // neither delivered nor counted as an edge.
    const int irq=enterCriticalSection();
    bool wasLate=false;
    const unsigned result=catcher.take(readPad(),wasLate,vblankCount);
    leaveCriticalSection(irq);
    late=wasLate;
    return result;
}
unsigned navKeyCatcherDiscarded() { return catcher.discarded; }
bool navKeyCatcherBusyBut(unsigned keys) { return ((catcher.pending()|catcher.answering)&~keys)!=0; }
unsigned navKeyCatcherBanked() {
    const int irq=enterCriticalSection();
    const unsigned banked=catcher.pending();
    leaveCriticalSection(irq);
    return banked;
}

// Install the decision hook now that `catcher` exists. Called once from
// navTraceInit() (navCatalogue.cpp:252 calls it at boot, before any
// navKeyCatcher* use in the browse loop); with the trace off the decider
// stays null and every noteDecision() is a null check.
void navInputAttachKeyTrace(void) {
    const int irq = enterCriticalSection();
    catcher.setDecider(navTrace() ? &keyTraceDecider : nullptr);
    leaveCriticalSection(irq);
}

// The one read of the pad every sampler gets, IRQs masked (the ISR, or a
// critical section). The arbiter judges it first: pages it decided go into the
// D-pad queue now, before the queue samples this same read, and the keys it
// claimed are masked out of what everyone else sees. The D-pad queue used to
// read ~REG_KEYINPUT itself; keysCurrent() reads that same register for the ten
// keys it cares about (calico's keypadGetState()), so its view is unchanged.
static unsigned judge(unsigned keys, uint32_t events) {
    const unsigned result = wiring.step(keys, events, vblankCount, [](unsigned bit) {
        return active && dpad.push(bit, vblankCount);
    });
#if NAV_SELECT_SHEET
    navSelectViewSample(wiring.arb.context(), keys);
    wiring.arb.visitPending([](const NavArb::Intent &it) {
        navSelectViewObserve(wiring.arb.context(), it);
    });
#endif
    return result;
}
static unsigned readPad() { return judge(sampleKeysForTrace()); }
#if CRASH_TEST_KEYS
unsigned navInputCrashTestHeld() { return readPad() & 0x3FFu; }
#endif

// ==== BEGIN console events (input_wiring_test.py pastes this block whole) ====
// The console's own SELECT+volume changes the backlight (the power chip does
// it; nothing can stop it). The ARM7 watches register 0x41 while asked and
// reports one change per request on FIFO_USER_04 (arm7 main.c:604-614). The
// report becomes the arbiter's EBrightness at the next VBlank, so a SELECT held
// for brightness never opens the SELECT menu (law L10). Asked for only while
// SELECT is held or its tap is still waiting, as the old SELECT loop did, and
// again after every report (each request gets one).
static volatile bool brightnessReported = false, brightnessWatching = false, levelButton = false;
static bool brightnessHandlerSet = false;
static uint32_t consoleConditions = 0;                 // what is true of the console, whatever page there is
static volatile int lastBrightness = -1;
static void brightnessReport(u32 value, void *) {   // IRQ context
    (void)fifoGetValue32(FIFO_USER_04);               // nothing polls this channel: keep its queue empty
    if (value & BRIGHTNESS_REPORT_PRESSED) levelButton = true;
    const int level = brightnessReportLevel(value);
    if (level >= 0) { lastBrightness = level; if (value & BRIGHTNESS_REPORT_CHANGED) brightnessReported = true; }
}
// The console's events for the HUD (navConsoleEvents.h). The volume level is
// the ARM7's polled one (FIFO_USER_03); read only once the main loop has said
// the chip can be read at all (navConsoleEventsEnable). A POWER tap has no
// source yet: navConsolePostPowerTap() is its slot.
// A volume-button press that changed nothing (the level already at its end)
// comes as a count in the same status word (arm7 main.c volumeEndService). It
// goes to the arbiter as a volume press, so SELECT picks the pill as for any
// press (law L10); the pill's end then gives the direction of its bump.
static volatile bool powerTapPosted = false, volumeReadable = false;
static int lastVolume = -1, lastVolumeEnds = -1;
static bool volumeEndPressed = false;
static uint32_t hudKeysPrev = 0;
static NavConsoleEvent consoleQueue[8];
static unsigned consoleHead = 0, consoleCount = 0, consoleOverflow = 0;
static uint32_t takeConsoleEvents() {                 // IRQs masked
    uint32_t events = 0;
    if (levelButton) { levelButton = false; wiring.arb.levelPressed(); }
    if (brightnessReported) { brightnessReported = false; events |= NavArb::EBrightness; }
    if (powerTapPosted) { powerTapPosted = false; events |= NavArb::EPowerTap; }
    if (volumeReadable) {
        const int volume = sys().volumeStatus();
        if (volume >= 0 && volume <= 31) {
            if (lastVolume >= 0 && volume != lastVolume) events |= volume > lastVolume ? NavArb::EVolUp : NavArb::EVolDown;
            lastVolume = volume;
        }
        const int ends = sys().volumeEndPresses();
        if (lastVolumeEnds >= 0 && ends != lastVolumeEnds) {
            volumeEndPressed = true;
            events |= NavArb::EVolUp | NavArb::EVolDown;   // a press; its direction is the pill's end
        }
        lastVolumeEnds = ends;
    }
    return events;
}
// The HUD layer's VBlank step takes these in the same interrupt; should it not
// (it is suspended for a launch), when the queue is full the OLDEST goes, so
// what is there is always recent.
static void postConsoleEvent(const NavConsoleEvent &e) {
    if (consoleCount >= 8) { consoleHead = (consoleHead + 1) % 8; --consoleCount; ++consoleOverflow; }
    consoleQueue[(consoleHead + consoleCount++) % 8] = e;
}
// A press at an end bumps its pill toward the press: +1 at the top, -1 at the
// bottom (hudCore.h: a signed event whose level did not change).
static int8_t endSign(int level, int top) { return int8_t(level == top ? 1 : level == 0 ? -1 : 0); }
// After the VBlank's step: what the arbiter decided the menu answers (the
// pills, the POWER reply), with the values only the menu knows, and any fresh press.
static void postConsoleEvents(uint32_t keys) {     // IRQs masked
    NavArb::Intent it;
    while (wiring.arb.takeEvent(it)) {
        NavConsoleEvent e = {0, 0, 0, 0, it.frame};
        if (it.action == NavArb::ActVolumePill) {
            e.kind = NavConsoleVolume; e.aux = 31;
            e.value = lastVolume >= 0 ? (uint16_t)lastVolume : NavConsoleUnknown;
            if (volumeEndPressed) e.sign = endSign(lastVolume, 31);
            if (volumeEndPressed) navThingsVolumeEnd();
        } else if (it.action == NavArb::ActBrightnessPill) {
            e.kind = NavConsoleBrightness; e.aux = 4; e.value = lastBrightness >= 0 ? uint16_t(lastBrightness) : NavConsoleUnknown;
            e.sign = endSign(lastBrightness, 4);      // the press that gets there too: the console tells of none after it (hudCore.h)
            navThingsBrightness();
        } else if (it.action == NavArb::ActPowerReply) {
            e.kind = NavConsolePowerTap;
        } else continue;                              // Home's and games' own: not the menu's
        postConsoleEvent(e);
    }
    volumeEndPressed = false;
    const uint32_t fresh = keys & ~hudKeysPrev & NavArb::Physical;
    hudKeysPrev = keys;
    if (fresh) postConsoleEvent({NavConsoleKey, 0, (uint16_t)fresh, 0, vblankCount});
}
// ==== END console events ====
#ifdef HOME_GUEST
void navConsoleBrightness(int level, bool changed) {      // the service's sample stands in for the ARM7's report
    if (level < 0 || level > 4) return;
    lastBrightness = level;
    if (changed) brightnessReported = true;
}
void navConsoleButton() { levelButton = true; }
void navConsoleVolumeStands(int level) { lastVolume = level; navThingsVolumeStands(); }
int navConsoleStands() {
    const int level = volumeReadable ? sys().volumeStatus() : -1;
    const int irq = enterCriticalSection();
    if (level >= 0 && level <= 31) navConsoleVolumeStands(level);
    lastVolumeEnds = sys().volumeEndPresses();
    brightnessReported = false;
    leaveCriticalSection(irq);
    return level;
}
#endif

bool navInputEnabled() { return active; }
void navInputEnable(bool enabled, bool heldIsStale) {
    if (active == enabled) return;
    const int irq = enterCriticalSection();
    // Judged before the switch: a page decided on this very read goes the way
    // everything queued goes at a switch - reset() starts the queue afresh.
    const unsigned keys = readPad();
    active = enabled;
    dpad.reset(keys, vblankCount, heldIsStale);
    leaveCriticalSection(irq);
}

extern bool showdialogbox;
volatile bool navEarlyLeave = false;
// An arrow that has just gone down: its movement starts here. Everything that waits before it has to be on the screen already.
static void sampleArrows(unsigned keys) {
    const unsigned waiting = dpad.count();
    dpad.sample(keys, vblankCount);
    if (!active || dpad.count() != waiting + 1) return;
    const unsigned key = dpad.newest();
    // The oldest of them may be under way itself, begun here and not yet seen by the loop (navEarly.h), which can be in a card read
    // of ten frames: what comes behind it turns the slide all the same.
    const unsigned begun = waiting && dpad.at(0) == (navEarlyStarted() & (KEY_UP | KEY_DOWN)) && !catcher.queued;
    if ((key & (KEY_UP | KEY_DOWN)) && waiting == navTransitionAhead() + begun && navTransitionTurnAhead(key == KEY_UP ? -1 : 1)) return;
    if (!waiting) navEarlyStart(keys);
}
#ifdef START_PICTURE
extern unsigned startPictureMash(unsigned keys);    // startPicture.cpp: less the button somebody hurried through the scene with
#else
static unsigned startPictureMash(unsigned keys) { return keys; }
#endif
static unsigned sampled = 0;        // the pad as this refresh read it
unsigned navInputNow() { return sampled; }
static unsigned keysBefore = ~0u;   // the refresh before: a button counts as it goes down, alone
void navInputVBlank() {
    // One read of the pad for the arbiter and all five samplers: sampleKeysForTrace()
    // goes out to the keypad (and the touch driver) every time it is called, and
    // this runs in the VBlank ISR. It also means none of them can ever disagree
    // about what was down this frame.
    const unsigned raw = sampled = startPictureMash(tilePagePad(sampleKeysForTrace()));
    const unsigned keys = judge(raw, takeConsoleEvents());
    postConsoleEvents(raw);
    if (readerActive) reader.sample(keys);
    if (cancelActive) sampleCancel(keys);
    // Unconditional, exactly as the two latches it replaces were: navInputEnable
    // gates the d-pad queue only, and the browse loop turns that off the moment
    // a non-direction key is held.
    catcher.sample(keys, vblankCount);
    carryButtons.sample(keys);
    modalButtons.sample(keys);
    if (active) {
        const bool waiting = dpad.pending();
        sampleArrows(keys);
        if (!waiting && !keysBefore && (keys & (NavEarlyAside | KEY_Y)) && !dpad.pending()) navEarlyStart(keys);
    }
    if (navEarlyLeave && !keysBefore && keys == KEY_B) { navEarlyLeave = false; showdialogbox = false; navPadBackToRow(); }
    keysBefore = keys;
}


#ifdef START_PICTURE
#include "startPicture.h"   // a tap in the scene is the scene's
#else
static constexpr bool startPictureUp = false;
#endif
static touchPosition penAt;
void navPenVBlank() {
    static unsigned before = KEY_TOUCH;   // only a pen that comes down is a tap
    static touchPosition lies;
    const bool down = sampled & KEY_TOUCH, fresh = down && !(before & KEY_TOUCH) && catcher.settled() && !startPictureUp;
    if (fresh) { touchRead(&penAt); lies = penAt; catcher.penWaits = true; }
    else if (touchPosition at; down && touchRead(&at)) lies = at;
    navEarlyPen(fresh, down, lies.px, lies.py);
    before = sampled;
}
bool navPenTake(int &x, int &y, bool answered) {
    const int irq = enterCriticalSection();
    // Noted after this pass read the keys, and still down: the next pass sees the pen by itself. The note stays for the case that it is gone by then.
    const bool coming = !answered && (sampled & ~keysHeld() & KEY_TOUCH);
    const bool waits = catcher.penWaits && !answered && !coming;
    if (waits) { x = penAt.px; y = penAt.py; }
    if (!coming) catcher.penWaits = false;
    leaveCriticalSection(irq);
    return waits;
}

unsigned navKeysNow() { return sampled; }      // as this refresh read them, for the page of the paused games (quickSwapPage.cpp)
unsigned navCarryButtonsPeek() { return carryButtons.latched; }

void navArbiterOwn(unsigned ctx) {
    const int irq = enterCriticalSection();
    wiring.own(ctx, sampleKeysForTrace(), vblankCount);
    leaveCriticalSection(irq);
}
void navArbiterEnter(unsigned ctx, uint32_t conditions, unsigned behind) {
    const int irq = enterCriticalSection();
    const unsigned keys = sampleKeysForTrace();
    if (!wiring.ready) wiring.init(keys, vblankCount);
    wiring.arb.setContext(ctx, conditions, keys & NavArb::Physical & ~behind, vblankCount);
    if (behind) wiring.arb.step((keys | behind) & NavArb::Physical, 0, 0, vblankCount);
    leaveCriticalSection(irq);
}
unsigned navArbiterContext() { return wiring.arb.context(); }
const NavArb::Row *navArbiterTable(unsigned &count) { count = NavArb::kShortcutCount; return NavArb::kShortcuts; }
uint32_t navArbiterConditionBits() { return wiring.arb.conditions(); }
bool navInputLidClosed() { return (keysCurrent() & KEY_LID) != 0; }
#ifdef HOME_GUEST_HW
#include "homeGuest/homePage.h"
// The registered Settings and Manual contexts have Legacy rows. Keep the
// programs' own repeat, drag and simultaneous-key semantics. Their only tap
// row uses SettingsInput::SelectTap, just as in the standalone program.
// A key down on entry or wake is stale through ALL its repeats.
HomePage::Input HomePage::sample(bool reset) {
    static unsigned stale;
    const auto owner = navArbiterContext();
    if (owner != NavArb::CtxSettingsApp && owner != NavArb::CtxManualApp) return {};
    scanKeys();
    unsigned held = keysHeld();
    if (reset) stale = held;
    stale &= held;
    held &= ~stale;
    Input event{held, keysDown() & held, keysDownRepeat() & held, {}, reset};
    if ((held & KEY_TOUCH) && !touchRead(&event.pen)) {
        event.held &= ~KEY_TOUCH;
        event.down &= ~KEY_TOUCH;
        event.repeat &= ~KEY_TOUCH;
    }
    return event;
}
#endif
unsigned navDialogTake() {
    scanKeys();   // libnds's latch only: every decision below comes from the judged read
    navArbiterJudge();
    return navArbiterTake();
}
void navArbiterConditions(uint32_t cond) {
    const int irq = enterCriticalSection();
    wiring.conditions(cond | consoleConditions, vblankCount);
    leaveCriticalSection(irq);
}
unsigned navArbiterTake() {
    const int irq = enterCriticalSection();
    NavArb::Intent it;
    const bool got = wiring.arb.take(it);
    if (got && it.action == NavArb::ActSelectMenu) catcher.answersBeside(KEY_SELECT, it.frame - NavArb::Arbiter::TapGrace);
    leaveCriticalSection(irq);
    return got ? it.action : 0;
}
unsigned navArbiterRing() {
    const int irq = enterCriticalSection();
    const unsigned ring = wiring.arb.ring();
    leaveCriticalSection(irq);
    return ring;
}
static void brightnessHandler() {
    if (!brightnessHandlerSet) { fifoSetValue32Handler(FIFO_USER_04, brightnessReport, nullptr); brightnessHandlerSet = true; }
}
void navConsoleEventsEnable(bool volumeChip) {
    volumeReadable = volumeChip;
    if (volumeChip && ms().consoleModel < 2) { consoleConditions = NavArb::FDsiBrightness; brightnessHandler(); }     // its level moves without SELECT being watched too
}
void navConsolePostPowerTap() { powerTapPosted = true; }
bool navConsoleEventTake(NavConsoleEvent &out) {
    const int irq = enterCriticalSection();
    const bool got = consoleCount != 0;
    if (got) { out = consoleQueue[consoleHead]; consoleHead = (consoleHead + 1) % 8; --consoleCount; }
    leaveCriticalSection(irq);
    return got;
}
unsigned navArbiterJudge() {
    const int irq = enterCriticalSection();
    readPad();
    const unsigned mask = wiring.mask;
    leaveCriticalSection(irq);
    return mask;
}
void navArbiterBrightnessService(bool dsiBrightness) {
    if (!dsiBrightness) return;
    brightnessHandler();
    const int irq = enterCriticalSection();
    const bool want = wiring.arb.modifierActive(NavArb::KSelect);
    const bool watching = brightnessWatching;
    if (want && !watching) brightnessWatching = true;
    leaveCriticalSection(irq);
    static bool asked = false;
    if (want && !watching) { fifoSendValue32(FIFO_USER_04, 1); asked = true; }   // watch 0x41 until the stop request
    else if (!want && asked) {
        const int irq2 = enterCriticalSection(); brightnessWatching = false; leaveCriticalSection(irq2);
        fifoSendValue32(FIFO_USER_04, 2);                                         // stop watching
        asked = false;
    }
}

#ifndef HOME_GUEST
bool navBrightnessThere() { return isDSiMode() && !sys().i2cBricked() && ms().consoleModel < 2; }
void navBrightnessAsk() {
    if (!navBrightnessThere()) return;
    navArbiterBrightnessService(true);                 // the handler is there
    if (brightnessWatching) return;                    // SELECT is held: it has been asked
    fifoSendValue32(FIFO_USER_04, 1);                  // the first answer comes whether it has changed or not
    fifoSendValue32(FIFO_USER_04, 2);
}
int navBrightness() { navArbiterBrightnessService(navBrightnessThere()); return lastBrightness; }
void navBrightnessSet(int level) {
    if (!navBrightnessThere() || level < 0 || level > 4) return;
    lastBrightness = level;
    fifoSendValue32(FIFO_USER_04, brightnessSetWord(level));
}
#else   // the level is the power chip's: Home's service tells it (menuHome.cpp) and gives it the new one; a loader without that order has no such line
extern bool homeMenuBrightness(int level, bool &knows);
static bool brightnessOrder = true;
bool navBrightnessThere() { return brightnessOrder && lastBrightness >= 0 && ms().consoleModel < 2; }   // not isDSiMode(): its register is shut beside a game
void navBrightnessAsk() {}
int navBrightness() { return navBrightnessThere() ? lastBrightness : -1; }
void navBrightnessSet(int level) {
    if (navBrightnessThere() && level >= 0 && level <= 4 && homeMenuBrightness(level, brightnessOrder)) lastBrightness = level;
}
#endif

// Also sample now, for a press arriving between VBlank and this read: it starts its movement as the refresh would have.
static void sampleArrowsNow() {
    sampleArrows(readPad());
}

unsigned navInputPoll(bool *repeat) {
    const int irq = enterCriticalSection();
    sampleArrowsNow();
    const unsigned result = dpad.pop(vblankCount);
    const unsigned age = dpad.lastAge();
    if (repeat) *repeat = dpad.lastRepeat();
    leaveCriticalSection(irq);
    if (result && navTrace()) {
        char note[100];
        snprintf(note, sizeof(note), "nav: input key=%u age=%uVB at=%lu dropped=%u", result, age, (unsigned long)vblankCount, dpad.dropped());
        navLogNote(note);
    }
    return result;
}

void navInputTurnsAhead() {
    const int irq = enterCriticalSection();
    for (unsigned i = navTransitionAhead(); i < dpad.count(); ++i) {
        const unsigned key = dpad.at(i);
        // A button that went down before it means the row as it is now.
        if (!(key & (KEY_UP | KEY_DOWN)) || (catcher.queued && (int32_t)(catcher.slotAt[0] - dpad.whenAt(i)) < 0)
            || !navTransitionTurnAhead(key == KEY_UP ? -1 : 1)) break;
    }
    leaveCriticalSection(irq);
}

bool navInputButtonFirst() {
    const int irq = enterCriticalSection();
    const unsigned keys = readPad();
    sampleArrows(keys);
    catcher.sample(keys, vblankCount);
    const bool first = catcher.armed() && catcher.queued && (!dpad.pending() || (int32_t)(catcher.slotAt[0] - dpad.oldestAt()) < 0);
    leaveCriticalSection(irq);
    return first;
}
bool navInputRuns() { return active && dpad.runs(); }
bool navInputStepDue() {
    if (!active) return false;   // the queue is off: nobody takes the step
    const int irq = enterCriticalSection();
    sampleArrowsNow();
    const bool result = dpad.due(vblankCount);
    leaveCriticalSection(irq);
    return result;
}

int navInputRowAhead(int tile, int last, unsigned glides, bool (*may)(int), int &presses) {
    presses = 0;
    if (!active) return tile;
    const int irq = enterCriticalSection();
    sampleArrowsNow();
    for (unsigned i = 0; i < dpad.count(); ++i) {
        const unsigned key = dpad.at(i);
        const bool right = key & (KEY_RIGHT | KEY_R);
        // A button that went down before it means the row as it is now.
        if (!(key & (KEY_LEFT | KEY_RIGHT | glides)) || (right ? tile >= last : tile <= 0)
            || (catcher.queued && (int32_t)(catcher.slotAt[0] - dpad.whenAt(i)) < 0)) break;
        const int next = key & (KEY_L | KEY_R) ? (right ? last : 0) : tile + (right ? 1 : -1);
        if (!may(next)) break;
        tile = next; ++presses;
    }
    leaveCriticalSection(irq);
    return tile;
}

bool navInputPending() {
    if (!active) return false;
    const int irq = enterCriticalSection();
    sampleArrowsNow();
    const bool result = dpad.pending();
    leaveCriticalSection(irq);
    return result;
}

void navCarryButtonsBegin(unsigned mask) {
    const int irq = enterCriticalSection();
    carryButtons.disarm();
    const unsigned keys = readPad();
    carryButtons.arm(mask, keys);
    if (catcher.answering) carryButtons.latched = (catcher.pending() | (keys & ~catcher.level)) & mask;   // behind the X that lifted
    leaveCriticalSection(irq);
}
unsigned navCarryButtonsTake() {
    // Take and re-sample in one critical section, so a press between the two
    // is neither lost nor handed over twice.
    const int irq = enterCriticalSection();
    const unsigned result = carryButtons.take(readPad());
    leaveCriticalSection(irq);
    return result;
}
void navCarryButtonsEnd() {
    const int irq = enterCriticalSection();
    carryButtons.disarm();
    leaveCriticalSection(irq);
}

// ---- The lid (customSleep, main.cpp) ---------------------------------------------
// Input-arbitration PLAN step 7: the lid is a change of owner. While it is shut
// the pad belongs to CtxLidShut, which no row answers - no page, no hook
// lock, no SELECT gesture, no pill or POWER reply (the table's Pills and
// PowerMenu leave it out: HUD spec 4.6). Opening it gives the pad back to the
// owner it was taken from, and the arbiter makes every key held then stale until
// it is let go (law L6), so a SELECT or L+R held across the lid is abandoned (C16).
//
// And nothing pressed while it was shut may act once it opens: the shoulders
// can be pressed with the lid shut (a console in a bag). The key catcher is
// re-synced (A and B), and the D-pad queue - which queues L and R too, from the
// raw read in any context whose rows do not claim them - starts afresh. The
// carry's buttons (A, B, X, Y) are inside the shell and need nothing. So do the
// console's events for the HUD (navConsoleEvents.h): what was queued in the
// dark was never seen, and nothing enters because of it.
static unsigned lidOwner = NavArb::CtxDialog;
static bool lidShut = false;
void navInputLidClose() {
    const int irq = enterCriticalSection();
    // Shut twice (Home prepares its page with the pad put aside, and puts it aside again when the page stands): who
    // named itself owner in between gets the pad back, not the owner of the first time.
    const unsigned owner = wiring.ready ? wiring.arb.context() : (unsigned)NavArb::CtxDialog;
    if (!lidShut || owner != NavArb::CtxLidShut) lidOwner = owner;
    lidShut = true;
    leaveCriticalSection(irq);
    navArbiterOwn(NavArb::CtxLidShut);
}
void navInputLidWake() {
    const int irq = enterCriticalSection();
    const bool wasShut = lidShut;
    lidShut = false;
    leaveCriticalSection(irq);
    if (wasShut) navArbiterOwn(lidOwner);
    const int irq2 = enterCriticalSection();
    const unsigned keys = readPad();
    catcher.resync(keys);
    dpad.reset(keys, vblankCount);
    consoleHead = consoleCount = 0;   // the VBlank kept hudKeysPrev current: a key held now is not fresh
    leaveCriticalSection(irq2);
}

// The modal's edge keys (navInput.h): the same latch as a carry's buttons, its
// own instance, so a modal opened from a carry leaves the carry's armed.
void navModalButtonsBegin(unsigned mask, unsigned already) {
    const int irq = enterCriticalSection();
    modalButtons.disarm();
    modalButtons.arm(mask, readPad());
    modalButtons.latched = already & mask;
    leaveCriticalSection(irq);
}
unsigned navModalButtonsTake() {
    // Take and re-sample in one critical section, so a press between the two
    // is neither lost nor delivered twice.
    const int irq = enterCriticalSection();
    const unsigned result = modalButtons.take(readPad());
    keysBefore |= result & modalButtons.level & KEY_B;   // had here before the refresh saw it: not a new one there (navEarlyLeave)
    leaveCriticalSection(irq);
    return result;
}
void navModalButtonsEnd() {
    const int irq = enterCriticalSection();
    modalButtons.disarm();
    leaveCriticalSection(irq);
}
bool navLibraryRecent();
void navPadBackToRow() {
    navInputEnable(ms().theme == TWLSettings::EThemeDSi);
    navKeyCatcherViewReady();
    navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);
}

#if NAV_RENAME_PROTOTYPE
void navDialogPointerPosition(int &x,int &y) {
    // Called only for a fresh ActDialogTouch from the dialog owner.
    touchPosition point; touchRead(&point); x=point.px; y=point.py;
}
#endif

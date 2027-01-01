#include "common/brightnessReport.h"
// input_wiring_test.cpp - the input arbiter as the menu wires it, frame by frame.
//
// input_wiring_test.py pastes navInput.cpp's OWN functions in at the glue
// marker below - the VBlank handler, the D-pad queue's poll and enable, the
// key catcher's hand-over and launch, the arbiter's API - and this file runs
// them against the real NavDpad and NavKeyCatcher (navInput.h), the real
// NavArbiterWiring (navArbiterWiring.h) and the real arbiter and table. Only
// the pad read, the IRQ mask and the trace are stand-ins. The browse loop is
// modelled as fileBrowse.cpp runs it on the DSi theme: each pass sets the
// conditions, enables the D-pad queue, polls one move, and reads the arbiter's
// decisions.
//
// Tags (each FAIL line starts with one; the driver's negative controls
// require the right one to fail):
//   [PAGE]   paging: at once with no computer linked; held back for the
//            lock's window only while it is live; never twice
//   [RACE]   a shoulder pressed between a VBlank and the loop's own poll is
//            judged before the D-pad queue sees it
//   [LOCK]   L+R held through the 0.5 s ring locks once, never pages; quick
//            or late chords do nothing more than a page
//   [ORDER]  a page decided by a rollover stays in order with the arrow that
//            caused it
//   [OWNER]  a dialog, a carry and a launch own the pad: Browse's lock is not
//            live there, and a carry's shoulders turn at once
//   [QUEUE]  a page decided while the D-pad queue is off is dropped, counted
//   [SELECT] SELECT through the arbiter: a tap opens the menu on release, a
//            long hold opens nothing, SELECT+X is the default folder and its X
//            never reaches keysDown(), keys under SELECT reach no sampler, the
//            console's brightness change (the ARM7's report) takes the tap back,
//            and the ARM7 is asked to watch only while it matters
//   [HUD]    the console's events for the HUD: a volume change with its level,
//            SELECT+VOL's brightness change (not a volume change), a POWER tap
//            where the menu answers it and nowhere after a launch, fresh presses;
//            a full queue keeps the newest
//   [SAME]   with no computer linked, the D-pad queue delivers exactly what it
//            delivered before the arbiter existed (random scripts; SELECT and
//            same-frame presses excepted, which the arbiter decides on purpose)
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>
#include <random>
#include <algorithm>

// ---- the SDK's key bits (calico's libnds), as navInput.cpp sees them --------
#define BIT(n) (1u << (n))
constexpr unsigned KEY_A = BIT(0), KEY_B = BIT(1), KEY_SELECT = BIT(2), KEY_START = BIT(3), KEY_RIGHT = BIT(4),
                   KEY_LEFT = BIT(5), KEY_UP = BIT(6), KEY_DOWN = BIT(7), KEY_R = BIT(8), KEY_L = BIT(9),
                   KEY_X = BIT(10), KEY_Y = BIT(11), KEY_LID = BIT(12), KEY_TOUCH = BIT(14);
typedef uint32_t u32;

#include "navInput.h"
#include "navArbiterWiring.h"
#include "navDialogInput.h"

// ---- stand-ins for the hardware and the trace -------------------------------
volatile u32 vblankCount = 0;
static int g_brightnessTicks = 0, g_volumeEndNotes = 0;   // what navThings.h is told; its own test says what it plays
void navThingsBrightness() { ++g_brightnessTicks; }
void navThingsVolumeEnd() { ++g_volumeEndNotes; }
static uint32_t g_pad = 0;                 // keysCurrent(), right now
static unsigned sampleKeysForTrace() { return g_pad; }
static unsigned keysCurrent() { return g_pad; }
// libnds's latch: keysHeld() is the pad as the last scanKeys() saw it.
static uint32_t g_latch = 0;
static unsigned g_scans = 0;
static void scanKeys() { g_latch = g_pad; ++g_scans; }
static int enterCriticalSection() { return 0; }
static void leaveCriticalSection(int) {}
static bool navTrace() { return false; }
static void navLogNote(const char *) {}
// The FIFO to the ARM7 (legacyFifoCompat.h): what the menu sent on
// FIFO_USER_04, and the handler it installed for the ARM7's report.
enum { FIFO_USER_04 = 3 };
typedef void (*FifoValue32Handler)(u32 value, void *userdata);
static std::vector<unsigned> g_fifo04Sent;
static FifoValue32Handler g_fifo04Handler = nullptr;
static unsigned g_fifo04Queued = 0;
static void fifoSendValue32(int channel, u32 value) { if (channel == FIFO_USER_04) g_fifo04Sent.push_back(value); }
static void fifoSetValue32Handler(int channel, FifoValue32Handler h, void *) { if (channel == FIFO_USER_04) g_fifo04Handler = h; }
static u32 fifoGetValue32(int channel) { if (channel == FIFO_USER_04 && g_fifo04Queued) { --g_fifo04Queued; return 1; } return 0; }
// The ARM7 reporting a backlight change: queued, then the handler, in IRQ context.
static unsigned g_brightness = 3;
static void arm7ReportsBrightness() { ++g_fifo04Queued; if (g_fifo04Handler) g_fifo04Handler(brightnessReportWord(g_brightness,1), nullptr); }
// The volume level the ARM7 last reported (SystemDetails::volumeStatus()), and
// its count of volume-button presses that changed nothing (volumeEndPresses()).
static int g_volume = 10, g_volumeEnds = 0;
struct SysStub { int volumeStatus() const { return g_volume; } int volumeEndPresses() const { return g_volumeEnds; } };
static SysStub &sys() { static SysStub s; return s; }

// ---- navInput.cpp's own state, by its own names ------------------------------
static NavDpad dpad;
static volatile bool active = false;
static NavReaderButtons reader;
static volatile bool readerActive = false;
static NavKeyLatch carryButtons;
static NavKeyLatch modalButtons;
static NavKeyCatcher catcher;
static volatile bool cancelActive = false, cancelRequested = false, cancelHeld = false;
static void sampleCancel(unsigned keys) {
    const bool held = keys & KEY_B;
    if (held && !cancelHeld) cancelRequested = true;
    cancelHeld = held;
}
// navEarly.h: what the VBlank starts ahead of the loop is its own test's; here only the names.
constexpr unsigned NavEarlyAside = KEY_A | KEY_B | KEY_L | KEY_R;
static unsigned g_earlyStarts = 0;
static void navEarlyStart(unsigned) { ++g_earlyStarts; }
static unsigned navEarlyStarted() { return 0; }
static unsigned navTransitionAhead() { return 0; }
static bool navTransitionTurnAhead(int) { return false; }
static volatile bool navEarlyLeave = false;
static bool showdialogbox = false;
static unsigned keysBefore = ~0u, sampled = 0;
struct TWLSettings { enum { EThemeDSi = 0 }; int theme = EThemeDSi, consoleModel = 0; };
static TWLSettings &ms() { static TWLSettings t; return t; }
static bool navLibraryRecent() { return false; }
static unsigned readPad();
static unsigned judge(unsigned keys, uint32_t events = 0);

static inline unsigned startPictureMash(unsigned pad) { return pad; }      // startPicture.cpp: nobody has hurried through the scene here
// graphics/tilePageMenu.cpp: what a page of wide tiles leaves of the pad. Its own text, with the page's state and its reader as stand-ins (the page takes everything).
enum : uint8_t { Off, Bare, On };
static volatile uint8_t stage = Off;
static uint8_t pageUp = Off;                           // the state the next run has
static volatile int sunk = 0;
static volatile unsigned sooner = 0;
struct touchPosition { int px = 0, py = 0; };
static void touchRead(touchPosition *) {}
namespace TilePage { static unsigned keys(unsigned, int, int) { return 0; } }
static int unfolds = 0;                                // the page that is up is being uncovered out of a notice
struct Worn { void *pill = nullptr; }; static Worn worn, *const w = &worn;
// TILEPAGE_GLUE
// NAVINPUT_GLUE

// ---- reporting ----------------------------------------------------------------
static unsigned checks = 0, failures = 0;
static void expect(bool ok, const char *tag, const std::string &what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: [%s] %s\n", tag, what.c_str()); }
}

// ---- one run of the browse loop -----------------------------------------------
struct PadEvent { uint32_t frame; enum { Down, Up, MidDown, MidUp, Cond, Own, Resync, Launch, QueueOff, Bright, Volume, Power, Reader, VolEnd, Button } type; uint32_t v; };
struct Run {
    std::vector<std::pair<uint32_t, unsigned>> moves;     // (frame, D-pad bit) the loop took
    std::vector<std::pair<uint32_t, unsigned>> actions;   // (frame, NavArb action) the loop read
    std::vector<std::pair<uint32_t, unsigned>> downs;     // (frame, keysDown() as the loop reads it, masked)
    std::vector<std::pair<uint32_t, unsigned>> caught;    // (frame, the key catcher's delivered key)
    std::vector<std::pair<uint32_t, unsigned>> fifo;      // (frame, value sent on FIFO_USER_04)
    std::vector<NavConsoleEvent> hud;                     // the console's events, as the HUD would take them
    uint32_t ringFrom = 0;                                // first frame the loop saw the ring
    unsigned dropped = 0;
};
static std::string fmt(const std::vector<std::pair<uint32_t, unsigned>> &v) {
    std::string s;
    for (auto &p : v) { char b[32]; std::snprintf(b, sizeof b, "%u@%u ", p.second, p.first); s += b; }
    return s.empty() ? "nothing" : s;
}

static void freshState() {
    keysBefore = ~0u; dpad = NavDpad(); active = false; reader = NavReaderButtons(); readerActive = false;
    carryButtons = NavKeyLatch(); modalButtons = NavKeyLatch(); catcher = NavKeyCatcher(); cancelActive = cancelRequested = cancelHeld = false;
    wiring = NavArbiterWiring();
    brightnessReported = brightnessWatching = levelButton = false; consoleConditions = 0; brightnessHandlerSet = false; lastBrightness = -1;
    powerTapPosted = false; volumeReadable = false; lastVolume = -1; lastVolumeEnds = -1; volumeEndPressed = false; hudKeysPrev = 0;
    consoleHead = consoleCount = consoleOverflow = 0; g_volume = 10; g_volumeEnds = 0; g_brightness = 3;
    g_fifo04Sent.clear(); g_fifo04Handler = nullptr; g_fifo04Queued = 0;
    g_pad = 0; vblankCount = 100; stage = pageUp; worn.pill = unfolds ? &unfolds : nullptr;
}

// Frames 1..last: pad changes at a frame land before that VBlank (Down/Up) or
// between the VBlank and the loop's pass (MidDown/MidUp). The loop owns the pad
// as Browse unless an event says otherwise, and runs one pass per frame.
static Run play(uint32_t cond, const std::vector<PadEvent> &evs, uint32_t last, unsigned owner = NavArb::CtxBrowse) {
    freshState();
    Run r;
    uint32_t curCond = cond;
    unsigned curOwner = owner;
    bool queueOff = false;
    navArbiterOwn(curOwner);
    navArbiterConditions(curCond);
    navKeyCatcherViewBuilding();
    navKeyCatcherViewReady();
    navConsoleEventsEnable(true);
    uint32_t lastScan = 0;            // scanKeys(): keysDown() is what changed since the last one
    size_t fifoSeen = 0;
    for (uint32_t f = 1; f <= last; ++f) {
        for (const PadEvent &e : evs) if (e.frame == f) {
            if (e.type == PadEvent::Down) g_pad |= e.v;
            if (e.type == PadEvent::Up) g_pad &= ~e.v;
        }
        ++vblankCount;
        navInputVBlank();
        for (const PadEvent &e : evs) if (e.frame == f) {
            switch (e.type) {
                case PadEvent::MidDown: g_pad |= e.v; break;
                case PadEvent::MidUp: g_pad &= ~e.v; break;
                case PadEvent::Cond: curCond = e.v; break;
                case PadEvent::Own: curOwner = e.v; navArbiterOwn(curOwner); break;
                case PadEvent::Resync: curOwner = ~0u; navKeyCatcherResync(); break;
                case PadEvent::Launch: curOwner = ~0u; navKeyCatcherEnd(); break;
                case PadEvent::QueueOff: queueOff = e.v != 0; if (queueOff) navInputEnable(false); break;
                case PadEvent::Button: ++g_fifo04Queued; if (g_fifo04Handler) g_fifo04Handler(BRIGHTNESS_REPORT_PRESSED, nullptr); break;
                case PadEvent::Bright: if (e.v) g_brightness = e.v - 1; arm7ReportsBrightness(); break;
                case PadEvent::VolEnd: g_volumeEnds = (g_volumeEnds + 1) & 15; break;
                case PadEvent::Volume: g_volume = (int)e.v; break;
                case PadEvent::Power: navConsolePostPowerTap(); break;
                case PadEvent::Reader: curOwner = ~0u; navReaderInputBegin(0, 4); break;
                default: break;
            }
        }
        // The loop's pass (fileBrowse.cpp's do-loop): the owner again at the top
        // of a pass it owns, the conditions, the queue, one move, the decisions.
        if (curOwner != ~0u) navArbiterOwn(curOwner);
        navArbiterConditions(curCond);
        if (!queueOff) navInputEnable(true);
        const uint32_t scan = g_pad;
        const uint32_t down = scan & ~lastScan & ~navArbiterJudge();
        lastScan = scan;
        if (down) r.downs.push_back({f, down});
        const unsigned move = navInputPoll();
        if (move) r.moves.push_back({f, move});
        bool late = false;
        const unsigned caught = navKeyCatcherTake(late);
        if (caught) r.caught.push_back({f, caught});
        navArbiterBrightnessService(true);
        for (; fifoSeen < g_fifo04Sent.size(); ++fifoSeen) r.fifo.push_back({f, g_fifo04Sent[fifoSeen]});
        for (unsigned a; (a = navArbiterTake()) != 0;) r.actions.push_back({f, a});
        if (!r.ringFrom && navArbiterRing()) r.ringFrom = f;
        for (NavConsoleEvent e; navConsoleEventTake(e);) r.hud.push_back(e);
    }
    r.dropped = wiring.navDropped;
    return r;
}

static PadEvent dn(uint32_t f, uint32_t k) { return {f, PadEvent::Down, k}; }
static PadEvent up(uint32_t f, uint32_t k) { return {f, PadEvent::Up, k}; }
static PadEvent midDn(uint32_t f, uint32_t k) { return {f, PadEvent::MidDown, k}; }
static PadEvent cond(uint32_t f, uint32_t c) { return {f, PadEvent::Cond, c}; }
static PadEvent own(uint32_t f, unsigned c) { return {f, PadEvent::Own, c}; }

// A Browse pass can spend seven or eight VBlanks in a theme music refill.
// scanKeys() runs only at its head; this drives the real ISR and catcher while
// the main thread is stalled, then takes one key at the next pass.
static unsigned slowBrowsePress(unsigned key, bool changeView = false) {
    freshState();
    navArbiterOwn(NavArb::CtxBrowse);
    navArbiterConditions(NavArb::FLibrary | NavArb::FCanDelete | NavArb::FDsiBrightness);
    navKeyCatcherViewBuilding();
    navKeyCatcherViewReady();
    for (unsigned f = 0; f < 8; ++f) {
        g_pad = (f >= 2 && f < 6) ? key : 0;
        ++vblankCount;
        navInputVBlank();
    }
    if (changeView) {
        navKeyCatcherViewChanging();
        navKeyCatcherViewBuilding();
        navKeyCatcherViewReady();
    }
    bool late = false;
    const unsigned first = navKeyCatcherTake(late);
    const unsigned second = navKeyCatcherTake(late);
    expect(second == 0, "BROWSE", "a four-frame Browse press is delivered at most once");
    return first;
}

static void want(const char *tag, const char *what, const Run &r, const std::vector<std::pair<uint32_t, unsigned>> &moves,
                 const std::vector<std::pair<uint32_t, unsigned>> &actions) {
    const bool ok = r.moves == moves && r.actions == actions;
    expect(ok, tag, std::string(what) + ": want moves [" + fmt(moves) + "] actions [" + fmt(actions) +
                    "], got moves [" + fmt(r.moves) + "] actions [" + fmt(r.actions) + "]");
    if (ok) std::printf("PASS: [%s] %s\n", tag, what);
}

int main() {
    {
        // Every press counts, in the order they went down.
        auto browse = [] { freshState(); navArbiterOwn(NavArb::CtxBrowse); navInputEnable(true); navKeyCatcherViewBuilding(); navKeyCatcherViewReady(); };
        auto at = [](unsigned vb, unsigned keys) { vblankCount = vb; g_pad = keys; navInputVBlank(); };
        bool late = false;
        browse(); at(10, KEY_RIGHT); at(12, 0); at(14, KEY_Y); at(16, 0);
        expect(!navInputButtonFirst() && navInputPoll(nullptr) == KEY_RIGHT && navInputButtonFirst() && navKeyCatcherTake(late) == KEY_Y,
               "ORDER", "a step and then Y in one long pass: the step first, then Y");
        browse(); at(10, KEY_Y); at(12, 0); at(14, KEY_RIGHT); at(16, 0);
        expect(navInputButtonFirst() && navKeyCatcherTake(late) == KEY_Y, "ORDER", "Y and then a step: Y first");
        navKeyCatcherSuspend(); navKeyCatcherViewReady(); navInputEnable(true);
        expect(navInputPoll(nullptr) == KEY_RIGHT, "ORDER", "a Y that opened nothing leaves the step behind it alone");
        browse(); at(10, KEY_Y); navKeyCatcherTake(late); at(12, 0); at(14, KEY_B);
        expect(navKeyCatcherBusyBut(KEY_B), "ORDER", "Home's B waits while Y is being answered");
        navModalButtonsBegin(KEY_B | KEY_Y, navKeyCatcherResync()); navArbiterOwn(NavArb::CtxDetails);
        at(16, 0);
        expect(navModalButtonsTake() == KEY_B && !navKeyCatcherBusyBut(KEY_B), "ORDER", "and is Details' first press");
        at(18, KEY_RIGHT); at(20, 0); navInputEnable(true);
        expect(navInputPoll(nullptr) == 0, "ORDER", "an arrow pressed in Details is not the row's afterwards");
        browse(); at(10, KEY_X); navKeyCatcherTake(late); navKeyCatcherSuspend(); at(12, KEY_X | KEY_B);
        { NavDialogInput sheet(NavArb::CtxDialog); at(14, 0);
          expect(sheet.take() == NavArb::ActDialogCancel && sheet.take() == 0, "ORDER", "B right behind the press that opens a sheet closes it, once"); }
        // SELECT is judged by the arbiter when it is let go, the buttons by the bank: B behind it closes its menu too.
        for (int pass = 0; pass < 3; ++pass) {   // B comes after the pass that takes SELECT, in the same one, or too early to be behind it
            browse(); if (pass == 2) { at(6, KEY_B); at(7, 0); }
            at(10, KEY_SELECT); at(12, 0); at(13, 0); at(14, 0);
            if (pass == 1) { at(16, KEY_B); at(18, 0); }
            navKeyCatcherTake(late); unsigned action = 0; for (unsigned a; (a = navArbiterTake()) != 0;) action = a;
            expect(action == NavArb::ActSelectMenu, "ORDER", "SELECT let go opens its menu");
            navKeyCatcherSuspend();
            if (pass == 0) { at(15, KEY_B); }
            NavDialogInput sheet(NavArb::CtxSelectMenu); at(20, 0);
            expect(sheet.take() == (pass == 2 ? 0u : unsigned(NavArb::ActMenuClose)) && sheet.take() == 0, "ORDER",
                   pass == 2 ? "a B before SELECT does not close it" : "B right behind SELECT closes its menu, once");
        }
        browse(); at(10, KEY_A); at(12, 0); navKeyCatcherViewChanging(navKeyCatcherKeys()); at(14, KEY_Y); at(16, 0);
        navKeyCatcherViewBuilding(); navKeyCatcherViewReady();
        expect(navKeyCatcherTake(late) == KEY_A && navKeyCatcherTake(late) == KEY_Y && late, "ORDER", "a row that is seen coming: what is pressed waits for it");
        browse(); at(10, KEY_X); navKeyCatcherTake(late); at(12, 0); at(14, KEY_RIGHT); at(16, 0);
        navCarryButtonsBegin(KEY_A | KEY_B); navKeyCatcherResync(true);
        expect(navInputPoll(nullptr) == KEY_RIGHT, "ORDER", "the arrow behind the X that lifts moves the lifted tile");
    }
    {
        freshState();
        g_pad = KEY_LID;
        expect(navInputLidClosed(), "MODAL", "hinge updates without a libnds scan in a modal");
        g_pad = 0;
        expect(!navInputLidClosed(), "MODAL", "open hinge is current too");
        navArbiterOwn(NavArb::CtxBrowse);
        NavDialogInput parent(NavArb::CtxDialog);
        g_pad = KEY_A; vblankCount = 3; navInputVBlank();
        vblankCount = 8; parent.shown();
        expect(parent.take() == 0, "MODAL", "A pressed during drawing and held through shown does nothing");
        g_pad = 0; vblankCount = 12; navInputVBlank();
        g_pad = KEY_A; vblankCount = 15; navInputVBlank();
        expect(parent.take() == NavArb::ActDialogOk, "MODAL", "fresh A after shown works");
        {
            NavDialogInput child(NavArb::CtxDialog);
            child.shown();
            expect(child.take() == 0, "MODAL", "same-context child rejects held A");
            g_pad = KEY_A | KEY_B; vblankCount = 16; navInputVBlank();
            expect(child.take() == NavArb::ActDialogCancel, "MODAL", "child receives its own fresh B");
        }
        expect(navArbiterContext() == NavArb::CtxDialog && !(navArbiterConditionBits() & NavArb::FPromptShown),
               "MODAL", "return restores parent, held keys stale and its shown gate closed until repaint");
        parent.shown();
        expect(parent.take() == 0, "MODAL", "child confirmation/cancellation never leaks to parent");
        g_pad = 0; vblankCount = 20; navInputVBlank();
        g_pad = KEY_A; vblankCount = 30; navInputVBlank();
        g_pad = 0; vblankCount = 32; navInputVBlank();
        vblankCount = 35;
        expect(parent.take() == NavArb::ActDialogOk && parent.take() == 0, "MODAL", "two-frame A during a busy iteration arrives exactly once");
        {
            NavDialogInput unopened(NavArb::CtxDialog);
            g_pad = KEY_B; vblankCount = 40; navInputVBlank();
            expect(unopened.take() == NavArb::ActDialogCancel, "MODAL", "fresh B remains live before shown");
        }
    }
    {
        // A modal opened from Browse's idle wait (a file-operation notice) runs
        // with the key catcher still armed: the B that answers it is banked
        // there too, and must not also take Browse back a folder afterwards.
        freshState();
        navArbiterOwn(NavArb::CtxBrowse);
        navKeyCatcherViewBuilding();
        navKeyCatcherViewReady();
        g_pad = KEY_A; vblankCount = 110; navInputVBlank();
        scanKeys();
        {
            NavDialogInput notice(NavArb::CtxDialog);
            notice.shown();
            g_pad = 0; vblankCount = 112; navInputVBlank();
            expect(g_latch == KEY_A, "MODAL", "the A held into the notice is in libnds's latch as the notice opens");
            const unsigned scansBefore = g_scans;
            expect(notice.take() == 0 && g_scans > scansBefore && g_latch == 0, "MODAL",
                   "a modal's read keeps libnds's latch current: the A let go inside it is not still held for keysHeld()");
            g_pad = KEY_B; vblankCount = 114; navInputVBlank();
            g_pad = 0; vblankCount = 116; navInputVBlank();
            expect(notice.take() == NavArb::ActDialogCancel, "MODAL", "the notice's own B dismisses it");
        }
        bool late = false;
        expect(navKeyCatcherTake(late) == 0, "MODAL", "the B that dismissed a modal never reaches Browse's key catcher as well");
        expect(navArbiterContext() == NavArb::CtxBrowse, "MODAL", "Browse owns the pad again after the notice");
        g_pad = KEY_B; vblankCount = 120; navInputVBlank();
        expect(navKeyCatcherTake(late) == KEY_B, "MODAL", "a fresh B after the modal is Browse's, once");
    }
    {
        // A sheet closed for good hands the pad back before its last picture
        // is gone: the arrow pressed while it still goes is the row's.
        freshState();
        navArbiterOwn(NavArb::CtxBrowse);
        navInputEnable(true);
        {
            NavDialogInput sheet(NavArb::CtxDialog);
            sheet.shown();
            g_pad = KEY_B; ++vblankCount; navInputVBlank();
            expect(sheet.take() == NavArb::ActDialogCancel, "MODAL", "B closes the sheet that then goes away");
            sheet.backToRow();
            g_pad = 0; ++vblankCount; navInputVBlank();
            g_pad = KEY_RIGHT; ++vblankCount; navInputVBlank();
            g_pad = 0; ++vblankCount; navInputVBlank();
        }
        expect(navArbiterContext() == NavArb::CtxBrowse, "MODAL", "the row owns the pad after a sheet closed for good");
        expect(navInputPoll(nullptr) == KEY_RIGHT && navInputPoll(nullptr) == 0, "MODAL", "the arrow pressed while the sheet goes moves the row, once");
    }
    {
        // Details: B is taken in its own refresh, and what follows is the row's.
        freshState();
        navArbiterOwn(NavArb::CtxDetails);
        NavDpadPause details;
        ++vblankCount; navInputVBlank();
        showdialogbox = navEarlyLeave = true;
        g_pad = KEY_B; ++vblankCount; navInputVBlank();
        expect(!showdialogbox && !navEarlyLeave, "MODAL", "B leaves Details in the refresh it is pressed in");
        g_pad = 0; ++vblankCount; navInputVBlank();
        g_pad = KEY_RIGHT; ++vblankCount; navInputVBlank();
        g_pad = 0; ++vblankCount; navInputVBlank();
        details.end();
        expect(navArbiterContext() == NavArb::CtxBrowse && navInputPoll(nullptr) == KEY_RIGHT, "MODAL", "the arrow pressed while Details goes moves the row");
    }
    {
        // The open case in Details: the loop reads the pad itself, before the refresh does. The B that shuts the lid there is
        // spent; the page may go by a B from then on, but by the next one.
        freshState();
        navArbiterOwn(NavArb::CtxInterior);
        NavDpadPause details;
        ++vblankCount; navInputVBlank();
        navModalButtonsBegin(KEY_A | KEY_B);
        showdialogbox = true; navEarlyLeave = false;
        g_pad = KEY_B;
        expect(navModalButtonsTake() == KEY_B, "MODAL", "the loop has the B before the refresh");
        navEarlyLeave = true;                       // the lid shuts: nothing is open any more
        ++vblankCount; navInputVBlank();
        expect(showdialogbox && navEarlyLeave, "MODAL", "the B that shut the lid does not leave Details too");
        g_pad = 0; ++vblankCount; navInputVBlank();
        g_pad = KEY_B; ++vblankCount; navInputVBlank();
        expect(!showdialogbox, "MODAL", "the next B leaves Details in its own refresh");
        details.end();
    }
    {
        // lane/sheet-press-leak: arrows pressed in a sheet (Menu preferences)
        // are the sheet's. Browse's D-pad queue must not bank them to replay
        // after the sheet closes - the owner saw Browse move 2-4 s later.
        freshState();
        navArbiterOwn(NavArb::CtxBrowse);
        navInputEnable(true);                        // Browse's pass
        g_pad = 0; vblankCount = 200; navInputVBlank();
        unsigned moved = 0, sheetMoves = 0;
        {
            NavDialogInput sheet(NavArb::CtxPrefs);
            sheet.shown();
            const unsigned arrows[] = {KEY_DOWN, KEY_DOWN, KEY_RIGHT, KEY_UP, KEY_LEFT};
            for (unsigned k : arrows) {
                g_pad = k; ++vblankCount; navInputVBlank();
                ++vblankCount; navInputVBlank();
                g_pad = 0; ++vblankCount; navInputVBlank();
                for (unsigned a; (a = sheet.take()) != 0;)
                    sheetMoves += a == NavArb::ActPrefDown || a == NavArb::ActPrefUp || a == NavArb::ActPrefNext || a == NavArb::ActPrefPrevious;
            }
            g_pad = KEY_B; ++vblankCount; navInputVBlank();
            g_pad = 0; ++vblankCount; navInputVBlank();
            expect(sheet.take() == NavArb::ActPrefClose, "MODAL", "B closes the sheet");
        }
        expect(sheetMoves == 5, "MODAL", "the sheet's own arrows reach the sheet (" + std::to_string(sheetMoves) + " of 5)");
        expect(navInputEnabled(), "MODAL", "Browse's D-pad queue is given back when the sheet closes");
        for (int f = 0; f < 4; ++f) {
            ++vblankCount; navInputVBlank();
            if (navInputPoll(nullptr)) ++moved;
        }
        expect(moved == 0, "MODAL", "arrows pressed in a sheet are never replayed into Browse after it closes (" +
                                    std::to_string(moved) + " replayed)");
        g_pad = KEY_RIGHT; ++vblankCount; navInputVBlank();
        g_pad = 0; ++vblankCount; navInputVBlank();
        expect(navInputPoll(nullptr) == KEY_RIGHT && navInputPoll(nullptr) == 0, "MODAL",
               "a fresh arrow after the sheet moves Browse, once");
        // An arrow held as the sheet closes is not a press for Browse either.
        {
            NavDialogInput sheet(NavArb::CtxDialog);
            g_pad = KEY_LEFT; ++vblankCount; navInputVBlank();
        }
        unsigned heldSteps = 0;
        for (int f = 0; f < 40; ++f) { ++vblankCount; navInputVBlank(); if (navInputPoll(nullptr)) ++heldSteps; }
        expect(heldSteps == 0, "MODAL", "an arrow still held as the sheet closes neither steps nor repeats in Browse (" +
                                        std::to_string(heldSteps) + " steps in 40 frames)");
        g_pad = 0; ++vblankCount; navInputVBlank();
        g_pad = KEY_LEFT; ++vblankCount; navInputVBlank();
        expect(navInputPoll(nullptr) == KEY_LEFT, "MODAL", "let go and pressed again, that arrow is Browse's");
        unsigned repeats = 0;
        for (int f = 0; f < 30; ++f) { ++vblankCount; navInputVBlank(); if (navInputPoll(nullptr)) ++repeats; }
        expect(repeats >= 2, "MODAL", "and held, it repeats in Browse as before");
        g_pad = 0; ++vblankCount; navInputVBlank();
    }

    using namespace NavArb;
    const uint32_t W = Arbiter::ChordWindow, H = Arbiter::ConsequentialHold;
    const uint32_t unlinked = FLibrary | FCanDelete | FDsiBrightness, linked = unlinked | FHookHold;
    const unsigned L = KEY_L, R = KEY_R, Lock = ActHookHold;

    // [BROWSE] The slow-pass regression, using navInput.cpp's actual mask and
    // VBlank sampler rather than another copy of its intended key set.
    for (unsigned key : {KEY_A, KEY_B, KEY_X, KEY_Y, KEY_START}) {
        const unsigned got = slowBrowsePress(key);
        expect(got == key, "BROWSE", "four-frame key " + std::to_string(key) +
               " survives an eight-frame Browse pass (got " + std::to_string(got) + ")");
    }
    for (unsigned key : {KEY_A, KEY_X, KEY_Y, KEY_START}) {
        const unsigned got = slowBrowsePress(key, true);
        expect(got == 0 && catcher.discarded == 1, "BROWSE", "view-bound key " + std::to_string(key) +
               " is discarded when its page changes");
    }
    expect(slowBrowsePress(KEY_B, true) == KEY_B, "BROWSE", "B survives a view change as the Back latch");
    {
        const Run r = play(unlinked, {dn(10, KEY_SELECT), dn(13, KEY_X), up(15, KEY_X), up(18, KEY_SELECT)}, 40);
        expect(r.caught.empty() && r.actions == std::vector<std::pair<uint32_t, unsigned>>{{13, ActDefaultFolder}},
               "BROWSE", "SELECT+X belongs only to the arbiter, never the catcher");
    }
    {
        freshState();
        navArbiterOwn(CtxCarry);
        navKeyCatcherViewBuilding();
        navKeyCatcherViewReady();
        navKeyCatcherSuspend();
        navKeyCatcherResync();
        navArbiterOwn(CtxCarry);
        navCarryButtonsBegin(KEY_A | KEY_B | KEY_X | KEY_Y);
        g_pad = KEY_X | KEY_Y;
        ++vblankCount; navInputVBlank();
        g_pad = 0;
        ++vblankCount; navInputVBlank();
        const unsigned carried = navCarryButtonsTake();
        bool late = false;
        expect(carried == (KEY_X | KEY_Y) && navKeyCatcherTake(late) == 0,
               "BROWSE", "while Carry owns the pad its X/Y latch delivers, not Browse's catcher");
        navCarryButtonsEnd();
    }
    {
        freshState();
        navArbiterOwn(CtxBrowse);
        navKeyCatcherViewBuilding();
        navKeyCatcherViewReady();
        // Five distinct keys before the next take: the fifth cannot silently
        // overwrite one of the first four.
        for (unsigned key : {KEY_A, KEY_B, KEY_START, KEY_X, KEY_Y}) {
            g_pad = key; ++vblankCount; navInputVBlank();
            g_pad = 0; ++vblankCount; navInputVBlank();
        }
        bool late = false;
        unsigned got[4] = {};
        for (unsigned &key : got) key = navKeyCatcherTake(late);
        expect(got[0] == KEY_A && got[1] == KEY_B && got[2] == KEY_START && got[3] == KEY_X &&
               navKeyCatcherTake(late) == 0 && catcher.overflow == 1,
               "BROWSE", "four slots keep the first four presses in order and count the fifth as overflow (got [" +
               std::to_string(got[0]) + "," + std::to_string(got[1]) + "," + std::to_string(got[2]) + "," +
               std::to_string(got[3]) + "], overflow " + std::to_string(catcher.overflow) + ")");
    }

    // [PAGE] No computer linked: the shoulder pages on its press, as always.
    want("PAGE", "no computer linked: L pages on the frame it goes down", play(unlinked, {dn(10, L), up(14, L)}, 30), {{10, L}}, {});
    want("PAGE", "no computer linked: R too", play(unlinked, {dn(10, R), up(12, R)}, 30), {{10, R}}, {});
    want("PAGE", "no computer linked: L and R in the same frame cancel, as the D-pad queue always did",
         play(unlinked, {dn(10, L | R), up(20, L | R)}, 30), {}, {});
    want("PAGE", "linked: a quick L pages when let go (it could have been the lock)", play(linked, {dn(10, L), up(13, L)}, 30), {{13, L}}, {});
    want("PAGE", "linked: L held pages once, when the window closes, and never again",
         play(linked, {dn(10, L), up(40, L)}, 60), {{10 + W, L}}, {});
    // [RACE] A press landing between the VBlank and the loop's own poll.
    want("RACE", "no computer linked: an L seen first by the loop's poll still pages at once",
         play(unlinked, {midDn(10, L), up(14, L)}, 30), {{10, L}}, {});
    want("RACE", "linked: an L seen first by the loop's poll waits like any other (no early page)",
         play(linked, {midDn(10, L), up(30, L)}, 40), {{10 + W, L}}, {});
    // [LOCK] The ring.
    {
        const Run r = play(linked, {dn(10, L), dn(11, R), up(60, L | R)}, 80);
        want("LOCK", "L+R held: one lock when the ring fills, no page", r, {}, {{11 + H, Lock}});
        expect(r.ringFrom == 11, "LOCK", "the ring shows from the frame the chord forms (got " + std::to_string(r.ringFrom) + ")");
    }
    want("LOCK", "L+R let go before the ring fills: nothing, not even a page", play(linked, {dn(10, L), dn(12, R), up(25, L | R)}, 60), {}, {});
    want("LOCK", "R after the window: one page for L, R swallowed, no lock",
         play(linked, {dn(10, L), dn(10 + W + 4, R), up(70, L | R)}, 90), {{10 + W, L}}, {});
    want("LOCK", "the link drops half way through the ring: no lock, no page until both are up, then L pages at once",
         play(linked, {dn(10, L), dn(11, R), cond(20, unlinked), up(60, L | R), dn(70, L), up(73, L)}, 90), {{70, L}}, {});
    // [ORDER] Rollover: the page the arrow's arrival decided goes first.
    want("ORDER", "linked: L then RIGHT inside the window: the page, then the move",
         play(linked, {dn(10, L), dn(12, KEY_RIGHT), up(13, L), up(15, KEY_RIGHT)}, 30), {{12, L}, {13, KEY_RIGHT}}, {});
    // [OWNER] Who has the pad.
    want("OWNER", "a carry: L turns on its press even when linked (no lock there)",
         play(linked, {dn(10, L), up(13, L)}, 30, CtxCarry), {{10, L}}, {});
    {
        std::vector<PadEvent> evs = {{5, PadEvent::Resync, 0}, dn(10, L), dn(11, R), up(60, L | R)};
        const Run r = play(linked, evs, 80);
        expect(std::none_of(r.actions.begin(), r.actions.end(), [&](const std::pair<uint32_t, unsigned> &a) { return a.second == Lock; }),
               "OWNER", "a dialog owns the pad (navKeyCatcherResync): L+R held through the ring does not lock (" + fmt(r.actions) + ")");
        if (r.actions.empty()) std::printf("PASS: [OWNER] a dialog owns the pad: no lock there\n");
    }
    want("OWNER", "back from a dialog with L+R still held: stale, nothing until let go; then the lock works",
         play(linked, {{5, PadEvent::Resync, 0}, dn(10, L | R), own(20, CtxBrowse), up(60, L | R), dn(70, L), dn(71, R), up(120, L | R)}, 130),
         {}, {{71 + H, Lock}});
    {
        const Run r = play(linked, {{5, PadEvent::Launch, 0}, dn(10, L), dn(11, R), up(60, L | R)}, 80);
        expect(r.actions.empty(), "OWNER", "a launch is committed: L+R does not lock (" + fmt(r.actions) + ")");
        if (r.actions.empty()) std::printf("PASS: [OWNER] a committed launch: no lock\n");
    }
    // [QUEUE] The D-pad queue turned off while a shoulder waited.
    {
        const Run r = play(linked, {dn(10, L), {12, PadEvent::QueueOff, 1}, up(13, L)}, 30);
        expect(r.moves.empty() && r.dropped == 1, "QUEUE",
               "a page decided while the queue is off is dropped and counted (moves [" + fmt(r.moves) + "], dropped " +
               std::to_string(r.dropped) + ")");
        if (r.moves.empty() && r.dropped == 1) std::printf("PASS: [QUEUE] a page decided while the queue is off: dropped, counted\n");
    }
    // [SELECT] SELECT held: the shoulders are its (no combo, so nothing).
    want("SELECT", "no computer linked: L pressed under SELECT does not page",
         play(unlinked, {dn(10, KEY_SELECT), dn(12, L), up(14, L), up(20, KEY_SELECT)}, 40), {}, {});
    {
        const uint32_t G = Arbiter::TapGrace, M = Arbiter::TapMax;
        const unsigned Sel = KEY_SELECT, Menu = ActSelectMenu, Folder = ActDefaultFolder;
        auto has = [](const std::vector<std::pair<uint32_t, unsigned>> &v, unsigned bits) {
            return std::any_of(v.begin(), v.end(), [&](const std::pair<uint32_t, unsigned> &e) { return (e.second & bits) != 0; });
        };
        // A tap: the menu, on the release plus the grace; SELECT itself never
        // reaches keysDown().
        Run r = play(unlinked, {dn(10, Sel), up(16, Sel)}, 40);
        want("SELECT", "a SELECT tap opens the SELECT menu when let go (plus 2 frames)", r, {}, {{16 + G, Menu}});
        expect(!has(r.downs, Sel), "SELECT", "SELECT itself never reaches keysDown()");
        // Held past 0.5 s with nothing else: nothing.
        want("SELECT", "SELECT held 40 frames: nothing", play(unlinked, {dn(10, Sel), up(10 + M + 10, Sel)}, 90), {}, {});
        // SELECT+X: the default folder, on X's press; X never reaches keysDown()
        // (where it would lift the entry), and SELECT's tap is used up.
        r = play(unlinked, {dn(10, Sel), dn(13, KEY_X), up(15, KEY_X), up(18, Sel)}, 40);
        want("SELECT", "SELECT+X: the default folder, once, and no menu", r, {}, {{13, Folder}});
        expect(!has(r.downs, KEY_X | Sel), "SELECT", "SELECT+X: X never reaches keysDown()");
        // A under SELECT reaches neither the key catcher nor anything else.
        r = play(unlinked, {dn(10, Sel), dn(12, KEY_A), up(14, KEY_A), up(18, Sel)}, 40);
        want("SELECT", "A pressed under SELECT: nothing (and no menu)", r, {}, {});
        expect(!has(r.caught, KEY_A) && !has(r.downs, KEY_A), "SELECT", "A under SELECT never reaches the key catcher or keysDown()");
        // An arrow held when SELECT goes down stops repeating.
        r = play(unlinked, {dn(10, KEY_RIGHT), dn(40, Sel), up(80, Sel), up(90, KEY_RIGHT)}, 100);
        expect(!std::any_of(r.moves.begin(), r.moves.end(), [](const std::pair<uint32_t, unsigned> &m) { return m.first >= 40; }),
               "SELECT", "RIGHT held, then SELECT: its repeats stop and do not come back (moves [" + fmt(r.moves) + "])");
        // The console's brightness change while SELECT is held (the ARM7's
        // report) takes the tap back: no menu. The ARM7 was asked to watch when
        // SELECT went down, keeps watching through reports, then stops.
        r = play(unlinked, {dn(10, Sel), {12, PadEvent::Bright, 0}, up(14, Sel)}, 40);
        want("SELECT", "SELECT+VOL changed the brightness: no menu", r, {}, {});
        expect(r.fifo.size() == 2 && r.fifo[0].second == 1 && r.fifo[0].first == 10 &&
               r.fifo[1].second == 2 && r.fifo[1].first == 14,
               "SELECT", "the ARM7 watches continuously from SELECT's press until it is let go with its tap used up (sent [" + fmt(r.fifo) + "])");
        // A plain tap: watched until the tap is decided, then stopped.
        r = play(unlinked, {dn(10, Sel), up(14, Sel)}, 40);
        expect(r.fifo.size() == 2 && r.fifo[0].second == 1 && r.fifo[0].first == 10 && r.fifo[1].second == 2 && r.fifo[1].first == 14 + G,
               "SELECT", "a tap: the ARM7 watches from SELECT's press until the tap is decided (sent [" + fmt(r.fifo) + "])");
        // A report that lags SELECT's release still takes the tap back, up to
        // the last frame of the grace (it reaches the arbiter at the next VBlank).
        r = play(unlinked, {dn(10, Sel), up(14, Sel), {15, PadEvent::Bright, 0}}, 40);
        want("SELECT", "a brightness report on the last frame of SELECT's grace: still no menu", r, {}, {});
        // No SELECT, no watching: the ARM7 is not asked to read the chip every frame.
        r = play(unlinked, {dn(10, KEY_A), up(12, KEY_A)}, 40);
        expect(r.fifo.empty(), "SELECT", "no SELECT: the ARM7 is never asked to watch the backlight");
        // A dialog owns the pad: a SELECT tap there opens no SELECT menu (it is
        // not Browse's; the dialog reads its own keysDown(), unmasked, as before).
        r = play(unlinked, {{5, PadEvent::Resync, 0}, dn(10, Sel), up(14, Sel)}, 40);
        expect(r.actions.empty(), "SELECT", "a SELECT tap in a dialog opens no SELECT menu (actions [" + fmt(r.actions) + "])");
        // Details: a SELECT tap opens the cover, on release; brightness does not;
        // a turn under SELECT stops. The SELECT menu: a tap closes it.
        r = play(FDsiBrightness, {dn(10, Sel), up(15, Sel)}, 40, CtxDetails);
        want("SELECT", "Details: a SELECT tap opens the cover when let go", r, {}, {{15 + G, ActCoverInspect}});
        r = play(FDsiBrightness, {dn(10, Sel), {12, PadEvent::Bright, 0}, up(15, Sel)}, 40, CtxDetails);
        want("SELECT", "Details: SELECT+VOL brightens and opens no cover (C4)", r, {}, {});
        r = play(FDsiBrightness, {dn(10, KEY_RIGHT), dn(20, Sel), up(30, Sel), up(40, KEY_RIGHT)}, 50, CtxDetails);
        expect(!has(r.downs, KEY_RIGHT) || r.downs.front().first == 10, "SELECT", "Details: RIGHT held under SELECT reaches no read after SELECT goes down");
        r = play(FDsiBrightness, {dn(10, Sel), up(14, Sel)}, 40, CtxSelectMenu);
        want("SELECT", "the SELECT menu: a SELECT tap closes it when let go", r, {}, {{14 + G, ActMenuClose}});
        // The same under a page of wide tiles, which has the pad to itself: SELECT stays down for the arbiter for as long as it is down.
        for (unsigned up_ : {(unsigned)Bare, (unsigned)On}) {
            for (unfolds = 0; unfolds < (up_ == On ? 2 : 1); ++unfolds) {
            pageUp = (uint8_t)up_; const std::string at = unfolds ? "the page opens out of a notice: " : up_ == On ? "the page is up: " : "the page is made ready: ";
            for (unsigned ctx : {(unsigned)CtxSelectMenu, (unsigned)CtxDetails}) {
                const unsigned act = ctx == CtxSelectMenu ? ActMenuClose : ActCoverInspect;
                r = play(FDsiBrightness, {dn(10, Sel), up(14, Sel)}, 40, ctx);
                want("SELECT", (at + "a SELECT tap counts when let go").c_str(), r, {}, {{14 + G, act}});
                r = play(FDsiBrightness, {dn(10, Sel), up(110, Sel)}, 140, ctx);
                want("SELECT", (at + "SELECT held does nothing, held or let go").c_str(), r, {}, {});
                r = play(FDsiBrightness, {dn(10, Sel), {18, PadEvent::Bright, 0}, up(24, Sel)}, 60, ctx);
                want("SELECT", (at + "SELECT+VOL is brightness alone").c_str(), r, {}, {});
            }
            }
        }
        pageUp = Off; unfolds = 0;
        // The reader owns the pad: a SELECT tap there is nothing of Details'.
        r = play(FDsiBrightness, {{5, PadEvent::Reader, 0}, dn(10, Sel), up(14, Sel)}, 40, CtxDetails);
        want("SELECT", "the cover reader: a SELECT tap opens nothing (not the cover again)", r, {}, {});
        if (!failures) std::printf("PASS: [SELECT] tap, long hold, SELECT+X, keys under SELECT, repeats, brightness, the ARM7 request, dialogs, Details, the SELECT menu, the reader\n");
    }

    // [HUD] The console's events.
    {
        auto count = [](const Run &r, unsigned kind) { return (unsigned)std::count_if(r.hud.begin(), r.hud.end(), [&](const NavConsoleEvent &e) { return e.kind == kind; }); };
        auto first = [](const Run &r, unsigned kind) { for (const NavConsoleEvent &e : r.hud) if (e.kind == kind) return e; return NavConsoleEvent{0, 0, 0, 0, 0}; };
        // The volume level moves (the ARM7's poll): one volume event with the new level.
        Run r = play(unlinked, {{12, PadEvent::Volume, 14}}, 30);
        NavConsoleEvent v = first(r, NavConsoleVolume);
        expect(count(r, NavConsoleVolume) == 1 && v.value == 14 && v.aux == 31 && v.frame == 100 + 13, "HUD",
               "a volume change posts one volume event with its level, on the VBlank that saw it");
        // SELECT held, the brightness changes: a brightness event, no volume event, no menu.
        r = play(unlinked, {dn(10, KEY_SELECT), {12, PadEvent::Bright, 0}, up(16, KEY_SELECT)}, 40);
        expect(count(r, NavConsoleBrightness) == 1 && count(r, NavConsoleVolume) == 0 && first(r, NavConsoleBrightness).value == 3 && first(r, NavConsoleBrightness).aux == 4 &&
               r.actions.empty(), "HUD", "SELECT+VOL: one brightness event with the actual 0-4 level, no volume event, no SELECT menu");
        r = play(unlinked, {dn(10, KEY_SELECT), {12, PadEvent::Bright, 0}, {14, PadEvent::Bright, 0}, up(16, KEY_SELECT)}, 40);
        expect(count(r, NavConsoleBrightness) == 2 && count(r, NavConsoleVolume) == 0 && r.fifo.size() == 2 && r.actions.empty(),
               "HUD", "two brightness changes in one continuous watch both reach the pill without opening SELECT");
        // A volume press at an end (the ARM7's VOLEND count; the level is unchanged):
        // the volume pill's event with its level and the press's direction, so
        // the pill bumps (owner decision D5). At the top +1, at the bottom -1.
        auto signs = [](const Run &r, unsigned kind) { std::string s; for (const NavConsoleEvent &e : r.hud) if (e.kind == kind) s += std::to_string(e.value) + (e.sign > 0 ? "+" : e.sign < 0 ? "-" : "0") + " "; return s; };
        g_volumeEndNotes = 0;
        r = play(unlinked, {{8, PadEvent::Volume, 31}, {12, PadEvent::VolEnd, 0}, {20, PadEvent::VolEnd, 0}}, 30);
        expect(g_volumeEndNotes == 2, "HUD", "volume + at 31: the volume's note is asked for at each press");
        expect(signs(r, NavConsoleVolume) == "310 31+ 31+ " && r.actions.empty(), "HUD",
               "volume + at 31: each press that changed nothing posts the volume pill at 31, bumping up (got " + signs(r, NavConsoleVolume) + ")");
        r = play(unlinked, {{8, PadEvent::Volume, 0}, {12, PadEvent::VolEnd, 0}}, 30);
        expect(signs(r, NavConsoleVolume) == "00 0- ", "HUD", "volume - at 0: the pill at 0, bumping down (got " + signs(r, NavConsoleVolume) + ")");
        r = play(unlinked, {{8, PadEvent::Volume, 20}, {12, PadEvent::Volume, 21}}, 30);
        expect(signs(r, NavConsoleVolume) == "200 210 ", "HUD", "a press that moved the volume never bumps (got " + signs(r, NavConsoleVolume) + ")");
        // SELECT held (the console's brightness chord): the brightness pill at its end, no volume event, no SELECT menu.
        g_volumeEndNotes = g_brightnessTicks = 0;
        r = play(unlinked, {dn(10, KEY_SELECT), {12, PadEvent::Bright, 5}, {14, PadEvent::VolEnd, 0}, up(20, KEY_SELECT)}, 40);
        expect(g_volumeEndNotes == 0 && g_brightnessTicks == 2, "HUD", "SELECT + volume at brightness 4: its own tick, never the volume's note");
        expect(signs(r, NavConsoleBrightness) == "4+ 4+ " && count(r, NavConsoleVolume) == 0 && r.actions.empty(), "HUD",
               "SELECT + volume at brightness 4: the brightness pill bumps up, no volume pill, no SELECT menu (got " + signs(r, NavConsoleBrightness) + ")");
        r = play(unlinked, {dn(10, KEY_SELECT), {12, PadEvent::Bright, 1}, {14, PadEvent::VolEnd, 0}, up(20, KEY_SELECT)}, 40);
        expect(signs(r, NavConsoleBrightness) == "0- 0- " && count(r, NavConsoleVolume) == 0 && r.actions.empty(), "HUD",
               "SELECT + volume at brightness 0: the brightness pill bumps down (got " + signs(r, NavConsoleBrightness) + ")");
        // A power chip that tells the press before it has moved the level: SELECT is let go in between. The brightness still shows, and no menu opens.
        r = play(unlinked, {dn(10, KEY_SELECT), {12, PadEvent::Button, 0}, up(13, KEY_SELECT), {17, PadEvent::Bright, 3}}, 40);
        expect(signs(r, NavConsoleBrightness) == "20 " && count(r, NavConsoleVolume) == 0 && r.actions.empty(), "HUD",
               "a level that moves after SELECT was let go: the brightness pill, no SELECT menu (got " + signs(r, NavConsoleBrightness) + ", actions [" + fmt(r.actions) + "])");
        r = play(unlinked, {dn(10, KEY_SELECT), up(13, KEY_SELECT), {14, PadEvent::Button, 0}}, 40);
        expect(r.actions.empty(), "HUD", "the press is told while SELECT's tap still waits: no SELECT menu");
        r = play(unlinked, {{8, PadEvent::Button, 0}, dn(20, KEY_SELECT), up(24, KEY_SELECT)}, 40);
        expect(!r.actions.empty(), "HUD", "a press before SELECT went down takes nothing from its tap");
        // At an end it is certain only some pictures after the press (in Home up to 15): SELECT counts as it was at the press.
        r = play(unlinked, {{5, PadEvent::Bright, 1}, dn(10, KEY_SELECT), {12, PadEvent::Button, 0}, up(13, KEY_SELECT), {24, PadEvent::VolEnd, 0}}, 40);
        expect(signs(r, NavConsoleBrightness) == "0- 0- " && count(r, NavConsoleVolume) == 0 && r.actions.empty(), "HUD",
               "SELECT + volume at brightness 0, SELECT let go before the end is certain: the brightness pill (got " + signs(r, NavConsoleBrightness) + ", volume " + signs(r, NavConsoleVolume) + ")");
        r = play(unlinked, {dn(10, KEY_SELECT), {12, PadEvent::Button, 0}, up(13, KEY_SELECT), {16, PadEvent::Bright, 3}, {5, PadEvent::Volume, 31}, {30, PadEvent::Button, 0}, {42, PadEvent::VolEnd, 0}}, 60);
        expect(signs(r, NavConsoleVolume).find("31") != std::string::npos && count(r, NavConsoleBrightness) == 1, "HUD",
               "the next press without SELECT is the volume's again (got " + signs(r, NavConsoleVolume) + ")");
        // A page that says nothing about the console: its SELECT + volume is brightness all the same, at an end too.
        r = play(0, {dn(10, KEY_SELECT), {12, PadEvent::Bright, 1}, {14, PadEvent::VolEnd, 0}, up(20, KEY_SELECT)}, 40);
        expect(signs(r, NavConsoleBrightness) == "0- 0- " && count(r, NavConsoleVolume) == 0, "HUD",
               "a page without conditions of its own: brightness, never the volume pill (got " + signs(r, NavConsoleBrightness) + ")");
        // A committed launch still answers the console's levels, an end press too, and nothing else.
        r = play(unlinked, {{5, PadEvent::Launch, 0}, {12, PadEvent::VolEnd, 0}}, 30);
        expect(count(r, NavConsoleVolume) == 1, "HUD", "after a launch is committed: the bump");
        // A POWER tap (the future ARM7 report) in Browse: the menu's reply event.
        r = play(unlinked, {{12, PadEvent::Power, 0}}, 30);
        expect(count(r, NavConsolePowerTap) == 1, "HUD", "a POWER tap in Browse posts the POWER reply's event");
        r = play(unlinked, {{5, PadEvent::Launch, 0}, {12, PadEvent::Volume, 20}, {14, PadEvent::Power, 0}}, 30);
        expect(count(r, NavConsoleVolume) == 1 && count(r, NavConsolePowerTap) == 0 && r.actions.empty(), "HUD",
               "after a launch is committed: the volume pill, no POWER reply");
        r = play(unlinked, {{5, PadEvent::Launch, 0}, dn(10, KEY_SELECT), {12, PadEvent::Bright, 1}, up(20, KEY_SELECT)}, 40);
        expect(count(r, NavConsoleBrightness) == 1 && r.actions.empty(), "HUD", "after a launch is committed: the brightness pill, no SELECT menu");
        // Fresh presses, for dismissing a notice's text: one per frame with a new press.
        r = play(unlinked, {dn(10, KEY_A), up(12, KEY_A), dn(14, KEY_B | KEY_TOUCH), up(16, KEY_B | KEY_TOUCH)}, 30);
        expect(count(r, NavConsoleKey) == 2 && first(r, NavConsoleKey).value == KEY_A, "HUD", "each fresh press posts a key event");
        // Nobody reading: the queue keeps the newest eight.
        freshState(); navConsoleEventsEnable(true);
        for (int i = 0; i < 20; ++i) { g_pad = (i & 1) ? KEY_A : 0; ++vblankCount; navInputVBlank(); }   // ten presses
        NavConsoleEvent e{}; unsigned n = 0; uint32_t firstFrame = 0, last = 0;
        while (navConsoleEventTake(e)) { if (!n) firstFrame = e.frame; ++n; last = e.frame; }
        expect(n == 8 && firstFrame == 100 + 6 && last == 100 + 20, "HUD",
               "the queue keeps the newest eight of ten when nobody reads it (got " + std::to_string(n) + ", frames " +
               std::to_string(firstFrame) + ".." + std::to_string(last) + ")");
        if (!failures) std::printf("PASS: [HUD] volume with its level, brightness under SELECT, the POWER reply's slot, none after a launch, fresh presses, newest kept\n");
    }

    // [STEP] A held arrow's next step. The loop asks at the end of a pass whether it has come (navInputStepDue) and then goes on
    // without waiting for another refresh (bgOperations). The answer has to be the very one the next poll gives, or the loop
    // would wait too long, or never again.
    {
        std::mt19937 rng(20261225);
        const unsigned arrows[] = {KEY_RIGHT, KEY_LEFT, KEY_RIGHT | KEY_LEFT, KEY_UP, KEY_RIGHT | KEY_A, KEY_LEFT | KEY_DOWN, 0};
        unsigned asked = 0, came = 0, wrong = 0, soon = 0;
        for (unsigned n = 0; n < 2000; ++n) {
            freshState(); g_pad = rng() % 3 ? 0 : arrows[rng() % 7]; navPadBackToRow();
            uint32_t last = 0;
            for (unsigned pass = 0; pass < 60; ++pass) {
                for (unsigned r = rng() % 4; r > 0; --r) { ++vblankCount; navInputVBlank(); }
                if (rng() % 9 == 0) g_pad = arrows[rng() % 7];
                const bool waits = navInputPending(), due = navInputStepDue(); bool repeat = false; const unsigned move = navInputPoll(&repeat);
                ++asked; if (!waits && due != (move && repeat)) ++wrong;
                if (repeat) { ++came; if (last && vblankCount - last < 6) ++soon; }
                if (move) last = vblankCount;
                if (navInputStepDue() && !navInputPending()) ++wrong;      // taken: the next pass waits
            }
        }
        expect(!wrong && came > 500, "STEP", "the step is due exactly when the poll hands it over (" + std::to_string(wrong) + " of " + std::to_string(asked) + " not, " + std::to_string(came) + " came)");
        expect(!soon, "STEP", "no step comes sooner than 6 refreshes after the last");

        // Steps whose work ends in the middle of the sixth refresh after them: the row keeps its pace of 6. The same loop that always waits needs 7.
        auto pace = [&](bool asks) {
            freshState(); navPadBackToRow(); g_pad = KEY_RIGHT; std::vector<uint32_t> steps; unsigned open = 0, most = 0;
            auto refreshes = [](unsigned k) { while (k--) { ++vblankCount; navInputVBlank(); } };
            while (vblankCount < 220) { if (navInputPoll(nullptr)) { steps.push_back(uint32_t(vblankCount)); refreshes(6); open = 0; }
                if (asks && (navInputPending() || navInputStepDue())) { most = std::max(most, ++open); if (open < 50) continue; } open = 0; refreshes(1); }   // (50: it would go round for ever)
            unsigned slow = 0; for (size_t i = 2; i < steps.size(); ++i) slow += steps[i] - steps[i - 1] != 6;
            return std::make_tuple(steps.size() > 8, slow, most); };
        const auto with = pace(true), without = pace(false);
        expect(std::get<0>(with) && !std::get<1>(with), "STEP", "work that ends in the sixth refresh: a step every 6 (" + std::to_string(std::get<1>(with)) + " later)");
        expect(std::get<2>(with) == 1, "STEP", "one pass goes on without a refresh, and it takes the step");
        expect(std::get<0>(without) && std::get<1>(without), "STEP", "control: the loop that always waits is late");

        // Nobody takes a step from a queue that is off (every theme but DSi): the loop must wait.
        freshState(); navInputEnable(false); g_pad = KEY_RIGHT; bool off = false;
        for (int f = 0; f < 60; ++f) { ++vblankCount; navInputVBlank(); off |= navInputStepDue(); }
        expect(!off, "STEP", "with the queue off no step is ever due");
        if (!failures) std::printf("PASS: [STEP] a held arrow's step: due when the poll hands it over, every 6 refreshes and never sooner, one pass without a wait, none with the queue off\n");
    }

    // [SAME] With no computer linked, the queue delivers what it always did.
    // The old path: the D-pad queue sampling the raw pad at VBlank and at the
    // loop's poll. Scripts with SELECT, or with a shoulder pressed in the same
    // frame as another key, are the arbiter's to decide (L3, L7) and are left out.
    {
        std::mt19937 rng(20260922);
        const unsigned keys[] = {KEY_L, KEY_R, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_A, KEY_B, KEY_X, KEY_Y, KEY_START};
        unsigned compared = 0, skipped = 0, differ = 0;
        for (unsigned n = 0; n < 4000; ++n) {
            std::vector<PadEvent> evs;
            const unsigned presses = 1 + rng() % 6;
            for (unsigned i = 0; i < presses; ++i) {
                const unsigned k = keys[rng() % 11];
                const uint32_t at = 2 + rng() % 40, len = 1 + rng() % 30;
                evs.push_back((rng() % 4) ? dn(at, k) : midDn(at, k));
                evs.push_back(up(at + len, k));
            }
            // Leave out same-frame shoulder presses: the arbiter decides those on purpose.
            bool sameFrame = false;
            for (const PadEvent &a : evs) for (const PadEvent &b : evs)
                if (&a != &b && (a.type == PadEvent::Down || a.type == PadEvent::MidDown) && (b.type == PadEvent::Down || b.type == PadEvent::MidDown) &&
                    a.frame == b.frame && ((a.v | b.v) & (KEY_L | KEY_R)) && a.v != b.v) sameFrame = true;
            if (sameFrame) { ++skipped; continue; }
            const Run now = play(unlinked, evs, 90);
            // The old path, same pad, same schedule.
            NavDpad old; bool oldActive = false; uint32_t pad = 0; uint32_t tick = 100;
            std::vector<std::pair<uint32_t, unsigned>> oldMoves;
            for (uint32_t f = 1; f <= 90; ++f) {
                for (const PadEvent &e : evs) if (e.frame == f) { if (e.type == PadEvent::Down) pad |= e.v; if (e.type == PadEvent::Up) pad &= ~e.v; }
                ++tick;
                if (oldActive) old.sample(pad, tick);
                for (const PadEvent &e : evs) if (e.frame == f && e.type == PadEvent::MidDown) pad |= e.v;
                if (!oldActive) { oldActive = true; old.reset(pad, tick); }
                old.sample(pad, tick);
                const unsigned m = old.pop(tick);
                if (m) oldMoves.push_back({f, m});
            }
            ++compared;
            if (now.moves != oldMoves) {
                if (++differ <= 5) expect(false, "SAME", "script " + std::to_string(n) + ": old [" + fmt(oldMoves) + "] now [" + fmt(now.moves) + "]");
            }
        }
        checks += compared;
        if (differ) { failures += differ > 5 ? differ - 5 : 0; std::printf("FAIL: [SAME] %u of %u scripts differ from the old D-pad queue\n", differ, compared); }
        else std::printf("PASS: [SAME] %u random scripts with no computer linked: the D-pad queue delivers exactly what it did before (%u same-frame shoulder scripts left to the arbiter)\n", compared, skipped);
    }

    std::printf("SUMMARY: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}

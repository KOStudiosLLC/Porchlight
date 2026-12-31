#pragma once
// navInputArbiter.h - one shortcut registry, one arbiter, one collision check.
//
// Designed in ds/agent-coordination-20260916/input-arbitration (DESIGN.md,
// PLAN.md). Header-only, integer-only, no allocation, no virtual calls, no
// libnds, no C library: the host test (tools/host-tests/input_arbitration_test)
// compiles exactly this file, and the menu runs it in its VBlank interrupt
// (navInput.cpp).
//
// WIRED MODE (the menu). The menu still has samplers of its own that deliver
// most keys: the key catcher (A/B), the D-pad queue (arrows, and L/R as pages),
// the carry latch, and loops that read keysDown(). A row flagged Legacy is
// delivered by those samplers; the arbiter only arbitrates it. Every press the
// arbiter decides itself - a modifier, a combo, a chord member it had to hold
// back, a key it swallowed - is CLAIMED until that key is let go, and the menu
// hands the samplers the pad with the claimed keys masked out, so a decided
// press can never also arrive the old way. Navigation it decides (ToNav rows:
// pages) goes into the D-pad queue in the same VBlank, so it stays in order
// with the arrows. A Legacy row whose key had to be held back for a chord is
// delivered by the arbiter: the samplers never saw it. What a modifier claims
// (the keys under SELECT) is also kept apart (modifierClaimed()), so the menu
// can honour those claims for every key while it moves the rest over one
// step at a time. The console's own events (Event rows: the volume and
// brightness pills, the POWER reply) go to their own small queue
// (takeEvent()) for the HUD, never to the main loop's.
//
// WHAT IT IS
//   A Row declares one shortcut: which keys, in which contexts, under which
//   conditions, how it triggers (Kind), what it does (an action id), who may
//   press it (the owner's buttons, the stylus, a hook's own) and how much
//   it matters (Weight). The Arbiter runs at VBlank over the rows that are live
//   in the current context, decides what each press means, and queues the
//   decisions (Intents) for the main loop. Lint checks a whole table for
//   collisions before any of it runs, so a shortcut added later is checked
//   against every other shortcut in every context and condition.
//
// THE LAWS (DESIGN.md says them for people; each one is a check in the test)
//   L1  One table. A shortcut exists only as a Row; the test drives every row.
//   L2  Latency only where a live collision exists. A key acts on its press
//       frame unless, in this context and with these conditions, it is also a
//       chord member (then it waits at most ChordWindow frames, or until its
//       release) or a modifier (then it acts on release).
//   L3  Modifiers act on release. A modifier's own action (Tap) fires on its
//       release only if nothing else went down while it was held and it was
//       held at most TapMax frames; it then waits TapGrace frames for a late
//       brightness report. While a modifier is held, a key that is not one of
//       its combos is swallowed and arrows stop repeating.
//   L4  Chords. Every member down within ChordWindow of the first, nothing else
//       live held. A member's own action is deferred, never dropped: a
//       different key arriving inside the window fires it first, in order. A
//       key pressed while a formed chord is held cancels the chord, and nothing
//       acts until every key is up. A partner that arrives after the window is
//       swallowed, because the first member already acted: never "page, then
//       lock".
//   L5  Consequential = hold with a ring. A Consequential row is ChordHold or
//       Hold with frames >= ConsequentialHold; letting go early does nothing.
//       A Destructive row lives only in a prompt, and only once it is shown.
//   L6  Fresh presses only. Keys held when a context begins are stale: they
//       cannot act, modify, chord or repeat until released. Intents decided in
//       an older context are dropped at take(), except CrossesView (Back).
//   L7  One command per frame. Presses in the same frame that do not combine
//       resolve to the lowest prio value; the rest are dropped and counted.
//       Opposites pressed in the same frame (L and R, LEFT and RIGHT, UP and
//       DOWN) cancel each other, as the D-pad queue has always cancelled a held
//       pair. A held key's repeats never pile up behind a busy main loop.
//   L8  Sources never mix. A computer's (remote) presses are single Press or
//       Repeat commands, taken only when the owner holds nothing and no gesture
//       is open; they never start, join or complete a chord, modifier or hold.
//   L9  Ownership. Inside a game only the POWER tap is ours; anything else
//       declared there is External and a named exception (or the console's
//       own). POWER hold is never a row.
//   L10 The console's own chord. SELECT+volume changes the backlight in
//       hardware; we only choose which pill answers it, and any volume or
//       brightness event while SELECT is held consumes SELECT's tap. It
//       follows the physical SELECT, stale or not.
#include <stdint.h>

// Where a row's behaviour lives today (INVENTORY.md). Kept on the host for the
// test report; a device build defines NAVARB_NO_CITES and pays nothing for it.
#ifdef NAVARB_NO_CITES
#define NAVARB_CITE(s) nullptr
#else
#define NAVARB_CITE(s) s
#endif

namespace NavArb {

// ---- Inputs ----------------------------------------------------------------
// Pad bits are the menu's own KEY_* bits (calico's libnds), so the menu hands
// keysCurrent() straight in: the ten REG_KEYINPUT keys live, X and Y relayed by
// the ARM7 every 4 ms, the lid (KEY_LID, the hinge) at bit 12 and the pen
// (KEY_TOUCH) at bit 14. Not classic libnds, where the pen was 12 and the lid
// 13: navInput.cpp pins every value against the SDK's with a static_assert.
enum : uint32_t {
    KA = 1u << 0, KB = 1u << 1, KSelect = 1u << 2, KStart = 1u << 3,
    KRight = 1u << 4, KLeft = 1u << 5, KUp = 1u << 6, KDown = 1u << 7,
    KR = 1u << 8, KL = 1u << 9, KX = 1u << 10, KY = 1u << 11,
    KLid = 1u << 12, KTouch = 1u << 14,
};
constexpr uint32_t Buttons = 0x0FFFu;            // the twelve buttons
constexpr uint32_t Physical = Buttons | KTouch;  // what the owner presses, holds and chords
constexpr uint32_t Dpad = KRight | KLeft | KUp | KDown;
// What a hook (navHooks.h) may press: never
// SELECT, START or the stylus.
constexpr uint32_t RemoteKeys = 0x0FF3u;

// Hardware pulses posted by the ARM7, one frame each. Never held, never keys.
enum : uint32_t {
    EVolUp = 1u << 16, EVolDown = 1u << 17,
    EBrightness = 1u << 18,  // MCU register 0x41 changed (the console's SELECT+volume)
    EPowerTap = 1u << 19,    // MCU "reset" IRQ: released before the hold delay
    EPowerHold = 1u << 20,   // MCU "shutdown" IRQ: never ours (HUD spec E7)
};
constexpr uint32_t Events = EVolUp | EVolDown | EBrightness | EPowerTap | EPowerHold;
constexpr uint32_t LevelEvents = EVolUp | EVolDown | EBrightness;

// ---- Contexts ----------------------------------------------------------------
// One per owner of the pad. INVENTORY.md lists what each one does today.
enum Ctx : uint8_t {
    CtxBrowse, CtxRecent, CtxTransition, CtxCarry, CtxDetails, CtxInterior, CtxReader,
    CtxSelectMenu, CtxPrefs, CtxDialog, CtxPrompt, CtxNotice, CtxLeadIn, CtxCommitted,
    CtxPerGame, CtxCheats, CtxLidShut, CtxHome, CtxHomeConfirm, CtxHomeLegacy, CtxGame,
    CtxSettingsApp, CtxManualApp,
    CtxCount
};
static_assert(CtxCount <= 32, "contexts are a 32-bit mask");
constexpr uint32_t ctxBit(unsigned c) { return 1u << c; }
// Our screens with the console's brightness and volume: everything but the lid and the game.
constexpr uint32_t AllMenu = ctxBit(CtxBrowse) | ctxBit(CtxRecent) | ctxBit(CtxTransition) |
    ctxBit(CtxCarry) | ctxBit(CtxDetails) | ctxBit(CtxInterior) | ctxBit(CtxReader) |
    ctxBit(CtxSelectMenu) | ctxBit(CtxPrefs) | ctxBit(CtxDialog) | ctxBit(CtxPrompt) |
    ctxBit(CtxNotice) | ctxBit(CtxLeadIn) | ctxBit(CtxCommitted) | ctxBit(CtxPerGame) |
    ctxBit(CtxCheats);
constexpr uint32_t OurApps = ctxBit(CtxSettingsApp) | ctxBit(CtxManualApp);

inline const char *ctxName(unsigned c) {
    static const char *const names[CtxCount] = {
        "Browse", "Recent", "Transition", "Carry", "Details", "Interior", "Reader",
        "SelectMenu", "Prefs", "Dialog", "Prompt", "Notice", "LeadIn", "Committed",
        "PerGame", "Cheats", "LidShut", "Home", "HomeConfirm", "HomeLegacy", "Game",
        "SettingsApp", "ManualApp"};
    return c < CtxCount ? names[c] : "?";
}

// ---- Conditions (set by the caller when they change) --------------------------
enum : uint32_t {
    FLibrary = 1u << 0,        // the library view (navLibraryEnabled())
    FHookHold = 1u << 1,       // a hook answers L+R held together (navHooks.h)
    FBothDevices = 1u << 2,    // an SD card and a flashcard are both present
    FKiosk = 1u << 3,          // kiosk mode (rows use it as `unless`)
    FDsiBrightness = 1u << 4,  // a DSi: the console itself does SELECT+volume brightness
    FPromptShown = 1u << 5,    // a prompt's buttons are on screen: its confirm may act
    FCanDelete = 1u << 6,      // deleting is allowed (!preventDeletion)
    FHomeCard = 1u << 7,       // Home's card is up: the Home hotkey resumes
    FPowerHome = 1u << 8,      // this game can open Home on a POWER tap (future, HUD step 10)
    FReadOnly = 1u << 10,     // guest storage has no write capability
    FPreciseVolume = 1u << 9,  // nds-bootstrap "precise volume control" is on (default off)
    FUndo = 1u << 11,          // the last change can be taken back (navUndo.h)
    FDeleted = 1u << 12,       // a game in "Deleted" is chosen
};
constexpr unsigned FCondCount = 13;

// ---- Rows ----------------------------------------------------------------------
enum Kind : uint8_t {
    Press,       // one key; acts on its press (deferred only while it is a live chord member)
    Repeat,      // Press, then again every `rate` frames after `frames` while held
    Tap,         // a modifier's own action: on release, clean and within TapMax
    Combo,       // `mod` held, then `keys` pressed: acts on that press
    Chord,       // every key down within ChordWindow; acts when the chord forms
    ChordHold,   // a Chord that must then be held `frames` (the ring); early release = nothing
    AllHeld,     // every key held at once, any order, no window (Home's hotkey inside Home)
    Hold,        // one key held `frames`; that key's Press becomes a release tap
    Event,       // a hardware pulse, optionally only with `mod` physically held
    Continuous,  // acts every frame while held (turn, zoom, scroll, pan): no intents
    External,    // declared for the collision check only; run elsewhere (ARM7, nds-bootstrap)
    KindCount
};
enum : uint8_t { SrcPhysical = 1, SrcRemote = 2, SrcTouch = 4, SrcHardware = 8 };
enum : uint8_t { PrioCancel = 0, PrioConfirm = 1, PrioAction = 2, PrioNav = 3 };
enum : uint8_t { Normal = 0, Consequential = 1, Destructive = 2 };
enum : uint8_t {
    CrossesView = 1,  // Back: delivered on the new view (V43's rule), never dropped by L6
    Exception = 2,    // a named exception (DESIGN.md): allowed to break L9 with a reason
    Console = 4,      // the console does this itself; we can only observe it
    Legacy = 8,       // wired: the menu's own samplers deliver this row's plain press
    ToNav = 16,       // wired: a navigation intent, handed to the D-pad queue (takeNav)
};

struct Row {
    uint16_t action;
    uint8_t kind;
    uint8_t prio;
    uint32_t keys;      // the key (Press/Repeat/Tap/Hold/Combo), the set (Chord*/AllHeld/External), or events (Event)
    uint32_t mod;       // Combo/Event: the key that must be held (0 = none)
    uint32_t contexts;  // ctxBit(...) mask
    uint32_t needs;     // every one of these condition bits must be set
    uint32_t unless;    // none of these may be set
    uint16_t frames;    // Hold/ChordHold: frames to hold; Repeat: first repeat; External: its hold
    uint8_t rate;       // Repeat: frames between repeats
    uint8_t sources;
    uint8_t weight;
    uint8_t flags;
    const char *cite;
};

struct Intent {
    uint16_t action;
    uint8_t source;
    uint8_t flags;
    uint16_t gen;
    uint16_t row;
    uint32_t frame;   // the VBlank the decision was made on
    uint32_t key;     // the input that decided it
};

// ---- Small helpers ---------------------------------------------------------------
constexpr unsigned popcount(uint32_t v) { return v ? 1u + popcount(v & (v - 1)) : 0u; }
constexpr uint32_t lowestBit(uint32_t v) { return v & (~v + 1u); }
constexpr bool condLive(const Row &r, uint32_t cond) {
    return (cond & r.needs) == r.needs && !(cond & r.unless);
}
constexpr bool rowLive(const Row &r, unsigned ctx, uint32_t cond) {
    return ((r.contexts >> ctx) & 1u) && condLive(r, cond);
}

// ---- The arbiter -------------------------------------------------------------------
class Arbiter {
public:
    static constexpr uint32_t ChordWindow = 6;        // frames for the second shoulder to follow
    static constexpr uint32_t TapMax = 30;            // frames a modifier may be held and still tap
    static constexpr uint32_t TapGrace = 2;           // frames a released modifier waits for a late brightness report
    static constexpr uint32_t ConsequentialHold = 30; // frames: about 0.5 s, the hold's ring
    static constexpr unsigned QueueSlots = 8;
    static constexpr unsigned NavSlots = 4;           // navigation intents per VBlank, at most
    static constexpr unsigned EventSlots = 8;         // wired: the console's events, for the HUD
    static constexpr unsigned MaxLive = 48;           // live rows per context (lint checks)
    // L7: opposites pressed in the same frame cancel each other.
    static constexpr uint32_t Opposites[3] = {KL | KR, KLeft | KRight, KUp | KDown};

    enum Latency : uint8_t { Immediate, Window, OnRelease };

    void init(const Row *rows, unsigned count) {
        rows_ = rows; count_ = count > 255 ? 255 : count;
        qHead_ = qCount_ = 0; navCount_ = 0; evCount_ = 0; gen_ = 0; claimed_ = modClaimed_ = 0;
        setContext(CtxBrowse, 0, 0, 0);
    }

    // Wired: Legacy rows are delivered by the menu's own samplers (see the top).
    void setWired(bool on) { wired_ = on; }
    // The keys whose current press the arbiter decided; the menu masks them out
    // of every other sampler until they are let go.
    uint32_t claimed() const { return claimed_; }
    // Wired: the navigation intents decided this VBlank, oldest first, for the
    // D-pad queue. Called right after step(), in the same interrupt.
    bool takeNav(Intent &out) {
        if (!navCount_) return false;
        out = nav_[0];
        for (unsigned i = 1; i < navCount_; ++i) nav_[i - 1] = nav_[i];
        --navCount_;
        return true;
    }
    bool modifierHeld(uint32_t key) const { return modKey_ == key; }
    // The modifier is held, or let go and its tap is still waiting out TapGrace:
    // a brightness report may still take it back.
    bool modifierActive(uint32_t key) const { return modKey_ == key || tapKey_ == key; }
    // The volume button went down; what it moves is told later (levels_), and SELECT may be up again by then. A modifier that is held, or was just now, was held for it.
    void levelPressed() { if (modKey_) modUsed_ = true; tapKey_ = 0; pressSelect_ = (prev_ & KSelect) != 0; }
    // The part of claimed() that a modifier made: the keys held when it went
    // down and every key pressed under it, each until it is let go.
    uint32_t modifierClaimed() const { return modClaimed_; }
    // Wired: the console's events decided so far (Event rows), oldest first.
    bool takeEvent(Intent &out) {
        if (!evCount_) return false;
        out = ev_[0];
        for (unsigned i = 1; i < evCount_; ++i) ev_[i - 1] = ev_[i];
        --evCount_;
        return true;
    }

    // A new owner of the pad. Everything held now is stale (L6). A gesture in
    // progress is abandoned, not flushed: the screen it was aimed at is going.
    // A claimed key stays claimed until it is let go, whatever the owner: the
    // X of SELECT+X must not also press X in the dialog it opened.
    void setContext(unsigned ctx, uint32_t cond, uint32_t held, uint32_t frame) {
        ctx_ = (uint8_t)ctx; cond_ = cond; ++gen_; now_ = frame;
        recompute_();
        prev_ = stale_ = held & Physical;
        clearGesture_();
        poison_ = false;
    }

    // Same owner, new conditions (a hook went live, a prompt finished showing).
    // A deferred key that stopped being a chord member acts now; a modifier that
    // stopped being one is let go without its tap; a formed chord whose row
    // stopped being live (the hook went away mid-hold) is abandoned, and
    // nothing acts until every key is up - never "no hold, then a page".
    void setConditions(uint32_t cond, uint32_t frame) {
        if (cond == cond_) return;
        cond_ = cond; now_ = frame;
        recompute_();
        if (pendKey_ && !(chordKeys_ & pendKey_)) flushPend_();
        if (modKey_ && !(modKeys_ & modKey_)) { modKey_ = 0; modUsed_ = false; }
        if (chordRow_ >= 0 && !rowLive(rows_[chordRow_], ctx_, cond_)) {
            chordRow_ = -1; chordDone_ = false;
            poison_ = true;                               // its keys are claimed already
        }
    }

    // Once per VBlank. `held`: the pad as keysCurrent() reads it. `events`:
    // hardware pulses from the ARM7. `remote`: a hook's own press edges,
    // already judged by it (navHooks.h).
    void step(uint32_t held, uint32_t events, uint32_t remote, uint32_t frame) {
        now_ = frame;
        const uint32_t phys = held & Physical;
        const uint32_t down = phys & ~prev_;          // a stale key is in prev_: never an edge
        const uint32_t up = prev_ & ~phys;
        const uint32_t upLive = up & ~stale_;
        stale_ &= phys;                               // let go: live again next time it goes down
        const uint32_t live = phys & ~stale_;
        claimed_ &= phys;                             // a key let go is nobody's
        modClaimed_ &= phys;

        if (events & EPowerTap) power_(phys, live);   // outranks everything in progress
        if (poison_) {
            if (!phys) poison_ = false;
            else if (down) { swallowed += popcount(down); claimed_ |= down; }
        } else {
            if (upLive) releases_(upLive, live);
            if (poison_) {
                if (down) { swallowed += popcount(down); claimed_ |= down; }
            } else if (down) presses_(down, live);
        }
        // After the pad: a SELECT that went down in this same frame is already
        // the modifier the console's brightness chord uses up. Before the
        // timers: a report on the last frame of a tap's grace still takes it back.
        if (events & LevelEvents) levels_(events & LevelEvents, phys);
        if (!poison_) timers_(live);
        remote_(remote, phys);
        prev_ = phys;
    }

    // Main loop, oldest first. An intent decided under an older context is
    // dropped (L6) unless it is Back (CrossesView).
    bool take(Intent &out) {
        while (qCount_) {
            out = q_[qHead_];
            qHead_ = (uint8_t)((qHead_ + 1) % QueueSlots);
            --qCount_;
            if (out.gen == gen_ || (out.flags & CrossesView)) return true;
            ++droppedStale;
        }
        return false;
    }

    // 0: no ring. Otherwise 1..256: how far a consequential hold has filled.
    unsigned ring() const {
        if (chordRow_ < 0 || chordDone_) return 0;
        const Row &r = rows_[chordRow_];
        if (r.kind != ChordHold || !r.frames) return 0;
        const uint32_t age = now_ - chordAt_;
        return age >= r.frames ? 256u : 1u + (unsigned)(age * 255u / r.frames);
    }

    // Keys whose Continuous rows may act this frame (turn, zoom, scroll, pan).
    uint32_t continuousHeld() const {
        if (poison_ || modKey_ || chordRow_ >= 0) return 0;
        return prev_ & ~stale_ & contKeys_;
    }

    // What the first press of `key` costs in this context (L2). OnRelease for a
    // modifier means its release plus TapGrace frames.
    Latency latency(uint32_t key) const {
        if ((modKeys_ | holdKeys_) & key) return OnRelease;
        if (chordKeys_ & key) return Window;
        return Immediate;
    }

    unsigned context() const { return ctx_; }
    uint32_t conditions() const { return cond_; }
    uint16_t generation() const { return gen_; }
    bool busy() const { return pendKey_ || modKey_ || tapKey_ || chordRow_ >= 0 || holdKey_ || poison_; }
    unsigned queued() const { return qCount_; }

    // Read-only presentation observer. It cannot consume an action or bypass
    // the context generation that take() enforces. Optional clients dedupe
    // the immutable intent identity; the business owner still calls take().
    template<class Visit> void visitPending(Visit visit) const {
        for (unsigned i = 0; i < qCount_; ++i) {
            const Intent &it = q_[(qHead_ + i) % QueueSlots];
            if (it.gen == gen_) visit(it);
        }
    }

    // Counters: the test and the trace read these; nothing is dropped silently.
    uint32_t swallowed = 0, refusedRemote = 0, droppedStale = 0, overflow = 0,
             simultaneousDropped = 0, coalesced = 0;

private:
    const Row *rows_ = nullptr;
    unsigned count_ = 0;
    uint8_t ctx_ = 0;
    uint32_t cond_ = 0, now_ = 0;
    uint16_t gen_ = 0;
    uint8_t live_[MaxLive] = {};
    uint8_t nLive_ = 0;
    uint32_t chordKeys_ = 0, modKeys_ = 0, holdKeys_ = 0, contKeys_ = 0;

    uint32_t prev_ = 0, stale_ = 0;
    uint32_t pendKey_ = 0, pendAt_ = 0;     // a chord member waiting out the window
    uint32_t lateKey_ = 0;                  // a member that already acted alone, still held
    int chordRow_ = -1;
    uint32_t chordAt_ = 0;
    bool chordDone_ = false;
    uint32_t modKey_ = 0, modAt_ = 0;
    bool modUsed_ = false, pressSelect_ = false;
    uint32_t tapKey_ = 0, tapAt_ = 0;       // a released modifier's tap, waiting out TapGrace
    uint32_t holdKey_ = 0, holdAt_ = 0;
    bool holdDone_ = false;
    uint32_t repKey_ = 0, repAt_ = 0;
    int repRow_ = -1;
    uint32_t allHeldLatch_ = 0;
    bool poison_ = false;

    Intent q_[QueueSlots] = {};
    uint8_t qHead_ = 0, qCount_ = 0;
    Intent nav_[NavSlots] = {};
    uint8_t navCount_ = 0;
    Intent ev_[EventSlots] = {};
    uint8_t evCount_ = 0;
    bool wired_ = false;
    uint32_t claimed_ = 0, modClaimed_ = 0;

    void clearGesture_() {
        pendKey_ = pendAt_ = lateKey_ = 0;
        chordRow_ = -1; chordDone_ = false;
        modKey_ = 0; modUsed_ = false;
        tapKey_ = 0;
        holdKey_ = 0; holdDone_ = false;
        repKey_ = 0; repRow_ = -1;
        allHeldLatch_ = 0;
    }
    // Nothing acts until every key is up (L4's third key, a chord let go early,
    // a POWER tap, Home's hotkey).
    void poisonAll_(uint32_t live) { clearGesture_(); poison_ = true; claimed_ |= live; }

    void recompute_() {
        nLive_ = 0;
        chordKeys_ = modKeys_ = holdKeys_ = contKeys_ = 0;
        for (unsigned i = 0; i < count_; ++i) {
            const Row &r = rows_[i];
            if (r.kind == External || !rowLive(r, ctx_, cond_)) continue;
            if (nLive_ < MaxLive) live_[nLive_++] = (uint8_t)i;
            switch (r.kind) {
                case Chord: case ChordHold: if (r.sources & SrcPhysical) chordKeys_ |= r.keys; break;
                case Tap: modKeys_ |= r.keys; break;
                case Combo: modKeys_ |= r.mod; break;
                case Event: modKeys_ |= r.mod & Physical; break;
                case Hold: holdKeys_ |= r.keys; break;
                case Continuous: contKeys_ |= r.keys; break;
                default: break;
            }
        }
    }

    // ---- row lookup over the live set ----
    int find_(uint8_t kind, uint32_t keys, uint32_t mod, uint8_t source) const {
        for (unsigned i = 0; i < nLive_; ++i) {
            const Row &r = rows_[live_[i]];
            if (r.kind == kind && r.keys == keys && r.mod == mod && (r.sources & source))
                return live_[i];
        }
        return -1;
    }
    int pressRow_(uint32_t k, uint8_t source) const {
        const int p = find_(Press, k, 0, source);
        return p >= 0 ? p : find_(Repeat, k, 0, source);
    }
    int chordFor_(uint32_t keys) const {
        for (unsigned i = 0; i < nLive_; ++i) {
            const Row &r = rows_[live_[i]];
            if ((r.kind == Chord || r.kind == ChordHold) && r.keys == keys && (r.sources & SrcPhysical))
                return live_[i];
        }
        return -1;
    }
    int eventFor_(uint32_t keys, uint32_t mod) const {
        for (unsigned i = 0; i < nLive_; ++i) {
            const Row &r = rows_[live_[i]];
            if (r.kind == Event && (r.keys & keys) && r.mod == mod) return live_[i];
        }
        return -1;
    }

    // ---- output ----
    void emit_(int row, uint32_t key, uint8_t source) {
        if (row < 0) return;
        const Row &r = rows_[row];
        if (wired_ && (r.flags & ToNav)) {
            if (navCount_ >= NavSlots) { ++overflow; return; }
            nav_[navCount_++] = Intent{r.action, source, r.flags, gen_, (uint16_t)row, now_, key};
            return;
        }
        if (wired_ && r.kind == Event) {
            if (evCount_ >= EventSlots) { ++overflow; return; }
            ev_[evCount_++] = Intent{r.action, source, r.flags, gen_, (uint16_t)row, now_, key};
            return;
        }
        if (qCount_ >= QueueSlots) { ++overflow; return; }
        Intent &it = q_[(qHead_ + qCount_) % QueueSlots];
        it.action = r.action; it.source = source; it.flags = r.flags;
        it.gen = gen_; it.row = (uint16_t)row; it.frame = now_; it.key = key;
        ++qCount_;
    }
    bool queuedRow_(int row) const {
        for (unsigned i = 0; i < qCount_; ++i) if (q_[(qHead_ + i) % QueueSlots].row == (uint16_t)row) return true;
        return false;
    }
    uint8_t srcOf_(uint32_t k) const { return (k & KTouch) ? SrcTouch : SrcPhysical; }
    // A press the arbiter lets through. `decided`: the arbiter held it back (a
    // chord member, a hold) or owns the row, so the samplers never saw it and it
    // must be delivered here. A plain press of a Legacy row, wired, is left to
    // the samplers: nothing is emitted and the key is not claimed.
    void deliverPress_(uint32_t k, bool decided) {
        const int row = pressRow_(k, srcOf_(k));
        if (row < 0) return;
        const bool legacy = wired_ && (rows_[row].flags & Legacy);
        if (legacy && !decided) return;
        claimed_ |= k & Physical;
        emit_(row, k, srcOf_(k));
        if (rows_[row].kind == Repeat && !legacy) {    // a held arrow repeats from here
            repKey_ = k; repRow_ = row; repAt_ = now_ + rows_[row].frames;
        }
    }
    void flushPend_() {   // L4: deferred, never dropped
        const uint32_t k = pendKey_;
        pendKey_ = 0;
        deliverPress_(k, true);
    }

    // ---- hardware pulses (L9, L10) ----
    // A POWER tap outranks every gesture in progress. Nothing deferred is
    // flushed: the screen is about to answer the tap. (POWER hold is never
    // read here at all: the console turns itself off.)
    void power_(uint32_t phys, uint32_t live) {
        emit_(eventFor_(EPowerTap, 0), EPowerTap, SrcHardware);
        if (phys) poisonAll_(live); else clearGesture_();
    }
    void levels_(uint32_t level, uint32_t phys) {
        int pick = -1;
        if (level & EBrightness) pick = eventFor_(EBrightness, 0);           // the backlight moved
        if (pick < 0 && ((phys & KSelect) || pressSelect_)) pick = eventFor_(level, KSelect);  // the console's own chord
        if (pick < 0) pick = eventFor_(level & (EVolUp | EVolDown), 0);      // the volume moved
        emit_(pick, level, SrcHardware);
        if (modKey_) modUsed_ = true;       // a volume press while a modifier is held uses it
        if (level & EBrightness) tapKey_ = 0; // the backlight moved: a waiting tap was brightness
    }
    void flushTap_() {                      // L4's rule for a waiting tap: acts first, in order
        const uint32_t m = tapKey_;
        tapKey_ = 0;
        emit_(find_(Tap, m, 0, SrcPhysical), m, SrcPhysical);
    }

    // ---- releases ----
    void releases_(uint32_t upLive, uint32_t live) {
        if (pendKey_ & upLive) flushPend_();                 // a quick tap acts on release
        if (modKey_ & upLive) {
            if (!modUsed_ && now_ - modAt_ <= TapMax) {
                // A clean tap. It waits TapGrace frames, so a brightness
                // report that lags the release can still take it back.
                tapKey_ = modKey_; tapAt_ = now_ + TapGrace;
                if (!TapGrace) flushTap_();
            }
            modKey_ = 0; modUsed_ = false;
        }
        if (chordRow_ >= 0 && (upLive & rows_[chordRow_].keys)) {
            chordRow_ = -1; chordDone_ = false;              // let go early: nothing (L5)
            if (live) { poisonAll_(live); return; }          // the rest act only after all are up
        }
        if (lateKey_ & upLive) lateKey_ = 0;
        if (holdKey_ & upLive) {
            if (!holdDone_) deliverPress_(holdKey_, true);   // released before the hold: its tap
            holdKey_ = 0;
        }
        if (repKey_ & upLive) { repKey_ = 0; repRow_ = -1; }
        if (allHeldLatch_ & upLive) allHeldLatch_ = 0;
    }

    // ---- presses ----
    void presses_(uint32_t down, uint32_t live) {
        // A key down while a chord is formed is the third key (L4).
        if (chordRow_ >= 0) { swallowed += popcount(down); poisonAll_(live); return; }
        // A tap still waiting out its grace acts before anything pressed after it.
        if (tapKey_) flushTap_();
        // AllHeld rows: the whole set held, any order (Home's own hotkey).
        for (unsigned i = 0; i < nLive_; ++i) {
            const Row &r = rows_[live_[i]];
            if (r.kind != AllHeld || (live & r.keys) != r.keys || !(down & r.keys) || allHeldLatch_ == r.keys) continue;
            emit_(live_[i], down & r.keys, SrcPhysical);
            poisonAll_(live);                                // the view is about to change
            allHeldLatch_ = r.keys;
            return;
        }
        uint32_t d = down;
        // Rollover (L4): a pending member acts first, in order, when anything
        // other than its chord partner goes down.
        if (pendKey_) {
            bool partnerOnly = !(d & ~chordKeys_);
            if (partnerOnly) {
                bool any = false;
                for (uint32_t k = d; k; k &= k - 1) if (chordFor_(pendKey_ | lowestBit(k)) >= 0) any = true;
                partnerOnly = any && popcount(d) == 1;
            }
            if (!partnerOnly) flushPend_();
        }
        // A modifier going down (at most one at a time: lint).
        if (!modKey_ && (d & modKeys_)) {
            modKey_ = lowestBit(d & modKeys_);
            modAt_ = now_; modUsed_ = false;
            d &= ~modKey_;
            repKey_ = 0; repRow_ = -1;                       // no repeats under a modifier
            claimed_ |= modKey_ | live;                      // everything held is under it now
            modClaimed_ |= modKey_ | live;
        }
        // With a modifier held, the other new keys are its combos or nothing (L3).
        if (modKey_) {
            if (!d) return;
            claimed_ |= d;
            modClaimed_ |= d;
            int best = -1; uint32_t bestKey = 0;
            for (uint32_t k = d; k; k &= k - 1) {
                const uint32_t key = lowestBit(k);
                const int row = find_(Combo, key, modKey_, srcOf_(key));
                if (row < 0) { ++swallowed; continue; }
                if (best < 0 || rows_[row].prio < rows_[best].prio) {
                    if (best >= 0) ++simultaneousDropped;
                    best = row; bestKey = key;
                } else ++simultaneousDropped;
            }
            modUsed_ = true;
            emit_(best, bestKey, srcOf_(bestKey));
            return;
        }
        // Small on purpose: this runs in the VBlank interrupt (row indexes fit
        // a byte: init() takes at most 255 rows; a key is its bit number).
        int best = -1; uint32_t bestKey = 0, candKeys = 0; unsigned cands = 0;
        uint8_t candRow[14], candBit[14];
        for (uint32_t rest = d; rest; rest &= rest - 1) {
            const uint32_t k = lowestBit(rest);
            if (chordKeys_ & k) {
                if (lateKey_ && (live & lateKey_) && chordFor_(lateKey_ | k) >= 0) {
                    ++swallowed; poisonAll_(live); return;   // too late to be a chord (L4)
                }
                if (pendKey_) {
                    const int c = chordFor_(pendKey_ | k);
                    if (c >= 0 && now_ - pendAt_ <= ChordWindow && (live & ~rows_[c].keys) == 0) {
                        form_(c);
                        continue;
                    }
                    flushPend_();
                }
                // Defer only while the chord can still form: nothing else live held.
                if ((live & ~k & ~chordKeys_) == 0) { pendKey_ = k; pendAt_ = now_; claimed_ |= k; continue; }
            }
            if (find_(Hold, k, 0, SrcPhysical) >= 0) { holdKey_ = k; holdAt_ = now_; holdDone_ = false; claimed_ |= k; continue; }
            const int row = pressRow_(k, srcOf_(k));
            if (row < 0 || cands >= 14) continue;
            candRow[cands] = (uint8_t)row; candBit[cands] = (uint8_t)popcount(k - 1); ++cands;
            candKeys |= k;
        }
        // L7: one command per frame, and opposites cancel each other.
        uint32_t cancelled = 0;
        for (uint32_t pair : Opposites) if ((candKeys & pair) == pair) cancelled |= pair;
        for (unsigned i = 0; i < cands; ++i) {
            const uint32_t key = 1u << candBit[i];
            if (key & cancelled) continue;
            if (best < 0 || rows_[candRow[i]].prio < rows_[best].prio) { best = candRow[i]; bestKey = key; }
        }
        if (cands > 1) {
            simultaneousDropped += cands - (best >= 0 ? 1u : 0u);
            claimed_ |= candKeys & ~bestKey & Physical;      // the others never arrive at all
        }
        if (best >= 0) deliverPress_(bestKey, false);
    }

    void form_(int row) {
        pendKey_ = 0; lateKey_ = 0;
        chordRow_ = row; chordAt_ = now_; chordDone_ = false;
        claimed_ |= rows_[row].keys;
        if (rows_[row].kind == Chord) { emit_(row, rows_[row].keys, SrcPhysical); chordDone_ = true; }
    }

    // ---- time ----
    void timers_(uint32_t live) {
        if (tapKey_ && (int32_t)(now_ - tapAt_) >= 0) flushTap_();
        if (pendKey_ && now_ - pendAt_ >= ChordWindow) {    // the window ran out: act alone
            const uint32_t k = pendKey_;
            flushPend_();
            lateKey_ = k;
        }
        if (chordRow_ >= 0 && !chordDone_) {
            const Row &r = rows_[chordRow_];
            if (r.kind == ChordHold && now_ - chordAt_ >= r.frames) { emit_(chordRow_, r.keys, SrcPhysical); chordDone_ = true; }
        }
        if (holdKey_ && !holdDone_) {
            const int h = find_(Hold, holdKey_, 0, SrcPhysical);
            if (h >= 0 && now_ - holdAt_ >= rows_[h].frames) { emit_(h, holdKey_, SrcPhysical); holdDone_ = true; }
        }
        if (repKey_ && repRow_ >= 0 && !modKey_ && (live & repKey_) && (int32_t)(now_ - repAt_) >= 0) {
            // A held key's repeats never pile up behind a busy main loop (the
            // D-pad queue's rule, navInput.h:5-6): while an intent of this row
            // is still unread, the repeat is dropped and counted.
            if (queuedRow_(repRow_)) ++coalesced;
            else emit_(repRow_, repKey_, SrcPhysical);
            repAt_ = now_ + (rows_[repRow_].rate ? rows_[repRow_].rate : 1u);
        }
    }

    // ---- a hook's own keys (L8) ----
    void remote_(uint32_t remote, uint32_t phys) {
        remote &= RemoteKeys;
        if (!remote) return;
        if (phys || busy()) { refusedRemote += popcount(remote); return; }
        int best = -1; uint32_t bestKey = 0;
        for (uint32_t k = remote; k; k &= k - 1) {
            const uint32_t key = lowestBit(k);
            const int row = pressRow_(key, SrcRemote);
            if (row < 0) { ++refusedRemote; continue; }
            if (best < 0 || rows_[row].prio < rows_[best].prio) {
                if (best >= 0) ++refusedRemote;
                best = row; bestKey = key;
            } else ++refusedRemote;
        }
        emit_(best, bestKey, SrcRemote);    // a hook's press never repeats
    }
};

// ---- The collision check ------------------------------------------------------------
// Everything that can be decided from the table alone, before a key is pressed.
enum Rule : uint8_t {
    RuleNone = 0,
    RuleAmbiguous,        // two rows answer the same trigger in the same context
    RulePressOnModifier,  // a Press/Repeat/Hold row on a key that is a live modifier (L3)
    RuleConsequential,    // a consequential row that is not a hold with a ring (L5)
    RuleDestructive,      // a destructive row outside a shown prompt (L5)
    RuleGameOwnership,    // a row of ours inside a game (L9)
    RulePowerHold,        // POWER hold used by a row (L9)
    RuleRemote,           // a hook may press something it must not (L8)
    RuleLatency,          // a hot key costs latency in a hot context (L2)
    RuleModifierChain,    // two modifiers live together, or a combo on a modifier (L3)
    RuleChordSubset,      // a set inside a bigger set fires on the way to it (L4)
    RuleMalformed,        // a row that cannot mean anything
    RuleTooManyLive,      // more than MaxLive rows live in one context
    RuleCount
};
inline const char *ruleName(unsigned r) {
    static const char *const names[RuleCount] = {"none", "ambiguous", "press-on-modifier",
        "consequential-without-hold", "destructive-outside-prompt", "game-ownership",
        "power-hold", "remote", "latency", "modifier-chain", "chord-subset", "malformed",
        "too-many-live"};
    return r < RuleCount ? names[r] : "?";
}

struct Issue { uint8_t rule; uint8_t ctx; uint16_t a, b; uint32_t cond; };

// The keys that must never wait in the contexts people live in (L2): A, B, X,
// Y, START and the D-pad. L and R may wait ChordWindow only while the hold is
// live (FHookHold). SELECT is a modifier by design and acts on release.
constexpr uint32_t HotKeys = KA | KB | KX | KY | KStart | Dpad;
constexpr uint32_t HotContexts = ctxBit(CtxBrowse) | ctxBit(CtxRecent) | ctxBit(CtxCarry) |
    ctxBit(CtxDetails) | ctxBit(CtxHome);

class Lint {
public:
    static constexpr unsigned MaxIssues = 512;
    Issue issues[MaxIssues];
    unsigned count = 0;

    unsigned run(const Row *rows, unsigned n) {
        count = 0;
        for (unsigned i = 0; i < n; ++i) perRow_(rows, i);
        uint16_t idx[256];
        for (unsigned c = 0; c < CtxCount; ++c) {
            unsigned m = 0;
            uint32_t used = 0;
            for (unsigned i = 0; i < n && m < 256; ++i)
                if ((rows[i].contexts >> c) & 1u) { idx[m++] = (uint16_t)i; used |= rows[i].needs | rows[i].unless; }
            // Every combination of the conditions this context's rows mention.
            uint32_t sub = 0;
            do {
                perContext_(rows, idx, m, c, sub);
                sub = (sub - used) & used;
            } while (sub);
        }
        return count;
    }

private:
    void add_(uint8_t rule, unsigned ctx, unsigned a, unsigned b, uint32_t cond) {
        for (unsigned i = 0; i < count; ++i)
            if (issues[i].rule == rule && issues[i].ctx == ctx && issues[i].a == a && issues[i].b == b) return;
        if (count < MaxIssues) issues[count++] = {rule, (uint8_t)ctx, (uint16_t)a, (uint16_t)b, cond};
    }

    void perRow_(const Row *rows, unsigned i) {
        const Row &r = rows[i];
        const bool one = r.kind == Press || r.kind == Repeat || r.kind == Tap || r.kind == Hold || r.kind == Combo;
        const bool set = r.kind == Chord || r.kind == ChordHold || r.kind == AllHeld;
        if (!r.contexts || !r.keys || r.kind >= KindCount ||
            (r.kind != Event && r.kind != External && (r.keys & Events)) ||
            (r.kind == Event && (r.keys & ~Events)) ||
            (r.kind == External && (r.keys & Events) && !(r.flags & Console)) ||
            (one && popcount(r.keys) != 1) || (set && popcount(r.keys) < 2) ||
            (r.kind == Combo && (!r.mod || (r.mod & r.keys))) ||
            (r.kind == Repeat && (!r.frames || !r.rate)) ||
            ((r.flags & Legacy) && !(r.kind == Press || r.kind == Repeat)) ||
            ((r.flags & ToNav) && r.kind != Press) ||
            ((r.kind == Hold || r.kind == ChordHold) && !r.frames))
            add_(RuleMalformed, 0, i, i, 0);
        if (r.keys & EPowerHold) add_(RulePowerHold, 0, i, i, 0);
        if ((r.sources & SrcRemote) &&
            !((r.kind == Press || r.kind == Repeat) && r.weight == Normal && !(r.keys & ~RemoteKeys)))
            add_(RuleRemote, 0, i, i, 0);
        if (r.weight == Consequential && r.kind != External &&
            !((r.kind == ChordHold || r.kind == Hold) && r.frames >= Arbiter::ConsequentialHold))
            add_(RuleConsequential, 0, i, i, 0);
        if (r.weight == Destructive &&
            !(r.contexts == ctxBit(CtxPrompt) && (r.needs & FPromptShown) && r.kind == Press))
            add_(RuleDestructive, 0, i, i, 0);
        if (r.contexts & ctxBit(CtxGame)) {
            const bool powerTap = r.kind == Event && r.keys == EPowerTap && !r.mod;
            const bool named = r.kind == External && (r.flags & (Exception | Console));
            if (!powerTap && !named) add_(RuleGameOwnership, CtxGame, i, i, 0);
        }
    }

    static int triggerClass_(uint8_t k) {
        switch (k) {
            case Press: case Repeat: case Hold: return 1;    // one key's own action
            case Chord: case ChordHold: return 2;
            default: return 10 + k;
        }
    }
    static bool sameTrigger_(const Row &a, const Row &b) {
        if (a.kind == External || b.kind == External) return false;
        if (triggerClass_(a.kind) != triggerClass_(b.kind)) return false;
        if (a.kind == Event) return (a.keys & b.keys) && a.mod == b.mod;
        return a.keys == b.keys && a.mod == b.mod && (a.sources & b.sources);
    }
    static bool isSet_(const Row &r) {
        return r.kind == Chord || r.kind == ChordHold || r.kind == AllHeld ||
               (r.kind == External && popcount(r.keys & Physical) > 1);
    }

    void perContext_(const Row *rows, const uint16_t *idx, unsigned m, unsigned c, uint32_t cond) {
        unsigned liveCount = 0;
        uint32_t mods = 0;
        for (unsigned t = 0; t < m; ++t) {
            const Row &r = rows[idx[t]];
            if (!condLive(r, cond) || r.kind == External) continue;
            ++liveCount;
            if (r.kind == Tap) mods |= r.keys;
            if (r.kind == Combo) mods |= r.mod;
            if (r.kind == Event) mods |= r.mod & Physical;
        }
        if (liveCount > Arbiter::MaxLive) add_(RuleTooManyLive, c, 0, 0, cond);
        if (popcount(mods) > 1) add_(RuleModifierChain, c, 0, 0, cond);
        const bool hot = (HotContexts >> c) & 1u;
        for (unsigned s = 0; s < m; ++s) {
            const unsigned i = idx[s];
            const Row &a = rows[i];
            if (!condLive(a, cond)) continue;
            if (a.kind != External) {
                // L3: a key that is a modifier here cannot also act on its press.
                if ((a.kind == Press || a.kind == Repeat || a.kind == Hold) && (a.keys & mods) && (a.sources & SrcPhysical))
                    add_(RulePressOnModifier, c, i, i, cond);
                if (a.kind == Combo && (a.keys & mods)) add_(RuleModifierChain, c, i, i, cond);
                // L2: what this row makes a key wait for, against the hot keys.
                if (hot) {
                    uint32_t costly = 0;
                    if (a.kind == Chord || a.kind == ChordHold) costly = a.keys;
                    if (a.kind == Hold || a.kind == Tap) costly = a.keys;
                    if (a.kind == Combo || a.kind == Event) costly = a.mod & Physical;
                    uint32_t forbidden = HotKeys;
                    if (!(cond & FHookHold) || !(a.kind == Chord || a.kind == ChordHold)) forbidden |= KL | KR;
                    if (costly & forbidden) add_(RuleLatency, c, i, i, cond);
                }
            }
            for (unsigned t = s + 1; t < m; ++t) {
                const unsigned j = idx[t];
                const Row &b = rows[j];
                if (!condLive(b, cond)) continue;
                if (sameTrigger_(a, b)) add_(RuleAmbiguous, c, i, j, cond);
                // L4: a set inside a bigger set. Ours must wait for a hold (a
                // plain Chord would fire on the way to the bigger one); two
                // External sets inside each other are reported so the table
                // has to name them.
                if (isSet_(a) && isSet_(b) && a.keys != b.keys) {
                    const bool aInB = (a.keys & b.keys) == a.keys, bInA = (a.keys & b.keys) == b.keys;
                    if (aInB || bInA) {
                        const Row &small = aInB ? a : b;
                        const bool bothExternal = a.kind == External && b.kind == External;
                        if (small.kind == Chord || small.kind == AllHeld || bothExternal)
                            add_(RuleChordSubset, c, aInB ? i : j, aInB ? j : i, cond);
                    }
                }
            }
        }
    }
};

// A user-chosen game hotkey (the Settings app's "hold keys to set hotkey"):
// accepted only if it is at least two buttons and neither contains nor sits
// inside any other game hotkey that is live under `cond`. `self` is the row
// being replaced, or -1.
inline bool gameHotkeyAcceptable(const Row *rows, unsigned n, uint32_t keys, int self, uint32_t cond) {
    keys &= Physical;
    if (popcount(keys & Buttons) < 2) return false;
    for (unsigned i = 0; i < n; ++i) {
        if ((int)i == self) continue;
        const Row &r = rows[i];
        if (!rowLive(r, CtxGame, cond) || r.kind != External) continue;
        const uint32_t k = r.keys & Physical;
        if (popcount(k) < 2) continue;
        if ((k & keys) == k || (k & keys) == keys) return false;
    }
    return true;
}

} // namespace NavArb

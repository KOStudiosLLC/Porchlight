// settings_input_test.cpp - the Settings app's two input rules (C21, C8),
// proved frame by frame against the same arbiter, the same table and the same
// header (universal/include/common/settingsInput.h) the ARM9 build compiles.
//
//   [C21] SELECT's macro-mode screen swap is a tap: on release, clean (a
//         volume or brightness event while held uses it up, with the 2-frame
//         grace for a late report), within the 30-frame limit. Today's code
//         acts on SELECT's press (settingsgui.cpp:29) - the negative control
//         NC-C21-acts-on-press reproduces that and must FAIL this family.
//   [C8]  the in-game hotkey setter refuses a chord that contains or sits
//         inside another live game shortcut, names it, and keeps the old
//         hotkey. Today's code stores any 2+ keys held 1 s
//         (settings/arm9/source/main.cpp) - NC-C8-accepts-anything
//         reproduces that and must FAIL this family.
//
// The driver settings_input_test.py breaks one rule in a scratch copy and
// requires the named family to fail; the same driver runs this test clean.
#include "settingsInput.h"

#include <cstdio>
#include <cstdarg>
#include <string>
#include <vector>

using namespace NavArb;

// ---------------------------------------------------------------- reporting --
static unsigned checks = 0, failures = 0;
static unsigned familyFails[4];
static const char *familyTag = "";
static unsigned familyIndex = 0;
static void beginFamily(unsigned idx, const char *tag) { familyIndex = idx; familyTag = tag; familyFails[idx] = 0; }
static void fail(const char *fmt, ...) {
    ++failures; ++familyFails[familyIndex];
    if (familyFails[familyIndex] > 12) return;   // enough to read; the count is below
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    std::printf("FAIL: [%s] %s\n", familyTag, buf);
}
static void expect(bool ok, const char *what) {
    ++checks;
    if (!ok) fail("%s", what);
}
static void endFamily(const char *what, unsigned scripts) {
    if (familyFails[familyIndex]) std::printf("FAIL: [%s] %s: %u of %u scripts failed\n", familyTag, what, familyFails[familyIndex], scripts);
    else std::printf("PASS: [%s] %s (%u scripts)\n", familyTag, what, scripts);
}

// --------------------------------------------------------------------- C21 --
// One frame of a script: what the pad holds, what the console posted.
struct Frame { uint32_t held; uint32_t events; };
static constexpr uint32_t kBeginFrame = 100;   // any fixed start; only gaps matter

// Run a script through the real seam. out[i] is what step() returned on the
// i-th frame (frame number kBeginFrame+1+i).
static std::vector<bool> runTap(const std::vector<Frame> &script,
                                std::vector<bool> *wantsOut = nullptr) {
    SettingsInput::SelectTap tap;
    std::vector<bool> out;
    tap.begin(0, kBeginFrame);
    for (unsigned i = 0; i < script.size(); ++i) {
        const bool swap = tap.step(script[i].held, script[i].events, kBeginFrame + 1 + i);
        out.push_back(swap);
        if (wantsOut) wantsOut->push_back(tap.wantsBrightness());
    }
    return out;
}

static bool onlyAt(const std::vector<bool> &v, int at) {
    for (unsigned i = 0; i < v.size(); ++i)
        if (v[i] != (at >= 0 && (unsigned)at == i)) return false;
    return true;
}

static void testSelectTap() {
    beginFamily(0, "C21");

    // A clean tap: pressed at frame 101, released at 106, acts at 106+2.
    std::vector<Frame> clean = {{KSelect, 0}, {KSelect, 0}, {KSelect, 0}, {KSelect, 0}, {KSelect, 0},
                                {0, 0}, {0, 0}, {0, 0}, {0, 0}};
    expect(onlyAt(runTap(clean), 7), "clean tap: swaps on the release frame + the 2-frame grace, once");

    // The collision itself (C21): SELECT held while the console's SELECT+volume
    // moves the backlight - the report must use the tap up, not swap screens.
    std::vector<Frame> bright = clean; bright[2].events = EBrightness;
    expect(onlyAt(runTap(bright), -1), "brightness while SELECT is held: no swap at all");
    std::vector<Frame> vol = clean; vol[2].events = EVolUp;
    expect(onlyAt(runTap(vol), -1), "a volume event while SELECT is held: no swap at all");
    std::vector<Frame> volDown = clean; volDown[3].events = EVolDown;
    expect(onlyAt(runTap(volDown), -1), "volume down while held: no swap either");

    // The grace exists for the report that lags the release (C5(b)): one or two
    // frames late still takes the tap back; three frames late is another event.
    std::vector<Frame> late1 = clean; late1[5].events = EBrightness;   // the release frame itself
    expect(onlyAt(runTap(late1), -1), "a brightness report on the release frame: no swap");
    std::vector<Frame> late2 = clean; late2[6].events = EBrightness;   // grace frame 1
    expect(onlyAt(runTap(late2), -1), "a report on grace frame 1: no swap");
    std::vector<Frame> late3 = clean; late3[7].events = EBrightness;   // grace frame 2, before the timer
    expect(onlyAt(runTap(late3), -1), "a report on grace frame 2 (same frame, before the timer): no swap");
    std::vector<Frame> after = clean; after[8].events = EBrightness;   // after the tap acted
    expect(onlyAt(runTap(after), 7), "a report after the grace: the tap already acted, at its frame");

    // The 30-frame limit: held to exactly TapMax still taps; one frame over is
    // a hold, not a tap (the menu's C-select-long, same rule).
    std::vector<Frame> edge;   // pressed f101, released f131 (held 30 frames), acts f133
    for (int i = 0; i < 30; ++i) edge.push_back({KSelect, 0});
    for (int i = 0; i < 5; ++i) edge.push_back({0, 0});
    expect(onlyAt(runTap(edge), 32), "held exactly TapMax frames: still a tap");
    std::vector<Frame> longHold = edge; longHold.insert(longHold.begin() + 30, {KSelect, 0});  // +1 frame held
    expect(onlyAt(runTap(longHold), -1), "one frame over the limit: not a tap, no swap");

    // A quick tap and a same-frame press during the grace: the waiting tap
    // acts first, in order (the menu's flushTap_ rule), then the new press is
    // a new modifier: press 101, release 106, press again 107 (grace frame 1:
    // the waiting tap acts at once), release 109, tap again 111.
    std::vector<Frame> again = clean;
    again[6] = {KSelect, 0};   // frame 107: pressed again inside the grace
    again[7] = {KSelect, 0};   // frame 108: still held
    again[8] = {0, 0};         // frame 109: released -> new tap at 111
    again.push_back({0, 0});   // frame 110
    again.push_back({0, 0});   // frame 111: the second tap acts
    again.push_back({0, 0});   // frame 112
    {
        const std::vector<bool> out = runTap(again);
        expect(out[6] && out[10], "a press during the grace: the waiting tap acts at once, the new release taps later");
        expect(!out[7] && !out[8] && !out[9] && !out[11], "and nothing extra in between");
    }

    // The backlight watch: asked only while a tap is possible (held, or the
    // grace waiting) - the ARM7 must not poll 0x41 any other time.
    {
        std::vector<bool> wants;
        runTap(clean, &wants);
        bool ok = true;
        for (unsigned i = 0; i < wants.size(); ++i) {
            const bool want = i >= 0 && i <= 6;   // press 101 .. grace ends 107
            if (wants[i] != want) ok = false;
        }
        expect(ok, "the ARM7 backlight watch runs from the press to the end of the grace, no more");
    }

    // A SELECT held into the screen is stale (L6, same as the menu's resync):
    // its release does nothing.
    {
        SettingsInput::SelectTap tap;
        tap.begin(KSelect, kBeginFrame);
        bool swap = tap.step(KSelect, 0, kBeginFrame + 1);
        swap = tap.step(0, 0, kBeginFrame + 2) || swap;
        swap = tap.step(0, 0, kBeginFrame + 3) || swap;
        swap = tap.step(0, 0, kBeginFrame + 4) || swap;
        expect(!swap, "a SELECT held when the loop takes the pad is stale: its release never swaps");
    }

    // Two clean taps in a row both act (no latch left behind).
    {
        std::vector<Frame> two = clean;
        for (int i = 0; i < 4; ++i) two.push_back({KSelect, 0});   // frames 110..113: pressed again
        for (int i = 0; i < 4; ++i) two.push_back({0, 0});         // released 114, tap at 116, idle on
        const std::vector<bool> out = runTap(two);
        expect(out[7] && out[15] && !out[8] && !out[12] && !out[13] && !out[14] && !out[16],
               "two taps in a row: each acts once, 2 frames after its release");
    }

    // A key pressed while SELECT is held uses its tap up (the arbiter's L3:
    // "with a modifier held, the other new keys are its combos or nothing" -
    // C18/D-IA2). The Settings GUI still reads the D-pad itself, but SELECT
    // was not a clean tap, so the screens do not swap.
    {
        std::vector<Frame> under = clean; under[2].held = KSelect | KDown; under[3].held = KSelect;
        expect(onlyAt(runTap(under), -1), "a key pressed under SELECT uses the tap up: no swap");
    }

    endFamily("SELECT's screen swap is a tap (C21)", 15);
}

// ---------------------------------------------------------------------- C8 --
static const char *clashName(const NavArb::Row *rows, int clash) {
    return clash >= 0 ? SettingsInput::gameHotkeyName(rows[clash].action)
                      : (clash == -2 ? "two-buttons" : "accepted");
}

static void testHotkeyGate() {
    beginFamily(1, "C8");
    NavArb::Row rows[SettingsInput::MaxGameRows];
    int home = -1, swap = -1;
    const unsigned n = SettingsInput::gameHotkeyRows(rows, SettingsInput::MaxGameRows,
                                                     0x284 /*L+DOWN+SELECT*/, 0x740 /*L+R+UP+X*/,
                                                     &home, &swap);
    expect(home >= 0 && swap >= 0 && rows[home].action == ActGameHome && rows[swap].action == ActGameScreenSwap,
           "the setter's row set holds the two user rows, patched with the stored values");

    struct Case { uint32_t keys; int self; uint32_t cond; const char *want; const char *what; };
    const Case cases[] = {
        // The two from the brief, today accepted by the setter:
        {KL | KR, home, 0, "screen swap", "L+R (a hook's hold in the menu) as the Home hotkey"},
        {KStart | KSelect, home, 0, "reset", "START+SELECT (needs 2 s in games) as the Home hotkey"},
        // The same candidate against the other setter: the screen-swap row is
        // the one being replaced, so the next containing row names itself.
        {KL | KR, swap, 0, "return to menu", "L+R as the screen-swap hotkey names return to menu"},
        // Accepted ones:
        {KX | KY, home, 0, "accepted", "X+Y is nothing's chord"},
        {KL | KDown | KSelect, home, 0, "accepted", "the Home hotkey replacing itself"},
        {KL | KR | KUp | KX, swap, 0, "accepted", "the screen-swap hotkey replacing itself"},
        {KSelect | KDown, home, 0, "accepted", "SELECT+DOWN with precise volume off"},
        // Refused by containment in a user row or a live external one:
        {KL | KR | KUp | KX, home, 0, "screen swap", "the Home hotkey set to screen swap's keys"},
        {KSelect | KDown, home, FPreciseVolume, "precise volume", "SELECT+DOWN with precise volume on sits inside it"},
        {KA | KTouch, home, 0, "two-buttons", "A+stylus is not two buttons"},
        {KL | KR | KStart | KSelect, home, 0, "reset", "the reset chord itself as the Home hotkey"},
    };
    unsigned ns = 0;
    for (const Case &c : cases) {
        ++ns; ++checks;
        std::string msg = "";
        const int clash = SettingsInput::gameHotkeyClash(rows, n, c.keys, c.self, c.cond);
        const char *got = clashName(rows, clash);
        if (std::string(got) != c.want)
            fail("%s: want \"%s\", got \"%s\"", c.what, c.want, got);
        // The same predicate the menu's host test (HK) proves: accepted iff no
        // clash AND at least two buttons.
        const bool acceptable = gameHotkeyAcceptable(rows, n, c.keys, c.self, c.cond);
        if (acceptable != (clash == -1))
            fail("%s: gameHotkeyAcceptable says %s, the clash helper says %s",
                 c.what, acceptable ? "accept" : "refuse", clash == -1 ? "accept" : "refuse");
    }

    // The rows carry the USER's values, not the defaults: a custom hotkey in
    // one setter is refused by the other, and a changed row stops clashing.
    {
        NavArb::Row custom[SettingsInput::MaxGameRows];
        int h2 = -1, s2 = -1;
        const unsigned cn = SettingsInput::gameHotkeyRows(custom, SettingsInput::MaxGameRows,
                                                          KX | KY /*user's Home hotkey*/,
                                                          KA | KB /*user's screen-swap hotkey*/,
                                                          &h2, &s2);
        std::string msg;
        expect(std::string(clashName(custom, SettingsInput::gameHotkeyClash(custom, cn, KA | KB, h2, 0))) == "screen swap",
               "the screen-swap hotkey the user stored is what the Home setter checks against");
        expect(SettingsInput::gameHotkeyClash(custom, cn, KL | KR | KUp | KX, h2, 0) == -1,
               "the factory screen-swap chord is free once the user changed that hotkey");
        expect(std::string(clashName(custom, SettingsInput::gameHotkeyClash(custom, cn, KX | KY, s2, 0))) == "in-game Home",
               "and the stored Home hotkey is what the screen-swap setter checks against");
    }

    endFamily("the hotkey setter refuses clashing chords (C8)", ns);
}

int main() {
    std::printf("settings input: %u rows, tap max %u, tap grace %u\n",
                NavArb::kShortcutCount, (unsigned)Arbiter::TapMax, (unsigned)Arbiter::TapGrace);
    testSelectTap();
    testHotkeyGate();
    std::printf("SUMMARY: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}

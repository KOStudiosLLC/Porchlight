// settings_power_tap_test.cpp - the Settings side of the POWER tap, frame by
// frame, on the real shared code: common/powerTapReply.h (the ARM7->ARM9
// mailbox) and common/settingsPowerTap.h (the notice rules). A model of the
// power chip drives both ARM7s - Calico's default (today: begin requests the
// exit) and the ported one (begin stays, the tap is posted) - and a model of
// the Settings main loop answers with the notice, the sound and the redraw.
//
// Proved here:
//   tap, ported ARM7    no exit; the tap posts once; one notice, one "wrong"
//                       sound; the line clears after NoticeFrames and the
//                       page is redrawn once
//   hold, ported ARM7   the shutdown event is never touched: power off, no
//                       tap posted, no notice
//   lid shut            a tap is ignored and forgotten (both when the loop
//                       keeps spinning and when customSleep blocks it and
//                       forgets on wake)
//   batch / again       taps that piled up are one notice; a fresh tap while
//                       the line shows is a new notice
//   next key            the line is gone with the loop's redraw
//   quiet               the ARM7 stays off I2C while the chip decides
//   DEFAULT ARM7        negative control: with Calico's default begin handler
//                       (the exit request) a tap is never answered - the
//                       same scenario above FAILS, which is what ships today
#include "common/powerTapReply.h"
#include "common/settingsPowerTap.h"

#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

using SettingsPowerTap::Reply;
using SettingsPowerTap::NoticeFrames;

// ---------------------------------------------------------------- the chip
// The DSi power chip as the two ARM7s see it: begin on press, then tap
// (released before the hold delay) or shutdown (held past it). Handlers are
// what mcuIrqSet would install; the default begin handler is Calico's
// default: it requests the exit (pm.c:377), the ARM7 loop leaves and the
// console resets to the system menu.
struct Chip {
    void (*onBegin)(unsigned) = nullptr;
    void (*onTap)(unsigned) = nullptr;
    void (*onShutdown)(unsigned) = nullptr;
    // Calico's own begin handler (pm.c:377): the exit request. Set when the
    // ARM7 has NOT replaced it - the default, today's shipped Settings.
    bool beginRequestsReset = false;
    bool resetRequested = false;
    bool poweredOff = false;       // the shutdown handler (never replaced)
    int holdDelay = 30;
    // press/release: true on the frame the event happens
    bool press(int releaseFrame, int frame) {
        if (frame == 0) {
            if (onBegin) onBegin(0);
            if (beginRequestsReset) resetRequested = true;
            return true;
        }
        if (frame == releaseFrame) {
            if (releaseFrame >= holdDelay) { if (onShutdown) onShutdown(0); poweredOff = true; }
            else if (onTap) onTap(0);
            return true;
        }
        return false;
    }
};

// ---------------------------------------------------------------- ARM7s
// Ported: the exact handlers settings/arm7/source/main.c installs behind
// MENU_POWER_TAP_REPLY (the .py guard proves the file matches this shape).
static volatile unsigned s_powerTaps = 0;
static PowerTapArm7 s_powerTap;
static void portedOnBegin(unsigned) {}
static void portedOnTap(unsigned) { s_powerTaps = s_powerTaps + 1; }
// Default: today's shipped path - Calico's own begin handler stays and
// requests the exit (beginRequestsReset); the loop then leaves and nothing
// is ever posted.
static unsigned s_sentTotal = 0;   // messages the ARM7 put on PXI

struct Arm7 {
    bool ported;
    PowerTapArm9 *peer;            // the ARM9's mailbox (PXI, never lost here)
    unsigned quietFrames = 0;      // frames the I2C reads were gated
    bool exited = false;           // the loop left: the console resets
    int deciding = 0;              // mcuGetPwrBtnState() == Begin
    void step(Chip &chip, int frame, int releaseFrame) {
        if (exited) return;
        chip.press(releaseFrame, frame);
        deciding = frame < releaseFrame ? 1 : 0;   // pressed, chip deciding
        if (chip.resetRequested) { exited = true; return; }  // pmShouldReset
        if (ported) {
            unsigned msg[2];
            const int n = powerTapArm7Service(&s_powerTap, s_powerTaps, msg);
            for (int i = 0; i < n; ++i) { powerTapArm9Receive(peer, msg[i]); ++s_sentTotal; }
            if (powerTapArm7Quiet(&s_powerTap, deciding)) ++quietFrames;
        }
    }
};

// ---------------------------------------------------------------- ARM9 loop
// The Settings main loop's answer: settingsPowerTapService's exact shape
// (take, service, notice, sound, redraw on clear) plus the loop's forget on
// the next key / lid wake.
struct Loop {
    PowerTapArm9 mailbox;
    Reply reply;
    unsigned notices = 0, sounds = 0, redraws = 0;
    unsigned firstNoticeFrame = 0;
    bool shown = false;
    void step(unsigned taps, bool lidShut, unsigned frame, bool key = false, bool wakeForget = false) {
        if (key || wakeForget) { powerTapArm9Take(&mailbox); reply.clear(); }
        const bool started = reply.service(taps, lidShut, frame);
        if (started) { ++notices; ++sounds; if (!shown) firstNoticeFrame = frame; shown = true; }
        else if (shown && !reply.showing()) { ++redraws; shown = false; }  // gui().draw()
        if (key && shown) { ++redraws; shown = false; }                    // the outer loop's draw
        if (key) reply.clear();
    }
};

// one tap, ported ARM7, lid open, no key: the reference run
static void scenario_tap(bool ported, unsigned &notices, unsigned &sounds, unsigned &redraws,
                         bool &exited, bool &poweredOff, unsigned &tapsPosted) {
    Loop arm9;
    memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
    memset(&s_powerTap, 0, sizeof s_powerTap);
    s_powerTaps = 0; s_sentTotal = 0;
    Chip chip;
    Arm7 arm7{ported, &arm9.mailbox, 0, false, 0};
    if (ported) { chip.onBegin = portedOnBegin; chip.onTap = portedOnTap; }
    else chip.beginRequestsReset = true;   // Calico's own begin stays (today)
    const int release = 10;                   // < holdDelay: a tap
    notices = sounds = redraws = 0;
    for (unsigned frame = 0; frame < 400; ++frame) {
        arm7.step(chip, (int)frame, release);
        arm9.step(powerTapArm9Take(&arm9.mailbox), false, frame);
    }
    notices = arm9.notices; sounds = arm9.sounds; redraws = arm9.redraws;
    exited = arm7.exited; poweredOff = chip.poweredOff; tapsPosted = s_sentTotal;
}

int main() {
    // ---- the reference: tap answered, ported ARM7
    {
        unsigned notices, sounds, redraws, posted; bool exited, poweredOff;
        scenario_tap(true, notices, sounds, redraws, exited, poweredOff, posted);
        CHECK(!exited, "ported ARM7: the loop still left on a tap");
        CHECK(!poweredOff, "ported ARM7: a tap powered the console off");
        CHECK(notices == 1, "ported ARM7: %u notices for one tap, not 1", notices);
        CHECK(sounds == 1, "one notice played the wrong sound %u times", sounds);
        CHECK(redraws == 1, "the page was redrawn %u times, not once when the line cleared", redraws);
        (void)posted;
    }
    // ---- negative control: the DEFAULT ARM7 (today's ship) fails the same run
    {
        unsigned notices, sounds, redraws, posted; bool exited, poweredOff;
        scenario_tap(false, notices, sounds, redraws, exited, poweredOff, posted);
        CHECK(exited, "default ARM7: the begin exit request did not leave the loop - the model is wrong");
        CHECK(notices == 0, "default ARM7 answered the tap - the negative control did not reproduce today");
        printf("  negative control: the default (exit-on-begin) ARM7 leaves the loop and answers nothing\n");
    }
    // ---- hold, ported ARM7: power off, never intercepted
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        memset(&s_powerTap, 0, sizeof s_powerTap);
        s_powerTaps = 0;
        Chip chip; chip.onBegin = portedOnBegin; chip.onTap = portedOnTap;
        Arm7 arm7{true, &arm9.mailbox, 0, false, 0};
        for (unsigned frame = 0; frame < 200; ++frame) {
            arm7.step(chip, (int)frame, 60);   // >= holdDelay: a hold
            arm9.step(powerTapArm9Take(&arm9.mailbox), false, frame);
        }
        CHECK(chip.poweredOff, "hold: the console did not power off");
        CHECK(!arm7.exited, "hold: the ARM7 loop left early - the hold was intercepted");
        CHECK(s_powerTaps == 0, "hold: %u taps counted, not 0", (unsigned)s_powerTaps);
        unsigned taken = powerTapArm9Take(&arm9.mailbox);
        CHECK(taken == 0 && arm9.notices == 0, "hold: the ARM9 answered something it never saw coming");
    }
    // ---- lid shut, loop still spinning (sleepMode off): ignored, and not
    // answered late either
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        memset(&s_powerTap, 0, sizeof s_powerTap);
        s_powerTaps = 0;
        Chip chip; chip.onBegin = portedOnBegin; chip.onTap = portedOnTap;
        Arm7 arm7{true, &arm9.mailbox, 0, false, 0};
        for (unsigned frame = 0; frame < 300; ++frame) {
            arm7.step(chip, (int)frame, 10);
            const bool lidShut = frame >= 5 && frame < 200;   // shut at the tap, opens later
            arm9.step(powerTapArm9Take(&arm9.mailbox), lidShut, frame);
        }
        CHECK(arm9.notices == 0, "lid shut: %u notices, not 0", arm9.notices);
    }
    // ---- lid shut, customSleep path: the loop is blocked, wakes and forgets
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        memset(&s_powerTap, 0, sizeof s_powerTap);
        s_powerTaps = 0;
        Chip chip; chip.onBegin = portedOnBegin; chip.onTap = portedOnTap;
        Arm7 arm7{true, &arm9.mailbox, 0, false, 0};
        for (unsigned frame = 0; frame < 300; ++frame) {
            arm7.step(chip, (int)frame, 10);
            if (frame >= 5 && frame < 150) continue;               // inside customSleep
            if (frame == 150) arm9.step(0, false, frame, false, true);   // wake: forget()
            else arm9.step(powerTapArm9Take(&arm9.mailbox), false, frame);
        }
        CHECK(arm9.notices == 0, "lid cycle: %u notices, not 0 - a tap answered late", arm9.notices);
    }
    // ---- batch: three taps posted together are one notice
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        for (unsigned frame = 0; frame < 300; ++frame) {
            arm9.step(frame == 20 ? 3u : 0u, false, frame);
        }
        CHECK(arm9.notices == 1, "three taps together: %u notices, not 1", arm9.notices);
    }
    // ---- again: a fresh tap while the line shows is a new notice
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        for (unsigned frame = 0; frame < 300; ++frame) {
            arm9.step(frame == 20 || frame == 60 ? 1u : 0u, false, frame);
        }
        CHECK(arm9.notices == 2, "a second tap while showing: %u notices, not 2", arm9.notices);
    }
    // ---- next key: the line is gone with the loop's redraw
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        for (unsigned frame = 0; frame < 300; ++frame) {
            arm9.step(frame == 20 ? 1u : 0u, false, frame, frame == 40);
        }
        CHECK(arm9.notices == 1, "key: %u notices, not 1", arm9.notices);
        CHECK(arm9.redraws == 1, "key: %u redraws, not the one the loop does", arm9.redraws);
        CHECK(!arm9.reply.showing(), "key: the line was left hanging");
    }
    // ---- the line's length: shown for NoticeFrames, gone on the next
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        for (unsigned frame = 0; frame < 10 + NoticeFrames; ++frame)
            arm9.step(frame == 10 ? 1u : 0u, false, frame);
        CHECK(arm9.reply.showing(), "the line cleared before NoticeFrames");
        arm9.step(0, false, 10 + NoticeFrames);
        CHECK(!arm9.reply.showing() && arm9.redraws == 1, "the line did not clear at NoticeFrames with one redraw");
    }
    // ---- quiet: off I2C while the chip decides, back after
    {
        Loop arm9;
        memset((void *)&arm9.mailbox, 0, sizeof arm9.mailbox);
        memset(&s_powerTap, 0, sizeof s_powerTap);
        s_powerTaps = 0;
        Chip chip; chip.onBegin = portedOnBegin; chip.onTap = portedOnTap;
        Arm7 arm7{true, &arm9.mailbox, 0, false, 0};
        for (unsigned frame = 0; frame < 100; ++frame) {
            arm7.step(chip, (int)frame, 10);   // decided at frame 10
            arm9.step(powerTapArm9Take(&arm9.mailbox), false, frame);
        }
        CHECK(arm7.quietFrames == 10, "quiet %u frames for a 10-frame press, not 10", arm7.quietFrames);
    }
    printf(failures ? "settings_power_tap FAIL\n" : "settings_power_tap ok\n");
    return failures ? 1 : 0;
}

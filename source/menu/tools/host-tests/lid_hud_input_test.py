#!/usr/bin/env python3
"""The lid and what is on top of the page: pills, the status bar, the keys, the clock.

HUD spec 4.6 (hud-system/HUD-SYSTEM-SPEC.md) and the owner's rule "lid
close/open never restarts or flickers a pill":
  - at black every transient goes at once and forgets itself. Before, a pill up when the lid closed
    came back lit with the page, frozen, and only then slid away (its hold had
    run out in the dark) - or, after a short sleep, carried on as if nothing had
    happened;
  - opening, nothing enters because of anything before or during the sleep: a
    volume change made with the lid shut shows no pill; the next press after
    opening shows as any press does;
  - the status bar is current on the first lit frame (the clock of the moment
    the lid closed used to show for a frame).
And the rest of what opening the lid must not do:
  - an L or R pressed with the lid shut (a console in a bag) turns no page: the
    d-pad queue samples the shoulders at VBlank and kept those presses;
  - the case's clock (the Details halo's pulse, the aligning card's bob) does
    not jump by the time the lid was shut (it was the absolute vblankCount).

Built on the lid rig (lid_harness.py): the REAL customSleep(), lidHudBlack(),
lidHudWake(), navInputLidWake(), the REAL HUD layer (navHudLayer.cpp and
navHudTick.itcm.cpp, whose core holds every pill: HUD spec 4.4 and 4.6), the REAL
console events (navInput.cpp) and the REAL
prepareStatusBar()'s lines that tell the core what changed. Negative
controls: each fix taken out of the real source, each caught by its own check.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import sys
sys.dont_write_bytecode = True   # no __pycache__ in the tree
from lid_harness import run_rig

SCENARIOS = r'''
static bool anyTransientLitAfter(long from, long to) {
    for (auto &r : recs) if ((long)r.vb >= from && (long)r.vb <= to && (r.sub == 0 || r.main == 0) && (r.pill || r.statusPiece)) return true;
    return false;
}
int main() {
    // Keys first: on opening the pad goes back to its owner (navInputLidWake),
    // and with it the console's events the pills are made from.
    // L pressed with the lid shut; L held as the lid opens.
    resetAll(); active = true; run(10); lid(400);
    actAt = (long)vblankCount + 150; act = [] { padHeld = KEY_L; actAt = (long)vblankCount + 6; act = [] { padHeld = KEY_R; actAt = (long)vblankCount + 6; act = [] { padHeld = 0; }; }; };
    run(1); run(3);
    CHECK("keys: L and R pressed shut do nothing", dpad.pop(vblankCount) == 0);
    resetAll(); active = true; run(10); lid(300); actAt = (long)vblankCount + 290; act = [] { padHeld = KEY_L; };
    run(1); run(3);
    CHECK("keys: L held as it opens is held, not pressed", dpad.pop(vblankCount) == 0);
    padHeld = 0; run(3); padHeld = KEY_R; run(2);
    CHECK("keys: the next press after opening acts", dpad.pop(vblankCount) != 0);
    // Put aside twice, a new owner named in between (Home: prepared with the pad put aside, put aside again when its page
    // stands): the row that named itself gets the pad, or its bar has no words until the first press.
    resetAll(); navArbiterOwn(NavArb::CtxHome); navInputLidClose(); navArbiterOwn(NavArb::CtxRecent); navInputLidClose();
    CHECK("owner: nobody's while put aside", wiring.arb.context() == NavArb::CtxLidShut);
    navInputLidWake();
    CHECK("owner: the last one named gets the pad back", wiring.arb.context() == NavArb::CtxRecent);
    navInputLidClose(); navInputLidClose(); navInputLidWake();
    CHECK("owner: put aside twice, nobody named, the same owner", wiring.arb.context() == NavArb::CtxRecent);
    // The volume pill, up when the lid closes: holding, sliding in, sliding out
    // (spec 4.4: in over 10 frames, held 90 after the press, out over 8).
    for (int at : {30, 3, 94}) {
        resetAll(); run(20); sysObj.raw = 21; run(at);
        const bool wasUp = volHudOnScreen;
        lid(400); run(1);
        CHECK("pill: was up", wasUp);
        CHECK("pill: gone at black, not back", !anyTransientLitAfter(lidSeenOpenAt, (long)vblankCount + 200) && (run(200), !anyTransientLitAfter(lidSeenOpenAt, (long)vblankCount)));
        sysObj.raw = 22; run(12);
        CHECK("pill: the next press shows", pillVisible);
    }
    // A short sleep inside the pill's hold: it still does not come back.
    resetAll(); run(20); sysObj.raw = 21; run(10); lid(2); run(1); run(120);
    CHECK("pill: short sleep, not back", !anyTransientLitAfter(lidSeenOpenAt, (long)vblankCount));
    // The volume changed with the lid shut.
    resetAll(); run(20); lid(400); actAt = (long)vblankCount + 200; act = [] { sysObj.raw = 5; };
    run(1); run(150);
    CHECK("pill: a change made shut shows nothing", !anyTransientLitAfter(lidSeenOpenAt, (long)vblankCount));
    sysObj.raw = 6; run(12);
    CHECK("pill: the next press after it shows", pillVisible);
    // The status bar on the first lit frame.
    resetAll(); run(30); lid(60 * 90); run(1); run(5);
    { bool ok = true; for (auto &r : recs) if ((long)r.vb >= lidSeenOpenAt && r.sub == 0 && r.topLight && r.bar < ((long)r.vb - 1 + sleptVb) / 60) ok = false;
      CHECK("bar: current when lit", ok); }
    // A button held as the lid opens (a console in a bag) is no press for whoever reads the pad next.
    resetAll(); run(10); lid(300); actAt = (long)vblankCount + 150; act = [] { padHeld = KEY_A; }; run(1); scanKeys();
    CHECK("keys: held as the lid opens, no press", padHeld == KEY_A && !(keysDown() & KEY_A));
    // The case's clock: the Details halo's pulse, the aligning card's bob.
    resetAll(); run(10); { const u32 a0 = caseModel::caseClock; lid(5000); run(1); const u32 a1 = caseModel::caseClock;
      CHECK("clock: the halo's phase does not jump", a1 - a0 <= 4); }
    printf("hud and input: pills gone at black and never back, bar current, shut presses dropped, the case clock kept\n");
    return 0;
}
'''

ok, out = run_rig(SCENARIOS, label='lid-hud')
if not ok:
    sys.exit('FAIL: the lid HUD and input rules\n' + out)
report = out.strip().splitlines()[-1]
for way, name in ((1, 'the console stops'), (2, 'the sleep is refused')):
    ok, out = run_rig(SCENARIOS, label='lid-hud-sleep%d' % way, real_sleep=way)
    if not ok:
        sys.exit('FAIL: the lid HUD and input rules, %s\n%s' % (name, out))
ok, out = run_rig(SCENARIOS, mut={'main.cpp': [('\t\tscanKeys();\n#ifndef HOME_GUEST\n\t\tif (slept.slept) break;', '#ifndef HOME_GUEST\n\t\tif (slept.slept) break;\n#endif\n\t\tscanKeys();\n#ifndef HOME_GUEST')]}, label='lid-hud-scan', real_sleep=1)
if ok or 'FAILED keys: held as the lid opens, no press ' not in out:
    sys.exit('FAIL: the keys left unread after a real sleep were not caught\n' + out[-3000:])

M = 'main.cpp'
controls = [
    # The core's clock runs through the sleep, so after a long one a pill left up
    # has gone by itself: a short sleep is what shows it coming back.
    ('no HUD removal at black', 'pill: short sleep, not back', {M: [('\ttex().lidHudBlack();', '')]}),
    ('the lid never opened for the HUD', 'pill: the next press shows', {M: [('\ttex().lidHudWake();\n', '')]}),
    ('shut presses kept', 'keys: L and R pressed shut do nothing', {M: [('\tnavInputLidWake();\n', '')]}),
    ('the first owner kept', 'owner: the last one named gets the pad back',
     {'navInput.cpp': [('if (!lidShut || owner != NavArb::CtxLidShut) lidOwner', 'if (!lidShut) lidOwner')]}),
    ('the halo drawn from the absolute vblankCount', 'clock: the halo\'s phase does not jump',
     {'gameCase.cpp': [('caseClock += elapsed;', 'caseClock = vblankCount;')]}),
]
for name, check, mut in controls:
    ok, out = run_rig(SCENARIOS, mut=mut, label='lid-hud-nc')
    if ok or ('FAILED ' + check + ' ') not in out:
        sys.exit('FAIL: negative control "%s" was not caught by "%s":\n%s' % (name, check, out[-3000:]))
print('PASS: %s; %d negative controls caught (HUD at black, the lid opening for the HUD, '
      'shut presses, the case clock; the order of the bar is checked by lid_wake_test) (ASan/UBSan)' % (report, len(controls)))

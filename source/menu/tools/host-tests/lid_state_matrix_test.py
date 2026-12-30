#!/usr/bin/env python3
"""The lid in every menu state the host can drive: close, sleep, open - nothing
restarts, nothing flickers, nothing is lost.

Builds the lid rig (lid_harness.py): the REAL customSleep() and everything it
calls that decides what is seen and heard - the mixer's hold, the preview's
freeze, the HUD's lid rules, the fade, the key queue - around a VBlank model and
a browse-loop model, and puts the lid through each state below. Then it runs the
SAME matrix on the menu as integration/v59e31 had it - its customSleep(), its
browse loop reading the lid as a key press, its case drawing the halo from the
absolute vblankCount - and requires that version to fail exactly where the audit
says it did: every row is shown both ways, and the test cannot pass by testing
nothing.

Invariants (each state checks the ones that apply):
  lit      the page is lit on the first vblank after the lid opens, before the
           backlights (a fade in progress instead goes on from its level)
  keep     the preview is not released, its clip not unloaded
  frame    the video resumes on the frame it stopped on (within one)
  sync     picture and clip stay together: the offset between them is what it
           was before the lid, within three quarters of a vblank
  music    every music sample is heard once, in order: none skipped, none twice
  pop      no step in the sound larger than the signal's own plus one ease step
  pill     no transient (the volume pill) on any lit frame after
           opening - none left over, none re-entering
  bar      the status bar's clock is current on every lit frame after opening
  dark     once the page reaches black (darkened, not faded to white: a light
           theme's fade is to white) it stays black until the lid opens, and
           the backlights are never touched (the test DSi, v59e35: clearing the power
           chip's backlight bits left the DSi's panel white and lit)
  photo    no new photo, no stage-backdrop rebuild, no wake re-arm
  keys     an L/R press made while the lid was shut does nothing
  fade     a fade in progress goes on and the loop waiting on it ends
  phase    the case's clock (the Details halo's pulse) did not jump
  bound    the sleep ends even when the sound is never serviced
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import sys
sys.dont_write_bytecode = True   # no __pycache__ in the tree
from lid_harness import run_rig

SCENARIOS = r'''
static double syncOffset() {
    const long c = heardClip(); if (c < 0 || !videoStartVb || vblankCount < videoStartVb) return 1e9;
    return (double)(vblankCount - videoStartVb) - (double)c / PerVb;
}
static int popBound() {
    int slope = 0; for (long i = 1; i < 60000; ++i) slope = std::max(slope, std::abs(clipS(i) - clipS(i - 1)) + std::abs(musicS(i) - musicS(i - 1)));
    return slope + (18000 * (STREAM_LID_GAIN_ONE / (32000 * STREAM_LID_RAMP_MS / 1000)) >> STREAM_LID_GAIN_BITS) + 4;
}
struct Row { const char *name; std::vector<std::pair<std::string, int>> r; };
static std::vector<Row> rows;
static void put(Row &row, const char *inv, bool ok) { row.r.push_back({inv, ok ? 1 : 0}); }
// The vblank a scan first found the lid open (the lid loop polls every vblank).
static long openSeen() { return lidSeenOpenAt; }
static bool litAfterOpen() {
    // The lid loop sees the hinge open, waits out that frame, and the next vblank
    // publishes the page lit - before the backlights are switched on.
    const long seen = openSeen();
    const size_t at = recAt(seen + 2);
    if (at >= recs.size()) return false;
    return recs[at].sub == 0 && (ms().macroMode || recs[at].main == 0);
}
// Black from the moment the fade reaches it until the lid opens; the backlights
// never switched (the menu build leaves them alone: lidBacklights, main.cpp).
static bool darkWhileShut() {
    const long seen = openSeen(); bool black = false;
    for (auto &r : recs) {
        if ((long)r.vb < (long)closedAt) continue;
        if (realSleep != 1 && (!r.topLight || !r.bottomLight)) return false;   // (a stopped console's lights are off)
        if ((long)r.vb > seen + (realSleep != 1)) continue;   // (awake, the loop sees the lid open and waits out that refresh)
        const bool isBlack = r.main > 24 && r.mainMode == 2 && (ms().macroMode || (r.sub > 24 && r.subMode == 2));
        if (isBlack) black = true; else if (black) return false;
    }
    return black && !lightBeforePage && pmicCtl == pmicBeforeLid && !arm7Rebooted;
}
// The preview's last tick before the lid opened and its first after (past the gate).
static bool tickAround(TickRec &a, TickRec &b) {
    const long seen = openSeen(); int ia = -1, ib = -1;
    for (int i = 0; i < (int)ticks.size(); ++i) { if ((long)ticks[i].vb < seen) ia = i; else if (ib < 0) ib = i; }
    if (ia < 0 || ib < 0) return false;
    a = ticks[ia]; b = ticks[ib]; return true;
}
static bool frameContinues() { TickRec a, b; return tickAround(a, b) && b.frame >= a.frame && b.frame - a.frame <= 1; }
static bool clockContinues(u32 TickRec::*age) { TickRec a, b; return tickAround(a, b) && b.*age >= a.*age && b.*age - a.*age <= 2; }
static bool noTransientAfterOpen(long upTo) {
    for (size_t i = recAt(openSeen()); i < recs.size() && (long)recs[i].vb <= upTo; ++i)
        if ((recs[i].sub == 0 || recs[i].main == 0) && (recs[i].pill || recs[i].statusPiece)) return false;
    return true;
}
static bool barCurrentAfterOpen() {
    // Seen means lit AND backlit: from the first frame anyone can see, the bar's
    // clock is the RTC's, at most one frame old (composed, then out at the next vblank).
    for (size_t i = recAt(openSeen()); i < recs.size(); ++i)
        if (recs[i].sub == 0 && recs[i].topLight && !recs[i].previewOwns && recs[i].bar < ((long)recs[i].vb - 1 + sleptVb) / 60) return false;
    return true;
}
// A pop is the sound stopping or starting at full level: at every edge between
// the mix and silence, the samples next to the edge must be far quieter than the
// mix would have been there (the ease) - a hard stop is at full level whatever
// the waveform is doing at that instant (the rig checks each edge as it goes).
static bool popFree() { return edgesQuiet && maxStep <= popBound(); }
static void common(Row &row, u32 gen0) {
    put(row, "dark", darkWhileShut());
    put(row, "photo", !photoLoaded && backdropResets == 0 && menuWakeGeneration() == gen0);
    put(row, "music", musicOnceOk);
    put(row, "pop", popFree());
}

int main() {
    const u32 gen0 = menuWakeGeneration();
    // 1. browse idle, music playing
    { Row row{"idle"}; resetAll(); run(80); lid(400); run(60);
      put(row, "lit", litAfterOpen()); put(row, "bar", barCurrentAfterOpen()); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 2. a preview playing: footage on the clip's clock, clip over the music
    { Row row{"preview+clip"}; resetAll(); startClip(); playVideo(); run(150);
      const double before = syncOffset(); const u32 g = menuWakeGeneration();
      lid(500); run(1);
      while (lidHeld && vblankCount < 3000) run(1);
      run(40);
      put(row, "lit", litAfterOpen()); put(row, "keep", !previewReleased && !clipUnloaded && state == StVideoPlay);
      put(row, "frame", !previewReleased && frameContinues());
      put(row, "sync", !previewReleased && std::fabs(syncOffset() - before) <= 0.75);
      put(row, "pill", noTransientAfterOpen(vblankCount)); common(row, g); rows.push_back(row); }
    // 3. a preview with no clip: footage on the vblank clock, music underneath
    { Row row{"preview, no clip"}; resetAll(); playVideo(); run(150); const u32 g = menuWakeGeneration();
      lid(300); run(1); run(30);
      put(row, "lit", litAfterOpen()); put(row, "keep", !previewReleased && state == StVideoPlay);
      put(row, "frame", !previewReleased && frameContinues()); common(row, g); rows.push_back(row); }
    // 4. the preview easing in
    { Row row{"preview easing in"}; resetAll(); state = StIntro; introStarted = true; introStartVb = introLastVb = vblankCount; run(4);
      lid(300); run(1); run(10);
      put(row, "keep", !previewReleased && state == StIntro); put(row, "frame", clockContinues(&TickRec::introAge));
      common(row, menuWakeGeneration()); rows.push_back(row); }
    // 5. the preview's exit fade
    { Row row{"preview leaving"}; resetAll(); exitActive = true; exitStartVb = exitLastVb = vblankCount; run(3);
      lid(300); run(1); run(3);
      put(row, "frame", exitActive && clockContinues(&TickRec::exitAge)); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 6-8. the volume pill: holding, sliding in, sliding out (spec 4.4: held 90, out over 8)
    for (int at : {30, 3, 94}) {
        Row row{at == 30 ? "volume pill, holding" : at == 3 ? "volume pill, sliding in" : "volume pill, sliding out"};
        resetAll(); run(20); sysObj.raw = 21; run(at); lid(400); run(1); const u32 openVb = vblankCount; run(150);
        put(row, "lit", litAfterOpen()); put(row, "pill", noTransientAfterOpen(openVb + 150));
        // and the next press after opening shows as any press does
        sysObj.raw = 22; run(20); put(row, "pill", pillVisible);
        common(row, menuWakeGeneration()); rows.push_back(row);
    }
    // 9. the volume changed with the lid shut
    { Row row{"volume changed while shut"}; resetAll(); run(20); lid(400);
      actAt = (long)vblankCount + 200; act = [] { sysObj.raw = 9; };
      run(1); run(150); put(row, "pill", noTransientAfterOpen(vblankCount)); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 11. a launch's fade to black in progress (A pressed; the lid closes)
    { Row row{"launch fade in progress"}; resetAll(); controlTopBright = true; fadeType = false; run(5);
      const int level = screenBrightness; lid(300); run(1);
      const long seen = openSeen(); const size_t at = recAt(seen + 2);
      bool flashed = false; for (size_t i = recAt(seen); i < recs.size(); ++i) if (recs[i].sub < level - 2) flashed = true;
      int waited = 0; while (!screenFadedOut() && waited < 200) { frame(); ++waited; }
      put(row, "fade", !flashed && waited < 40 && at < recs.size()); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 12. a carry turning the page: fade to white, then wait for it (fileBrowse's showPage)
    { Row row{"carry page turn (fade wait)"}; resetAll(); fadeType = false; run(2); lid(300);
      int waited = 0; while (!screenFadedOut() && waited < 400) { frame(); ++waited; }
      put(row, "fade", waited < 400); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 13. L pressed with the lid shut (a console in a bag)
    { Row row{"L pressed while shut"}; resetAll(); active = true; run(10); lid(400);
      actAt = (long)vblankCount + 150; act = [] { padHeld = KEY_L; actAt = (long)vblankCount + 5; act = [] { padHeld = 0; }; };
      run(1); run(5);
      put(row, "keys", dpad.pop(vblankCount) == 0); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 13b. a hook's hold: L+R held as the lid closes and on in the dark (the chord is live). Nothing may lock or page in the dark.
    { Row row{"L+R lock ring held across the lid"}; resetAll(); active = true;
      navArbiterConditions(NavArb::FLibrary | NavArb::FHookHold); run(2);
      padHeld = KEY_L | KEY_R; run(10);                          // the ring filling
      const unsigned ringBefore = navArbiterRing();
      lid(300); actAt = (long)vblankCount + 120; act = [] { padHeld = 0; };   // let go in the dark
      run(1); run(5);
      bool locked = false, paged = false;
      for (unsigned a; (a = navArbiterTake()) != 0;) { if (a == NavArb::ActHookHold) locked = true; if (a == NavArb::ActPagePrev || a == NavArb::ActPageNext) paged = true; }
      for (unsigned k; (k = dpad.pop(vblankCount)) != 0;) if (k & (KEY_L | KEY_R)) paged = true;
      put(row, "keys", ringBefore > 0 && !locked && !paged && navArbiterRing() == 0);
      common(row, menuWakeGeneration()); rows.push_back(row); }
    // 14. a preview left still under a dialog (the browse loop is not ticking it)
    { Row row{"preview under a dialog"}; resetAll(); playVideo(); run(60);
      browseLoop = false;                      // a dialog's own loop: no browse pass, no preview tick
      for (int i = 0; i < 20; ++i) vblank();
      const u32 clock0 = vblankCount - videoStartVb; lid(300); frame();
      // Not played on into the fade (it was still), and its clock resumes where the lid found it.
      const u32 clock1 = ticks.empty() ? 0 : ticks.back().clock;
      put(row, "keep", !previewReleased && state == StVideoPlay);
      put(row, "frame", !previewReleased && clock1 >= clock0 && clock1 - clock0 <= 2);
      common(row, menuWakeGeneration()); rows.push_back(row); }
    // 15. a stream the VBlank handler never services: the sleep does not wait on it
    { Row row{"sound never serviced"}; resetAll(); run(10); sc.serviced = false; lid(300); run(1); run(5);
      put(row, "bound", lidSeenOpenAt >= 0 && litAfterOpen()); rows.push_back(row); }
    // 16. no music at all
    { Row row{"music off"}; resetAll(); sc.stream_is_playing = false; playVideo(); run(40); lid(300); run(1); run(10);
      put(row, "lit", litAfterOpen()); put(row, "keep", !previewReleased); put(row, "frame", frameContinues()); rows.push_back(row); }
    // 17. macro mode (one screen)
    { Row row{"macro mode"}; resetAll(); settingsObj.macroMode = true; run(20); lid(300); run(1); run(10);
      put(row, "lit", litAfterOpen()); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 18. a lid barely shut (opens the vblank the page goes black)
    { Row row{"lid barely shut"}; resetAll(); startClip(); playVideo(); run(120); const double before = syncOffset();
      lid(1); run(1); while (lidHeld && vblankCount < 3000) run(1); run(30);
      put(row, "lit", litAfterOpen()); put(row, "sync", !previewReleased && std::fabs(syncOffset() - before) <= 0.75);
      common(row, menuWakeGeneration()); rows.push_back(row); }
    // 19. a night shut
    { Row row{"shut all night"}; resetAll(); startClip(); playVideo(); run(120); const double before = syncOffset();
      lid(60L * 60 * 60 * 9); run(1); while (lidHeld && vblankCount < 3000000u) run(1); run(30);
      put(row, "sync", !previewReleased && std::fabs(syncOffset() - before) <= 0.75);
      put(row, "bar", barCurrentAfterOpen()); common(row, menuWakeGeneration()); rows.push_back(row); }
    // 20. the Details halo: drawn from the case's own clock
    { Row row{"Details halo"}; resetAll(); run(10); const u32 a0 = caseModel::caseClock; lid(900); run(1); const u32 a1 = caseModel::caseClock;
      put(row, "phase", a1 - a0 <= 4); rows.push_back(row); }
    // 21. a Recent/Browse page with a preview, closed again before its sound was heard
    { Row row{"closed again at once"}; resetAll(); startClip(); playVideo(); run(150); const double before = syncOffset();
      lid(200); run(1); lid(120); run(1); while (lidHeld && vblankCount < 3000) run(1); run(30);
      put(row, "sync", !previewReleased && std::fabs(syncOffset() - before) <= 0.75);
      common(row, menuWakeGeneration()); rows.push_back(row); }
    printf("STOPS %d\n", stopsMade);
    for (auto &row : rows) {
        printf("ROW %s|", row.name);
        for (auto &kv : row.r) printf(" %s=%d", kv.first.c_str(), kv.second);
        printf("\n");
    }
    (void)gen0;
    return 0;
}
'''

# What integration/v59e31 did in each state (the audit's "today"): the invariants
# its customSleep() must FAIL. Everything else must hold on both.
BEFORE_FAILS = {
    'idle': {'bar', 'photo', 'pop'},
    'preview+clip': {'keep', 'frame', 'sync', 'photo', 'pop'},
    'preview, no clip': {'keep', 'frame', 'photo', 'pop'},
    'preview easing in': {'keep', 'photo', 'pop'},
    'preview leaving': {'frame', 'photo', 'pop'},
    # The volume rows sleep 400 frames. The HUD layer's core (HUD step 2) keeps
    # time through a sleep, so even under the old customSleep a pill left up runs
    # its course in the dark and is gone before the lid opens: these rows no
    # longer tell the two apart on 'pill'. The lid rule itself is still proven
    # needed on a short sleep: lid_hud_input_test ('pill: short sleep, not back'
    # and its negative control).
    'volume pill, holding': {'photo', 'pop'},
    'volume pill, sliding in': {'photo', 'pop'},
    'volume pill, sliding out': {'photo', 'pop'},
    'volume changed while shut': {'photo', 'pop'},
    'launch fade in progress': {'fade', 'photo', 'pop'},
    'carry page turn (fade wait)': {'fade', 'photo', 'pop'},
    'L pressed while shut': {'keys', 'photo', 'pop'},
    'L+R lock ring held across the lid': {'keys', 'photo', 'pop'},
    'preview under a dialog': {'keep', 'frame', 'photo', 'pop'},
    'sound never serviced': set(),
    'music off': {'frame', 'keep'},
    'macro mode': {'photo', 'pop'},
    'lid barely shut': {'sync', 'photo', 'pop'},
    'shut all night': {'sync', 'bar', 'photo', 'pop'},
    'Details halo': {'phase'},
    'closed again at once': {'sync', 'photo', 'pop'},
}


def parse(out):
    rows = {}
    for line in out.splitlines():
        if not line.startswith('ROW '):
            continue
        name, rest = line[4:].split('|', 1)
        inv = {}
        for kv in rest.split():
            k, v = kv.split('=')
            inv.setdefault(k, []).append(v == '1')
        rows[name] = {k: all(v) for k, v in inv.items()}
    return rows


ok, out = run_rig(SCENARIOS, label='lid-matrix')
if not ok:
    sys.exit('FAIL: the lid state matrix did not run\n' + out)
after = parse(out)
bad = ['%s: %s' % (name, ', '.join(k for k, v in inv.items() if not v)) for name, inv in after.items() if not all(inv.values())]
if bad or set(after) != set(BEFORE_FAILS):
    sys.exit('FAIL: the lid state matrix, this tree:\n  ' + '\n  '.join(bad or ['states run: %s' % sorted(after)]))

# The console's real sleep, and a sleep refused after the screens went off: the same matrix, the same invariants.
for way, name in ((1, 'the console stops'), (2, 'the sleep is refused')):
    ok, out = run_rig(SCENARIOS, label='lid-matrix-sleep%d' % way, real_sleep=way)
    if not ok:
        sys.exit('FAIL: the lid state matrix did not run: %s\n%s' % (name, out))
    slept = parse(out)
    bad = ['%s: %s' % (n, ', '.join(k for k, v in inv.items() if not v)) for n, inv in slept.items() if not all(inv.values())]
    if bad or set(slept) != set(BEFORE_FAILS) or ('STOPS 0' in out) != (way == 2):
        sys.exit('FAIL: the lid state matrix, %s:\n  ' % name + '\n  '.join(bad or ['states run: %s' % sorted(slept)]))
# ...and its lights before its page must be seen.
ok, out = run_rig(SCENARIOS, mut={'main.cpp': [('\t\tswiWaitForVBlank();   // the lit page is on the screens before their light is\n\t\tlidSleepLights();\n', ''),
                                               ('\tnavInputLidWake();\n', '\tif (slept.slept) lidSleepLights();\n\tnavInputLidWake();\n')]}, label='lid-matrix-early', real_sleep=1)
if not ok or parse(out)['idle']['dark']:
    sys.exit('FAIL: the lights before the page were not caught\n' + out)

# v59e31 as a whole: its customSleep, the browse loop reading the lid as a key,
# and the case drawing its halo from the absolute vblankCount.
BEFORE_MUT = {'fileBrowse.cpp': [('\t\t\t\tpressed &= ~KEY_LID;\n\t\t\t\theld &= ~KEY_LID;\n', '')],
              'gameCase.cpp': [('caseClock += elapsed;', 'caseClock = vblankCount;')]}
ok, out = run_rig(SCENARIOS, mut=BEFORE_MUT, label='lid-matrix-before', old_sleep=True)
if not ok:
    sys.exit('FAIL: the matrix could not run v59e31\'s customSleep (the negative control)\n' + out)
before = parse(out)
wrong = []
for name, inv in before.items():
    failed = {k for k, v in inv.items() if not v}
    if failed != BEFORE_FAILS[name]:
        wrong.append('%s: v59e31 failed %s, the audit says %s' % (name, sorted(failed), sorted(BEFORE_FAILS[name])))
if wrong:
    sys.exit('FAIL: the negative control (v59e31) did not fail as the audit says:\n  ' + '\n  '.join(wrong))

# The fade to white: a light theme's own fade, which lit a shut console's page
# white (the test DSi, 2026-09-23). Every state that reaches black must fail 'dark'.
WHITE_MUT = {'graphics/graphics.cpp': [('const bool fadeDark = tc().darkLoading() || fadeSleep;',
                                        'const bool fadeDark = tc().darkLoading();')]}
ok, out = run_rig(SCENARIOS, mut=WHITE_MUT, label='lid-matrix-white')
if not ok:
    sys.exit('FAIL: the matrix could not run the white-fade negative control\n' + out)
white = parse(out)
missed = [name for name, inv in white.items() if 'dark' in inv and inv['dark']]
if missed:
    sys.exit('FAIL: a fade to white while shut was not caught by \'dark\' in: ' + ', '.join(missed))

checks = sum(len(v) for v in after.values())
caught = sum(len(v) for v in BEFORE_FAILS.values())
print('PASS: %d lid states, %d invariant checks hold on this tree; v59e31\'s customSleep fails %d of them '
      'exactly where the audit says; a fade to white while shut fails \'dark\' in every state (ASan/UBSan)' % (len(after), checks, caught))
for name in BEFORE_FAILS:
    print('  %-30s before: %-40s after: all hold' % (name, ', '.join(sorted(BEFORE_FAILS[name])) or '-'))

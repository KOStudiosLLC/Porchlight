#!/usr/bin/env python3
"""A lid close/open resumes the game preview mid-loop: same frame, same sound, in step.

Before, customSleep() called stopStream(), which released the preview and
unloaded its clip, and the browse loop started the title over on waking: a
fresh ease-in, frame 0, the clip's first sample. Now the preview is held
(gamePreviewLid*, gamePreview.cpp) while the mixer holds the sound
(streamingaudio.c), and both go on from where they were.

Built on the lid rig (lid_harness.py): the REAL customSleep(), the REAL mixer
and SoundControl lid methods, the REAL preview lid block and tick gate, with the
speaker modelled as maxmod's 4096-sample buffer at the hardware's 280095/524
samples a vblank. Checks:
  1. footage on the clip's clock: after the lid the first frame is the frame the
     lid stopped on (within one), and the offset between the picture and the
     clip heard is what it was before, within three quarters of a vblank;
  2. forty lid cycles of different lengths: the offset never wanders further -
     the part of a vblank a shift cannot take is carried, not lost;
  3. footage on the vblank clock (no clip), an ease-in and an exit fade in
     progress: each resumes on its own clock where it stopped;
  4. a preview left still under a dialog is not played on into the fade;
  5. closed again before the last opening's sound was heard: one hold, in step;
  6. nothing is released, nothing unloaded, the clip is never restarted;
  7. a lid shut for four days on a charger, more silent samples than 32 bits
     count (2^32 is 37 hours at 32 kHz, 75 at 16): still in step.
The browse loop's own pass is modelled too, with whatever it masks out of its
keys cut from fileBrowse.cpp: before lane/lid-audit it read the lid as a key
press and broke out to its release, which let go of the preview and the clip
before the sleep could hold them (found on the emulator, not by the first
version of this test).
Negative controls, each the real source put back a wrong way and each caught:
the old lid path (stopStream), the lid read as a key, no video-clock shift, a
release that does not wait for the sound, whole-vblank shifts with no carry,
footage stopped at the close instead of with its sound, the gap turned into
vblanks with the wrong divisor, and the gap counted in 32 bits.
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
static bool tickAround(long seen, TickRec &a, TickRec &b) {
    int ia = -1, ib = -1;
    for (int i = 0; i < (int)ticks.size(); ++i) { if ((long)ticks[i].vb < seen) ia = i; else if (ib < 0) ib = i; }
    if (ia < 0 || ib < 0) return false;
    a = ticks[ia]; b = ticks[ib]; return true;
}
static void settle() { run(1); while (lidHeld && vblankCount < 4000000u) run(1); }
// Days in the dark as one jump, once the hold is silent: the vblank clock, the
// hinge's opening and the mixer's silent-sample count move by what the speaker
// plays in them (nothing else runs through a held stream: lid_audio_hold_test 3).
static bool warped = false;
static void warpFourDays() {
    if (stream_lid_state != STREAM_LID_HELD) return;
    const u64 days = 4ull * 24 * 3600 * 60;   // vblanks: about 96 hours
    const u64 acc = (u64)perVbAcc + days * 280095u;
    const u64 samples = acc / rigN();
    perVbAcc = (u32)(acc % rigN());
    stream_lid_held_samples = stream_lid_held_samples + samples;
    for (long k = 0; k < RING; ++k) { const long i = totalSamples + (long)samples - RING + k; ringV[i % RING] = 0; ringM[i % RING] = -1; ringC[i % RING] = -1; }
    totalSamples += (long)samples;
    vblankCount += (u32)days; lidOpensAt += (long)days;
    warped = true;
}
int main(int argc, char **argv) {
    rigRate = argc > 1 ? (u32)atoi(argv[1]) : 32000;   // the theme's stream: 32 kHz (Better DSi Music) or 16 kHz
    // 1. one lid, footage on the clip's clock
    resetAll(); startClip(); playVideo(); run(150);
    const double before = syncOffset();
    CHECK("anchored to the clip", videoClockIsClip && std::fabs(before) < 2);
    lid(600); settle();
    { TickRec a, b; CHECK("ticks around the lid", tickAround(lidSeenOpenAt, a, b));
      CHECK("resumes on its frame", b.frame >= a.frame && b.frame - a.frame <= 1); }
    run(30);
    CHECK("not released", !previewReleased && !clipUnloaded && state == StVideoPlay);
    CHECK("in step after one lid", std::fabs(syncOffset() - before) <= 0.75);
    // 2. forty lids
    double worst = 0;
    for (int i = 0; i < 40; ++i) { lid(37 + i * 101); settle(); run(12); worst = std::max(worst, std::fabs(syncOffset() - before)); }
    CHECK("in step after forty lids", worst <= 0.75);
    printf("sync: worst drift over 40 lids %.3f VB\n", worst);
    // 3a. no clip: the vblank clock
    resetAll(); playVideo(); run(150); lid(300); settle(); run(5);
    { TickRec a, b; CHECK("no clip: ticks", tickAround(lidSeenOpenAt, a, b));
      CHECK("no clip: resumes on its frame", b.frame >= a.frame && b.frame - a.frame <= 1); }
    // 3b. easing in
    resetAll(); state = StIntro; introStarted = true; introStartVb = introLastVb = vblankCount; run(4); lid(300); settle(); run(3);
    { TickRec a, b; CHECK("intro: ticks", tickAround(lidSeenOpenAt, a, b));
      CHECK("intro: resumes where it was", b.introAge >= a.introAge && b.introAge - a.introAge <= 2); }
    // 3c. leaving
    resetAll(); exitActive = true; exitStartVb = exitLastVb = vblankCount; run(3); lid(300); settle(); run(2);
    { TickRec a, b; CHECK("exit: ticks", tickAround(lidSeenOpenAt, a, b));
      CHECK("exit: resumes where it was", b.exitAge >= a.exitAge && b.exitAge - a.exitAge <= 2); }
    // 4. still under a dialog
    resetAll(); playVideo(); run(60); for (int i = 0; i < 20; ++i) vblank();
    { const size_t n = ticks.size(); const u32 clock0 = vblankCount - videoStartVb; lid(300); frame();
      CHECK("dialog: not played on into the fade", ticks.size() == n + 1);
      CHECK("dialog: its clock resumes where the lid found it", ticks.back().clock - clock0 <= 2); }
    // 5. closed again before the sound was heard
    resetAll(); startClip(); playVideo(); run(150);
    { const double b0 = syncOffset(); lid(200); run(1); CHECK("waiting for the sound", lidHeld);
      lid(90); settle(); run(20); CHECK("re-closed: in step", std::fabs(syncOffset() - b0) <= 0.75); }
    // 6. the clip was never restarted: the heard clip index only ever grew
    CHECK("clip never restarted", clipTaken > 0 && !clipUnloaded);
    // 7. four days shut
    if (realSleep != 1) resetAll(), startClip(), playVideo(), run(150);   // (a stopped console counts no refreshes)
    if (realSleep != 1) { const double b0 = syncOffset(); warped = false;
      lid(400); act = warpFourDays; actAt = (long)vblankCount + 200;
      run(1); while (lidHeld && vblankCount < 30000000u) run(1); run(30);
      CHECK("four days: the days went by in the hold", warped && vblankCount > 20000000u);
      CHECK("four days: in step", !previewReleased && std::fabs(syncOffset() - b0) <= 0.75); }
    printf("preview resume at %u Hz: frame kept, sync kept (%.3f VB worst over 40 lids)\n", rigRate, worst);
    return 0;
}
'''

RATES = ((32000,), (16000,))   # both of the themes' stream rates: N 524 and 1047
ok, out = run_rig(SCENARIOS, label='lid-preview', runs=RATES)
if not ok:
    sys.exit('FAIL: the preview resume\n' + out)
report = '; '.join(l for l in out.strip().splitlines() if l.startswith('preview resume'))
for way, name in ((1, 'the console stops'), (2, 'the sleep is refused')):
    ok, out = run_rig(SCENARIOS, label='lid-preview-sleep%d' % way, runs=RATES, real_sleep=way)
    if not ok:
        sys.exit('FAIL: the preview resume, %s\n%s' % (name, out))

GP = 'gamePreview.cpp'
controls = [
    ('the old lid path: stopStream()', ('resumes on its frame', 'not released'),
     {'main.cpp': [('\tsnd().pauseStreamForLid();\n', '\tsnd().stopStream();\n')]}),
    ('the browse loop reads the lid as a key (found on the emulator)', ('resumes on its frame', 'not released'),
     {'fileBrowse.cpp': [('\t\t\t\tpressed &= ~KEY_LID;\n\t\t\t\theld &= ~KEY_LID;\n', '')]}),
    ('no video-clock shift', 'no clip: resumes on its frame',
     {GP: [('\t\tlidShiftVideoClock(slept);\n', '\t\t(void)slept;\n')]}),
    ('released before the sound is heard', 'in step after one lid',
     {GP: [('\tif (!heard && !late) return false;\n', '\t(void)late;\n')]}),
    ('whole-vblank shifts, no carry', 'in step after forty lids',
     {GP: [('\t\td = (u32)((exact + PREVIEW_VBLANK_HALFCLKS / 2) / PREVIEW_VBLANK_HALFCLKS);\n'
            '\t\tlidCarry = (s32)(exact - (s64)d * PREVIEW_VBLANK_HALFCLKS);\n',
            '\t\td = (u32)(exact / PREVIEW_VBLANK_HALFCLKS);\n')]}),
    ('footage stopped at the close, not with its sound', 'resumes on its frame',
     {GP: [('\tif (soundSilent || !lidLive) { lidFreeze();', '\tif (true) { lidFreeze();')]}),
    ("the gap turned into vblanks with gameSfxSoundTimer() (1048 at 16 kHz; found on the emulator)",
     'in step after forty lids',
     {GP: [('* snd().streamTimerN()) + lidCarry;', '* gameSfxSoundTimer()) + lidCarry;')]}),
    ('the gap counted in 32 bits', 'four days: in step',
     {GP: [('(s64)((snd().streamLidHeldSamples() - lidHeldBase) * snd().streamTimerN())',
            '(s64)((u64)(u32)(snd().streamLidHeldSamples() - lidHeldBase) * snd().streamTimerN())')]}),
]
for name, check, mut in controls:
    ok, out = run_rig(SCENARIOS, mut=mut, label='lid-preview-nc', runs=RATES)
    checks = check if isinstance(check, tuple) else (check,)
    if ok or not any(('FAILED ' + c + ' ') in out for c in checks):
        sys.exit('FAIL: negative control "%s" was not caught by %s:\n%s' % (name, checks, out[-3000:]))
print('PASS: %s; %d negative controls caught (old stopStream path, the lid read as a key, no shift, '
      'no wait for the sound, no carry, stopped at the close, the truncating divisor, a 32-bit gap) (ASan/UBSan)' % (report, len(controls)))

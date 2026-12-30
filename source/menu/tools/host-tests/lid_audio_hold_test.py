#!/usr/bin/env python3
"""The lid holds the sound: music and clip ease out, hold their place, ease back in.

Closing the lid used to call stopStream(): the title preview and its clip were
released (so both started over on waking) and the music was cut mid-wave. Now
customSleep() asks the mixer to hold (SoundControl::pauseStreamForLid) and to
pick up again (resumeStreamFromLid).

This builds the REAL streamingaudio.c (the whole file: the mix and the lid's ease
and hold around it) and the REAL SoundControl lid methods (sound.cpp) and the
REAL gameSfxLatencyVblanks() (gameSfx.cpp) on the host, drives the callback one
vblank at a time the way the menu's manual maxmod stream is driven, with a clip
cross-faded at half gain over the music, and models the speaker as maxmod's
4096-sample buffer. It checks:
  1. continuity: the samples the mix takes, in order, are exactly the samples it
     would have taken with no lid - music and clip - each taken once; the only
     difference is the ease on each edge, computed independently here;
  2. no pop: no two consecutive output samples differ by more than the signal's
     own steepest step plus one ramp step;
  3. the hold: while held every output sample is 0 and neither cursor, the
     clip's gain nor the stats move, for 300 vblanks;
  4. timing: streamLidSilent() turns true exactly when the last non-silent
     sample has left the speaker, and streamLidHeard() when the first resumed
     sample reaches it;
  5. the clip's audible zero moves by exactly the time held (the preview's video
     clock is anchored to it), and not when the launch transport had already
     parked the clip;
  6. 8-bit stereo streams: each channel's byte is eased on its own;
  7. an ease turned round (opened before the hold was reached) and a re-close
     before the mix picked up both keep continuity;
  8. a lid shut for four days (a console on its charger): more silent samples
     than 32 bits count (2^32 is 37 hours at 32 kHz), and the clip's clock still
     moves by the whole hold.
Negative controls (the real source mutated back, each must be caught by its
check): no ease (a hard cut), a hold that keeps consuming, no clip-clock shift,
stereo eased as one number, "silent" without the speaker's latency, the hold
counted in 32 bits.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import sys
sys.dont_write_bytecode = True   # no __pycache__ in the tree
from lid_harness import read, between, function, mutate, build_and_run, regular_menu_rate, SRC

stream_c = (SRC / 'streamingaudio.c').read_text()
sound = read('sound.cpp')
lid_methods = between(sound, '// ---- The lid ----', function(sound, 'u64 SoundControl::streamLidHeldSamples() {'))
lid_methods += '\n' + function(sound, 'bool SoundControl::streamLidHeard() {')
lid_methods += '\n' + function(sound, 'u32 SoundControl::streamLidPauseDuration()')
lid_methods += '\n' + function(sound, 'int SoundControl::streamLidState()')
sfx = read('gameSfx.cpp')
latency = regular_menu_rate(sfx) + '\n'.join(function(sfx, sig) for sig in (
    'u32 gameSfxStreamRate(void) {', 'u32 gameSfxSoundTimer(void) {', 'u32 gameSfxLatencyVblanks(void) {'))

PRELUDE = r'''
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include "streamingaudio.h"
// The music ring, as sound.cpp declares it.
extern volatile s16 *play_stream_buf;
extern volatile s16 *fill_stream_buf;
extern volatile s32 streaming_buf_ptr;
extern "C" u32 themeAudioTicks(void) { return 0; }
volatile u32 vblankCount = 0;
static int enterCriticalSection() { return 0; }
static void leaveCriticalSection(int) {}
void startAirLeave() {}   // the start's own sound (startAir.h) fades out by itself, not looked at here
#define GAMESFX_ASSUMED_RAW_RATE 16000
#define GAMESFX_VBLANK_HALFCLKS 280095u
static u32 outRate = 0;
struct Stream { u32 sampling_rate = 32000; mm_word format = MM_STREAM_16BIT_MONO; mm_word buffer_length = 0x1000; };
struct SoundControl {
    FILE *stream_source = (FILE *)1; bool stream_is_playing = true; Stream stream;
    u32 getStreamRate() { return stream.sampling_rate; }
    u32 getStreamBufferLength() { return stream.buffer_length; }
    void pauseStreamForLid(); bool streamLidSilent(); void resumeStreamFromLid();
    u32 streamLidResumeVblank(); u32 streamLidPauseDuration(); u64 streamLidHeldSamples(); bool streamLidHeard(); int streamLidState();
    u32 streamTimerN();
};
static SoundControl sc;
SoundControl &snd() { return sc; }
u32 gameSfxLatencyVblanks(void);
u32 gameSfxSoundTimer(void);
'''

TESTS = r'''
static int failures = 0;
#define CHECK(name, cond) do { if (!(cond)) { printf("FAILED %s (line %d)\n", name, __LINE__); exit(1); } } while (0)

// The signals: music and clip, both smooth, loud, and different, so any sample
// taken twice, skipped, or taken from the wrong ring shows.
static s16 music(long k) { return (s16)lround(12000.0 * sin(2 * M_PI * k * 220.0 / 32000.0)); }
static s16 clipS(long j) { return (s16)lround(12000.0 * sin(2 * M_PI * j * 330.0 / 32000.0 + 1.0)); }
static s16 ideal(long n) { return (s16)(((s32)music(n) * 128 + (s32)clipS(n) * 128) >> 8); }   // g = 128

static long clipFilled = 0;
static void clipTopUp() {   // what gameSfx's refill() does, instantly
    for (;;) {
        s32 next = gamesfx_fill_ptr + 1; if (next >= GAMESFX_BUF_LENGTH) next = 0;
        if (next == gamesfx_play_ptr) break;
        gamesfx_buf[gamesfx_fill_ptr] = clipS(clipFilled++);
        gamesfx_fill_ptr = next;
    }
}
static const int PerVb = 534;          // 280095/524: what a 32 kHz stream takes a vblank
static std::vector<s16> timeline;      // every sample handed to maxmod, in order
static std::vector<s16> taken;         // only the samples the mix consumed
static std::vector<int> takenAtVb;
static std::vector<bool> consumedAt;   // per timeline sample: taken from the mix (not silence in its place)
static void vblank() {                 // the VBlank handler's mmStreamUpdate()
    ++vblankCount;
    s16 buf[PerVb];
    const s32 before = streaming_buf_ptr;
    on_stream_request(PerVb, buf, MM_STREAM_16BIT_MONO);
    const s32 used = streaming_buf_ptr - before;   // no wrap: < 96000 samples in this test
    for (int i = 0; i < PerVb; ++i) { timeline.push_back(buf[i]); consumedAt.push_back(i < used); }
    for (int i = 0; i < used; ++i) { taken.push_back(buf[i]); takenAtVb.push_back((int)vblankCount); }
    clipTopUp();
}
// maxmod's buffer is 4096 samples: a sample handed over at index i is heard once
// i + 4096 samples have been handed over.
static long heardUpTo() { return (long)timeline.size() - 4096; }
static long lastNonZero() { for (long i = (long)timeline.size() - 1; i >= 0; --i) if (timeline[i]) return i; return -1; }

static void setup(mm_word format) {
    timeline.clear(); taken.clear(); takenAtVb.clear(); consumedAt.clear();
    if (!play_stream_buf) alloc_streaming_buf();
    resetStreamSettings();
    for (int k = 0; k < STREAMING_BUF_LENGTH; ++k) { play_stream_buf[k] = music(k); fill_stream_buf[k] = 0; }
    static s16 ring[GAMESFX_BUF_LENGTH];
    gamesfx_buf = ring;
    resetGameSfxMixer();
    clipFilled = 0; clipTopUp();
    gamesfx_gain_fp = gamesfx_gain_target = 128 << GAMESFX_GAIN_FP; gamesfx_gain_step = 1;
    sc.stream.format = format; sc.stream_is_playing = true;
    vblankCount = 1000;
}

static void checkContinuity(const char *name, long rampOutAt, long rampInAt, s32 step) {
    // Independent model of the two eases.
    const long n = (long)taken.size();
    long outLen = (STREAM_LID_GAIN_ONE + step - 1) / step;
    for (long i = 0; i < n; ++i) {
        s32 g = STREAM_LID_GAIN_ONE;
        if (rampOutAt >= 0 && i >= rampOutAt && i < rampOutAt + outLen) g = STREAM_LID_GAIN_ONE - (s32)(i - rampOutAt) * step;
        if (rampInAt >= 0 && i >= rampInAt) { const long k = i - rampInAt + 1; g = k * step >= STREAM_LID_GAIN_ONE ? STREAM_LID_GAIN_ONE : (s32)(k * step); }
        const s16 want = (s16)(((s32)ideal(i) * g) >> STREAM_LID_GAIN_BITS);
        if (taken[i] != want) { printf("FAILED %s: sample %ld is %d, want %d (ideal %d, gain %d)\n", name, i, taken[i], want, ideal(i), g); exit(1); }
    }
}

static int maxJump(const std::vector<s16> &v) { int m = 0; for (size_t i = 1; i < v.size(); ++i) m = std::max(m, std::abs(v[i] - v[i - 1])); return m; }

int main() {
    // ---- 1-5: close, hold 300 vblanks, open ---------------------------------
    setup(MM_STREAM_16BIT_MONO);
    gamesfx_stat_consumed = 1; gamesfx_first_mix_vblank = 777;   // an audible clip whose zero the video took
    for (int i = 0; i < 40; ++i) vblank();
    const long rampOutAt = (long)taken.size();
    const u64 heldBase = snd().streamLidHeldSamples();
    snd().pauseStreamForLid();
    const s32 step = stream_lid_step;
    int toSilent = 0;
    while (!snd().streamLidSilent()) { vblank(); ++toSilent; CHECK("silent in bounded time", toSilent < 60); }
    CHECK("hold reached", stream_lid_state == STREAM_LID_HELD);
    // 4. silent == the last sound has left the speaker, and not a vblank later than the rule.
    CHECK("silent only once heard", heardUpTo() > lastNonZero());
    CHECK("silent at latency+1", vblankCount - stream_lid_pause_vblank == gameSfxLatencyVblanks() + 1);
    // 3. the hold
    const s32 mPtr = streaming_buf_ptr, cPtr = gamesfx_play_ptr, gain = gamesfx_gain_fp;
    const u32 consumed = themeAudioStats.consumed;
    const size_t heldFrom = timeline.size();
    for (int i = 0; i < 300; ++i) vblank();
    for (size_t i = heldFrom; i < timeline.size(); ++i) CHECK("held is silent", timeline[i] == 0);
    CHECK("held: music cursor still", streaming_buf_ptr == mPtr);
    CHECK("held: clip cursor still", gamesfx_play_ptr == cPtr);
    CHECK("held: clip gain still", gamesfx_gain_fp == gain);
    CHECK("held: stats still", themeAudioStats.consumed == consumed);
    const u32 pausedAt = stream_lid_pause_vblank;
    const long rampInAt = (long)taken.size();
    snd().resumeStreamFromLid();
    CHECK("not heard before the mix picks up", !snd().streamLidHeard());
    int toHeard = 0;
    while (!snd().streamLidHeard()) { vblank(); ++toHeard; CHECK("heard in bounded time", toHeard < 60); }
    CHECK("heard at latency+1", vblankCount - stream_lid_resume_vblank == gameSfxLatencyVblanks() + 1);
    // the first resumed sample has reached the speaker by then
    long firstResumed = -1; for (size_t i = heldFrom; i < timeline.size(); ++i) if (timeline[i]) { firstResumed = (long)i; break; }
    CHECK("heard only once it has reached the speaker", firstResumed >= 0 && heardUpTo() > firstResumed);
    for (int i = 0; i < 40; ++i) vblank();
    CHECK("running again", stream_lid_state == STREAM_LID_RUNNING);
    // 5. the gap the listener heard: counted exactly, in samples, and the clip's
    // audible zero moved by it in whole vblanks (280095/N samples a vblank).
    long lastOut = -1, firstIn = -1;
    for (long i = (long)heldFrom - 1; i >= 0; --i) if (consumedAt[i]) { lastOut = i; break; }
    for (size_t i = heldFrom; i < timeline.size(); ++i) if (consumedAt[i]) { firstIn = (long)i; break; }
    const u64 gap = snd().streamLidHeldSamples() - heldBase;
    CHECK("gap counted exactly", (long)gap == firstIn - lastOut - 1);
    const u32 n = (16756991u + 16000u) / 32000u;   // the linked maxmod's divisor (calico rounds)
    CHECK("pause duration", snd().streamLidPauseDuration() == (u32)(((u64)gap * n + 280095u / 2) / 280095u));
    CHECK("pause duration near the hold", std::abs((int)snd().streamLidPauseDuration() - (int)(stream_lid_resume_vblank - pausedAt)) <= 1);
    CHECK("clip clock moved by the hold", gamesfx_first_mix_vblank == 777 + snd().streamLidPauseDuration());
    // 2 first (a hard cut must be caught as the pop it is), then 1.
    const s32 designStep = STREAM_LID_GAIN_ONE / (32000 * STREAM_LID_RAMP_MS / 1000);
    int slope = 0; for (long i = 1; i < (long)taken.size() + 100; ++i) slope = std::max(slope, std::abs(ideal(i) - ideal(i - 1)));
    const int bound = slope + (12000 * designStep >> STREAM_LID_GAIN_BITS) + 2;
    CHECK("no pop", maxJump(timeline) <= bound);
    CHECK("ease step", step == designStep);
    checkContinuity("continuity", rampOutAt, rampInAt, step);

    // ---- 5b: a clip the launch transport had parked keeps its own accounting
    setup(MM_STREAM_16BIT_MONO);
    gamesfx_stat_consumed = 1; gamesfx_first_mix_vblank = 555; gamesfx_launch_state = 2;
    for (int i = 0; i < 5; ++i) vblank();
    snd().pauseStreamForLid(); while (!snd().streamLidSilent()) vblank();
    for (int i = 0; i < 50; ++i) vblank();
    snd().resumeStreamFromLid(); while (!snd().streamLidHeard()) vblank();
    CHECK("parked clip not shifted twice", gamesfx_first_mix_vblank == 555);
    gamesfx_launch_state = 0;

    // ---- 6: 8-bit stereo: each channel on its own ------------------------------
    setup(MM_STREAM_8BIT_STEREO);
    gamesfx_buf = nullptr;   // the clip is only ever mixed into 16-bit mono streams
    for (int k = 0; k < STREAMING_BUF_LENGTH; ++k) {
        const int l = (int)lround(100 * sin(2 * M_PI * k / 97.0)), r = -l;
        play_stream_buf[k] = (s16)(u16)((l & 0xFF) | ((r & 0xFF) << 8));
    }
    for (int i = 0; i < 10; ++i) vblank();
    const long sOut = (long)taken.size();
    snd().pauseStreamForLid();
    while (!snd().streamLidSilent()) vblank();
    const s32 st = stream_lid_step;
    for (long i = sOut; i < (long)taken.size(); ++i) {
        const s32 g = STREAM_LID_GAIN_ONE - (s32)(i - sOut) * st;
        const int l = (int)lround(100 * sin(2 * M_PI * i / 97.0)), r = -l;
        const int wl = (l * g) >> STREAM_LID_GAIN_BITS, wr = (r * g) >> STREAM_LID_GAIN_BITS;
        const u16 got = (u16)taken[i];
        CHECK("stereo: left byte eased alone", (s8)(got & 0xFF) == (s8)wl);
        CHECK("stereo: right byte eased alone", (s8)(got >> 8) == (s8)wr);
    }

    // ---- 7a: opened before the hold was reached: the ease turns round ----------
    setup(MM_STREAM_16BIT_MONO);
    for (int i = 0; i < 20; ++i) vblank();
    long at = (long)taken.size();
    // A request of 150 samples: the close lands mid-ease.
    snd().pauseStreamForLid();
    { s16 b[150]; const s32 p0 = streaming_buf_ptr; ++vblankCount; on_stream_request(150, b, MM_STREAM_16BIT_MONO);
      for (int i = 0; i < 150; ++i) { timeline.push_back(b[i]); consumedAt.push_back(i < streaming_buf_ptr - p0); }
      for (int i = 0; i < streaming_buf_ptr - p0; ++i) { taken.push_back(b[i]); takenAtVb.push_back((int)vblankCount); } }
    CHECK("mid-ease", stream_lid_state == STREAM_LID_EASE_OUT);
    snd().resumeStreamFromLid();
    CHECK("turned round", stream_lid_state == STREAM_LID_EASE_IN);
    for (int i = 0; i < 20; ++i) vblank();
    CHECK("turned round: running", stream_lid_state == STREAM_LID_RUNNING);
    for (long i = at; i < (long)taken.size(); ++i) CHECK("turned round: no gap", taken[i] != 0 || ideal(i) == 0 || std::abs(ideal(i)) < 3);
    CHECK("turned round: nothing lost", (long)taken.size() == streaming_buf_ptr);
    CHECK("turned round: no pop", maxJump(timeline) <= bound);

    // ---- 7b: closed again before the mix picked up: still held -----------------
    setup(MM_STREAM_16BIT_MONO);
    for (int i = 0; i < 5; ++i) vblank();
    snd().pauseStreamForLid(); while (!snd().streamLidSilent()) vblank();
    const s32 heldPtr = streaming_buf_ptr;
    snd().resumeStreamFromLid(); snd().pauseStreamForLid();
    for (int i = 0; i < 20; ++i) vblank();
    CHECK("re-close: held", stream_lid_state == STREAM_LID_HELD && streaming_buf_ptr == heldPtr);

    // ---- 8: shut for four days on a charger: the whole hold is counted ---------
    // The days pass as one jump in the dark - the mixer's count and the vblank
    // clock together, by what the speaker plays in them - once the hold is silent
    // (a held callback does nothing but count, as 3 shows).
    setup(MM_STREAM_16BIT_MONO);
    gamesfx_stat_consumed = 1; gamesfx_first_mix_vblank = 777;
    for (int i = 0; i < 5; ++i) vblank();
    snd().pauseStreamForLid(); while (!snd().streamLidSilent()) vblank();
    for (int i = 0; i < 10; ++i) vblank();
    { const u64 days = 4ull * 24 * 3600 * 60;   // vblanks: about 96 hours
      stream_lid_held_samples = stream_lid_held_samples + (days * 280095u + n / 2) / n;
      vblankCount += (u32)days; }
    for (int i = 0; i < 10; ++i) vblank();
    const u32 longPausedAt = stream_lid_pause_vblank;
    snd().resumeStreamFromLid(); while (!snd().streamLidHeard()) vblank();
    CHECK("four days: the whole hold",
          std::labs((long)snd().streamLidPauseDuration() - (long)(stream_lid_resume_vblank - longPausedAt)) <= 1);
    CHECK("four days: the clip's clock by all of it", gamesfx_first_mix_vblank == 777 + snd().streamLidPauseDuration());

    // ---- no stream: nothing to wait for ----------------------------------------
    sc.stream_is_playing = false;
    CHECK("no stream: silent", snd().streamLidSilent());
    CHECK("no stream: heard", snd().streamLidHeard());
    printf("audio hold: %d ramp samples a side at 32 kHz, silent %d VB after the close, heard %d VB after the open\n",
           (int)((STREAM_LID_GAIN_ONE + step - 1) / step), toSilent, toHeard);
    return failures;
}
'''


def run(stream_src=stream_c, methods=lid_methods, label='lid-audio'):
    cpp = PRELUDE + methods + '\n' + latency + '\n' + TESTS
    return build_and_run(cpp, [stream_src], label=label)


ok, out = run()
if not ok:
    sys.exit('FAIL: the lid audio hold\n' + out)
report = out.strip().splitlines()[-1]

# Negative controls: each is the real source put back the old or a broken way.
controls = [
    ('no ease: a hard cut', 'no pop',
     lambda s, m: (s, mutate(m, 'stream_lid_step = step;', 'stream_lid_step = STREAM_LID_GAIN_ONE;'))),
    ('the hold keeps consuming', 'held: music cursor still',
     lambda s, m: (mutate(s, '        for (mm_word i = 0; i < length; i++) out[i] = 0;\n        stream_lid_held_samples += length;',
                          '        stream_mix(length, out);\n        for (mm_word i = 0; i < length; i++) out[i] = 0;\n        stream_lid_held_samples += length;'), m)),
    ('no clip-clock shift', 'clip clock moved by the hold',
     lambda s, m: (mutate(s, 'gamesfx_first_mix_vblank += stream_lid_pause_duration;', ';'), m)),
    ('stereo eased as one number', 'stereo: left byte eased alone',
     lambda s, m: (mutate(s, 'if (!stream_lid_stereo8) return', 'if (true) return'), m)),
    ('silent without the speaker', 'silent only once heard',
     lambda s, m: (s, mutate(m, 'return held && since >= streamLidLatencyVblanks();', 'return held;'))),
    ('the hold counted in 32 bits', 'four days: the whole hold',
     lambda s, m: (mutate(s, '(u32)(((stream_lid_held_samples - stream_lid_hold_base) * n',
                          '(u32)(((u64)(u32)(stream_lid_held_samples - stream_lid_hold_base) * n'), m)),
]
for name, check, apply in controls:
    s, m = apply(stream_c, lid_methods)
    ok, out = run(s, m, label='lid-audio-nc')
    if ok or ('FAILED ' + check) not in out:
        sys.exit('FAIL: negative control "%s" was not caught by "%s":\n%s' % (name, check, out))
print('PASS: %s; 6 negative controls caught (hard cut, consuming hold, clip clock, stereo, latency, 32-bit hold) (ASan/UBSan)' % report)

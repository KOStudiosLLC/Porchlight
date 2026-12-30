#!/usr/bin/env python3
"""A start chosen while a title's own clip is heard: the theme's music stays away.

It had made room for the clip. When the clip faded for the start the mixer passed the music through at full level, for
about a second, until the card's dive took it: clip, music and the theme's voice stood on each other.

Builds the REAL streamingaudio.c and the REAL gameSfxPauseForLaunch(), gameSfxResumeFromLaunch(), gameSfxMusicBack() and
rampStepFor(), drives the mix one vblank at a time and reads each side's share out of the samples (one side a constant,
the other zero). Checks, for a clip at full gain, one half-way in and one that is just ending:
  1. the start goes on: the music's share only falls from the moment of the press, is 0 within 80 ms and stays 0, also
     after the clip was dropped for the hand-over (resetGameSfxMixer);
  2. the start is refused then: the music comes back to exactly its full share;
  3. the start is called back: the clip stands again, the music is not heard before it does, and both have the shares of
     before, also when that comes while the clip still fades; a clip that was ending is gone and the music is back;
  4. no step: no share moves by more than one ramp step in a sample;
  5. no clip: the music's samples are what they were, bit for bit.
Negative control: the line that asks for it taken out."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import sys
sys.dont_write_bytecode = True
from lid_harness import read, function, mutate, build_and_run, SRC

stream_c = (SRC / 'streamingaudio.c').read_text()
sfx = read('gameSfx.cpp')
code = '\n'.join(function(sfx, s) for s in ('s32 rampStepFor(u32 ms) {', 'void gameSfxMusicBack() {', 'void gameSfxPauseForLaunch() {', 'void gameSfxResumeFromLaunch() {'))
CPP = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "streamingaudio.h"
extern volatile s16 *play_stream_buf, *fill_stream_buf; extern volatile s32 streaming_buf_ptr;
extern "C" u32 themeAudioTicks(void) { return 0; }
extern "C" { volatile u32 vblankCount = 0; }
static int enterCriticalSection() { return 0; } static void leaveCriticalSection(int) {}
#define GAMESFX_FADE_IN_MS 150
static u32 outRate = 32000; static bool launchHeld, launchResuming, launchHadAudio; static s32 launchGain, launchStep;
enum { StIdle, StProbe, StPriming, StPlaying, StFading } state = StPlaying;
static bool featureUsable() { return true; }
u32 gameSfxLatencyVblanks() { return 8; }
@CODE@
static s16 ring[GAMESFX_BUF_LENGTH]; static int fault;
#define NEED(x) do { if (!(x)) { printf("FAULT line %d: %s\n", __LINE__, #x); fault = 1; } } while (0)
static std::vector<s16> run(int vblanks, s16 music, s16 clip) {
    std::vector<s16> all; s16 out[600];
    for (int v = 0; v < vblanks; ++v) {
        ++vblankCount; const int n = 535 + v % 3;
        for (int i = 0; i < STREAMING_BUF_LENGTH; ++i) play_stream_buf[i] = fill_stream_buf[i] = music;
        for (int i = 0; i < GAMESFX_BUF_LENGTH; ++i) ring[i] = clip;
        if (state == StPlaying) gamesfx_fill_ptr = (gamesfx_play_ptr + GAMESFX_BUF_LENGTH - 1) % GAMESFX_BUF_LENGTH;
        on_stream_request(n, out, MM_STREAM_16BIT_MONO); all.insert(all.end(), out, out + n);
    }
    return all;
}
static int worst(const std::vector<s16> &x, int from) { int w = 0; for (int v : x) { w = std::max(w, std::abs(v - from)); from = v; } return w; }
// One story, heard twice: once only the music (FULL, 0), once only the clip (0, FULL).
static std::vector<s16> story(int gain, int target, int back, bool refused, bool music, size_t *mark) {
    const s16 m = music ? 25600 : 0, c = music ? 0 : 25600; std::vector<s16> x; auto add = [&](std::vector<s16> y) { x.insert(x.end(), y.begin(), y.end()); };
    resetGameSfxMixer(); theme_away = 0; launchHeld = launchResuming = false; gamesfx_buf = ring; state = StPlaying;
    gamesfx_gain_fp = gain << 8; gamesfx_gain_target = target << 8; gamesfx_gain_step = rampStepFor(target > gain ? 150 : 80);
    add(run(1, m, c)); mark[0] = x.size(); gameSfxPauseForLaunch(); add(run(back == 2 ? 3 : 30, m, c)); mark[1] = x.size();
    if (back) { gameSfxResumeFromLaunch(); add(run(60, m, c)); mark[2] = x.size(); return x; }
    resetGameSfxMixer(); state = StIdle; launchHeld = false; add(run(150, m, c)); mark[2] = x.size();
    if (refused) { gameSfxMusicBack(); add(run(30, m, c)); }
    return x;
}
int main() {
    static volatile s16 a[STREAMING_BUF_LENGTH], b[STREAMING_BUF_LENGTH]; play_stream_buf = a; fill_stream_buf = b;
    const int one = 25600, step = 100 * 2;     // a share of 1/256 is 100; the ramps move less than one of them in a sample, the rounding one more
    size_t k[3];
    struct { int gain, target; } was[] = {{256, 256}, {90, 256}, {200, 0}};
    for (auto w : was) {
        const bool ending = !w.target;
        auto m = story(w.gain, w.target, 0, true, true, k); const int at = m[k[0] - 1];
        NEED(worst({m.begin() + k[0], m.end()}, at) <= step);
        if (!ending) {
            for (size_t i = k[0]; i < k[2]; ++i) if (m[i] > (i > k[0] ? m[i - 1] : at + step)) { NEED(!"the music rises during the start"); break; }
            for (size_t i = k[0] + 32 * 80 + 600; i < k[2]; ++i) if (m[i]) { NEED(!"the music is heard during the start"); break; }
        }
        NEED(m.back() == one);
        auto c = story(w.gain, w.target, 0, true, false, k); NEED(c[k[1] - 1] == 0 && c.back() == 0);
        for (int back : {1, 2}) {                  // 2: called back before the clip was silent
        auto r = story(w.gain, w.target, back, false, true, k), s = story(w.gain, w.target, back, false, false, k);
        NEED(worst({r.begin() + k[0], r.end()}, r[k[0] - 1]) <= step && worst({s.begin() + k[0], s.end()}, s[k[0] - 1]) <= step);
        NEED(r.back() == (ending ? one : 0) && s.back() == (ending ? 0 : one));
        if (!ending) for (size_t i = k[1]; i < r.size(); ++i) if (r[i] && s[i] < one) { NEED(!"the music is heard before the clip stands again"); break; }
        NEED(!theme_away);
        }
    }
    resetGameSfxMixer(); theme_away = 0; state = StIdle; for (s16 v : {12345, -32768, 32767, -1}) for (s16 y : run(3, v, 0)) NEED(y == v);
    state = StIdle; launchHeld = launchResuming = false; gameSfxPauseForLaunch(); NEED(!theme_away); for (s16 y : run(5, -12345, 0)) NEED(y == -12345);
    return fault;
}
'''
def go(s): return build_and_run(CPP.replace('@CODE@', s), [stream_c], label='away')
ok, out = go(code)
if not ok: sys.exit('FAIL\n' + out)
bad, _ = go(mutate(code, 'theme_away=1;', ''))
if bad: sys.exit('FAIL: the control without the new line was not caught')
print('PASS: the music stays away once a start is chosen from a clip, and comes back only when it is called back or refused; 1 negative control caught (ASan/UBSan)')

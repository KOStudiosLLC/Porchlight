#!/usr/bin/env python3
"""Home's music has a short path for its usual case (homeGuest/menuHome.cpp, homeSoundTickMusic: no clip, no lid, no ending). The program's own function with it and
without it, through the same thousands of refreshes with clips, lids, endings, an empty queue and late frames between them: every pair written, every place kept and
every counter the same. A wrong short path must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import shutil
import subprocess
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source/homeGuest/menuHome.cpp'
text = SRC.read_text()
i = text.index('__attribute__((target("arm"), noinline)) static void homeSoundTickMusic()')
code = text[i:text.index('\n}\n', i) + 3].replace('__attribute__((target("arm"), noinline)) ', '')
a, b = code.index('    if (lid==LidRunning && !clipOn && !away && !page && fade<0) {'), code.index('    for (;i<n;i++) {')
plain = code[:a] + code[b:]
# Run the actual resets made when Home returns from the game. The ring and
# music stream are filled independently below, after those resets.
visit = text.split('void menuHomeAside() {', 1)[1].split('produced = consumed = 0; musicNextBytes = 0;', 1)[1].split('musicAt = musicBase;', 1)[0]

head = (SRC.parents[1] / 'streamingaudio.h').read_text(); h = head.index('static inline s32 theme_part('); part = head[h:head.index('\n}\n', h) + 3].replace('static inline ', '')      # the menu's rule
assert ' part=fraction' in code and ' part=fraction' not in plain and 'constexpr unsigned queueLen = 16384;' in text and 'enum : u8 { LidRunning, LidEaseOut, LidHeld, LidEaseIn };' in text
FIRST = r'''
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using s16 = int16_t; using s32 = int32_t; using u64 = uint64_t;
enum { HV_cursor_stalls, HV_write_errors, HV_underruns, HV_starved, HV_bursts, HV_samples, HV_n };
enum : u8 { LidRunning, LidEaseOut, LidHeld, LidEaseIn };
enum { LidRamp = 700, EndRamp = 16000, GAMESFX_BUF_LENGTH = 2048, GAMESFX_GAIN_FP = 8, GAMESFX_GAIN_ONE = 256, SetLen = 400 };
constexpr unsigned queueLen = 16384;
static s16 ring[GAMESFX_BUF_LENGTH];
static int loudest;
#define STATE int theme_away; s32 theme_away_step, theme_weight_fp; s16 musicQ[queueLen], mixed[1536], lead[2048]; u32 hgVisit[HV_n], nextPair, fraction, produced, consumed, voiceAt, cursorBefore, audioUnderruns, audioBursts, queueLow, lidHeldVb, clipPhase; \
    int lidGain, endGain, clipSample, tailSample; u8 lidState; bool primed, clipSounds, lidAsleep, queueWasFull, gamesfx_drained, s_endRises; void *musicFile, *audioPort; \
    s32 gamesfx_gain_step, gamesfx_gain_target, gamesfx_fill_ptr, gamesfx_play_ptr, gamesfx_gain_fp; u32 gamesfx_stat_consumed, gamesfx_first_mix_vblank, gamesfx_stat_dry, gamesfx_stat_loud; const s16 *gamesfx_buf; u32 sum
static u32 speaker, __hg_vblank_count, vblankCount;
static u32 gameSfxSoundTimer() { return 1100; }
namespace HomePage { struct Music { u32 k; int next() { return s16(++k * 2654435761u >> 16) / 2; } }; static Music *pageMusic; }      // a page with music of its own
'''
BODY = r'''
struct NAME { STATE;
u32 hgWriteMusic(u32 pos, const s16 *samples, u32 count) { if (count) loudest = 0; for (u32 k = 0; k < count; ++k) loudest = std::max(loudest, abs(samples[k])); sum = sum * 31 + pos * 7 + count; for (u32 k = 0; k < count; ++k) sum = sum * 33 + u16(samples[k]); return speaker; }
PART
void reopen() { VISIT }
CODE
};
'''
LAST = r'''
static u32 seed = 5; static int dice() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return int(seed & 0x7FFFFFFF); }      // (rand() is another on every system, and the rare cases came too seldom on a Mac)
static bool again(bool preview) {
    static Short s;
    memset(&s, 0, sizeof s);
    s.musicFile = s.audioPort = ring;
    s.endGain = EndRamp;
    for (auto &v : s.musicQ) v = 6000;
    s.produced = queueLen;
    for (int i = 0; i < 35; ++i) {
        speaker = (speaker + 547) & 8191;
        s.homeSoundTickMusic();
    }
    if (s.endGain || loudest) return false;
    s.reopen();
    s.primed = false;
    s.consumed = 0;
    if (preview) {
        for (auto &v : s.musicQ) v = 0;
        for (auto &v : ring) v = 12000;
        s.gamesfx_buf = ring; s.gamesfx_fill_ptr = 1500;
        s.gamesfx_gain_fp = s.gamesfx_gain_target = GAMESFX_GAIN_ONE << GAMESFX_GAIN_FP;
    }
    s.homeSoundTickMusic();
    return loudest == (preview ? 6000 : 3000) && (!preview || s.gamesfx_stat_consumed);
}
int main() {
    const bool music = again(false), preview = again(true);
    printf("after leaving and reopening Home: music %d, preview %d\n", music, preview);
    if (!music || !preview) return 1;
    speaker = 0;
    static Plain p; static Short s; memset(&p, 0, sizeof p); for (auto &v : ring) v = s16(dice());
    p.nextPair = 96; p.endGain = -1; p.musicFile = p.audioPort = ring; p.gamesfx_buf = ring; for (auto &v : p.musicQ) v = s16(dice());
    static_assert(sizeof p == sizeof s); int usual = 0, away = 0, pages = 0;
    for (int n = 0; n < 40000; ++n) {
        ++vblankCount; ++__hg_vblank_count; speaker = (speaker + (dice() % 40 ? 547 : dice() % 2500)) & 8191;
        if (dice() % 25) p.produced = std::min(p.consumed + queueLen, p.produced + dice() % 420); else p.produced = p.consumed + dice() % 60;       // now and then nearly dry
        const int what = dice() % 200;
        if (what == 0) { p.lidState = LidEaseOut; p.lidGain = LidRamp; } else if (what == 1) { p.lidState = LidEaseIn; p.lidGain = 0; } else if (what == 2) p.lidState = LidRunning;
        else if (what == 3) { p.endGain = EndRamp; p.s_endRises = false; } else if (what < 7) p.endGain = -1; else if (what > 188) p.s_endRises = p.endGain >= 0;      // (turned round on the way into the game: it swells again)
        else if (what == 7) { p.gamesfx_gain_step = 3; p.gamesfx_gain_target = 256 << 8; } else if (what == 8) p.gamesfx_gain_target = 0; else if (what == 9) { p.gamesfx_gain_step = p.gamesfx_gain_fp = 0; }
        else if (what == 10) { p.theme_away = 1; p.theme_away_step = 200; } else if (what < 60 && p.theme_away) p.theme_away = 3;
        const bool clip = p.gamesfx_gain_fp > 0 || p.gamesfx_gain_step > 0, gone = p.theme_away == 2 && !p.theme_weight_fp && !clip; loudest = 0;
        p.gamesfx_fill_ptr = (p.gamesfx_fill_ptr + dice() % 300) % GAMESFX_BUF_LENGTH;
        usual += p.lidState == LidRunning && p.endGain < 0 && !clip && !p.theme_away; away += gone;
        memcpy(&s, &p, sizeof p); HomePage::Music one{u32(n)}, two{u32(n)}; const bool paged = n % 3000 > 2800 && !p.theme_away; pages += paged;
        HomePage::pageMusic = paged ? &one : nullptr; p.homeSoundTickMusic(); HomePage::pageMusic = paged ? &two : nullptr; s.homeSoundTickMusic();
        if (gone && loudest) { printf("music in refresh %d while it is away\n", n); return 1; }
        if (memcmp(&p, &s, sizeof p)) { printf("another sound in refresh %d (sum %s)\n", n, p.sum == s.sum ? "the same" : "another"); return 1; }
    }
    if (usual < 8000 || usual > 38000 || away < 200 || pages < 1000) { printf("the usual case came %d times, the music was away %d times: no test\n", usual, away); return 2; }
    printf("40000 refreshes the same, %d of them the usual case, %d with the music away\n", usual, away); return 0;
}
'''
cxx = shutil.which('c++') or shutil.which('g++') or shutil.which('clang++')
assert cxx, 'no compiler'


def run(short, name, folder, resets=visit):
    s, e = folder / (name + '.cpp'), folder / name
    s.write_text(FIRST + ''.join(BODY.replace('NAME', n).replace('CODE', c.replace('static void', 'void')).replace('PART', part).replace('VISIT', resets) for n, c in (('Plain', plain), ('Short', short))) + LAST)
    r = subprocess.run([cxx, '-std=c++17', '-O2', '-w', str(s), '-o', str(e)], capture_output=True, text=True)
    assert not r.returncode, r.stderr[:2500]
    return subprocess.run([str(e)], capture_output=True, text=True, timeout=300)


with tempfile.TemporaryDirectory(prefix='home-music-mix-') as d:
    d = Path(d)
    r = run(code, 'right', d)
    print('as it is:', r.stdout.strip())
    assert r.returncode == 0
    r = run(code, 'stale_fade', d, '')
    assert r.returncode == 1 and 'music 0, preview 0' in r.stdout, r.stdout
    for n, (what, x, y) in enumerate((
            ('the start that took the music away forgotten', ' && !away && !page && fade<0', ' && !page && fade<0'), ('a page with its own music forgotten', ' && !page && fade<0', ' && fade<0'), ('an ending forgotten', ' && fade<0) {', ') {'), ('a clip forgotten', ' && !clipOn && !away', ' && !away'), ('the lid forgotten', 'if (lid==LidRunning && ', 'if ('),
            ('past the queue', 'while (stop-to>=3 && read!=end) {', 'while (stop-to>=3) {'), ('the rest thrown away', 'fraction=part; ', ''), ('another speed', '*to++=v; part+=16000; }', '*to++=v; part+=16001; }'), ('past its end', 'stop-to>=3', 'stop-to>=0'),
            ('not round the end of what is kept', 'memcpy(lead,mixed+straight,(i-straight)*2);', ''))):
        assert code.count(x) == 1, what
        r = run(code.replace(x, y), 'wrong%d' % n, d)
        print('%s:' % what, r.stdout.strip()[:120])
        assert r.returncode == 1, what + ' is not caught'
print('home_music_mix_test: PASS')

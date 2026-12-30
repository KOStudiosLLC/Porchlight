#!/usr/bin/env python3
"""Home's music is read from the card while the next picture is drawn: a read that is asked for in one pass and taken in a later one
(universal/home_guest/runtime/hgSd.c hgSdPost, homeGuest/menuHome.cpp musicAsk/musicTake). The program's own code runs against a model
of the other processor: it writes rubbish into the buffer when it is asked and the sectors only when it answers. Whatever comes between
(other reads, a thread that wants to leave, a late pass, a file in pieces, the file's end): the queue holds the file's samples in their
order, there is never a second question before the answer, and nobody leaves while one is open. The row's covers ask the same way,
beside it: each gets the answer to its own question, the good one and the bad one. Wrong versions must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
sd = (ROOT / 'universal/home_guest/runtime/hgSd.c').read_text()
home = (ROOT / 'romsel_dsimenutheme/arm9/source/homeGuest/menuHome.cpp').read_text()
def take(text, name):
    m = re.search(r'^(?:extern "C" )?(?:static )?(?:bool|void|int|u32) ' + name + r'\([^\n]*\)\s*\{', text, re.M); assert m, name
    i = text.index('{', m.start()) + 1; n = 1
    while n: n += (text[i] == '{') - (text[i] == '}'); i += 1
    return text[m.start():i]
def const(name):
    m = re.search(r'^constexpr \w+ ' + name + r' = [^\n]*', home, re.M); assert m, name
    return m[0]
service = take(home, 'homeSoundService'); by = service.index('    if (musicBySectors) {')
service = 'void service() {\n' + service[by:service.index('    // Through the file system', by)] + '}\n'
CODE = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include "homeGuestAbi.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32;
#define HGS_SD_READ 9u
#define HGS_SD_COMMIT 10u
#define HGS_SD_UNCERTAIN 99u
enum { HV_sd_requests, HV_sd_lines, HV_sd_peak, HV_move_until, HV_sd_moving, HV_moving_sd_lines };
static u32 hgVisit[16], __hg_vblank_count; static void hgPeak(unsigned, u32) {}
static u32 s_seq, s_settingsUnsafe; static volatile u32 s_busy, s_posted; static u32 s_postedAt, s_postedSectors;
#define HG_SD_ENDS 8u
static volatile struct { u32 number; s32 end; } s_ends[HG_SD_ENDS];
static u32 __hg_sd_requests, __hg_sd_sectors, __hg_sd_errors, __hg_sd_lastStatus, __hg_sd_lines;
static u32 lineNow; 
#define REG_VCOUNT (++lineNow / 7 % 263)
static long wrong; static const char *first = "";
static void bad(const char *what) { if (!wrong++) first = what; }
static u32 some(u32 n) { return u32(rand()) % n; }
// ---- the other processor ----
static HomeGuestSd box; static u8 *asked; static u8 *lastBuffer; static u32 inWork; static int left; static bool cardOut; static bool open_;
static std::vector<u8> card;
static bool postedIn(); static bool hgSdBusy();
static bool leaveWanted, left_; static int locked;
static void leaveThread() {          // comes between any two steps of the first one, unless interrupts are off
    static bool inside;               // (it looks at the answer itself, and does not come between its own steps)
    if (inside || locked || !leaveWanted) return;
    inside = true;
    if (!hgSdBusy()) { if (open_) bad("left with a read under way"); left_ = true; }
    inside = false;
}
static void work() {
    if (!open_ || --left > 0) return;
    const bool no = inWork >= 3200 ? inWork >= 3600 : cardOut;      // from 3200 on lie the covers, from 3600 on those that cannot be read
    if (!no) memcpy(asked, card.data() + inWork * 512, box.req.count * 512);
    box.rep.status = no ? HGA_SD_IO_ERROR : HGA_SD_OK; box.rep.sectors = box.req.count; box.rep.seq = box.req.seq; open_ = false;
}
static long waits;                    // looks at the answer since the last question or answer
static void armDCacheFlush(void *p, unsigned) {
    if (p != (void *)&box.req) { lastBuffer = static_cast<u8 *>(p); return; }
    static u32 seen;
    if (box.req.seq == seen) return;
    seen = box.req.seq;
    if (open_) bad("a second question before the answer");
    waits = 0; open_ = true; asked = lastBuffer; inWork = box.req.sector; left = 1 + some(40);
    for (u32 i = 0; i < box.req.count * 512; ++i) asked[i] = u8(0xA5 + i);
}
static void armDCacheInvalidate(void *, unsigned) {
    const bool was = open_; work(); if (was != open_) waits = 0;
    if (++waits > 3000000) { puts("it waits for ever"); fflush(stdout); _Exit(1); }      // (an answer that was lost: the console would stand still)
    leaveThread();
}
static u32 armIrqLockByPsr() { ++locked; return 0; }
static void armIrqUnlockByPsr(u32) { --locked; }
static volatile HomeGuestSd *mailbox() { return &box; }
static bool insideLent(u32, u32) { return true; }
static void hgLeaveIfSafe() {}
static void hgSdFinish(); static bool hgSdPostOpen();
''' + '\n'.join(take(sd, n) for n in ('hgSdBusy', 'postedIn', 'hgSdFinish', 'hgSdPostOpen', 'hgSdPost', 'hgSdPosted', 'requestOp')) + r'''
static bool hgSdReadSectors(u32 sector, u32 count, void *buffer) { return requestOp(HGA_SD_READ, sector, count, buffer); }
// ---- the music ----
struct CardRunSpan { u32 lba, sectors; };
struct CardRun { bool armed; int runCount; CardRunSpan run[8]; };
static void cardRunDisarm(CardRun *r) { r->armed = false; }
struct FILE_ {}; static FILE_ theFile, *musicFile = &theFile; static void *audioPort = &box; static bool failed;
#define fseek(f, at, how) (failed = true, 0)
#define fclose(f) ((void)0)
static long musicBase;
namespace HomePage { struct Music { void fill() {} }; static Music *pageMusic; }      // no page with music of its own is open
''' + '\n'.join(const(n) for n in ('queueLen', 'MusicBite', 'MusicAhead')) + r'''
alignas(32) static s16 musicQ[queueLen]; static volatile u32 produced, consumed; static CardRun musicRun; static u32 musicAt, musicEnd;
alignas(32) static u8 musicNext[MusicAhead * 512]; static u32 musicNextBytes, musicNextRead; static bool musicFeeding, musicBySectors;
''' + take(home, 'musicPlace') + take(home, 'musicAsk') + take(home, 'musicTake') + take(home, 'musicFeedSectors') + take(home, 'homeSoundCardHook') + service + r'''
int main() {
    srand(1); card.assign(4000 * 512, 0); for (auto &b : card) b = u8(rand() >> 7);
    long asksAll = 0, took = 0, dry = 0, fellBack = 0, covers = 0, spoiled = 0, forgotten = 0;
    for (int run = 0; run < 400 && !wrong; ++run) {
        srand(run);
        const u32 sectors = 60 + some(200); musicBase = run % 3 ? 0 : 44; musicEnd = (sectors * 512 - some(500)) & ~1u;
        musicRun = {}; musicRun.armed = true; std::vector<u8> file;
        for (u32 have = 0, at = 100; have < sectors;) {
            const u32 n = musicRun.runCount == 7 ? sectors - have : std::min(sectors - have, 1 + some(60));
            musicRun.run[musicRun.runCount++] = {at, n}; file.insert(file.end(), card.begin() + at * 512, card.begin() + (at + n) * 512); have += n; at += n + 1 + some(300);
        }
        const auto sample = [&](u32 i) { const u32 n = (musicEnd - musicBase) / 2; s16 v; memcpy(&v, &file[musicBase + i % n * 2], 2); return v; };
        produced = consumed = 0; musicNextBytes = 0; musicBySectors = true; musicFeeding = false; failed = false; cardOut = false; leaveWanted = left_ = false; open_ = false;
        musicAt = musicBase + 4096; for (u32 i = 0; i < 2048; ++i) musicQ[i] = sample(i); produced = 2048;
        const int errorAt = run % 5 == 4 ? int(some(300)) : -1, leaveAt = run % 4 == 1 ? int(some(400)) : -1; alignas(32) static u8 other[512 * 16];
        alignas(32) static u8 cover[512 * 37]; u32 coverIs = 0, coverAt = 0; int coverLate = 0; bool flooded = false;
        const u32 slow = some(3) ? 1100 : 6000;
        for (int pass = 0; pass < 400 && !wrong; ++pass) {
            if (pass == errorAt) cardOut = true;
            if (pass == leaveAt) leaveWanted = true;
            const u32 before = musicNextBytes; service(); if (!before && musicNextBytes) ++asksAll; if (before && !musicNextBytes) ++took;
            if (failed || !musicBySectors) { ++fellBack; if (!cardOut) bad("given up without a card error"); break; }
            // a cover: asked for when nothing is on its way, taken some passes later or after a wait
            if (coverIs && --coverLate <= 0) {
                const int how = hgSdPosted(coverIs, !some(4));
                if (how) {
                    if (how != (coverAt >= 3600 ? -1 : 1)) bad("a cover got another read's answer");
                    if (how > 0 && memcmp(cover, card.data() + coverAt * 512, sizeof cover)) bad("a cover is not whole");
                    ++(how > 0 ? covers : spoiled); coverIs = 0;
                } else if (!open_) bad("a cover that is in is said to be on its way");
            }
            if (!coverIs && !hgSdPostOpen() && !some(2)) { coverAt = 3200 + some(760); if (!(coverIs = hgSdPost(coverAt, 37, cover))) bad("a cover is not asked for"); coverLate = some(5); }
            for (u32 i = 0, n = some(60); i < n; ++i) work();               // a picture is drawn
            if (pass >= 200 && !flooded && coverIs && !musicNextBytes) {      // one that was asked for long ago is not said to be on its way for ever (nine at once: not while the music's own waits to be taken)
                flooded = true;
                const u32 old = coverIs; coverIs = 0;
                for (int i = 0; i < 9; ++i) { hgSdPost(3200, 1, cover); hgSdFinish(); }
                if (hgSdPosted(old, false) != -1) bad("a read long gone is still answered for"); else ++forgotten;
            }
            leaveThread(); if (left_) break;
            for (u32 n = some(3); n--;) {                                      // something else is read
                homeSoundCardHook(); const u32 at = some(3000), c = 1 + some(16);
                if (requestOp(HGA_SD_READ, at, c, other) && memcmp(other, card.data() + at * 512, c * 512)) bad("another read got the wrong sectors");
                if (left_) break;
            }
            if (left_) break;
            for (u32 n = some(slow); n--;) {                                  // the speaker
                if (consumed == produced) { ++dry; break; }
                if (musicQ[consumed & (queueLen - 1)] != sample(consumed)) { bad("a wrong sample"); break; }
                consumed = consumed + 1;
            }
            if (produced - consumed > queueLen) bad("written over what is still to be played");
        }
        while (open_) work();
        postedIn(); if (hgSdPosted(0, true) != -1) bad("no read has an answer");
    }
    printf("%ld asked for ahead, %ld taken later, %ld covers beside it, %ld that could not be read, %ld long gone, the queue dry %ld times, %ld on through the file system; wrong %ld %s\n", asksAll, took, covers, spoiled, forgotten, dry, fellBack, wrong, first);
    if (!wrong && (asksAll < 5000 || !fellBack || covers < 5000 || spoiled < 5000 || !forgotten)) { puts("the way is not walked"); return 2; }
    return wrong ? 1 : 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    def run(text, name):
        p = Path(d) / (name + '.cpp'); p.write_text(text)
        c = subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-I', str(ROOT / 'universal/include'), '-I', str(ROOT / 'universal/home_guest/include'), str(p), '-o', str(p.with_suffix(''))], capture_output=True, text=True)
        assert not c.returncode, c.stderr[-3000:]
        return subprocess.run([str(p.with_suffix(''))], capture_output=True, text=True, timeout=120)
    r = run(CODE, 'right'); print(r.stdout.strip()); assert r.returncode == 0, 'the music ahead is wrong (it ended with %d): %s' % (r.returncode, r.stdout.strip())
    WRONG = (('another request does not wait', '{ __hg_sd_lastStatus = HGA_SD_IO_ERROR; return false; }\n\thgSdFinish();', '{ __hg_sd_lastStatus = HGA_SD_IO_ERROR; return false; }'),
             ('the feeder does not take it first', '    musicTake(true);\n', ''),
             ('leaving does not see it', ' || !postedIn();', ';'),
             ('taken before it is in', '    if (!how) return false;\n', ''),
             ("the last read's end is everybody's", 'if (s_ends[i].number == number) return s_ends[i].end;', 'if (i == s_postedAt) return s_ends[i].end;'),
             ('a number long gone counts as on its way', 'return -1;                                        // so long ago', 'return 0;                                        // so long ago'),
             ("not round the queue's end", 'memcpy(musicQ,musicNext+first*2,(n-first)*2);', ''),
             ("the file's end is read past", '(musicEnd-musicAt)>>9', '9999u'))
    for i, (what, a, b) in enumerate(WRONG):
        assert CODE.count(a) == 1, (CODE.count(a), a)
        w = run(CODE.replace(a, b), 'wrong%d' % i); print('  %s: %s' % (what, w.stdout.strip()[-60:] or w.returncode)); assert w.returncode == 1, 'not seen: %s (it ended with %d)' % (what, w.returncode)
# There is one mailbox: whoever asks in it lets a read under way end first, or that read's answer is gone and Home waits for it without end
# (the brightness did not, and Home stood still at the first LEFT that met a read).
def hasty(text):
    out = []
    for m in re.finditer(r'^[\w ]+?\**(\w+)\([^;{}]*\)\n\{\n(.*?)^\}', text, re.M | re.S):
        at = m[2].find('sd->req.op =')
        if at >= 0 and 'hgSdFinish();' not in m[2][:at]: out.append(m[1])
    return out
ASKS = len(re.findall(r'sd->req\.op =', sd)); assert ASKS >= 4, 'the requests are written another way now'
assert not hasty(sd), 'asks while a read may be under way: ' + ', '.join(hasty(sd))
for wrong in re.finditer(r'\thgSdFinish\(\);\n(?=(?:(?!^\}).*\n)*?\tsd->req\.op =)', sd, re.M):
    assert len(hasty(sd[:wrong.start()] + sd[wrong.end():])) == 1, 'a request that does not wait is not seen'
    ASKS -= 1
assert ASKS == 0, 'a request was not tried without its wait'
print('PASS: the music that is read ahead (400 runs, eight wrong versions caught), and every request lets a read under way end first')

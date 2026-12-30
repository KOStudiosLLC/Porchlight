#!/usr/bin/env python3
"""A clip's way in and out in Home without a layer (graphics/clipFade.cpp, HOME_GUEST_HW), with the beam. The program's own code runs on a model of the
sprites' memory: every row the beam shows is taken from what lies there at that moment. Whatever page stands, whenever the handler begins and however
long the row's drawing takes: no row of blocks that are not made yet, every picture whole (one strength), the clip only ever gets less, the stage at
the end. Wrong versions must be caught.
And in Details: a clip that goes onto its box while that is drawn under it, and two pictures of the stage, one over into the other in its place. Every
refresh shows a whole picture, one of those there are for it (place and strength), never what is half drawn, and the new stage at the end."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'
fade = (SRC / 'graphics/clipFade.cpp').read_text()
home = fade[fade.index('#elif defined(HOME_GUEST_HW)') + len('#elif defined(HOME_GUEST_HW)'):fade.rindex('#endif')]
home = re.sub(r'#include [^\n]*\n', '', home).replace('extern volatile u32 vblankCount;', '')
sprites, head = (SRC / 'graphics/topSprites.cpp').read_text(), (SRC / 'graphics/topSprites.h').read_text()


def take(text, start):
    i = text.index(start)
    return text[i:text.index('\n}\n', i) + 3]


slot = take(sprites, 'constexpr u32 clipSlot(').replace('bool clipShown;\nint clipPage;\n', '')
assert '((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128' in head
# A clip that began while the last one left comes without the mixer. What the screen gets of its colours, its way out gets too.
assert 'topClipPalette(' not in (SRC / 'gamePreview.cpp').read_text()
FIRST = r'''
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "previewMotion.h"
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t;
typedef u32 __attribute__((may_alias)) word;
alignas(4) static u8 memory[0x20000];
static const uintptr_t ObjBase = reinterpret_cast<uintptr_t>(memory);
constexpr int TopOams = 12;
volatile u32 vblankCount;
static u16 BG_PALETTE_SUB[256], stage[256 * 192], colour[256], picture[192][256];
static bool clipShown, halfDrawn; static int clipPage;
static double now;                     // lines since the start; the picture is lines 0-191 of 263
static double perRow = 0.7;            // what a row of the mix takes
static long shownTo;                   // the first line the beam has not shown yet
static void frameDone();
static u32 dice = 11; static int rnd() { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return int(dice >> 1); }      // the same cases on every machine
''' + slot + r'''
static const u16 *paletteNow = colour;
static void beam() {
    for (; shownTo < long(now); ++shownTo) {
        const int y = shownTo % 263;
        if (y < 192) for (int bx = 0; bx < 4; ++bx) {
            if (!clipShown) { memcpy(picture[y] + bx * 64, memory + 0x4000 + ((y >> 6) * 4 + bx) * 0x2000 + (y & 63) * 128, 128); continue; }
            const u8 *s = memory + clipSlot(clipPage, (y >> 6) * 4 + bx) + ((y & 63) >> 3) * 512 + (y & 7) * 8;
            for (int x = 0; x < 64; ++x) picture[y][bx * 64 + x] = paletteNow[s[(x >> 3) * 64 + (x & 7)]] | 0x8000;
        }
        if (y == 192) frameDone();
    }
}
static void spend(double lines) { now += lines; beam(); }
static int beamLine() { beam(); return int(long(now) % 263); }
#define REG_VCOUNT beamLine()
static inline volatile u32 *topRow(int x, int y) {
    if (x == 0) spend(perRow);
    return reinterpret_cast<volatile u32 *>(memory + 0x4000 + ((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128);
}
static int topClipShown() { return clipPage; }
static void armCopyMem32(void *to, const void *from, u32 n) { memcpy(to, from, n); }
static int enterCriticalSection() { return 0; } static void leaveCriticalSection(int) {}
static u32 drawnSeq;
struct ThemeTextures { static const u16 *bgSubStands() { return stage; } static bool stageHalfDrawn() { return halfDrawn; } bool bgSubDeferred() { return halfDrawn; }
    static bool bgSubLocked() { return false; } static bool bgSubCommitQueued() { return false; } static u32 bgSubCommitSeqPending() { return drawnSeq; } static u32 bgSubCommitSeqDone() { return drawnSeq; } };
alignas(4) static u8 shared[256 * 192 * 2]; static int sharedIs;
namespace HomeRoom { enum Of { Nobody, Clip, Case, Page, Reader, Stage }; static void *take(Of who) { if (sharedIs) return nullptr; sharedIs = who; return shared; } static void give(Of who) { if (sharedIs == who) sharedIs = 0; } }
constexpr unsigned ClipFadeFront = 182; static void swiWaitForVBlank() {}
static ThemeTextures &tex() { static ThemeTextures t; return t; }
static bool homeClipLayerMay() { return false; } static bool homeClipLayerBuild(int, const u16 *) { return false; }
static void homeClipLayerShow(unsigned) {} static void homeClipLayerOnto(const ClipOnto::At &, unsigned) {} static void homeClipLayerOff() {} static const u16 *homeClipLayerText() { return nullptr; }
static bool landedSeen; void gamePreviewClipLanded() { landedSeen = true; }
static void topClipPalette(const u16 *) {}
static void topClipShow(int page) { beam(); clipPage = page; clipShown = true; }
static void topClipOff(u16) { beam(); clipShown = false; }
static void topPut(const u16 *src, int y0, int rows) { for (int y = y0; y < y0 + rows; ++y) for (int x = 0; x < 256; x += 64) { if (!x) spend(0.2 - perRow); memcpy((void *)topRow(x, y), src + (y - y0) * 256 + x, 128); } }
void clipFadeDrop(); void clipFadeStep(); void clipFadeTop(); void clipFadeVBlank(); bool clipFadeIn(const u8 *); bool clipFadeOut(const u8 *, u8 *, bool = false); bool clipFadeBusy(); bool clipFadeLanded();
bool clipFadeWaits(); void clipFadeOnBox(unsigned); void clipFadeNoBox(bool = true); bool clipFadeFront(u16 *); bool clipFadeStage(bool = false); PreviewMotion::Grows *clipFadeGrows(); void clipFadeGrowsOn(); bool clipFadeLeaving(); void clipFadeRoomBack(); int clipFadeShrunk(); bool clipFadeDue();
void clipFadeColours(const u16 *); void clipFadeStands(const u16 *); void clipFadeOutGoesOn();
''' + take(sprites, '__attribute__((target("arm"), optimize("O2"))) void topClipRow(') + take(sprites, '__attribute__((target("arm"), optimize("O2"))) void topClipRows(') + take(sprites, '__attribute__((target("arm"), optimize("O2"))) void topClipWrite(')
LAST = r'''
static std::vector<u16> want[34];      // the picture at every strength; 33 = the clip itself
static u8 clip[256 * 192];
static std::vector<int> seen; static bool strict; static const char *fault; static int rowAt;
static void shown(); static void boxShown(); static bool details, boxGrows;
static void frameDone() {
    if (boxGrows) { boxShown(); return; }
    if (details) { shown(); return; }
    int same = -1;
    for (int k = 33; k >= 0 && same < 0; --k) if (!memcmp(picture, want[k].data(), sizeof picture)) same = k;
    if (same < 0) {
        if (strict && !fault) fault = "a picture that is not whole";
        for (int y = 0; y < 192; ++y) {
            bool any = false;
            for (int k = 0; k < 34 && !any; ++k) any = !memcmp(picture[y], want[k].data() + y * 256, 512);
            if (!any) { fault = "a row of blocks not made yet"; rowAt = y; return; }
        }
        return;
    }
    if (seen.empty() || seen.back() != same) seen.push_back(same);
}
// What Details shows: `now` the clip in some place and strength on the stage as it is, or the stage's two pictures in some strength.
static u16 stageWas[256 * 192], one[256 * 192]; static bool overOnly, boxDrawn; static int ageSeen, meltSeen; static std::vector<int> ways;
static void shown() {
    if (fault || !strict) return;
    static u32 room[256]; int age = -1, melt = -1;
    const auto is = [&](const u16 *what) { return !memcmp(picture, what, sizeof picture); };
    const auto on = [&](const u16 *ground, int a, unsigned mine) {
        PreviewMotion::placed(ground, [](int r) { return static_cast<const u8 *>(clip) + ((3 * r + 1) >> 1) * 256; }, colour, ClipOnto::at(a), mine, room, 0, 192, 0, 256, [](int x, int y, const u32 *dots) { memcpy(one + y * 256 + x, dots, 128); });
        return is(one);
    };
    if (overOnly) {
        for (int m = 0; m <= ClipOnto::Melts && melt < 0; ++m) {
            memcpy(one, stageWas, sizeof one);
            for (int y = 20; y < 192; ++y) if (memcmp(stageWas + y * 256, stage + y * 256, 512)) PreviewMotion::meltWords(reinterpret_cast<u32 *>(one + y * 256), reinterpret_cast<const u32 *>(stageWas + y * 256), reinterpret_cast<const u32 *>(stage + y * 256), 128, ClipOnto::melted(m), 0x03E07C1F);
            if (is(one)) melt = m;
        }
        if (melt < 0 && is(stageWas)) melt = 0;
        if (melt < 0 && is(stage)) melt = ClipOnto::Melts;
        age = 0;
    } else {
        for (int a = 0; a <= ClipOnto::Shrinks && age < 0; ++a) for (const u16 *g : {stageWas, stage}) if (on(g, a, 32)) { age = a; melt = 0; break; }
        for (int a = ClipOnto::Before; a <= ClipOnto::Shrinks && age < 0; ++a) for (int m = 1; m < ClipOnto::Melts && age < 0; ++m) if (on(stage, a, (ClipOnto::melted(m) + 1) / 2 * 2)) { age = a; melt = m; }
        if (age < 0 && is(want[33].data())) age = melt = 0;        // the clip itself
        if (age < 0 && is(stage)) { age = ClipOnto::Shrinks; melt = ClipOnto::Melts; }
    }
    if (age < 0 || melt < 0) { fault = "not one of its pictures"; for (int y = 0; y < 192; ++y) if (memcmp(picture[y], one + y * 256, 512)) { rowAt = y; break; } return; }
    if (melt && !boxDrawn) fault = "over into a box that is not drawn";
    if (age < ageSeen || melt < meltSeen) fault = "it goes back";
    ageSeen = age; meltSeen = melt; ways.push_back(age * 100 + melt);
}
// A box that becomes its clip: the stage with that box in one of its places, the clip in a wider and wider middle, or the clip.
static PreviewMotion::Grows boxIs; static bool sinks, onlyStage; constexpr int GrowsAll = PreviewMotion::Grows::Steps + 8;
static void boxShown() {
    if (fault || !strict) return;
    if (onlyStage) { if (memcmp(picture, stage, sizeof picture)) fault = "out of a stage with another box in it"; return; }
    static u32 room[256]; int age = -1;
    const auto put = [](int x, int y, const u32 *dots) { memcpy(one + y * 256 + x, dots, 128); };
    const auto of = [](int r) { return static_cast<const u8 *>(clip) + ((3 * r + 1) >> 1) * 256; };
    if (!memcmp(picture, stage, sizeof picture)) age = 0;
    if (age < 0 && !memcmp(picture, want[33].data(), sizeof picture)) age = GrowsAll;
    for (int a = 1; a <= GrowsAll && age < 0; ++a) {
        memcpy(one, stage, sizeof one);
        if (a <= PreviewMotion::Grows::Steps) PreviewMotion::grown(stage, of, colour, boxIs, a, ClipFadeFront, false, put);
        else { const float t = (a - PreviewMotion::Grows::Steps) / 8.f; auto at = PreviewMotion::layerLies(32); at.left = 37 - int(37 * t * t * (3 - 2 * t)); at.right = 256 - at.left; PreviewMotion::placed(stage, of, colour, at, 32, room, 0, 192, 0, 256, put); }
        if (!memcmp(picture, one, sizeof picture)) age = a;
    }
    if (age < 0) { fault = "not one of its pictures"; rowAt = -1; return; }
    if (!sinks && age < ageSeen) fault = "it goes back";
    if (sinks && age > ageSeen) fault = "it comes on";
    ageSeen = age; ways.push_back(age);
}
static double nextBlank() { const long f = long(now) / 263; return f * 263 + 192 > now ? f * 263 + 192 : (f + 1) * 263 + 192; }
static u8 spare[128 * 256]; static u16 other[256];
static bool handler(double before, double after) {      // from the blank on; false: it ran into the next one
    const double end = nextBlank();
    vblankCount = vblankCount + 1;
    spend(1); clipFadeStep(); spend(before);
    if (clipFadeBusy()) clipFadeTop();
    spend(after); clipFadeVBlank();
    if (now >= end) return false;
    now = end; beam(); return true;
}
static double some(double most) { return most * (rnd() & 0x3FF) / 0x3FF; }
int main(int n, char **with) {
    const int runs = n > 1 ? atoi(with[1]) : 3000; if (n > 2) dice = atoi(with[2]);
    for (auto &v : stage) v = rnd() | 0x8000; for (auto &v : colour) v = rnd() | 0x8000; for (auto &v : clip) v = rnd() >> 5;
    for (int k = 0; k < 33; ++k) {
        std::vector<u32> table(256); want[k].resize(256 * 192); u16 *w = want[k].data();
        PreviewMotion::layer(stage, [](int r) { return static_cast<const u8 *>(clip) + ((3 * r + 1) >> 1) * 256; }, colour, k, table.data(), 0, 192, [w](int x, int y, const u32 *dots) { memcpy(w + y * 256 + x, dots, 128); });
    }
    want[33].resize(256 * 192); for (int i = 0; i < 256 * 192; ++i) want[33][i] = colour[clip[i]];
    for (int run = 0; run < runs; ++run) {
        const int page = run / 6 & 1, way = run % 6;        // way 4: called away while it comes; 5: with a row that takes too long
        perRow = 0.2 + some(0.75); strict = way != 5; fault = nullptr; seen.clear();
        now = 263.0 * 4 + 192; shownTo = long(now) + 1; vblankCount = 100;      // (the picture that ends here is the last run's)
        for (auto &b : memory) b = rnd() >> 3;
        halfDrawn = false; clipShown = false;
        const auto load = [&] { return way == 5 ? some(300) : some(way == 0 ? 4 : 120); };
        memset(other, 0x55, sizeof other); clipFadeColours(way == 4 ? colour : other);      // the next clip's may be read already
        if (way == 4) {
            for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; x += 64) memcpy(memory + 0x4000 + ((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128, stage + y * 256 + x, 128);
            clipFadeIn(clip);
            for (int n = 2 + rnd() % 14; n > 0; --n) handler(some(6), some(60));
            const bool whole = clipFadeLanded();
            seen.clear();
            if (whole) clipFadeOut(clip, spare); else clipFadeOut(nullptr, spare);
        } else {
            clipFadeStands(colour); topClipWrite(page, clip, 0, 12); topClipShow(page);      // as in gamePreviewVBlank
            clipFadeOut(clip, spare, way == 3);
        }
        for (int n = 0; n < 40 && clipFadeBusy(); ++n) {
            if (way == 3 && n == 5) clipFadeOutGoesOn();
            if (way == 2) halfDrawn = (rnd() & 7) == 0;
            handler(some(6), load());
        }
        halfDrawn = false;
        if (clipFadeBusy()) fault = "it does not end";
        const double end = nextBlank(); now = end + 2; beam(); strict = true; now = end + 265; beam();      // the one it ended in, and a whole one
        if (!fault && seen.back() != 0 && seen.back() != 1) fault = "the stage is not there at the end";
        if (way != 2 && way != 5) for (size_t i = 1; i < seen.size(); ++i) if (seen[i] > seen[i - 1] && !fault) fault = "the clip gets more again";
        if (way < 2 && seen.size() < 5 && !fault) fault = "too few pictures";
        if (fault) { printf("run %d, page %d, way %d: %s (row %d); strengths", run, page, way, fault, rowAt); for (int s : seen) printf(" %d", s); printf("\n"); return 1; }
    }
    // Details: ways 0 and 1, the clip onto its box, which is drawn meanwhile (1: there is none, or it takes longer than the clip); 2 and 3: the picture of a paused game over into it.
    details = true;
    for (int run = 0; run < runs / 10; ++run) {
        const int way = run & 3, page = run >> 2 & 1; overOnly = way > 1; perRow = 0.2 + some(0.35); strict = false; fault = nullptr; ways.clear(); ageSeen = meltSeen = 0; boxDrawn = false; sharedIs = 0;
        now = 263.0 * 4 + 192; shownTo = long(now) + 1; vblankCount = 100; halfDrawn = false; clipFadeDrop();
        memcpy(stageWas, stage, sizeof stage);
        clipFadeColours(colour); clipFadeStands(colour);
        if (!overOnly) { topClipWrite(page, clip, 0, 12); topClipShow(page); clipFadeOut(clip, spare, true); handler(2, 2); handler(2, 2); }
        else { clipShown = false; topPut(stage, 0, 192); }
        now = nextBlank() + 2; beam(); strict = true;
        static u16 front[128 * 128];
        if (overOnly ? !clipFadeStage() : !clipFadeFront(front)) { printf("run %d, way %d: it does not begin\n", run, way); return 1; }
        if (overOnly && clipFadeStage()) { printf("twice\n"); return 1; }
        clipFadeOutGoesOn();                                     // (whoever let the clip go on would take it away from its box)
        const bool none = way == 1 && run % 3 == 0, late = way == 3 && run % 3 == 0;      // late: it is being drawn just when nobody would wait any longer
        const int begins = late ? ClipOnto::Patience - 6 : 1 + rnd() % 8, ends = late ? begins + 20 : begins + 1 + rnd() % (way & 1 ? 60 : 6);
        int n = 0, whole = 0;
        for (; n < 200 && clipFadeBusy(); ++n) {
            if (n == begins && !none) { halfDrawn = true; if (overOnly) for (int y = 30; y < 90; ++y) for (int x = 60; x < 200; ++x) stage[y * 256 + x] = rnd() | 0x8000; }
            if (n == ends && !none) {                            // the box, drawn in one go between two pictures; what it covers is new
                for (int y = 30; y < 160; ++y) for (int x = 60 + y % 7; x < 200; ++x) stage[y * 256 + x] = rnd() | 0x8000;
                halfDrawn = false; ++drawnSeq; boxDrawn = true; clipFadeOnBox(drawnSeq); whole = n;
            }
            if (n == ends && none) { boxDrawn = true; if (run % 2) clipFadeNoBox(); }      // or nobody says anything: it ends by itself
            if (clipFadeDue() && !clipFadeBusy()) fault = "a commit would come between";
            handler(some(4), some(20));
        }
        const double end = nextBlank(); now = end + 2; beam(); clipFadeRoomBack();
        if (!fault && sharedIs) fault = "the room is not given back";
        if (!fault && n >= 200) fault = "it does not end";
        if (!fault && memcmp(picture, stage, sizeof stage)) fault = "the stage is not there at the end";
        if (!fault && !none && (ways.empty() || ways.size() < size_t(ClipOnto::Melts))) fault = "too few pictures";
        if (!fault && !none && way != 1 && n > std::max(whole, int(ClipOnto::Before)) + ClipOnto::Melts + 6) fault = "it takes too long";
        if (fault) { printf("Details %d, way %d: %s (row %d) after %d; seen", run, way, fault, rowAt, n); for (int w : ways) printf(" %d", w); printf("\n"); return 1; }
    }
    // The box that stands becomes the clip that comes; and every other time a key sends it back on the way, sometimes with another box in the stage by then.
    boxGrows = true;
    for (int run = 0; run < runs / 10; ++run) {
        const bool back = run & 1, other = run % 6 == 5; perRow = 0.2 + some(0.35); strict = sinks = onlyStage = false; fault = nullptr; ways.clear(); ageSeen = 0;
        now = 263.0 * 4 + 192; shownTo = long(now) + 1; vblankCount = 100; halfDrawn = false; clipFadeDrop(); clipShown = false; topPut(stage, 0, 192);
        clipFadeColours(colour); clipFadeIn(clip);
        auto *g = clipFadeGrows(); if (!g) { printf("no box\n"); return 1; }
        const int slant = rnd() % 5, narrow = rnd() % 30;
        boxIs.y0 = 30 + rnd() % 5; boxIs.y1 = 153; boxIs.top = boxIs.y0 + 3; boxIs.bottom = 150; boxIs.x = (77 + 190 - narrow) * 8; boxIs.y = (boxIs.top + boxIs.bottom) * 8; boxIs.wide = (190 - narrow - 77) * 16;
        for (int y = 0; y < 192; ++y) { const bool in = y >= boxIs.y0 && y < boxIs.y1, front = y >= boxIs.top && y < boxIs.bottom; boxIs.left[y] = in ? 65 + y * slant / 64 : 0; boxIs.right[y] = in ? 192 - narrow - y * slant / 64 : 0; boxIs.a[y] = front ? 77 + y * slant / 64 : 0; boxIs.b[y] = front ? 190 - narrow - y * slant / 64 : 0; }
        *g = boxIs; clipFadeGrowsOn(); if (clipFadeGrows()) { printf("twice\n"); return 1; }
        now = nextBlank() + 2; beam(); strict = true;
        const int turns = back ? 3 + rnd() % 16 : 999; int n = 0;
        for (; n < 90 && (clipFadeBusy() || n < 2); ++n) {
            if (n == turns + 1) sinks = true;      // (what the last blank made is still to be seen)
            if (n == turns) { if (!clipFadeOut(nullptr, spare) || !clipFadeLeaving()) fault = "it does not go back"; }
            if (other && n == turns + 2) { strict = false; for (int y = 30; y < 160; ++y) for (int x = 60; x < 200; ++x) stage[y * 256 + x] = rnd() | 0x8000; ++drawnSeq; }
            if (run % 5 == 4 && n == 11) vblankCount = vblankCount + 1;      // a row that took too long: one is left out
            if (other && n == turns + 3) strict = onlyStage = true;
            handler(some(4), some(20));
        }
        sinks = back; now = nextBlank() + 2; beam();
        if (!fault && n >= 90) fault = "it does not end";
        if (!fault && memcmp(picture, back ? stage : want[33].data(), sizeof picture)) fault = back ? "the stage is not there at the end" : "the clip is not there at the end";
        if (!fault && !back && (!clipFadeLanded() || n > GrowsAll + 4)) fault = "it lands late";
        for (int a = 1; !fault && !back && run % 5 != 4 && a <= PreviewMotion::Grows::Steps; ++a) if (std::find(ways.begin(), ways.end(), a) == ways.end()) fault = "a step is left out";
        if (!fault && back && n > turns + GrowsAll / 2 + 4) fault = "it goes back too slowly";
        if (fault) { printf("Box %d%s: %s after %d; seen", run, back ? ", back" : "", fault, n); for (int w : ways) printf(" %d", w); printf("\n"); return 1; }
    }
    printf("%d ways out, every picture whole; %d onto a box, %d out of one\n", runs, runs / 10, runs / 10);
    return 0;
}
'''
cxx = shutil.which('c++') or shutil.which('g++') or shutil.which('clang++')
assert cxx, 'no compiler'


def run(text, name, folder):
    s, e = folder / (name + '.cpp'), folder / name
    s.write_text(FIRST + text + LAST)
    b = subprocess.run([cxx, '-std=c++17', '-O2', '-w', '-I', str(SRC), str(s), '-o', str(e)], capture_output=True, text=True)
    assert not b.returncode, b.stderr[:3000]
    return subprocess.run([str(e)], capture_output=True, text=True, timeout=300)


with tempfile.TemporaryDirectory(prefix='home-clip-bands-') as d:
    d = Path(d)
    r = run(home, 'right', d)
    print('as it is:', r.stdout.strip())
    assert r.returncode == 0
    for n, (what, a, b) in enumerate((
            ('shown before it is made', 'if (line < 192 || ((wait || !ahead) && !(made & overPage()))) return;', 'if (wait && !(made & overPage())) return;'),
            ('a clip that stands on half written over', 'if (line < 192 || ((wait || !ahead) && !(made & overPage()))) return;', 'if (wait || !ahead) return;'),
            ('gone although it could stand', 'if (line < 192 || ((wait || !ahead) && !(made & overPage()))) return;', 'if ((wait || !ahead) && !made) return;'),
            ('a band under the beam', 'line >= (b + 1) * BandRows', 'line >= b * BandRows - 40'),
            ('page 0 written over', 'return below || (b * BandRows < 64', 'return below || (b * BandRows < 128'),
            ('page 1 written over', 'return !below || (line >= 128', 'return !below || (line >= 32'),
            ('a band forgotten', 'made |= 1u << b;', 'made |= 3u << b;'),
            ('a picture left in two strengths', '(wait && !made)', 'wait'),
            ('over before the box is drawn', 'if (due(since) && !half) {', 'if (since > 6) {'),
            ('nobody looks whether the stage has changed', 'seq != stageSeq && !half', 'false'),
            ('what it leaves is not made again', 'anew ? 0 : was.top, anew ? 192 : was.bottom', 'anew ? 0 : at.top, anew ? 192 : at.bottom'),
            ('a stage half drawn is mixed', '(ThemeTextures::stageHalfDrawn() && since < 2 * u32(ClipOnto::Patience))', 'false'),
            ('a clip told to go on', 'if (promised) { leaveCriticalSection(irq); return; }', ''),
            ('a box that goes back leaves its place as it was', 'ClipFadeFront, phase == Sinks, put)', 'ClipFadeFront, false, put)'),
            ('another box in the stage is taken for it', 'ThemeTextures::bgSubCommitSeqPending() == boxSeq && ', ''),
            ('a refresh left out, and with it the middle', 'if (!middle) {', 'if (open == 1) {'),
            ('the room kept', 'before = nullptr; HomeRoom::give(HomeRoom::Stage);', ''),
            ('the colours of the clip before', '{ armCopyMem32(own, clip, sizeof(own)); topClipPalette(own); }', '{ topClipPalette(clip); }'))):
        assert home.count(a) == 1, what
        r = run(home.replace(a, b), 'wrong%d' % n, d)
        print('%s:' % what, r.stdout.strip()[:120])
        assert r.returncode == 1, what + ' is not caught'
print('home_clip_bands_test: PASS')

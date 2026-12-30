#!/usr/bin/env python3
"""The pen in the manual's reader (manualReading.h, leave()): a refresh in which it is said to be down, but its place is not known, moves nothing.
That is the refresh in which it is lifted (the keys were read before, the place after), and all of Home, where no place is ever sent.
And a tap on the page's left or right third turns it, however long the main loop is away; a pull, a long rest, the bar, the middle do not.
manual_pen_test.py [SOURCE]: SOURCE = another romsel_dsimenutheme/arm9/source to try. Twelve broken ones must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'romsel_dsimenutheme/arm9/source'
STUBS = {
 'nds.h': '''#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int64_t s64; typedef uint64_t u64;
enum { KEY_A=1, KEY_B=2, KEY_SELECT=4, KEY_START=8, KEY_RIGHT=16, KEY_LEFT=32, KEY_UP=64, KEY_DOWN=128, KEY_R=256, KEY_L=512, KEY_X=1024, KEY_Y=2048, KEY_TOUCH=4096 };
struct touchPosition { u16 rawx, rawy, px, py, z1, z2; };
extern touchPosition penNow; extern bool penKnown; inline bool touchRead(touchPosition *t) { if (penKnown) *t = penNow; return penKnown; }
extern u16 BG_PALETTE[256]; inline int enterCriticalSection() { return 0; } inline void leaveCriticalSection(int) {}
''',
 'navSelectSheetView.h': '''#pragma once
#include <nds.h>
inline u16 navSheetPaper() { return 0x7fff; } inline u16 navThemeMark(u16) { return 0x1f; } namespace NavSelectSheet { inline u16 lineOn(u16 a, u16) { return a; } }
''',
 'graphics/ThemeTextures.h': '''#pragma once
#include <nds.h>
struct ThemeTextures { u16 pic[256*192]; static u32 beginCompose() { return 0; } static void endCompose(u32,int,int,bool) {} static void endComposeRect(u32,int,int,int,int,bool) {} static u32 bgSubCommitSeqDone() { return 0; } static u32 bgSubCommitSeqPending() { return 0; } u16 *bgSubShadow() { return pic; } void queueBgSubCommit() {} };
ThemeTextures &tex();
''',
 'graphics/draw2d.h': '#pragma once\n#include <nds.h>\nu16 *d2BaseRowsAt();\n',
 'graphics/navFooter.h': '#pragma once\nvoid navFooterAside(bool);\n',
 'graphics/navSheetText.h': '#pragma once\nbool navSheetTextAgain(); void navSheetUnderAside(bool);\n',
 'graphics/fontHandler.h': '''#pragma once
#include <nds.h>
#include <string_view>
enum class Alignment { left, center, right }; enum class FontPalette { a };
struct FontGraphic { static u8 textBuf[2][256*192]; static bool textTouched[2]; int calcWidth(const char *s, bool = false) { return 7 * int(strlen(s)); } };
inline int calcSmallFontWidth(const char *s) { return 7 * int(strlen(s)); } inline int calcLargeFontWidth(const char *s) { return 9 * int(strlen(s)); }
inline void clearText(bool) {} inline void updateText(bool, bool = true) {} inline void printLarge(bool,int,int,const char*,Alignment,FontPalette) {} inline void printSmall(bool,int,int,const char*,Alignment,FontPalette,bool=false) {}
inline int smallFontCapCentre() { return 6; }
''',
 'main.cpp': r'''#include "manualReading.h"
#include <vector>
touchPosition penNow{}; bool penKnown = true; u16 BG_PALETTE[256]; u8 FontGraphic::textBuf[2][256*192]; bool FontGraphic::textTouched[2];
bool showdialogbox, dboxStopped, dboxInFrame, displayGameIcons, showSTARTborder, showLshoulder, showRshoulder; int currentBg, bottomBgState; float dbox_Ypos; volatile u32 vblankCount;
void bgOperations(bool) {} FontGraphic *getFont(bool) { static FontGraphic f; return &f; } ThemeTextures &tex() { static ThemeTextures t; return t; }
static u16 blocks[12*4096]; u16 *d2BaseRowsAt() { return blocks; } bool navSheetTextAgain() { return true; } void navSheetUnderAside(bool) {} void navFooterAside(bool) {}
static std::vector<uint16_t> room[3]; static uint16_t *one[3];
static int bad = 0; static void must(bool ok, const char *what, int a = 0, int b = 0) { if (!ok) { ++bad; printf("  %s (%d, %d)\n", what, a, b); } }
int main() {
    alignas(64) static u8 memory[ManualReading::Bytes + 64]; const ManualPaper::Shown s{tex().pic, 60, 8, 130, 176};
    const auto fresh = [&] {
        for (int i = 0; i < 3; ++i) { room[i].assign(64 * 4096, 0xFFFF); one[i] = room[i].data(); }
        memset(memory, 0, sizeof memory); ManualReading r; r.lend(memory, {one, 1, 64*8192}, {one+1, 1, 64*8192}, {one+2, 1, int(ManualPaper::Least)});
        r.begin(40); r.open(4, 725, 1000, s, false); r.sheet = false; r.gives = 0; ManualLower::screen.on = true; return r;
    };
    const auto hand = [&](ManualReading &r, unsigned held, int px, int py, bool known, int &asked) { penNow = {0, 0, u16(px), u16(py), 0, 0}; penKnown = known; int by; bool foot; return r.leave(0, held, 1, false, asked, foot, by); };
    int asked = 4;
    {   // it pulls the page 60 rows, and in the refresh in which it is lifted its place is gone
        auto r = fresh(); r.y = 300 * 256 < r.mostY() ? 300 * 256 : r.mostY() / 2; const int from = r.y;
        for (int i = 0; i <= 20; ++i) hand(r, KEY_TOUCH, 120, 140 - 3 * i, true, asked);
        must(r.y - from == 60 * (r.y - from) / 60 && r.y > from, "the pen does not pull the page", from, r.y);
        const int x = r.x, y = r.y, vy = r.vy; hand(r, KEY_TOUCH, 0, 0, false, asked);
        must(r.x == x && r.y == y, "lifted: the page jumps", r.x - x, r.y - y); must(std::abs(r.vy) <= std::abs(vy), "lifted: it slides on faster than it was pulled", vy, r.vy);
        hand(r, 0, 0, 0, false, asked); must(!r.pen.down && asked == 4, "it is not let go", asked);
    }
    {   // on the bar: the page it said stays the one that is asked for
        auto r = fresh(); asked = 4; hand(r, KEY_TOUCH, 150, 180, true, asked); const int there = asked; must(there != 4, "the bar does not answer", there);
        hand(r, KEY_TOUCH, 0, 0, false, asked); must(asked == there, "lifted from the bar: another page is asked for", there, asked);
        hand(r, 0, 0, 0, false, asked); must(asked == there && !r.pen.down, "the bar is not let go", there, asked);
    }
    {   // Home: down and never a place
        auto r = fresh(); asked = 4; const int x = r.x, y = r.y; bool left = false;
        for (int i = 0; i < 40; ++i) left |= hand(r, KEY_TOUCH, 0, 0, false, asked);
        must(!left && asked == 4 && r.x == x && r.y == y && !r.pen.down, "a pen without a place does something", r.x - x, r.y - y);
        r.to(r.x, r.y + 40 * 256, 14); hand(r, KEY_TOUCH, 0, 0, false, asked); must(r.glide.on, "a pen without a place stops the page A has sent on");
    }
    // Taps: `blanks` refreshes with the pen where it is said to be, the main loop asleep; then one pass of it.
    const auto lies = [&](int px, int py, int blanks) { penNow = {0, 0, u16(px), u16(py), 0, 0}; penKnown = true; while (blanks--) ManualLower::vblank(false); };
    const auto gone = [&](int blanks) { penKnown = false; while (blanks--) ManualLower::vblank(false); };
    const auto pass = [&](ManualReading &r, int &asked) { int by; bool foot; r.leave(0, penKnown ? KEY_TOUCH : 0, 1, false, asked, foot, by); };
    const auto open = [&] { auto r = fresh(); auto &q = ManualLower::screen; q.paper = &r.paper(); q.due = q.bar = q.leaf = q.tag = q.grab = false; q.hand = {}; q.taps = 0; q.slides = false; gone(2); return r; };
    struct { const char *what; int x, y, blanks, to; } Taps[] = {{"a tap on the right third does not turn on", 220, 80, 5, 5}, {"a tap on the left third does not turn back", 30, 80, 5, 3}, {"a tap in the middle turns", 128, 80, 5, 4},
        {"a tap of two refreshes is lost", 200, 150, 2, 5}, {"a pen that rests turns", 220, 80, 60, 4}, {"a tap on the bar turns the page as well", 220, 180, 5, 4}};
    for (const auto &t : Taps) { auto r = open(); asked = 4; lies(t.x, t.y, t.blanks); gone(3); pass(r, asked); must(asked == t.to, t.what, asked, t.to); pass(r, asked); must(asked == t.to, "a tap counts twice", asked, t.to); }
    { auto r = open(); asked = 4; for (int i = 0; i < 2; ++i) { lies(220, 80, 5); gone(4); } pass(r, asked); must(asked == 6, "two taps while the loop was away are not two pages", asked, 6); }
    { auto r = open(); asked = 4; lies(220, 80, 2); lies(224, 77, 2); lies(219, 82, 2); gone(3); pass(r, asked); must(asked == 5, "a tap that trembles does not turn", asked, 5); }
    { auto r = open(); asked = 4; lies(220, 120, 2); gone(1); for (int i = 1; i < 12; ++i) { lies(220, 120 - 4 * i, 1); pass(r, asked); } gone(3); pass(r, asked); must(asked == 4, "a refresh without the pen makes a pull a tap", asked, 4); }
    { auto r = open(); asked = 4; lies(220, 120, 1); for (int i = 1; i < 12; ++i) { lies(220, 120 - 4 * i, 1); pass(r, asked); } gone(3); pass(r, asked); must(asked == 4, "a pull turns", asked, 4); }
    { auto r = open(); asked = 4; r.vy = 2000; pass(r, asked); r.vy = 2000; lies(220, 80, 5); pass(r, asked); gone(3); pass(r, asked); must(asked == 4, "the pen that stops a sliding page turns it", asked, 4); }
    { auto r = open(); asked = 4; lies(220, 80, 3); r.sheet = true; gone(3); pass(r, asked); r.sheet = false; pass(r, asked); must(asked == 4, "a tap on the sheet turns", asked, 4); }
    { ManualLower::screen.hand = {}; auto r = fresh(); ManualLower::screen.hand = {}; ManualLower::screen.taps = 0; asked = 4; lies(220, 80, 4); gone(3); pass(r, asked); must(asked == 4, "the pen that opened the page turns it", asked, 4); }
    { auto r = open(); asked = 4; ManualLower::screen.on = true; r.sheet = true; lies(220, 80, 3); r.uncover(4); gone(3); pass(r, asked); must(asked == 4, "the pen that lay on the sheet turns the page that comes", asked, 4); }
    { auto r = open(); asked = 4; r.x = r.mostX() + 50 * 256; r.to(r.mostX(), 0, 10); lies(220, 80, 2); pass(r, asked); lies(221, 80, 2); pass(r, asked); r.x = r.mostX() + 50 * 256; gone(3); pass(r, asked); pass(r, asked); must(asked == 5, "a tap on a page on its way back counts twice", asked, 5); }
    { auto r = open(); asked = 4; lies(120, 120, 1); pass(r, asked); lies(120, 100, 1); pass(r, asked); gone(3); lies(220, 80, 5); gone(3); pass(r, asked); must(asked == 4, "the tap that stops a page just let go turns it", asked, 4); }
    { auto r = open(); asked = 4; r.vy = 2000; pass(r, asked); r.vy = 2000; lies(220, 80, 3); pass(r, asked); gone(3); lies(220, 80, 5); gone(3); pass(r, asked); must(asked == 5, "the tap after the one that stopped the page is lost", asked, 5); }
    // The shoulders are the pages: one press, one page, at every size and wherever the view stands, while a page turns as well; kept down they leaf on.
    const auto keys = [&](ManualReading &r, unsigned down, unsigned held, bool turning, int &asked) { int by = 0; bool foot = true; const int was = asked; penKnown = false; r.leave(down, held, 1, turning, asked, foot, by); must(!by, "L or R changes the size", by); if (asked != was) must(!foot, "the page that L or R brings is not at its top"); };
    for (int size = 0; size < fresh().sizes; ++size) for (int place = 0; place < 9; ++place) for (const bool turning : {false, true}) {
        auto r = fresh(); for (int i = 0; i < size; ++i) r.resize(1, 725, 1000);
        r.glide.on = false; r.gives = 0; r.x = r.mostX() * (place % 3) / 2; r.y = r.mostY() * (place / 3) / 2;
        asked = 4; keys(r, KEY_R, KEY_R, turning, asked); must(asked == 5, "R is not the next page", size, place); keys(r, 0, 0, turning, asked);
        keys(r, KEY_L, KEY_L, turning, asked); keys(r, 0, 0, turning, asked); keys(r, KEY_L, KEY_L, turning, asked); must(asked == 3, "L is not the page before", size, place);
    }
    { auto r = fresh(); asked = 0; keys(r, KEY_L, KEY_L, false, asked); must(asked == 0, "before the first page lies another", asked); asked = 39; keys(r, KEY_R, KEY_R, false, asked); must(asked == 39, "behind the last page lies another", asked); }
    { auto r = fresh(); asked = 4; keys(r, KEY_R, KEY_R, false, asked); for (int i = 0; i < 20; ++i) keys(r, 0, KEY_R, false, asked); must(asked == 5, "a press of a third of a second is two pages", asked); for (int i = 0; i < 40; ++i) keys(r, 0, KEY_R, false, asked); must(asked > 7, "R kept down does not leaf on", asked); }
    for (const bool right : {false, true}) {   // the two signs at the ends of the bar
        auto r = fresh(); r.bar(4); const int px = right ? r.barRight + 12 : r.barLeft - 12; asked = 4; for (int i = 0; i < 5; ++i) hand(r, KEY_TOUCH, px, 180, true, asked); hand(r, 0, 0, 0, false, asked); must(asked == (right ? 5 : 3), "a tap on the sign of L or R is not one page", asked, right);
        auto q = fresh(); q.bar(4); int by; bool foot; penNow = {0, 0, 20, 180, 0, 0}; penKnown = true; must(q.leave(0, KEY_TOUCH, 1, false, asked, foot, by), "a tap on Back does not go back"); }
    // Pulled over the edge: sideways it turns, up or down with a slant it does not.
    for (const bool slant : {false, true}) {
        auto r = fresh(); asked = 4; r.x = r.mostX(); r.y = 0;
        for (int i = 0; i <= 12; ++i) hand(r, KEY_TOUCH, 200 - 8 * i, slant ? 10 + 12 * i : 80 + i, true, asked);
        hand(r, 0, 0, 0, false, asked); must(asked == (slant ? 4 : 5), slant ? "a slanting pull downwards turns" : "a pull over the edge does not turn", asked);
    }
    printf(bad ? "RESULT: FAIL\n" : "RESULT: PASS\n"); return bad ? 1 : 0;
}
'''}
CURE = 'if (on && !touchRead(&t)) { on = pen.down; t.px = pen.x; t.py = pen.y; }'
def run(*changes):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'graphics').mkdir()
        for n, text in STUBS.items(): (d / n).write_text(text)
        for n in ('manualReading.h', 'manualPaper.h', 'manualLeaf.h', 'manualTiles.h', 'manualPacked.h', 'manualPack.h', 'gameCoverView.h'):
            text = (SRC / n).read_text()
            for a, b in changes if n == 'manualReading.h' else ():
                assert text.count(a) == 1, a; text = text.replace(a, b)
            (d / n).write_text(text)
        built = subprocess.run(['clang++', '-std=gnu++20', '-O1', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', str(d), str(d / 'main.cpp'), '-o', str(d / 't')], capture_output=True, text=True)
        if built.returncode: sys.exit(built.stderr[:3000])
        r = subprocess.run([str(d / 't')], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr[-600:]
code, said = run(); print(said, end='')
if code: sys.exit(1)
if len(sys.argv) < 2:
    TAP = 'screen.taps = screen.taps + (h.x < Third ? -1 : h.x >= 256 - Third)'
    BROKEN = (('L and R wait for the turn', ('if (const int way = bool(down & KEY_R) - bool(down & KEY_L)) {', 'if (const int way = turning ? 0 : bool(down & KEY_R) - bool(down & KEY_L)) {')), ('the signs are the slider', ('pen.sign = pen.bar && (', 'pen.sign = false && (')),
                         ('a pen from the sheet counts', ('ManualLower::screen.hand = {}; ManualLower::screen.taps = 0; leaveCriticalSection(irq);', 'if (!ManualLower::screen.on) ManualLower::screen.hand = {}, ManualLower::screen.taps = 0; leaveCriticalSection(irq);')),
                         ('a tap is a pull as well', ('wide > ManualLower::Still && ', '')), ('the slide is noted a round late', ('        ManualLower::screen.slides = vx || vy;\n        if (on && pen.bar && !pen.sign)', '        if (on && pen.bar && !pen.sign)'), ('        // The pen: it takes the paper along', '        ManualLower::screen.slides = vx || vy;\n        // The pen: it takes the paper along')),
                         ('one refresh without the pen is a lifting', ('++h.gone == 2', '++h.gone == 1')), ('a pull is a tap', (' || std::abs(t.py - h.y) > Still', '')), ('a rest is a tap', ('++h.age > Long || ', '')),
                         ('a slanting pull turns', ('across && std::abs(over)', 'std::abs(over)')), ('the middle turns, too', (TAP, 'screen.taps = screen.taps + (h.x < 128 ? -1 : 1)')),
                         ('the place is taken as it comes', (CURE, 'if (on) touchRead(&t);')), ('without a place it is lifted, wherever it was', (CURE, 'if (on && !touchRead(&t)) { on = pen.down; }')))
    with ThreadPoolExecutor(4) as pool: results = list(pool.map(lambda b: run(*b[1:]), BROKEN))
    for (name, *_), (code, said) in zip(BROKEN, results):
        if not code: sys.exit('NOT REFUSED: ' + name)
        print('refused:', name, '|', said.splitlines()[0].strip())

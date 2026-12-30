#!/usr/bin/env python3
"""No press is lost in the manual, and none is taken twice.

The reader has two loops: the page flies out of the booklet, then it is read. This takes both as they stand in gameCover.cpp,
with the menu's own key catcher and hand-over (NavReaderButtons, navReaderInput*), and gives them a clock, a page that has to be
read from the card, and a hand: every key pressed at every refresh from the first of the flight until some pictures after it,
one key alone and two close together (and one while the page turns), on a fast and on a slow card, the press before and after the
VBlank's own look at the pad. (Covers and small rooms: the loop with L, R, X and the cross. The reader with its page below has a loop
of its own and takes the presses as they went down: line() gives those to it through the same flight and a turning page.) Then: the page that was asked for is there; X showed the page whole; L, R and the cross moved it
once for a tap; B closed it, once and with its sound.

manual_keys_test.py [SOURCE]: SOURCE = another romsel_dsimenutheme/arm9/source to try. Ten broken ones must be refused.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'romsel_dsimenutheme/arm9/source'

def part(text, start, end):
    assert text.count(start) == 1, start
    i = text.index(start); return text[i:text.index(end, i)]

PROGRAM = r'''
#include "manualHand.h"
#include "manualLeaf.h"
#include "gameCoverView.h"
#include "coverPaint.h"
#include "penWindow.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t;
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32, KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048, KEY_TOUCH = 4096 };
#define RGB15(r, g, b) ((r) | (g) << 5 | (b) << 10)
#define GAME_COVER_TURN_ROOM(p) false
#define GAME_COVER_TURN_ROOM_AGAIN(p) false
#define BELOW(...)                          // the page of wide tiles under a cover: not here
#define MANUAL_NO_MEMORY_TEXT ""
#define SCAN_NO_MEMORY_TEXT ""
static u16 blankPaper() { return 0xFFFF; }
// ---- the catcher, as it is
@BUTTONS@
static volatile u32 vblankCount = 0;
static NavReaderButtons reader; static volatile bool readerActive = false;
static int enterCriticalSection() { return 0; }
static void leaveCriticalSection(int) {}
namespace NavArb { enum { CtxReader }; }
static struct { void own(int, unsigned, u32) {} } wiring;
// ---- the hand and the clock
struct Press { unsigned key; int at, length; };
static std::vector<Press> hand; static unsigned pad = 0, scanned = 0; static u32 start = 0; static bool after = false;
static unsigned padAt(int t) { unsigned k = 0; for (const Press &p : hand) if (t >= p.at && t < p.at + p.length) k |= p.key; return k; }
static unsigned sampleKeysForTrace() { return pad; }
static unsigned readPad() { return pad; }
static void refresh() { ++vblankCount; const int t = vblankCount - start; if (t > 3000) { std::puts("FAIL: it does not end"); std::exit(1); }
    pad = padAt(t); if (readerActive) reader.sample(pad); if (after) pad = padAt(t + 1); }
static void work(int refreshes) { while (refreshes-- > 0) refresh(); }
static void bgOperations(bool) { refresh(); }
static void scanKeys() { scanned = pad; }
static unsigned keysHeld() { return scanned; }
#ifdef LINE
void navReaderInputBegin(int page, int pages, bool plain = false); unsigned navReaderInputPoll(int &target, unsigned wanted = ~0u);
static struct { explicit operator bool() const { return false; } u16 *const *tops() { return nullptr; } void *packed() { return nullptr; } } low;
#endif
@HANDOVER@
// ---- the page, the pictures, the sounds
static int Read = 6, Open = 0, Paint = 0;                        // steps a page needs from the card; refreshes it takes to open, to paint
struct Seen { int whole = 0, back = 0, turned = 0; struct Step { int t, x, y, z; unsigned down; }; std::vector<Step> steps; } seen;
struct ManualTiles { static constexpr int LeastSlots = 35; int left = Read, finest = 0, readLevel = 0, received = 0, fullBytes = 1; bool overviewReady = false; const char *error = nullptr;
    void prepare(const GameCover::View &) {} bool enough() const { return !left; } bool readable() const { return left <= Read / 2; } int paintLevel() const { return left; }
    bool step() { if (!left) return false; if (--left % 2) work(1); return true; } void take(ManualTiles &o) { left = std::min(left, o.left); } };
struct Loan { bool roomy = true, reads = false; u32 capacity = 0; std::vector<u16> room = std::vector<u16>(4 * 256 * 192); u16 *picture(int i) { return room.data() + i * 256 * 192; } u16 *kept() { return picture(3); } } loan;
struct Scan { std::unique_ptr<ManualTiles> tiles; FILE *file = nullptr, *opened = nullptr; int width = 725, height = 800; size_t received = 0, bytes = 0; const char *error = nullptr;
    template <class Room = int> void open(const std::string &, bool, int, const Loan *, bool = false, Room = {}, int = 0, void * = nullptr) { error = nullptr; tiles.reset(new ManualTiles); work(Open); }
    void close() { tiles.reset(); } void step() {} bool reads() const { return file; } bool ready() const { return tiles && (tiles->overviewReady || tiles->readable()); } };
namespace ManualPageRaster { struct Bounds { int left, right, top, bottom; }; static Bounds bounds(const GameCover::View &v) { const int w = std::min(256, v.width * v.scale / 256); return {128 - w / 2, 128 + w / 2, 0, 192}; } }
struct GameCaseBooklet { const u16 *front, *back, *bare; int yaw, zoom; };
static u16 face[128 * 128 * 4], shadow[256 * 192];
static bool gameCaseBooklet(GameCaseBooklet &b) { b = {face, face, face, 0, 4096}; return true; }
struct Theme { u16 *bgSubShadow() { return shadow; } void queueBgSubCommit() {} }; static Theme &tex() { static Theme t; return t; }
namespace ThemeTextures { static u32 beginCompose() { return 0; } static void endCompose(u32, int, int, bool) {} }
namespace NavThings { enum { Page }; }
struct Sound { void playBack() { ++seen.back; } void playThing(int) { ++seen.turned; } void updateStream() {} }; static Sound &snd() { static Sound s; return s; }
static struct { int width = 0, height = 0; ManualFlight::Part part; FILE *takeFile(const std::string &, int) { return nullptr; } } pageLook;
static struct { u32 frames, maxTicks; uint64_t totalTicks; } sheetTiming;
static bool navTrace() { return false; }
static u32 navTicks() { return 0; }
static void sampleMemory(const char *, u32 = 0) {}
template <class... T> static void nothing(T &&...) {}
static void paint(const Scan &, const GameCover::View &, u16 * = nullptr, const u16 * = nullptr) { work(Paint); }
static void panel(const Scan &, const GameCover::View &, bool, int = -1, int = 0) { work(Paint); }
// the pen on a cover: it is never down here, and a page is no cover
struct touchPosition { int px = 0, py = 0; }; static bool touchRead(touchPosition *) { return false; }
static bool flips = false; static CoverPaint::Place laid; static PenWindow::Pen pen; static int penX, penY; struct Places { PenWindow::Rect map, free; }; static Places places() { return {{20, 67, 82, 70}, {0, 12, 256, 144}}; }
static PenWindow::Rect mapOf(const Scan &scan) { return PenWindow::mapIn(places().map, scan.width, scan.height); } static void window(const Scan &, const GameCover::View &) {} static void navPresentText() {} static void navPresentTextRows(int, int, bool = false) {} static void navPresentTextNow() {}
static void shadeBehind(u16 *, const u16 *) {}
static void shadeBeside(u16 *, const ManualLeaf::Span &) {}
static void show(const u16 *) {}
struct Turns { static int sin(int a) { return int(4096 * std::sin((a & 32767) * 3.14159265 / 16384)); } static int cos(int a) { return sin(a + 8192); } };
constexpr u32 PictureBytes = 256 * 192 * 2;
struct End { int page, left; bool zoomed; };
static End inspect(int pages) {
    const auto tells = [](auto...) {};
    const std::string id = "TEST"; bool back = false; int page = 0; u16 *const saved = loan.picture(2);
@LOOPS@
    navReaderInputEnd(); return {page, int(vblankCount - start), view.scale > view.fitScale()};
}
constexpr int Pages = 5, Rest = 170;
static const struct { unsigned key; const char *name; } Keys[] = {{KEY_A, "A"}, {KEY_Y, "Y"}, {KEY_X, "X"}, {KEY_B, "B"}, {KEY_R, "R"}, {KEY_L, "L"}, {KEY_RIGHT, "right"}, {KEY_LEFT, "left"}, {KEY_UP, "up"}, {KEY_DOWN, "down"}};
static int runs = 0, bad = 0, landed = 0;
static End run(std::vector<Press> presses, bool later) {
    int last = landed; for (const Press &p : presses) last = std::max(last, p.at + p.length);
    hand = std::move(presses); hand.push_back({KEY_B, last + Rest, 2}); after = later; seen = {}; reader = NavReaderButtons(); vblankCount += 100; start = vblankCount; pad = padAt(0);
    ++runs; return inspect(Pages);
}
static void check(const std::vector<Press> &presses, bool later) {
    const End e = run(presses, later); std::string why;
    int b = 1 << 20; for (const Press &p : presses) if (p.key == KEY_B) b = std::min(b, p.at);
    const bool closed = b < 1 << 20; const int due = closed ? b : hand.back().at;
    if (seen.back != 1) why += " B's sound " + std::to_string(seen.back) + " times;";
    if (e.left < due - 1 || e.left > due + 12 + 3 * (Paint + Open)) why += " closed at " + std::to_string(e.left) + ", asked at " + std::to_string(due) + ";";
    if (!closed) {
        int want = 0, whole = 0, lastX = -1; const auto axis = [&](unsigned plus, unsigned minus, int Seen::Step::*of) {
            int lo = 0, hi = 0, got = 0; for (const auto &s : seen.steps) got += s.*of;
            for (const Press &p : presses) if (p.key == plus || p.key == minus) {
                int l = 0; for (const auto &s : seen.steps) l += s.down & p.key && s.t >= p.at - 1 && s.t < p.at + p.length;      // the looks that found it down
                l = std::max(1, l); const int h = l;
                for (const Press &x : presses) if (x.key == KEY_X && x.at >= p.at - 1) l = 0;                      // X came after it, or with it
                if (p.key == plus) lo += l, hi += h; else lo -= h, hi -= l;
            }
            if (got < lo || got > hi) why += " moved " + std::to_string(got) + " and not " + std::to_string(lo) + ".." + std::to_string(hi) + ";"; };
        std::vector<Press> inOrder = presses; std::stable_sort(inOrder.begin(), inOrder.end(), [](const Press &a, const Press &c) { return a.at < c.at; });
        for (size_t i = 0; i < inOrder.size(); ++i) { const Press &p = inOrder[i];
            if (i + 1 < inOrder.size() && inOrder[i + 1].at == p.at && (p.key | inOrder[i + 1].key) == (KEY_A | KEY_Y)) { ++i; continue; }   // both at once: neither
            const int step = p.key == KEY_A ? 1 : p.key == KEY_Y ? -1 : 0; if (want + step >= 0 && want + step < Pages) want += step; if (p.key == KEY_X) { ++whole; lastX = p.at; } }
        if (e.page != want) why += " page " + std::to_string(e.page) + " and not " + std::to_string(want) + ";";
        if (seen.whole > whole || (whole && !seen.whole)) why += " whole " + std::to_string(seen.whole) + " times for " + std::to_string(whole) + " X;";
        axis(KEY_RIGHT, KEY_LEFT, &Seen::Step::x); axis(KEY_DOWN, KEY_UP, &Seen::Step::y); axis(KEY_R, KEY_L, &Seen::Step::z);
        bool turns = false, smaller = false; int lastR = -1; for (const Press &p : presses) { turns |= p.key == KEY_A || p.key == KEY_Y; smaller |= p.key == KEY_L; if (p.key == KEY_R) lastR = p.at; }
        if (!turns && !smaller && lastR != lastX && e.zoomed != (lastR > lastX)) why += e.zoomed ? " closer than it was asked to be;" : " not closer;";
    }
    if (why.empty()) return;
    if (++bad <= 6) { std::string what; for (const Press &p : presses) for (const auto &k : Keys) if (k.key == p.key) what += std::string(what.empty() ? "" : ", ") + k.name + " at " + std::to_string(p.at) + " for " + std::to_string(p.length);
        std::printf("FAIL: %s%s:%s\n", what.c_str(), later ? " (after the VBlank's look)" : "", why.c_str()); }
}
#ifdef LINE
// The reader with its page below: the flight asks for B alone, a turning page for all but another size, and then everything.
static void line() {
    constexpr unsigned Sizes = KEY_L | KEY_R | KEY_X; int wrong = 0, tried = 0;
    for (int passes : {1, 3}) for (const auto &k : Keys) for (const auto &m : Keys) for (const auto &l : Keys) for (int t = 1; t < 40; t += 3) for (int gap : {2, 3, 5, 11, 17}) {
        hand = {{k.key, t, k.key == m.key || k.key == l.key || m.key == l.key ? 1 : 2}, {m.key, t + gap, 1}, {l.key, t + 2 * gap + 1, 2}}; after = (t + gap) & 1; vblankCount += 1000; start = vblankCount; pad = 0; reader = NavReaderButtons(); navReaderInputBegin(0, 5, true);
        std::vector<unsigned> got, want; bool closed = false; int turning = 0, closedAt = 0, page;
        for (; !closed && int(vblankCount - start) < 28;) { closed = navReaderInputPoll(page, KEY_B) & KEY_B; if (closed) got.push_back(KEY_B), closedAt = vblankCount - start; work(passes); }
        for (; !closed && int(vblankCount - start) < 260;) {
            const unsigned down = navReaderInputPoll(page, turning > 0 ? ~Sizes : ~0u); if (turning > 0) turning -= passes;
            if (down) got.push_back(down); if (down & KEY_B) closed = true, closedAt = vblankCount - start; if (down & (KEY_A | KEY_Y)) turning = 20; if (down & Sizes && turning > 0) ++wrong;
            work(passes);
        }
        for (const Press &p : hand) { if (p.key == KEY_B) { if (closedAt > p.at + 2 * passes) ++wrong; break; } want.push_back(p.key); }
        if (closed) { if (got.empty() || got.back() != KEY_B) ++wrong; got.pop_back(); if (got.size() > want.size() || !std::equal(got.begin(), got.end(), want.begin())) ++wrong; } else if (got != want) ++wrong;      // B passes the rest
        navReaderInputEnd(); ++tried;
    }
    bad += wrong; std::printf("%s: the page below: %d hands of three presses, %d wrong\n", wrong ? "FAIL" : "ok", tried, wrong);
}
#endif
int main(int argc, char **argv) {
#ifdef LINE
    if (argc > 1 && *argv[1] == '0') line();                     // it has no card to be slow: once
#endif
    if (std::atoi(argv[1])) Read = 40, Open = 3, Paint = 2;
    run({}, false); landed = seen.steps.empty() ? 0 : seen.steps[0].t; if (landed < 10 || seen.back != 1) { std::puts("FAIL: the page never landed"); return 1; }
    const int until = landed + 12;
    for (int t = 1; t <= until; ++t) {                          // (at 0 it is down already: the A that opened the manual)
        for (const auto &k : Keys) for (int length : {1, 2, 7}) for (bool later : {false, true}) check({{k.key, t, length}}, later);
        for (const auto &k : Keys) for (const auto &m : Keys) for (int gap : {0, 1, 2, 3, 5, 8, 14, 24}) {
            if (k.key == m.key && gap < 3) continue;
            if (gap > 8 && k.key != KEY_A && k.key != KEY_Y) continue;                                             // the longer ones: while the page turns
            check({{k.key, t, 2}, {m.key, t + gap, 2}}, (t + gap) & 1);
        }
    }
    std::printf("%s: %s card, the page lies there after %d refreshes: %d hands, %d wrong\n", bad ? "FAIL" : "ok", std::atoi(argv[1]) ? "slow" : "fast", landed, runs, bad);
    return bad ? 1 : 0;
}
'''

def program(header, handover, cover):
    loops = part(cover, '    const bool room = bool(saved);\n', '    if (flies && flight.comes > 0) {\n')
    if '    if (low && !leaves) {\n' in loops:                       # the page below: its own loop, line() below
        a = loops.index('    if (low && !leaves) {\n'); b = loops.index('\n    }\n', a) + 7; loops = loops[:a] + loops[b:]
        a = loops.index('    u16 *lentWhole[3];\n'); loops = loops[:a] + loops[loops.index('#endif\n', a) + 7:]      # its room
    loops = loops.replace('ManualFlight::compose(', 'nothing(').replace('ManualLeaf::compose(', 'nothing(')
    loops, n = re.subn(r'if \((asked\.whole|down & KEY_X)\) view\.fit\(\);', r'if (\1) { view.fit(); ++seen.whole; }', loops); assert n == 1, 'X'
    loops, n = re.subn(r'(\n\s*const int dx = [^\n]*(?:\n\s*const int dy = [^\n]*\n\s*const int dz = [^\n]*)?)', r'\1 seen.steps.push_back({int(vblankCount - start), dx, dy, dz, pad});', loops); assert n == 1, 'moves'
    return ('#define LINE\n' if 'bool plain' in header else '') + PROGRAM.replace('@BUTTONS@', part(header, '// Reader presses retarget', 'void navReaderInputBegin(')).replace(
        '@HANDOVER@', part(handover, 'void navReaderInputBegin(', 'static volatile bool cancelActive')).replace('@LOOPS@', loops)

def run(name, texts):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 't.cpp').write_text(program(*texts))
        made = subprocess.run(['c++', '-std=c++20', '-O1', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', str(SRC), d + '/t.cpp', '-o', d + '/t'], capture_output=True, text=True)
        if made.returncode: sys.exit('FAIL: %s did not build\n%s' % (name, (made.stdout + made.stderr)[-3000:]))
        with ThreadPoolExecutor(2) as two: both = list(two.map(lambda slow: subprocess.run([d + '/t', slow], capture_output=True, text=True), '01'))
    return any(r.returncode for r in both), ''.join(r.stdout + r.stderr for r in both)

FILES = [(SRC / n).read_text() for n in ('navInput.h', 'navInput.cpp', 'gameCover.cpp')]
BROKEN = (('what waits is thrown away when the flight looks for B (until 25 December)', 1, 'reader.take(wanted); leaveCriticalSection(irq); return down;', 'reader.take(wanted); reader.forget(); leaveCriticalSection(irq); return down;'),
          ('a tap that is still down counts twice', 0, 'tapped > down ? tapped : down', 'tapped + down'),
          ('two taps count as one', 0, 'taps[i] = taps[i] + 1;', 'taps[i] = 1;'),
          ('what was moved before X still counts', 0, 'if (down & 1024u) { forget(); whole = true; }', 'if (down & 1024u) whole = true;'),
          ('the flight does not see B', 2, 'if (navReaderInputPoll(asked, KEY_B) & KEY_B) {', 'if (navReaderInputPoll(asked, KEY_B) & 0) {'),
          ('the first look after the flight moves by nothing', 2, '\n        const int elapsed = std::clamp<int>(vblankCount - last, 1, 3)', '\n        const int elapsed = std::min<u32>(3, vblankCount - last)'),
          ('the flight throws the line away', 0, 'if (!lined || line[0] & ~wanted) return 0;', 'if (!lined) return 0; if (line[0] & ~wanted) { lined = 0; return 0; }'),
          ('only one press is kept', 0, 'if (down && lined < 8) {', 'if (down && lined < 1) {'),
          ('B waits its turn', 0, 'pending |= down & 2u;', 'if (!plain) pending |= down & 2u;'),
          ('a turning page uses the presses up', 2, 'bgOperations(true);\n            continue;', 'bgOperations(true); navReaderInputMoves();\n            continue;'))
def broken(one):
    name, file, old, new = one; texts = list(FILES)
    assert texts[file].count(old) == 1, (name, texts[file].count(old)); texts[file] = texts[file].replace(old, new); return name, run(name, texts)

text = FILES[2]; at = [text.find(x) for x in ('\n    active = true;\n#ifdef WIDE_TILES\n    const WordInks inks;\n#endif\n', '\n    ManualReading low;', '    low.begin(pages);')]
assert -1 < at[0] < at[1] < at[2], 'the words of the manual have no colours of their own where no Details lies under it: whatever was there last'
wrong, said = run('the menu', FILES); print(said, end='')
if wrong or len(sys.argv) > 1: sys.exit(int(wrong))
with ThreadPoolExecutor(4) as pool:
    for name, (refused, said) in pool.map(broken, BROKEN):
        first = next((l for l in said.splitlines() if l.startswith('FAIL')), '')
        print('%s: "%s" %s' % ('ok' if refused else 'FAIL', name, 'is refused: ' + first[6:] if refused else 'passes')); wrong |= not refused
print('PASS: every press in the manual is answered, once' if not wrong else 'FAIL'); sys.exit(int(wrong))

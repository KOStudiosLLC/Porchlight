#!/usr/bin/env python3
"""text_rows_test.py : the text layer leaves out a row that is empty on the page and stays empty (graphics/draw2d.cpp).

The code from "the text layer" to d2TextPlot is compiled as it is, on a plain array for the video memory, beside the old way that writes
every row. 40,000 random steps: whole pages and pages cut to a sheet, the first rows alone, some rows from
a given one on, dots, ink written by hand through d2TextTiles() (the whole page, some rows named, a whole page
with its note of ink), a layer set up anew, the start's picture on the second page. After each both memories must be the same. Then 4,000 pictures with the
blank's own picture coming in between two tiles of the same page: the next one must be whole. It also counts:
a page with a few lines of words must write few rows. Controls: the source with one thing broken must fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]
S = (R / 'romsel_dsimenutheme/arm9/source/graphics/draw2d.cpp').read_text()
a, b = S.index('// Most of a page is empty'), S.index('#if defined(HOME_GUEST_HW) && !defined(D2_LIMITS)\n// Home has no layer to spare')
body = S[a:b]
tiles = re.search(r'^void \*d2TextTiles.*$', S, re.M).group(0)
plot = S[S.index('void d2TextPlot('):S.index('#endif // !HG_PAINTED')]
rows = re.search(r'^void d2TextRows\(.*?\);', (R / 'romsel_dsimenutheme/arm9/source/graphics/draw2d.h').read_text(), re.M).group(0)   # with what is taken when nothing is said
again = 'textUnknown(0); textUnknown(1);'
assert S.count(again) == 3, 'both places that set the layers up, and the end of the still picture, forget what they knew'
still = 'constexpr bool stillWords() { return false; }\nconstexpr int PanelCharBase = 1;\n' + '\n'.join(re.search(rf'^inline int {n}\(.*$', S, re.M).group(0) for n in ('textBase', 'textNote')) + '\n'
fonts = (R / 'romsel_dsimenutheme/arm9/source/graphics/fontHandler.cpp').read_text()
assert 'toncset(FontGraphic::textBuf' not in fonts, 'the text picture lies in main memory: filled by words'

HEAD = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
static bool startPictureUp = false;
#define TEXT_PAGE(page) (startPictureUp ? 0 : (page) & 1)
alignas(64) static u8 vram[0x20000], want[0x20000];
static const uintptr_t BgBase = reinterpret_cast<uintptr_t>(vram) - 0x20000;
constexpr int TextCharBase[2] = {8, 12};
#define target(x) unused
#define optimize(x) unused
static int blankIn = -1;
void between();
void d2TextBlit(int page, const u8 *src, int top = 0, int bottom = 192, int left = 0, int right = 256);
void *d2TextTiles(int page, int first = 0, int end = 192, const u8 *ink = nullptr);
''' + rows
TAIL = r'''
static u8 *old(int page) { return want + (TextCharBase[TEXT_PAGE(page)] - 8) * 0x4000; }
static void oldRow(int page, int y, const u8 *row) { for (int x = 0; x < 256; ++x) old(page)[((y >> 3) * 32 + (x >> 3)) * 64 + (y & 7) * 8 + (x & 7)] = row[x]; }
alignas(4) static u8 pic[256 * 192 + 4];
alignas(4) static u8 other[256 * 192 + 4];
void between() { if (blankIn >= 0 && blankIn-- == 0) d2TextRows(0, other, 192); }
static void words(int lines) { memset(pic, 0, sizeof pic); while (lines--) { const int y = rand() % 180, x = rand() % 200; for (int i = 0; i < 9; ++i) memset(pic + (y + i) * 256 + x, 1 + rand() % 200, 1 + rand() % 40); } }
int main() {
    srand(5);
    for (int step = 0; step < 40000; ++step) {
        const int page = rand() & 1;
        switch (rand() % 12) {
        case 0: case 1: case 2: words(rand() % 5); d2TextBlit(page, pic); for (int y = 0; y < 192; ++y) oldRow(page, y, pic + y * 256); break;
        case 3: { words(rand() % 5); const int t = rand() % 60, b = 100 + rand() % 93, l = rand() % 30, r = 200 + rand() % 57; d2TextBlit(page, pic, t, b, l, r);
            for (int y = 0; y < 192; ++y) { u8 row[256]; for (int x = 0; x < 256; ++x) row[x] = y < t || y >= b || x < l || x >= r ? 0 : pic[y * 256 + x]; oldRow(page, y, row); } break; }
        case 4: { words(rand() % 3); const int n = rand() % 193; d2TextRows(page, pic, n); for (int y = 0; y < n; ++y) oldRow(page, y, pic + y * 256); break; }
        case 9: { words(rand() % 5); const int first = rand() % 193, n = rand() % (193 - first); d2TextRows(page, pic, n, first); for (int y = 0; y < n; ++y) oldRow(page, first + y, pic + y * 256); break; }   // src begins with row `first`
        case 5: { const int x = rand() % 256, y = rand() % 192, c = rand() % 256; d2TextPlot(page, x, y, c); old(page)[((y >> 3) * 32 + (x >> 3)) * 64 + (y & 7) * 8 + (x & 7)] = c; break; }
        case 11: { const int t = rand() % 192, b = t + 1 + rand() % (192 - t), y = t + rand() % (b - t), at = ((y >> 3) * 32 + rand() % 32) * 64 + (y & 7) * 8; const u32 ink = rand(); memcpy(static_cast<u8 *>(d2TextTiles(page, t, b)) + at, &ink, 4); memcpy(old(page) + at, &ink, 4); break; }
        case 10: { words(rand() % 4); u8 ink[192] = {}; for (int y = 0; y < 192; ++y) { for (int x = 0; x < 256; ++x) if (pic[y * 256 + x]) ink[y] = 1; oldRow(page, y, pic + y * 256); }
            memcpy(d2TextTiles(page, 0, 192, ink), old(page), 0xC000); break; }
        case 6: { const int at = rand() % (256 * 192 / 4) * 4; const u32 ink = rand(); memcpy(static_cast<u8 *>(d2TextTiles(page)) + at, &ink, 4); memcpy(old(page) + at, &ink, 4); break; }
        case 7: if (rand() % 40 == 0) { memset(vram, 0, sizeof vram); memset(want, 0, sizeof want); textUnknown(0); textUnknown(1); } break;
        case 8: if (rand() % 60 == 0) startPictureUp = !startPictureUp; break;
        }
        if (memcmp(vram, want, sizeof vram)) { printf("FAIL: step %d: the page is not the picture\n", step); return 1; }
    }
    // the blank writes the same page between two tiles of a row (once after the start's picture): the next picture is whole all the same
    startPictureUp = false;
    for (int turn = 0; turn < 4000; ++turn) {
        words(1 + rand() % 4); memcpy(other, pic, sizeof pic); words(rand() % 4); blankIn = rand() % 6000; d2TextBlit(0, pic); blankIn = -1;
        words(rand() % 4); d2TextBlit(0, pic);
        for (int y = 0; y < 192; ++y) oldRow(0, y, pic + y * 256);
        if (memcmp(vram, want, 0xC000)) { printf("FAIL: turn %d: ink of an interrupted picture stays\n", turn); return 1; }
    }
    // how much is left to write for a page with two lines, on a page that had two others
    startPictureUp = false; d2TextBlit(0, (memset(pic, 0, sizeof pic), pic));
    int written = 0;
    for (int turn = 0; turn < 50; ++turn) {
        words(2); d2TextBlit(0, pic); u8 seen[192]; memset(seen, 0, sizeof seen);
        memset(vram, 0xEE, 0xC000); words(2); d2TextBlit(0, pic);
        for (int y = 0; y < 192; ++y) if (vram[(y >> 3) * 32 * 64 + (y & 7) * 8] != 0xEE) ++written;
        for (int y = 0; y < 192; ++y) oldRow(0, y, pic + y * 256); memcpy(vram, want, 0xC000);
    }
    printf("%d rows written of %d\n", written / 50, 192);
    if (written / 50 > 40) { puts("FAIL: empty rows are still written"); return 1; }
    puts("PASS: text rows"); return 0;
}
'''
def run(code):
    with tempfile.TemporaryDirectory() as d:
        c, x = Path(d) / 't.cpp', Path(d) / 't'; c.write_text(HEAD + still + code + TAIL)
        p = subprocess.run(['c++', '-std=c++17', '-O1', '-fsanitize=address,undefined', '-w', str(c), '-o', str(x)], capture_output=True, text=True)
        if p.returncode: sys.exit('FAIL: does not compile\n' + p.stderr[:3000])
        r = subprocess.run([str(x)], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr[:1500]
lay = 'dst[0] = from[0]; dst[1] = from[1]; }'
assert body.count(lay) == 1
whole = body.replace(lay, lay[:-1] + 'between(); }') + tiles + '\n' + plot
rc, out = run(whole); print(out, end='')
if rc: sys.exit(1)
bad = 0
for name, was, now in (('ink written by hand is not noted', 'for (int y = first; y < end; ++y) textInk[textNote(page)][y] = !ink || ink[y]; return', 'return'),
                       ('the last of the rows named is not noted', 'y < end; ++y) textInk', 'y < end - 1; ++y) textInk'),
                       ('a page with its note is called empty', '= !ink || ink[y]; return', '= !ink; return'),
                       ('a dot is not noted', '    textInk[textNote(page)][y] = 1;\n', ''),
                       ('a row that was interrupted is not noted again', '    if (ink) note[y] = 1;', ''),
                       ('a row is called empty whatever it holds', 'if (ink) note[y] = 1;', 'note[y] = 0;'),
                       ('half a row is looked at', 'for (int i = 0; i < 64 && !ink; i += 8)', 'for (int i = 0; i < 32 && !ink; i += 8)'),
                       ('rows from a given one on are written at the top', 'textInk[textNote(page)], first + y,', 'textInk[textNote(page)], y,'),
                       ('rows from a given one on are read from further down', 'src + y * 256));\n}\nvoid d2TextBlit', 'src + (first + y) * 256));\n}\nvoid d2TextBlit'),
                       ('the note is not looked at', 'if (!ink && !note[y]) return;', 'if (!ink) return;'),
                       ('nothing is left out', 'if (!ink && !note[y]) return;', '')):
    assert whole.count(was) == 1, name
    ok = run(whole.replace(was, now))[0] != 0; bad += not ok
    print(('PASS: caught - ' if ok else 'FAIL: not caught - ') + name)
sys.exit(1 if bad else 0)

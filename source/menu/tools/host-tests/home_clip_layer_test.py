#!/usr/bin/env python3
"""A clip that goes, in Home after a Close (homeGuest/homeClipLayer.cpp): the numbers are the menu's (graphics/clipFade.cpp, show()), nothing is
written while a game is held, only this file may write those words, and a row of the clip's page is read back dot for dot (topClipRow against
topClipWrite, both pages, every row). A wrong version of each must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
menu = (SRC / 'graphics/clipFade.cpp').read_text()
home = (SRC / 'homeGuest/homeClipLayer.cpp').read_text()
sprites = (SRC / 'graphics/topSprites.cpp').read_text()


def body(text, head):
    i = text.index(head)
    j = text.index('\n}\n', i)
    return text[i:j]


def numbers(text, head):
    """The statements that say where the layer lies and how much of it shows, without what only one of the two has."""
    out = []
    for s in re.sub(r'//[^\n]*', '', body(text, head)).replace('\n', ' ').split(';'):
        s = ' '.join(s.split())
        if re.search(r'const int (scale|pa|left) =|REG_BG2(PA|PB|PC|PD|X)_SUB =|SUB_WIN|REG_BLDALPHA_SUB =', s) and 'REG_DISPCNT_SUB' not in s:
            out.append(s)
    return out


def same(a, b):
    return len(a) > 12 and a == b


still = menu.replace('std::max(sideNow(), x < 0 ? (-x + pa - 1) / pa : 0)', 'x < 0 ? (-x + pa - 1) / pa : 0')      # its sides come in only for a box's front (Details); Home's clip just goes
assert still != menu
mix = next(l.strip() for l in body(menu, 'void rowAndMix(int y, int pd, unsigned of32) {').split('\n') if 'REG_BLDALPHA_SUB' in l)      # the menu writes the mix together with the row, in one line's blank
for one in ('void showShrunk(int age, unsigned of32) {', 'void show(unsigned of32) {'):
    b = body(still, one); assert b.count('\n    rowAndMix(y, pd, of32);') == 1; still = still.replace(b, b.replace('\n    rowAndMix(y, pd, of32);', '\n    ' + mix))
def of_home(head):       # with what its two pictures have in common in their place
    b = body(home, head); assert len(re.findall(r'\n    mixed\(of32, [^\n]*', b)) == 1
    return re.sub(r'\n    mixed\(of32, [^\n]*', lambda _: body(home, 'static void mixed(').split('{', 1)[1], b) + '\n}\n'
m, h = sorted(numbers(still, 'void show(unsigned of32) {')), sorted(numbers(of_home('void homeClipLayerShow(unsigned of32) {'), 'void homeClipLayerShow('))
assert same(m, h), 'the two layers differ:\n%s\n%s' % (m, h)
assert not same(m, [s.replace('3840', '3841') for s in h]), 'the comparison sees nothing'
# And on its way onto its box (Details): the same numbers there too, out of the one table (clipOnto.h).
def plain(lines): return sorted(re.sub(r'\bat\.', '', s).replace('right < 256 ? right : 255', 'min(right)').replace('std::min(255, right)', 'min(right)') for s in lines)
m, h = plain(numbers(still, 'void showShrunk(int age, unsigned of32) {')), plain(numbers(of_home('void homeClipLayerOnto('), 'void homeClipLayerOnto('))
assert same(m, h), 'the two differ on the way onto the box:\n%s\n%s' % (m, h)
assert not same(m, [s.replace('= left', '= right') for s in h]), 'the second comparison sees nothing'
assert 'ClipOnto::at(age)' in body(menu, 'void showShrunk(') and 'homeClipLayerOnto(ClipOnto::at(since), amount)' in menu
assert 'REG_BG2Y_SUB = Rows * 256 - 1 - y -' in menu and 'REG_BG2Y_SUB = Rows * 256 - 1 - y;' in home
assert 'constexpr int sourceOf(int r) { return (3 * r + 1) >> 1; }' in menu and 'constexpr int sourceOf(int r) { return (3 * r + 1) >> 1; }' in home

def guarded(text):
    return ('return homeMenuStayed() && d2StoreAsMenu();' in text
            and all(re.search(re.escape(f) + r'[^\n]*\{\n    if \(!homeMenuStayed\(\) \|\|', text)
                    for f in ('homeClipLayerBuild(int page', 'homeClipLayerShow(unsigned of32)'))
            and re.search(r'void homeClipLayerOff\(\) \{\n    if \(!clipColours\) return;', text))      # (only Build turns that on)
assert guarded(home), 'something is written before a Close'
assert not guarded(home.replace('if (!homeMenuStayed() || !clipColours)', 'if (!clipColours)'))
assert re.search(r'bool d2StoreAsMenu\(\) \{.*?if \(!homeMenuStayed\(\) \|\| photoOn', (SRC / 'graphics/draw2d.cpp').read_text(), re.S)

sys.path.insert(0, str(ROOT / 'tools/home-guest'))
import guest_image_check as gic
who = [e[0] for e in gic.ALLOW if e[1] < 0x04001048 and e[2] > 0x04001010 and e[3] != 'data']      # (a font's dots are no addresses)
assert who == [r'^homeClipLayer\.o$', r'^homeCircle\.o$', r'^quickSwapPage\.o$'], 'others may write the hidden words: %s' % who
# Quick swap writes them with games waiting: the loader gives each game all of them back (hop9.c notesBack()), but only where one comes. So: in that one place alone.
swap = (SRC / 'quickSwapPage.cpp').read_text(); at = swap.index('bool quickSwapStand('); stand = range(at, swap.index('\n}\n', at))
hidden = lambda text: [m.start() for m in re.finditer(r'0x0400(?:10[1-4][0-9A-Fa-f])\b|REG_BG\d(?:HOFS|VOFS|P[A-D]|X|Y)_SUB|REG_WIN\w*_SUB', text)]
assert hidden(swap) and all(p in stand for p in hidden(swap)), 'the quick swap writes the hidden words where no other game comes'
assert not all(p in stand for p in hidden(swap + '\nvoid other() { REG_BG3PA_SUB = 0; }\n')), 'the look at the quick swap sees nothing'
circle = (SRC / 'homeGuest/homeCircle.cpp').read_text()     # the colour out of the slot at the end of a start: begun only after a Close too
assert re.search(r'void homeCircleReady\([^\n]*\{\n(?:[^\n]*\n){0,3}?[^\n]*!homeMenuStayed\(\)[^\n]*return', circle), 'the circle is made ready before a Close'

def take(text, head):
    return body(text, head) + '\n}\n'
slot = sprites[sprites.index('constexpr u32 clipSlot('):]
slot = slot[:slot.index('\n}\n') + 3]
write = take(sprites, 'void topClipWrite(int page')
row = take(sprites, 'void topClipRow(int page')
rows = take(sprites, 'void topClipRows(int page')
TEST = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using u8 = uint8_t; using u32 = uint32_t;
typedef u32 __attribute__((may_alias)) word;
alignas(4) static u8 memory[0x20000];
static const uintptr_t ObjBase = reinterpret_cast<uintptr_t>(memory);
static void armCopyMem32(void *to, const void *from, u32 n) { memcpy(to, from, n); }
''' + slot + write + row + rows + r'''
int main() {
    std::vector<u32> frame(256 * 192 / 4), got(66);
    srand(5);
    for (auto &w : frame) w = rand() * 65537u ^ rand();
    long wrong = 0;
    for (int page = 0; page < 2; ++page) {
        memset(memory, 0, sizeof memory);
        topClipWrite(page, reinterpret_cast<const u8 *>(frame.data()), 0, 12);
        for (int y = 0; y < 192; ++y) {
            got[64] = got[65] = 0x5A5A5A5A;
            topClipRow(page, y, got.data());
            wrong += memcmp(got.data(), frame.data() + y * 64, 256) != 0 || got[64] != 0x5A5A5A5A;
        }
    }
    for (int page = 0; page < 2; ++page) {                  // eight at once, not all of them wanted
        topClipWrite(page, reinterpret_cast<const u8 *>(frame.data()), 0, 12);
        for (int first = 0; first < 192; first += 8) {
            std::vector<u32> room(8 * 66, 0x5A5A5A5A); u32 *to[8];
            for (int r = 0; r < 8; ++r) to[r] = (first / 8 + r) % 3 ? room.data() + r * 66 : nullptr;
            topClipRows(page, first, to);
            for (int r = 0; r < 8; ++r) {
                if (to[r]) wrong += memcmp(to[r], frame.data() + (first + r) * 64, 256) != 0;
                else for (int i = 0; i < 64; ++i) wrong += room[r * 66 + i] != 0x5A5A5A5A;
                wrong += room[r * 66 + 64] != 0x5A5A5A5A || room[r * 66 + 65] != 0x5A5A5A5A;
            }
        }
    }
    printf("%ld rows differ\n", wrong);
    return wrong != 0;
}
'''
cxx = shutil.which('clang++') or shutil.which('g++')
assert cxx, 'no compiler'
with tempfile.TemporaryDirectory(prefix='home-clip-layer-') as d:
    def run(text, name):
        s, e = Path(d) / (name + '.cpp'), Path(d) / name
        s.write_text(text)
        b = subprocess.run([cxx, '-std=c++17', '-O1', '-Wno-attributes', '-Wno-unknown-pragmas', str(s), '-o', str(e)], capture_output=True, text=True)
        assert not b.returncode, b.stderr[:1500]
        return subprocess.run([str(e)], capture_output=True, text=True)
    r = run(TEST, 'right')
    assert r.returncode == 0, r.stdout
    assert '(y & 7) * 8' in row
    assert run(TEST.replace('(y & 7) * 8', '(y & 6) * 8'), 'wrong').returncode == 1, 'the wrong row was not seen'
    for n, (a, b) in enumerate((('strip + r * 2; u32 *d', 'strip + (r ^ 1) * 2; u32 *d'), ('s += 64 - 16', 's += 64 - 14'))):
        assert TEST.count(a) == 1
        assert run(TEST.replace(a, b), 'wrong%d' % n).returncode == 1, 'not seen: ' + b
print('home_clip_layer_test: PASS')

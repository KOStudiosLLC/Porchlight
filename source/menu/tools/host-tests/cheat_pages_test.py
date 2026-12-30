#!/usr/bin/env python3
"""The pages of a game's cheats on the lower screen (pages/pageCheats.cpp, all of it, on the real way from page to page): the plain ones, the list with its
groups, one group. What is shown is compared with a reading of the file of its own, and what is on with what a start takes (parseFound of the menu). Switching
changes the marks and nothing else in the file; in a group of which only one can be on the other one goes off first. Hard cases: no list, 182 lines, 1,822 in a
group, very long names and notes, a damaged spot anywhere, no memory, no room for the codes, a card that takes no write. With controls that must fail.
cheat_pages_test.py USRCHEAT.dat: every page of every game in a real cheat file as well. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, random, re, struct, subprocess, sys, tempfile, zlib
from pathlib import Path
HERE = Path(__file__).resolve().parent; R = HERE.parents[1]; S = R / 'romsel_dsimenutheme/arm9/source'
CHEAT = (S / 'cheat.cpp').read_text().replace('\r\n', '\n')
def cut(p): m = re.findall(p, CHEAT, re.M | re.S); assert len(m) == 1, p; return m[0]
WORDS = dict(re.findall(r'^STRING\((\w+), "(.*)"\)', (S / 'language.inl').read_text(), re.M))
USED = 'BACK CHEATS ON TP_OPEN TP_NUMBER_ON TP_TURN_ON TP_TURN_OFF CH_ALL CH_ONE CH_DAMAGED CH_NO_MEMORY CH_NOT_SAVED CH_NO_ROOM'.split()
STUB = {
 'nds.h': '#pragma once\n#include <cstdint>\ntypedef uint8_t u8; typedef uint16_t u16; typedef int16_t s16; typedef uint32_t u32; typedef uint64_t u64; typedef volatile uint16_t vu16;\n',
 'nds/ndstypes.h': '#pragma once\n#include <nds.h>\n',
 'language.h': '#pragma once\n#include <string>\n' + ''.join('inline const std::string STR_%s = "%s";\n' % (k, WORDS[k]) for k in USED if k in WORDS),
 'common/systemdetails.h': '#pragma once\nstruct Sys { bool isRunFromSD() { return true; } }; inline Sys sys() { return {}; }\n',
 'common/twlmenusettings.h': '#pragma once\n#include <string>\nextern std::string LANG; struct Ms { std::string getGuiLanguageString() { return LANG; } }; inline Ms ms() { return {}; }\n',
 'card.h': '''#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include <functional>
FILE *cardOpen(const char *, const char *); size_t cardRead(void *, size_t, size_t, FILE *); int cardPut(int, FILE *); void *pageMalloc(size_t); void pageFree(void *);
#define fopen cardOpen
#define fread cardRead
#define fputc cardPut
#define malloc pageMalloc
#define free pageFree
#define tonccpy memcpy
'''}
START = '#undef malloc\n#undef free\n' + '#define CRCPOLY 0xedb88320\nCheatCodelist::~CheatCodelist() {}\nstatic inline u32 gamecode(const char *c) { u32 v; memcpy(&v, c, 4); return v; }\n' + \
    cut(r'^static u32 crc32\(.*?^}\n') + cut(r'^bool CheatCodelist::Search::next\(.*?^}\n') + cut(r'^bool CheatCodelist::Search::more\(.*?^}\n') + cut(r'^bool CheatCodelist::Search::found\(.*?^}\n') + cut(r'^bool CheatCodelist::searchCheatData\(.*?^}\n') + cut(r'^bool CheatCodelist::romData\(.*?^}\n') + '#define HOME_GUEST\n' + \
    cut(r'^bool CheatCodelist::parseFound\(.*?^}\n').replace('(u32)', '(uintptr_t)') + '#undef HOME_GUEST\n' + cut(r'^std::vector<cCheatDatItem> CheatCodelist::getCheatsAlt\(\).*?^}\n') + '''
static void start(const std::string &path) {
	CheatCodelist l; u32 code, header; long pos; size_t size; CHECK(l.romData(path, code, header)); FILE *f = cardOpen("/usrcheat.dat", "rb"); printf("start:");
	if (f && l.searchCheatData(f, code, header, pos, size)) { l.parseFound(f, pos, size, true); auto c = l.getCheatsAlt(); const unsigned out = keepCheatsThatFit(c, cCheatDatItem::ESelected, room); for (auto &x : c) if (x._flags & cCheatDatItem::ESelected) printf(" %ld", long(x._offset) - pos - 3); if (out) printf(" left out %u", out); }
	printf("\\n"); if (f) fclose(f);
}
'''
FILES = {'romsel': ['pages/pageCheats.cpp', 'pages/pageCheats.h', 'pages/pageWords.h', 'cheat.h', 'cheatListFile.h', 'cheatsThatFit.h', 'plainCheats.h', 'plainCheats.cpp', 'plainCheatsFile.h']}
def build(d, change=None, fast=False):
    quiet = ['-w'] if change else []       # a control may leave something unused
    d = Path(tempfile.mkdtemp(dir=d)); (d / 'pages').mkdir(); (d / 'common').mkdir(); (d / 'nds').mkdir()
    for n, t in STUB.items(): (d / n).write_text(t)
    for n in FILES['romsel']:
        p = S / n; t = p.read_text() if p.exists() else '#pragma once\n#include <string>\n#include <string_view>\nstd::u16string pageWords(std::string_view utf8);\n'
        if change and change[0] in t: assert t.count(change[0]) == 1, change; t = t.replace(*change); change = None
        (d / n).write_text(t)
    assert change is None, 'the control changes nothing: %s' % (change,)
    (d / 'start.inc').write_text(START); inc = R / 'universal/include'; (d / 'common/cheatRecord.h').write_text((inc / 'common/cheatRecord.h').read_text())
    flags = ['-std=gnu++17', '-g', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-Wno-sign-compare', '-Wno-unknown-warning-option', '-fno-exceptions', '-fno-rtti', '-DWIDE_TILES', *quiet, '-include', 'card.h', '-I', d, '-I', d / 'pages', '-I', inc] + (['-O2'] if fast else ['-fsanitize=address,undefined', '-fno-sanitize-recover=all'])
    T = R / 'universal/source/tilepage'
    subprocess.run([os.environ.get('CXX', 'c++'), *flags, HERE / 'cheat_pages/test.cpp', d / 'pages/pageCheats.cpp', d / 'plainCheats.cpp', T / 'tilePages.cpp', T / 'tileAsk.cpp', '-o', d / 'a'], check=True); return d / 'a'
def ask(exe, card, *orders):
    r = subprocess.run([str(exe), str(card)], input='\n'.join(orders) + '\n', capture_output=True, encoding='latin1'); assert r.returncode == 0, (orders, r.stdout[-600:], r.stderr[-1500:]); return r.stdout

# ---- a made-up card
def pad(b): return b + bytes(-len(b) % 4)
def item(name, note=b'', on=0, words=2): b = pad(name + b'\0' + note + b'\0') + struct.pack('<I', words) + bytes(range(1, 5)) * words; return struct.pack('<I', len(b) // 4 | on << 24) + b
def group(name, only, items, note=b''): return (name, only, items, note)
def record(title, parts):
    r = pad(title + b'\0'); n = 0; body = b''
    for p in parts:
        if isinstance(p, bytes): body += p; n += 1
        else: name, only, items, note = p; body += struct.pack('<I', len(items) | (0x11 if only else 0x10) << 24) + pad(name + b'\0' + note + b'\0') + b''.join(items); n += 1 + len(items)
    return r + struct.pack('<I', n) + bytes(32) + body
def cheatfile(games):
    at = 0x100 + 16 * (len(games) + 1); at += -at % 512 + 40; head = b''; body = bytes(at - 0x100 - 16 * (len(games) + 1))
    for code, h, r in games: head += struct.pack('<4sIQ', code, h, at + len(body) - (at - 0x100 - 16 * (len(games) + 1))); body += pad(r)
    return b'R4 CheatCode'.ljust(0x100, b'\0') + head + bytes(16) + body
def rom(code, n): b = bytearray(512); b[12:16] = code; b[20] = n; return bytes(b)
def crc(b): return zlib.crc32(b) ^ 0xffffffff
# ---- the file, read on its own: [(place, name, note, words, on)] and groups (place, name, note, only, [cheats])
def lists(f):
    out = {}; p = 0x100; E = []
    while True:
        c, h, o = struct.unpack_from('<4sIQ', f, p); p += 16
        if not o: break
        E.append((c, h, o))
    for i, (c, h, o) in enumerate(E): out.setdefault((c, h), (o, E[i + 1][2] if i + 1 < len(E) else len(f)))
    return out
def entries(f, a, z):
    s = lambda q: (lambda e: (f[q:e], e + 1))(f.index(b'\0', q)); al = lambda q: a + ((q - a + 3) & ~3)
    _, q = s(a); q = al(q); n = struct.unpack_from('<I', f, q)[0] & 0x0fffffff; q += 36; k = 0; top = []
    def one(q): nm, e = s(q + 4); nt, e = s(e); w = struct.unpack_from('<I', f, al(e))[0]; return [q - a, nm, nt, w, f[q + 3]], q + 4 + 4 * (struct.unpack_from('<I', f, q)[0] & 0xffffff)
    while k < n:
        v = struct.unpack_from('<I', f, q)[0]
        if v >> 28 & 1:
            nm, e = s(q + 4); nt, e = s(e); g = [q - a, nm, nt, v >> 24 == 0x11, []]; q = al(e); k += 1 + (v & 0xffffff)
            for _ in range(v & 0xffffff): x, q = one(q); g[4].append(x)
            g[4] = [x for x in g[4] if x[3]]; seen = 0
            for x in g[4]: x[4] = bool(x[4]) and not (g[3] and seen); seen |= x[4]
            if g[4]: top.append(g)
        else:
            x, q = one(q); k += 1
            if x[3]: x[4] = bool(x[4]); top.append(x)
    return top
say = lambda b: b.decode('latin1').translate({i: ' ' for i in range(1, 32)})
def note(b): t = say(b[:1000]); return t[1:-1] if len(t) > 2 and t[0] == '(' and t[-1] == ')' and '(' not in t[1:-1] and ')' not in t[1:-1] else t
def fitted(t, room):
    if 5 * len(t) <= room: return t
    n = len(t)
    while n and 5 * n + 15 > room: n = len(t[:n - 1].rstrip(' :,-'))      # as tileNamed()
    return t[:n] + '...'
is_group = lambda x: isinstance(x[4], list)
def cheat_line(x, rested=False): return '  %s|%s|%s|%s' % (say(x[1]), 'On' if x[4] else '', (note(x[2]) if rested else ' ') if x[2] else '', 'Turn off' if x[4] else 'Turn on')
def page_all(top, title, game, rested=0):
    if len(top) == 1 and is_group(top[0]): return page_group(top[0], game, rested)
    o = ['[%s] %s, %d' % (title, game, len(top))]
    for i, x in enumerate(top):
        if is_group(x): k = sum(c[4] for c in x[4]); o.append('  %s|%s|%s|Open' % (say(x[1]), '%d on' % k if k else len(x[4]), (note(x[2]) if i == rested else ' ') if x[2] else ''))
        else: o.append(cheat_line(x, i == rested))
    return o
def page_group(g, game, rested=0):
    n = len(g[4]); w = 188 if n <= 4 else 180 - 5 * len('%d / %d' % (n, n))
    return ['[%s] %s, %d' % (fitted(say(g[1]), w), note(g[2]) or ('Only one at a time' if g[3] else game), n)] + [cheat_line(x, i == rested) for i, x in enumerate(g[4])]

r = random.Random(9)
def made(card, exe, damage=180):
    wrong = []; last = []
    def need(good, what):
        if not good: wrong.append(what + ''.join('\n        ' + x[:110] for x in last[-14:]))
    long_note = b'Press and hold L+R+Select, then press Up to make it larger, or Down to make it smaller. ' * 6
    H = {n: rom(c, i) for i, (n, c) in enumerate({'one': b'AAAE', 'none': b'BBBE', 'big': b'CCCE', 'single': b'DDDE', 'loose': b'EEEE', 'words': b'FFFE', 'over': b'GGGE'}.items())}
    G = {
     'one': record(b'First', [item(b'Loose 1', b'(Press L+R)'), group(b'Swap', 1, [item(b'S%d' % i, words=100) for i in range(1, 7)]), group(b'Nothing here', 0, [item(b'only text', words=0)]), group(b'Free', 0, [item(b'F1', b'(Press R): (twice)', words=500), item(b'text', words=0), item(b'F2', long_note, words=3400), item(b'F3', b'two\nlines')], b'(Press Select)'), item(b'Loose 2', words=60)]),
     'big': record(b'Big', [group(b'All items', 1, [item(b'%04d ' % i + bytes(r.choice(b'abcdefgh ') for _ in range(r.randrange(1, 14))), long_note if i % 97 == 0 else b'', words=r.randrange(1, 60)) for i in range(1822)])] + [group(b'G%d' % i, i & 1, [item(b'c%d' % k) for k in range(i % 9 + 1)]) for i in range(181)]),
     'single': record(b'Single', [group(b'A group with a rather long name of its own', 0, [item(b'x%d' % i) for i in range(5)])]),
     'loose': record(b'Loose', [item(b'n%d' % i, b'note' if i % 3 else b'') for i in range(182)]),
     'words': record(b'Words', [item(b'only text', words=0), group(b'nor here', 1, [])]),
     'over': record(b'Over', [group(b'Too many', 0, [item(b'A name that takes room %d' % i) for i in range(1500)])])}
    index = [(H[n][12:16], crc(H[n]), G[n]) for n in ('one', 'big', 'single', 'loose', 'words', 'over')]
    f = cheatfile(index); (card / 'plaincheats.bin').write_bytes(b''); dat = card / 'usrcheat.dat'
    for n, b in H.items(): (card / n).write_bytes(b)
    L = lists(f); span = {n: L[H[n][12:16], crc(H[n])] for n in G}
    top = lambda n, b=None: entries(b or dat.read_bytes(), *span[n]); start = lambda n: 'start:' + ''.join(' %d' % c[0] for x in top(n) for c in (x[4] if is_group(x) else [x]) if c[4])
    def marks(n, *names):       # the file with these on
        b = bytearray(f)
        for x in entries(f, *span[n]):
            for c in (x[4] if is_group(x) else [x]):
                if c[1] in names: b[span[n][0] + c[0] + 3] = 1
        return bytes(b)
    dat.write_bytes(f); 
    def run(*o): last[:] = ask(exe, card, *o).splitlines(); return list(last)
    # nothing for this game, and nothing to turn on: no line on the game's page
    need(run('game none') == ['-1 on'] and run('game words') == ['-1 on'], 'no cheats'); need(run('game none', 'page')[1:] == ['no page'], 'no page without a list')
    # what each page shows
    t = top('one'); need(run('game one', 'page') == ['0 on'] + page_all(t, 'Cheats', 'The Game'), 'first page')
    need(run('game one', 'page', 'press 1')[1 + 5:] == page_group(t[1], 'The Game'), 'a group of which only one can be on'); need(run('game one', 'page', 'press 2')[6:] == page_group(t[2], 'The Game'), 'a group with a note')
    need(run('game one', 'page', 'press 2', 'at 1')[-1] == cheat_line(t[2][4][1], True) and len(note(t[2][4][1][2])) > 500, 'a long note comes whole'); need(run('game one', 'page', 'press 2', 'at 1', 'at 2')[-1].split('|')[2] == 'two lines', 'the next note')
    need(run('game single', 'page') == ['0 on'] + page_all(top('single'), 'Cheats', 'The Game'), 'a single group: no page with one line'); need(run('game loose', 'page') == ['0 on'] + page_all(top('loose'), 'Cheats', 'The Game'), '182 cheats without a group')
    t = top('big'); o = run('game big', 'page', 'press 0', 'back', 'memory'); need(o[1:184] == page_all(t, 'Cheats', 'The Game') and o[184:184 + 1823] == page_group(t[0], 'The Game') and o[184 + 1823:-1] == page_all(t, 'Cheats', 'The Game'), '1,822 in one group')
    big = 1822 * 6 + sum(len(c[1]) + 1 for c in t[0][4]); need(o[-1].startswith('largest %d, ' % big) and big < 36864, 'the page takes what was counted: ' + o[-1])
    # switching
    def orders(name, n, *o):    # the file, the pages and a start agree after each step
        dat.write_bytes(n); return run('game ' + name, 'page', *o)
    o = orders('one', f, 'press 0', 'press 1', 'press 2', 'back', 'start'); need(dat.read_bytes() == marks('one', b'Loose 1', b'S3') and o[-6:-1] == page_all(top('one'), 'Cheats', 'The Game') and o[-1] == start('one') and '1 on' in o[-4], 'on')
    o = orders('one', marks('one', b'S2', b'Loose 2'), 'press 1', 'press 4', 'start'); need(dat.read_bytes() == marks('one', b'S5', b'Loose 2') and o[-8:-1] == page_group(top('one')[1], 'The Game') and o[-1] == start('one'), 'only one of the group: the other goes off')
    o = orders('one', marks('one', b'S2'), 'press 1', 'press 1', 'back'); need(dat.read_bytes() == f and o[-5:] == page_all(top('one'), 'Cheats', 'The Game'), 'off again')
    o = orders('one', marks('one', b'S2', b'S4', b'S5'), 'press 1', 'start'); need([x.split('|')[1] for x in o[-7:-1]] == ['', 'On', '', '', '', ''] and o[-1] == start('one'), 'three of them have the mark: the one a start takes is on')
    for k, left in ((1, ()), (3, (b'S4',)), (0, (b'S1',))): orders('one', marks('one', b'S2', b'S4', b'S5'), 'press 1', 'press %d' % k); need(dat.read_bytes() == marks('one', *left), 'and the rest of the marks goes with the first change, %d' % k)
    o = orders('one', f, 'press 2', 'right 0', 'right 0', 'left 2'); need(dat.read_bytes() == marks('one', b'F1') and o[-4:] == page_group(top('one')[2], 'The Game', 2)[0:], 'left and right')
    o = orders('one', f, 'press 2', 'left 0', 'right 0', 'left 0'); need(dat.read_bytes() == f, 'left and right, off again')
    # the loader's room: with one word more than it has it would take none at all
    for spare, good in ((0, True), (-4, False)):
        o = orders('one', marks('one', b'Loose 2', b'S1'), 'room %d' % ((60 + 100 + 3400 + 1) * 4 + spare), 'press 2', 'press 1', 'start'); need(dat.read_bytes() == marks('one', b'Loose 2', b'S1', *([b'F2'] if good else [])) and o[-1] == start('one') and (o[-3].split('|')[2] == WORDS['CH_NO_ROOM']) == (not good), 'the room, %d' % spare)
        o = orders('one', marks('one', b'F2', b'S1'), 'room %d' % ((3400 + 100 + 1) * 4 + spare), 'press 1', 'press 1'); need(dat.read_bytes() == marks('one', b'F2', b'S2' if good else b'S1'), 'the room of the one that goes counts as free, %d' % spare)
    o = orders('one', marks('one', b'F2'), 'room 13604', 'press 2', 'press 0', 'at 1', 'at 0'); need(o[-7].split('|')[2] == WORDS['CH_NO_ROOM'] and o[-1].split('|')[2] == '(Press R): (twice)', 'the reason goes when the list goes on')
    # a card that takes no write, or one and then none
    o = orders('one', marks('one', b'S2'), 'press 1', 'writes 0', 'press 4', 'at 0', 'at 4', 'back'); need(dat.read_bytes() == marks('one', b'S2') and o[18].split('|')[1:3] == ['', WORDS['CH_NOT_SAVED']] and o[15].split('|')[1] == 'On' and '1 on' in o[-3], 'no write: said, and everything as before')
    o = orders('one', marks('one', b'S2'), 'press 1', 'writes 1', 'press 4', 'writes -1', 'back', 'start'); need(dat.read_bytes() == f and o[-1] == 'start:' and o[-4].split('|')[1] == '6', 'the first write only: never two of them on, and the page says what is')
    # read ahead, a step at a time: then neither the line on the game's page nor the page nor the way back asks the card, also after a switch
    dat.write_bytes(f)
    for n in H:
        o = run('ahead ' + n, 'game ' + n, 'page', 'back', 'game ' + n, 'cost'); here = 'read ahead, %s: ' % n
        need(o[0].endswith(' at most 1 reads') and o[-1] == 'cost: on 0, page 0, back 0', here + o[0] + '; ' + o[-1]); need(o[1:-3] == run('game ' + n, 'page')[:len(o) - 4] or n in ('none', 'words'), here + 'the same page')
    o = run('ahead one', 'game one', 'page', 'press 0', 'press 1', 'press 2', 'back', 'back', 'game one', 'cost'); need(o[-2:] == ['2 on', 'cost: on 0, page 0, back 0'], 'back after a switch: ' + o[-1])
    for k in range(1, 9): dat.write_bytes(f); need(run('ahead1 one %d' % k, 'game one', 'page') == run('game one', 'page'), 'pressed before all of it is known, %d' % k); need(run('ahead1 big %d' % k, 'game one', 'page') == run('game one', 'page'), 'another game before, %d' % k)
    need(run('game one', 'forget', 'game one') == ['0 on'] * 2, 'forgotten and asked again')
    # anything pressed anywhere, a card that fails at times, marks that somebody else made: what is kept is what a fresh look finds
    def played(what, *games):
        for n in games:
            for k in range(max(2, damage // 30)):
                b = bytearray(f)
                for x in entries(f, *span[n]):
                    for c in (x[4] if is_group(x) else [x]):
                        if r.random() < .12: b[span[n][0] + c[0] + 3] = 1
                dat.write_bytes(b); o = run('game ' + n, 'play %d %d' % (r.randrange(10 ** 6), 300)); need(o[-1] == 'played: many switched, some failed', what + n + ': ' + '\n'.join(o[-40:]))
    played('played, ', 'one', 'single', 'loose'); dat.write_bytes(f)
    # no memory
    o = orders('big', f, 'refuse 4096', 'press 0', 'at 0', 'back'); need(o[184] == '[All items] %s, 0' % WORDS['CH_NO_MEMORY'] and o[-183:] == page_all(t, 'Cheats', 'The Game'), 'no memory for the group: ' + o[184])
    o = orders('over', f, 'memory'); need(o[1] == '[Cheats] %s, 0' % WORDS['CH_NO_MEMORY'] and o[-1].startswith('largest 5120,'), 'more than the page may take is not asked for: ' + o[-1])
    need(run('refuse 100', 'game one', 'page') == ['-1 on', 'no page'], 'no memory even for a piece')
    # damage: what is said is what a start does. A byte changed anywhere, the file cut anywhere
    lone = cheatfile([index[0]]); a0 = lists(lone)[index[0][0], index[0][1]][0]; spots = [r.randrange(a0, len(lone)) for _ in range(damage * 2 // 3)] + [a0 + k for k in range(0, damage // 3)]
    b = bytearray(lone); q = lone.rindex(b'Loose 2') + 12; assert struct.unpack_from('<I', b, q)[0] == 60; b[q + 1] = 1; dat.write_bytes(b); o = run('game one', 'page', 'start')      # a code that would go on past the end of the file
    need(o == ['0 on', '[Cheats] %s, 0' % WORDS['CH_DAMAGED'], 'start:'], 'one damaged length')
    n = 0
    for at in spots:
        for b in (bytearray(lone), lone[:at]):
            if len(b) == len(lone): b[at] ^= 1 << r.randrange(8)
            dat.write_bytes(b); o = run('game one', 'page', 'press 1', 'start', 'memory'); n += 'damaged' in ''.join(o)
            need(len(b) < len(lone) and o[0] in ('-1 on', '0 on') or len(b) == len(lone), 'cut'); need(dat.read_bytes()[:3] == b[:3] and len(dat.read_bytes()) == len(b), 'nothing longer')
            if any('damaged' in x for x in o): need(o[-2] == 'start:' and dat.read_bytes() == bytes(b), 'damaged: a start takes none, and nothing is written')
    need(n > damage // 3, 'some of them are damage')
    dat.unlink(); need(run('game one', 'page') == ['-1 on', 'no page'], 'no cheat file')
    # with plain cheats: they stand first
    sys.path.insert(0, str(R / 'tools/plain-cheats')); import make_table as T
    dat.write_bytes(f); (card / 'plaincheats.bin').write_bytes(plain_table(T, f, span['one'][0], H['one'], top('one')))
    played('played with plain ones, ', 'one'); dat.write_bytes(f)
    o = run('ahead one', 'game one', 'page', 'press 0', 'press 3', 'back', 'back', 'game one', 'cost'); need(o[0].endswith(' at most 1 reads') and o[-2:] == ['1 on', 'cost: on 0, page 0, back 0'], 'the plain ones read ahead: ' + o[0] + '; ' + o[-1]); dat.write_bytes(f)
    o = run('game one', 'page', 'press 0', 'press 2', 'back', 'press 2'); first = ['[Cheats] The Game, 3', '  Twice as fast|||Turn on', '  Never hungry|||Turn on', '  All cheats|11||Open']; on = [first[0], '  Twice as fast|On||Turn off', *first[2:]]
    need(o[1:5] == first and o[5:9] == on and o[9:14] == page_all(top('one'), 'All cheats', 'The Game') and o[14:18] == on, 'the plain ones: ' + '\n'.join(o))
    need(dat.read_bytes() == marks('one', b'S2'), 'a plain one is on'); o = run('game one', 'page', 'press 2', 'press 1', 'press 4', 'back', 'back', 'at 0'); need(o[0] == '1 on' and o[-6:-2] == first and dat.read_bytes() == marks('one', b'S5'), 'what was chosen in the list is seen on the plain page')
    o = orders('one', marks('one', b'F2'), 'room 13604', 'press 0', 'at 1', 'at 0'); need(o[6].split('|')[2] == WORDS['CH_NO_ROOM'] and o[-1].split('|')[2] == '' and dat.read_bytes() == marks('one', b'F2'), 'no room, on the plain page')
    o = orders('one', f, 'room %d' % ((3400 + 1) * 4), 'press 0', 'press 2', 'press 2', 'press 1', 'start'); need(dat.read_bytes() == marks('one', b'S2') and WORDS['CH_NO_ROOM'] in ''.join(o[-4:]) and o[-1] == start('one'), 'a plain one takes its part of the room in the list, too')
    o = orders('one', f, 'writes 0', 'press 1'); need(o[7].split('|')[1:3] == ['', WORDS['CH_NOT_SAVED']] and dat.read_bytes() == f, 'no write, on the plain page')
    return wrong
def plain_table(T, f, a, head, top):
    pick = [(b'FAST', b'Twice as fast', top[1], top[1][4][1]), (b'FOOD', b'Never hungry', None, top[2][4][2])]; rows = b''
    for key, words, g, c in pick:
        q = a + c[0]; end = q + 4 + 4 * (struct.unpack_from('<I', f, q)[0] & 0xffffff); h = 2166136261
        for b in f[q + 4:end]: h = (h ^ b) * 16777619 & 0xffffffff
        rows += T.ROW.pack(key, words, c[0], g[0] if g else 0, h, c[3], 1)
    return b'PLCH' + struct.pack('<4H', 1, 1, len(pick), T.ROW.size) + struct.pack('<4sIHH', head[12:16], crc(head), 0, len(pick)) + rows

def real(d, dat):
    f = dat.read_bytes(); card = d / 'real'; card.mkdir(); (card / 'usrcheat.dat').write_bytes(f); (card / 'plaincheats.bin').write_bytes(b'')
    exe = build(d, ('stage = CheatCodelist().romData(path, s.code, s.header) ? File : All; break;', '{ const std::string n = path.substr(path.rfind(\'/\') + 1); memcpy(&s.code, n.data(), 4); s.header = strtoul(n.c_str() + 4, nullptr, 16); stage = File; break; }'), True)      # no game files here
    L = lists(f); want = []; names = []
    for (c, h), (a, z) in L.items():
        n = c.decode('latin1') + '%08X' % h
        if not n.isalnum(): continue
        names.append('every ' + n); top = entries(f, a, z); k = sum(len(x[4]) if is_group(x) else 1 for x in top); want.append('== %s %d' % (n, 0 if k else -1))
        if not k: continue
        want += page_all(top, 'Cheats', 'G', -1)
        if not (len(top) == 1 and is_group(top[0])):
            for x in top: want += page_group(x, 'G', 0) if is_group(x) else []
    out = ask(exe, card, *names, 'memory').split('\n'); mem = out[-2]; have = out[:-2]
    for i, (x, y) in enumerate(zip(have, want)): assert x == y, (i, x, y)
    assert len(have) == len(want), (len(have), len(want)); print('real file: %d games, %d lines on their pages, all as in the file; %s' % (len(names), len(want), mem))
    big = max(L, key=lambda k: L[k][1] - L[k][0]); print('the longest list, %d bytes:' % (L[big][1] - L[big][0]), ask(exe, card, 'game %s%08X' % (big[0].decode(), big[1]), 'memory').split('\n')[1], '(the line on the game\'s page)')

def main():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t); card = t / 'card'; card.mkdir(); wrong = made(card, build(t)); assert not wrong, '\n'.join(wrong[:8])
        for what, a, b in (('two of a group stay on', 'bool good = !others || each([&](CheatListWalk &w) { return list.mark(w.at, false); });', 'bool good = true;'), ('the closing word is forgotten', '- before + length + 1) * 4 >', '- before + length) * 4 >'),
                           ('what goes off is not counted as free', 'if (w.on) { had = true; before = w.length; } return true;', 'return true;'), ('the page keeps the old mark of the other', 'if (one) for (int k = 0; k < count; ++k) mark(k, false);', ''), ('the page above does not hear of it', 'first.changed(at, one, to);', ''),
                           ('the note is not asked for again', 'note = noteAt(card.list, at);\n\t\treturn true;', 'note = noteAt(card.list, at);\n\t\treturn false;'), ('a refused write is taken for done', 'if (!good) { again(); return Failed; }', ''), ('a plain one switched is forgotten in the list', 'words += (to ? length : 0) - before;', ''),
                           ('a reason stays on its line', 'whyAt = -1; gone = true;', 'whyAt = -1;'), ('the list switched is forgotten on the plain page', 'if (plain) plain->changed(at, one, to);', ''), ('damage is not seen', 'length > (_list.size() - codes - 4) / 4', 'false'), ('a line of text is taken for a cheat', 'if (!length) continue;', ''), ('two marks count as two', 'head >> 24 && !(one && _chosen)', 'head >> 24'),
                           ("the number on the game's page stays the old one", 'on += int(to) - int(had);', ''), ('a write that failed is not looked at', 'if (!good) { again(); return Failed; }', 'if (!good) return Failed;'),
                           ('a step goes on after it has read', 'do met(s, s.walk->next()); while (stage == now && s.walk && list->reads == was);', 'do met(s, s.walk->next()); while (stage == now && s.walk);'),
                           ('a group with nothing to turn on gets a line', 'if (waits && (met != CheatListWalk::Cheat || !w.group)) to.less(last);', ''), ("another game's cheats are shown", 'kept->path != path || ', ''),
                           ('the page reads the card again', 'l.block ? nullptr : load()', 'load()'), ('the only group is not read ahead', 'deep <= Keep ? Only : Table', 'deep <= 0 ? Only : Table')):
            try: caught = made(card, build(t, (a, b)), 24)
            except (AssertionError, IndexError) as e: caught = ['%s: %s' % (type(e).__name__, e)]     # lines are missing: wrong as well. In the true build above it would end the test
            assert caught, 'not caught: ' + what; print('caught: %s (%s)' % (what, caught[0].split('\n')[0][:90]))
        if len(sys.argv) > 1: real(t, Path(sys.argv[1]))
    print('PASS')
if __name__ == '__main__': main()

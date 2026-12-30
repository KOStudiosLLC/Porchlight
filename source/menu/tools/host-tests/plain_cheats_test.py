#!/usr/bin/env python3
"""The plain cheats (plainCheats.cpp, all of it, with the menu's own search in the cheat file): a game's few codes are found without its
list being loaded, what is on is the list's own mark, and switching changes that mark and nothing else in the file. Too many: refused and
nothing changed. A list that is another one, or cut short: no plain cheats, never a wrong mark. The table in the repository agrees with
cheats.tsv and holds nothing from stay-out.tsv. With controls that must fail.
plain_cheats_test.py USRCHEAT.dat: the repository's table on a real cheat file as well."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import random, re, struct, subprocess, sys, tempfile, zlib
from pathlib import Path
R = Path(__file__).resolve().parents[2]; S = R / 'romsel_dsimenutheme/arm9/source'; sys.path.insert(0, str(R / 'tools/plain-cheats'))
import make_table as T
CHEAT = (S / 'cheat.cpp').read_text().replace('\r\n', '\n')
def cut(p): m = re.findall(p, CHEAT, re.M | re.S); assert len(m) == 1, p; return m[0]
CARD = '''#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
#define tonccpy memcpy
FILE *cardOpen(const char *path, const char *how);
'''
STUB = {'cheat.h': CARD + '''struct CheatCodelist { struct sDatIndex { u32 _gameCode, _crc32; u64 _offset; }; ''' + re.search(r'^  class Search\n.*?^  };\n', (S / 'cheat.h').read_text().replace('\r\n', '\n'), re.M | re.S)[0] + ''' bool searchCheatData(FILE *, u32, u32, long &, size_t &); bool romData(const std::string &, u32 &, u32 &); };
u32 cheatRoomHere();
#define fopen cardOpen
''', 'common/systemdetails.h': '#pragma once\nstruct Sys { bool isRunFromSD() { return true; } }; inline Sys sys() { return {}; }\n',
 'common/twlmenusettings.h': '#pragma once\n#include <string>\nextern std::string LANG; struct Ms { std::string getGuiLanguageString() { return LANG; } }; inline Ms ms() { return {}; }\n'}
PROG = CARD + '''#include "plainCheats.h"
#include "cheat.h"
#include "cheatsThatFit.h"
#include <cstdlib>
#include <iostream>
#undef fopen
std::string LANG = "en", DIR; static u32 ROOM = cheatRoom(false, false); u32 cheatRoomHere() { return ROOM; }
FILE *cardOpen(const char *path, const char *how) { std::string p = path; p = DIR + p.substr(p.rfind('/')); if (p.find("language.ini") != p.npos) p = DIR + "/" + LANG + ".ini"; return fopen(p.c_str(), how); }
static inline u32 gamecode(const char *c) { u32 v; memcpy(&v, c, 4); return v; }
#define CRCPOLY 0xedb88320
''' + cut(r'^static u32 crc32\(.*?^}\n') + cut(r'^bool CheatCodelist::Search::next\(.*?^}\n') + cut(r'^bool CheatCodelist::Search::more\(.*?^}\n') + cut(r'^bool CheatCodelist::Search::found\(.*?^}\n') + cut(r'^bool CheatCodelist::searchCheatData\(.*?^}\n') + cut(r'^bool CheatCodelist::romData\(.*?^}\n') + '''
int main(int, char **argv) {        // orders from stdin: lang X | room N | game FILE | set I ON
	DIR = argv[1]; PlainCheats c; std::string w;
	const auto show = [&] { printf("have %u", c.count()); for (unsigned i = 0; i < c.count(); ++i) printf("|%d %s", c.on(i), c.words(i).c_str()); printf("\\n"); };
	while (std::cin >> w) {
		if (w == "lang") std::cin >> LANG;
		else if (w == "room") std::cin >> ROOM;
		else if (w == "game") { std::cin >> w; const bool y = c.find(DIR + "/" + w); if (y != (c.count() > 0)) return 3; show(); }
		else if (w == "show") show();
		else if (w == "set") { int i, on; std::cin >> i >> on; static const char *const say[] = {"done", "no room", "failed"}; printf("%s\\n", say[int(c.set(i, on))]); }
		fflush(stdout);
	}
}
'''
def build(d, change=None, flags=()):
    d = Path(tempfile.mkdtemp(dir=d))
    for n, t in STUB.items(): (d / n).parent.mkdir(exist_ok=True); (d / n).write_text(t)
    for n in ('plainCheats.h', 'plainCheats.cpp', 'plainCheatsFile.h', 'cheatListFile.h', 'cheatsThatFit.h'):
        t = (S / n).read_text()
        if change and change[0] in t: assert t.count(change[0]) == 1, change; t = t.replace(*change); change = None
        (d / n).write_text(t)
    assert change is None, 'the control changes nothing: %s' % (change,)
    (d / 'a.cpp').write_text(PROG); subprocess.run(['c++', '-std=c++17', '-g', '-O1', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', *flags, '-I', str(d), str(d / 'a.cpp'), str(d / 'plainCheats.cpp'), '-o', str(d / 'a')], check=True); return d / 'a'
def ask(exe, card, *orders):
    r = subprocess.run([str(exe), str(card)], input='\n'.join(orders) + '\n', capture_output=True, text=True); assert r.returncode == 0, r.stderr[-1500:]; return r.stdout.splitlines()

# ---- a made-up card: its cheat file, its games, its table
def pad(b): return b + bytes(-len(b) % 4)
def item(name, note, on, words): b = pad(name + b'\0' + note + b'\0') + struct.pack('<I', len(words)) + struct.pack('<%dI' % len(words), *words); return struct.pack('<I', len(b) // 4 | on << 24) + b
def record(title, parts):
    r = title + b'\0'; r = pad(r); n = 0; body = b''
    for p in parts:
        if isinstance(p, tuple): body += item(*p); n += 1
        else: name, only, items = p['name'], p['only'], p['items']; body += struct.pack('<I', len(items) | (0x11 if only else 0x10) << 24) + pad(name + b'\0\0') + b''.join(item(*i) for i in items); n += 1 + len(items)
    return r + struct.pack('<I', n) + bytes(32) + body
def key(h): return '%08X' % ((zlib.crc32(h) ^ 0xffffffff) & 0xffffffff)
def cheatfile(recs):                                    # [(number, header, record)]
    at = 0x100 + 16 * (len(recs) + 1); t = b''
    for h, r in recs: t += h[12:16] + struct.pack('<III', int(key(h), 16), at, 0); at += len(r)
    return b'R4 CheatCode'.ljust(0x100, b'\0') + t + bytes(16) + b''.join(r for _, r in recs)
def header(code, k): h = bytearray(random.Random(k).randbytes(512)); h[12:16] = code; return bytes(h)
def words(r, n): return [r.randrange(1 << 32) for _ in range(n)]
def rowof(code, h, key_, text, name, number, seen='yes'): return dict(code=code, headers=h, key=key_, words=text, name=name, number=str(number), stays='', seen=seen)
def made(d, exe, r=None):
    """everything a user can do, on one made-up card -> what went wrong"""
    r = random.Random(7); wrong = []; h1, h2, h3, h4 = header(b'AAAE', 1), header(b'BBBE', 2), header(b'CCCE', 3), header(b'AAAE', 4)
    one = [(b'Lives', b'', 0, words(r, 6)), dict(name=b'Folder', only=False, items=[(b'Item %d' % i, b'a note that is long enough', 0, words(r, 2 + i)) for i in range(40)]),
           dict(name=b'Experience', only=True, items=[(b'x%d' % i, b'', 0, [0x12000002, 0, 0, 0] if i == 3 else words(r, 4)) for i in range(2, 9)]), (b'Big', b'', 0, words(r, 3000)), (b'Big 2', b'', 0, words(r, 900)), (b'Hidden', b'', 0, words(r, 2))]
    recs = [(h3, record(b'Before', [(b'Z', b'', 1, words(r, 4))])), (h1, record(b'Game one', one)), (h2, record(b'Two', [(b'Only', b'', 1, words(r, 2))])), (h4, record(b'Game one, another edition', [(b'Lives', b'', 0, words(r, 6))] + one[1:]))]
    f = cheatfile(recs); k = key(h1); rows = [rowof('AAAE', k, 'LIVES', 'Lives never run out', 'Lives', 0), rowof('AAAE', k, 'EXP', 'Twice the experience', 'x2', 41), rowof('AAAE', k, 'EXP3', 'Three times', 'x3', 42), rowof('AAAE', k, 'BIG', 'Big', 'Big', 48), rowof('AAAE', k, 'BIG2', 'Big two', 'Big 2', 49), rowof('AAAE', k, 'HID', 'Only read', 'Hidden', 50, ''), rowof('BBBE', key(h2), 'LIVES', 'Lives never run out', 'Only', 0)]
    t = T.table(f, rows, [])[0]; where = T.lists(f); start = where['AAAE', k][0]; e = T.entries(f[start:where['AAAE', k][1]]); mark = lambda n: start + e[n][0] + 3
    dat = d / 'usrcheat.dat'; (d / 'plaincheats.bin').write_bytes(t)
    for n, h in (('one', h1), ('two', h2), ('three', h3), ('four', h4)): (d / n).write_bytes(h + b'rest')
    (d / 'xx.ini').write_text('[LANGUAGE]\nPC_LIVE = no\nPC_LIVES = Leben gehen nie aus\r\nPC_EXP=Doppelte Erfahrung  \nPC_EXP3 = \nPC_BIG2 = Gro\u00df = zwei\n', encoding='utf-8')
    def need(ok, what): wrong.extend([] if ok else [what])
    def marks(*on): b = bytearray(f); [b.__setitem__(mark(i), 0) for i in range(len(e))]; [b.__setitem__(mark(i), 1) for i in on]; return bytes(b)
    EN = 'have 5|%d Lives never run out|%d Twice the experience|%d Three times|%d Big|%d Big two'
    dat.write_bytes(f); need(ask(exe, d, 'game one') == [EN % (0, 0, 0, 0, 0)] and dat.read_bytes() == f, 'what the game has')
    need(ask(exe, d, 'lang xx', 'game one') == ['have 5|0 Leben gehen nie aus|0 Doppelte Erfahrung|0 Three times|0 Big|0 Gro\u00df = zwei'], 'the words in another language'); need(ask(exe, d, 'lang yy', 'game one') == [EN % (0, 0, 0, 0, 0)], 'a language without a file')
    need(ask(exe, d, 'game two', 'game three', 'game four', 'game nothing') == ['have 1|1 Lives never run out', 'have 0', 'have 0', 'have 0'], 'other games, another edition, no game')
    need(ask(exe, d, 'game one', 'set 0 1', 'game one') == [EN % (0, 0, 0, 0, 0), 'done', EN % (1, 0, 0, 0, 0)] and dat.read_bytes() == marks(0), 'one on: one mark, nothing else')
    need(ask(exe, d, 'game one', 'set 1 1', 'set 0 1', 'game one')[1:] == ['done', 'done', EN % (1, 1, 0, 0, 0)] and dat.read_bytes() == marks(0, 41), 'a second one')
    need(ask(exe, d, 'game one', 'set 2 1', 'show', 'game one')[1:] == ['done', EN % (1, 0, 1, 0, 0), EN % (1, 0, 1, 0, 0)] and dat.read_bytes() == marks(0, 42), 'only one of its folder')
    dat.write_bytes(marks(7, 46, 47)); need(ask(exe, d, 'game one', 'set 1 1')[1:] == ['done'] and dat.read_bytes() == marks(7, 41), 'chosen in the full list: those of the folder go, the others stay')
    need(ask(exe, d, 'game one', 'set 1 0', 'game one')[1:] == ['done', EN % (0, 0, 0, 0, 0)] and dat.read_bytes() == marks(7), 'off again')
    dat.write_bytes(marks(3)); size = (3000 + len(e[3][3]) + 900 + 1) * 4
    need(ask(exe, d, 'room %d' % size, 'game one', 'set 3 1', 'set 4 1', 'game one')[1:] == ['done', 'done', EN % (0, 0, 0, 1, 1)] and dat.read_bytes() == marks(3, 48, 49), 'to the brim')
    dat.write_bytes(marks(3)); need(ask(exe, d, 'room %d' % (size - 4), 'game one', 'set 3 1', 'set 4 1', 'set 3 0', 'set 4 1', 'game one')[1:] == ['done', 'no room', 'done', 'done', EN % (0, 0, 0, 0, 1)] and dat.read_bytes() == marks(3, 49), 'one word too many: refused, nothing changed, and room again after one is off')
    dat.write_bytes(marks(3, 43)); size = (len(e[3][3]) + 4 + 1) * 4; need(ask(exe, d, 'room %d' % size, 'game one', 'set 1 1')[1:] == ['done'] and dat.read_bytes() == marks(3, 41), 'the room of the one it takes the place of counts as free')
    a = start + e[0][0]
    for at in (a + 5, a + 12, a + 20): b = bytearray(f); b[at] ^= 4; dat.write_bytes(b); need(ask(exe, d, 'game one')[0].startswith('have 4|0 Twice'), 'the code is another one now (%d)' % at); need(dat.read_bytes() == bytes(b), 'nothing written')
    dat.write_bytes(f); p = subprocess.Popen([str(exe), str(d)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); p.stdin.write('game one\n'); p.stdin.flush(); need(p.stdout.readline() == EN % (0, 0, 0, 0, 0) + '\n', 'asked first'); b = bytearray(f); b[a + 20] ^= 4; dat.write_bytes(b); o, _ = p.communicate('set 0 1\n'); need(o.splitlines()[-1] == 'failed' and dat.read_bytes() == bytes(b), 'the file changed after it was looked at: nothing written')
    # damaged somewhere else, our own code still whole: going over the list one comes to stand in the middle of x3's code and takes it for a marked one of the folder; or never comes by ours
    for at, v, what in ((start + e[42][0], 2, 'x3 ends in its own code'), (start + 12, 10, 'the list says it is over before ours')):
        b = bytearray(f); assert b[at] in (6, len(e) + 2), b[at]; b[at] = v; dat.write_bytes(b); need(ask(exe, d, 'game one', 'set 1 1')[-1] == 'failed' and dat.read_bytes() == bytes(b), 'damaged elsewhere, nothing written: ' + what)
    lone = cheatfile([(h1, recs[1][1])]); a0 = T.lists(lone)['AAAE', k][0]
    for n in [r.randrange(a0, len(lone)) for _ in range(40)] + [0, 11, 200, 0x100, 0x104, 0x110, a0, len(lone) - 1]: dat.write_bytes(lone[:n]); o = ask(exe, d, 'game one', 'set 0 1', 'set 1 1'); need(dat.stat().st_size == n and sum(x != y for x, y in zip(dat.read_bytes(), lone)) <= 2, 'cut short at %d' % n)
    dat.unlink(); need(ask(exe, d, 'game one', 'set 0 1') == ['have 0', 'failed'] and not dat.exists(), 'no cheat file')
    dat.write_bytes(f)
    for bad in (b'', t[:11], t[:20], t[:-1], b'XXXX' + t[4:], t[:4] + b'\2\0' + t[6:]): (d / 'plaincheats.bin').write_bytes(bad); o = ask(exe, d, 'game one', 'game two'); need(o[1] == 'have 0' and (o[0] == 'have 0' or bad == t[:-1]), 'a table that is not whole')
    return wrong

def main():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t); card = t / 'card'; card.mkdir(); exe = build(t); wrong = made(card, exe); assert not wrong, wrong
        for what, a, b in (('another code is taken for it', 'return sum == row.sum;', 'return true;'), ('the folder is forgotten', 'same = row.folder && at == row.folder;', ''), ('the closing word is forgotten', 'row.length + 1) * 4 > room', 'row.length) * 4 > room'),
                           ('the marks beside it are not counted', 'if (!same) words += length;', 'if (!same) {}'), ('all of the table is offered', 'while (_next < _have && !_rows[_next].seen) ++_next;', ''), ('the mark is written one byte beside', '_start + entry + 3', '_start + entry + 2'), ('a damaged list is gone over all the same', ' || codes + 4 + uint64_t(length) * 4 != end', ''),
                           ('nobody asks whether the walk came by ours', 'return met;', 'return true;'), ('what is on is not read again', '_on[k] = now;', '{}')):
            assert made(card, build(t, (a, b))), 'not caught: ' + what
        # the repository's own table
        rows = T.lines('cheats.tsv'); out = T.lines('stay-out.tsv'); b = (R / 'romsel_dsimenutheme/nitrofiles/plaincheats.bin').read_bytes(); v, games, n, size = struct.unpack_from('<4H', b, 4)
        want = sorted((r['code'], h, r['key'], r['words'], bool(r['seen'])) for r in rows for h in r['headers'].split(',')); have = []
        for i in range(games):
            c, h, first, count = struct.unpack_from('<4sIHH', b, 12 + 12 * i)
            for j in range(first, first + count): x = T.ROW.unpack_from(b, 12 + 12 * games + j * size); have.append((c.decode(), '%08X' % h, x[0].rstrip(b'\0').decode(), x[1].rstrip(b'\0').decode(), bool(x[6])))
        assert b[:4] == b'PLCH' and v == 1 and size == T.ROW.size and len(b) == 12 + 12 * games + n * size and sorted(have) == want, 'plaincheats.bin is not made from this cheats.tsv: tools/plain-cheats/make_table.py'
        assert not {(r['code'], r['name']) for r in rows} & {(o['code'], o['name']) for o in out}, 'a code that must stay out'
        if len(sys.argv) > 1: real(t, Path(sys.argv[1]), rows)
    print('PASS')
def real(t, dat, rows):
    """each plain cheat on, one after the other, then off again: the only bytes that change are the marks of these codes"""
    d = t / 'real'; d.mkdir(); f = dat.read_bytes(); w = T.lists(f); exe = build(t, flags=['-DPLAIN_CHEATS_TRY']); (d / 'plaincheats.bin').write_bytes((R / 'romsel_dsimenutheme/nitrofiles/plaincheats.bin').read_bytes()); (d / 'usrcheat.dat').write_bytes(f); (d / 'usrcheat.dat').chmod(0o644); n = 0
    games = {}
    for r in rows:
        for h in r['headers'].split(','): games.setdefault((r['code'], h), []).append(r)
    src = (d / 'x.cpp'); prog = PROG.replace('const bool y = c.find(DIR + "/" + w)', 'const bool y = c.find(w)'); assert prog != PROG      # no game files here: the number and the header come as a word
    prog = re.sub(r'bool CheatCodelist::romData\(.*?^}\n', 'bool CheatCodelist::romData(const std::string &w, u32 &c, u32 &h) { memcpy(&c, w.data(), 4); h = strtoul(w.c_str() + 4, nullptr, 16); return true; }\n', prog, flags=re.S | re.M); (exe.parent / 'a.cpp').write_text(prog)
    subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-fsanitize=address,undefined', '-DPLAIN_CHEATS_TRY', '-I', str(exe.parent), str(exe.parent / 'a.cpp'), str(exe.parent / 'plainCheats.cpp'), '-o', str(exe)], check=True)
    for (c, h), rs in games.items():
        a, z = w[c, h]; e = T.entries(f[a:z]); was = {i: f[a + x[0] + 3] for i, x in enumerate(e)}; assert not any(was.values()), 'this file has something on already'
        o = ask(exe, d, 'game ' + c + h, *['set %d 1' % i for i in range(len(rs))], 'game ' + c + h); on = bytearray(f)
        for r in rs: on[a + e[int(r['number'])][0] + 3] = 1
        assert o[1:-1] == ['done'] * len(rs) and o[-1] == 'have %d|' % len(rs) + '|'.join('1 ' + r['words'] for r in rs), (c, o); assert (d / 'usrcheat.dat').read_bytes() == bytes(on), c
        o = ask(exe, d, 'game ' + c + h, *['set %d 0' % i for i in range(len(rs))]); assert o[1:] == ['done'] * len(rs) and (d / 'usrcheat.dat').read_bytes() == f, c; n += len(rs)
    print('on the real file: %d plain cheats under %d headers, all found, all on together, each exactly its own mark, all off again: the file as before' % (n, len(games)))
if __name__ == '__main__': main()

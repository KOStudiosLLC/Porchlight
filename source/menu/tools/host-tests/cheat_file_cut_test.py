#!/usr/bin/env python3
"""A cheat file that was cut short while it was copied (usrcheat.dat) never keeps a game from starting.

searchCheatData() walks the list at the front of the file until it meets the empty entry behind the last one. In a cut file
there is none: the read gave nothing, the entry before it stayed, and the walk went on for ever; the menu looks there before
every start (main.cpp prepareCheats). A file cut behind its list named cheats that are not there, and what lay in memory was
taken for them. Run here: the function itself, cut out of each program that has one, on a small whole file and on that file cut
at every length."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, struct, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]
PROGRAMS = ('romsel_dsimenutheme', 'romsel_aktheme', 'romsel_r4theme', 'quickmenu', 'title')
HEAD = r'''
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
typedef uint32_t u32; typedef uint64_t u64;
#define tonccpy memcpy
struct CheatCodelist { struct sDatIndex { u32 _gameCode, _crc32; u64 _offset; }; bool searchCheatData(FILE *, u32, u32, long &, size_t &);
/*SEARCH*/ };
'''
MAIN = r'''
static int cutAt; static u32 game;
static void frozen(int) { char s[80]; write(1, s, snprintf(s, sizeof(s), "FROZEN cut at %d, game %x\n", cutAt, (unsigned)game)); _exit(3); }
int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);     // whole lines only: frozen() writes past stdio
    signal(SIGALRM, frozen); std::string whole; { FILE *f = fopen(argv[1], "rb"); char b[4096]; size_t n; while ((n = fread(b, 1, sizeof(b), f))) whole.append(b, n); fclose(f); }
    for (cutAt = (int)whole.size(); cutAt >= 0; --cutAt) {
        FILE *f = fopen(argv[2], "wb"); fwrite(whole.data(), 1, cutAt, f); fclose(f); f = fopen(argv[2], "rb");
        for (game = 1; game <= 4; ++game) {      // 4 is not in the file
            long at = 0; size_t size = 0; CheatCodelist c; rewind(f); alarm(2); const bool found = c.searchCheatData(f, game, game * 16, at, size); alarm(0);
            printf("%d %u %d %ld %zu\n", cutAt, (unsigned)game, found, found ? at : 0, found ? size : 0);
        }
        fclose(f);
    }
}
'''
# Three games: header, the list at 0x100 with an empty entry behind it, then the records.
records = [b'One\0' * 10, b'Two\0' * 25, b'Three\0\0\0' * 6]; start = 0x100 + 16 * 4; at = []
for r in records: at.append(start); start += len(r)
whole = b'R4 CheatCode'.ljust(0x100, b'\0') + b''.join(struct.pack('<IIQ', i + 1, (i + 1) * 16, a) for i, a in enumerate(at)) + bytes(16) + b''.join(records)
def run(d, name, function, program=None):
    (d / (name + '.cpp')).write_text(HEAD.replace('/*SEARCH*/', SEARCH[program or name]) + function + MAIN); (d / 'whole.dat').write_bytes(whole)
    subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-o', str(d / name), str(d / (name + '.cpp'))], check=True)
    r = subprocess.run([str(d / name), str(d / 'whole.dat'), str(d / (name + '.dat'))], capture_output=True, text=True)
    bad = [l for l in r.stdout.splitlines() if l.startswith('FROZEN')] or ([] if r.returncode == 0 else ['stopped with %d' % r.returncode])
    for l in r.stdout.splitlines():
        if l.startswith('FROZEN'): continue
        cut, game, found, pos, size = map(int, l.split())
        # Found exactly when its record is wholly in the file (the last one ends where the file does: whether it is cut is seen when it is read, cheat_record_cut_test).
        if game == 4: want = (0, 0, 0)
        elif game == 3: want = (1, at[2], cut - at[2]) if cut > at[2] else (0, 0, 0)
        else: want = (1, at[game - 1], len(records[game - 1])) if cut >= at[game - 1] + len(records[game - 1]) else (0, 0, 0)
        if (found, pos, size) != want: bad.append('cut at %d, game %d: found %d at %d, %d bytes; wanted %s' % (cut, game, found, pos, size, want))
    return bad
failed = 0
def say(ok, what):
    global failed
    failed |= not ok; print(('PASS: ' if ok else 'FAIL: ') + what)
def cut_out(p):
    t = (R / p / 'arm9/source/cheat.cpp').read_text().replace('\r\n', '\n'); m = re.findall(r'^bool CheatCodelist::searchCheatData\(.*?^}\n', t, re.M | re.S)
    if len(m) != 1: sys.exit('FAIL: searchCheatData not once in ' + p)
    # The menu's goes through the list in pieces (class Search, cheat.h): that is what is run here, to its end.
    return ''.join(re.findall(r'^bool CheatCodelist::Search::.*?^}\n', t, re.M | re.S)) + m[0]
def search_of(p):
    h = (R / p / 'arm9/source/cheat.h').read_text(); m = re.findall(r'^  class Search\n.*?^  };\n', h, re.M | re.S)
    return 'public:\n' + m[0] if m else ''
SEARCH = {p: search_of(p) for p in PROGRAMS}
if not SEARCH[PROGRAMS[0]]: sys.exit('FAIL: no class Search in the menu')
# A list of three pieces: every place at the edges of one, and a game behind the last.
LONG = r'''
int main(int, char **argv) {
    const int n = 600; FILE *f = fopen(argv[1], "w+b"); char head[0x100] = "R4 CheatCode"; fwrite(head, 1, sizeof(head), f);
    for (u32 i = 1; i <= n + 1; ++i) { CheatCodelist::sDatIndex e{i <= n ? i : 0, i <= n ? i * 16 : 0, i <= n ? 0x100 + 16 * (n + 1) + (i - 1) * 8 : 0}; fwrite(&e, 16, 1, f); }
    for (int i = 0; i < n; ++i) fwrite("cheats..", 1, 8, f);
    int bad = 0; alarm(5);
    for (u32 game : {1u, 2u, 255u, 256u, 257u, 258u, 512u, 513u, 514u, 599u, 600u, 601u}) {
        long at = 0; size_t size = 0; CheatCodelist c; rewind(f); const bool found = c.searchCheatData(f, game, game * 16, at, size);
        if (found != (game <= n) || (found && (at != long(0x100 + 16 * (n + 1) + (game - 1) * 8) || size != 8))) { printf("game %u: found %d at %ld, %zu bytes\n", game, found, at, size); ++bad; }
    }
    return bad != 0;
}
'''
def long_list(d, name, function):
    (d / (name + '.cpp')).write_text(HEAD.replace('/*SEARCH*/', SEARCH[PROGRAMS[0]]) + function + LONG)
    subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-o', str(d / name), str(d / (name + '.cpp'))], check=True)
    r = subprocess.run([str(d / name), str(d / 'long.dat')], capture_output=True, text=True); return r.returncode, r.stdout.strip().splitlines()
with tempfile.TemporaryDirectory() as t:
    d = Path(t)
    for p in PROGRAMS:
        bad = run(d, p, cut_out(p)); say(not bad, '%s: whole, and cut at each of %d lengths%s' % (p, len(whole), ''.join('\n   ' + b for b in bad[:3])))
    f = cut_out(PROGRAMS[0])
    for i, (name, old, new, says) in enumerate((
        ('the walk does not see the end of the file', '    if (!next(aDat)) return false;\n', '    next(aDat);\n', 'FROZEN'),
        ('a record is not looked at', 'return (aPos>0&&aSize&&aPos<_fileSize&&aSize<=(size_t)(_fileSize-aPos));', 'return (aPos&&aSize);', 'found 1'))):
        if f.count(old) != 1: say(False, 'control, not there once: ' + name); continue
        say(any(says in b for b in run(d, 'control%d' % i, f.replace(old, new), PROGRAMS[0])), 'control caught: ' + name)
    code, said = long_list(d, 'long', f); say(not code, 'a list of three pieces, the games at their edges' + ''.join('\n   ' + x for x in said[:3]))
    old, new = '  for (int i=0;i<256;++i)\n', '  next(aDat);\n  for (int i=0;i<256;++i)\n'     # the entry a piece ends with is lost
    if f.count(old) != 1: say(False, 'control, not there once: the edge of a piece')
    else: say(long_list(d, 'longcontrol', f.replace(old, new))[0], 'control caught: the edge of a piece')
print('RESULT:', 'FAIL' if failed else 'PASS'); sys.exit(1 if failed else 0)

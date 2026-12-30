#!/usr/bin/env python3
"""The last game's record in the cheat file (usrcheat.dat) is never read past its end.

It has no end of its own: in a file cut short while it was copied it goes as far as the file does, and the reader took the
memory behind it for names, lengths and codes. Run here, with the address sanitizer: the reader itself, cut out of each program
that has one, on a record of every kind of entry, cut at every length, and on that record with a few bytes spoilt."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, struct, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]
PROGRAMS = ('romsel_dsimenutheme', 'romsel_aktheme', 'romsel_r4theme', 'quickmenu', 'title')
HEAD = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "common/cheatRecord.h"
#if __has_include("cheatListRoom.h")
#include "cheatListRoom.h"
#endif
typedef uint32_t u32; typedef uint64_t u64;
#define tonccpy memcpy
struct cCheatDatItem {
    enum { EFolder = 1, EInFolder = 2, EOne = 4, ESelected = 8, EOpen = 16 };
    std::string _title, _comment; u32 _flags; u64 _offset; std::vector<u32> _cheat;
    cCheatDatItem(const char *t, const char *c, u32 f, u64 o = 0, u32 = 0) : _title(t), _comment(c), _flags(f), _offset(o) {}
};
static size_t recordSize;
struct CheatCodelist {
    std::vector<cCheatDatItem> _data; bool _noRoom = false; void generateList() {}
    bool searchCheatData(FILE *, u32, u32, long &at, size_t &size) { at = 0; size = recordSize; return size; }
    bool parseFound(FILE *, long, size_t, bool); bool parseInternal(FILE *, u32, u32, bool); bool parseInternal(FILE *, u32, u32);
};
'''
MAIN = r'''
static std::string read(const std::string &record, bool chosen) {
    FILE *f = tmpfile(); fwrite(record.data(), 1, record.size(), f); rewind(f); recordSize = record.size();
    CheatCodelist c; const bool ok = CALL; fclose(f); std::string s = ok ? "read" : "none";
    for (auto &i : c._data) { s += "|" + i._title + "," + i._comment + "," + std::to_string(i._flags) + "," + std::to_string(i._offset); if (chosen) for (u32 w : i._cheat) s += " " + std::to_string(w); }
    return s;
}
int main(int, char **argv) {
    std::string whole; { FILE *f = fopen(argv[1], "rb"); char b[4096]; size_t n; while ((n = fread(b, 1, sizeof(b), f))) whole.append(b, n); fclose(f); }
    printf("whole %s\n", read(whole, false).c_str()); printf("chosen %s\n", read(whole, true).c_str());
    for (size_t cut = whole.size() - 1; cut; --cut) for (bool chosen : {false, true}) { const auto s = read(whole.substr(0, cut), chosen); if (s != "none") { printf("cut at %zu: %s\n", cut, s.c_str()); return 1; } }
    std::mt19937 r(1);
    for (int i = 0; i < 20000; ++i) { std::string s = whole; for (int n = 1 + r() % 3; n; --n) s[r() % s.size()] = r() % 3 ? char(r()) : char(r() % 2 ? 0 : 0xff); read(s, i & 1); }
    puts("done");
}
'''
def text(name, note): b = name + b'\0' + note + b'\0'; return b + bytes(-len(b) % 4)
def cheat(name, note, codes, on=False): b = text(name, note) + struct.pack('<%dI' % (len(codes) + 1), len(codes), *codes); return struct.pack('<I', len(b) // 4 | on << 24) + b
def folder(name, note, one, *cheats): return struct.pack('<I', 0x10000000 | one << 24 | len(cheats)) + text(name, note) + b''.join(cheats)
title = b'A game\0'; title += bytes(-len(title) % 4)
lives, sword, bow, last = cheat(b'Lives', b'', [0x02000000, 99], True), cheat(b'Sword', b'long', [1, 2, 3, 4]), cheat(b'Bow', b'', [5, 6], True), cheat(b'Last', b'its note', [7, 8, 9, 10, 11, 12])
record = title + struct.pack('<9I', 6, *range(8)) + lives + folder(b'Weapons', b'one of them', 1, sword, bow) + folder(b'None', b'', 0) + last
on = [record.index(c) + 3 for c in (lives, sword, bow, last)]      # where the file says that a cheat is chosen
ALL = 'chosen read|Lives,,8,%d 33554432 99|Weapons,one of them,1,0|Sword,long,6,%d 1 2 3 4|Bow,,14,%d 5 6|None,,1,0|Last,its note,0,%d 7 8 9 10 11 12' % tuple(on)     # a program that knows no "chosen only"
WHOLE = 'whole read|Lives,,8,%d|Weapons,one of them,1,0|Sword,long,6,%d|Bow,,14,%d|None,,1,0|Last,its note,0,%d' % tuple(on)     # its codes may stay on the card
CHOSEN = 'chosen read|Lives,,8,%d 33554432 99|Bow,,14,%d 5 6' % (on[0], on[2])
def cut_out(p):
    t = (R / p / 'arm9/source/cheat.cpp').read_text().replace('\r\n', '\n')
    for name in ('parseFound', 'parseInternal'):     # one program looks a game up apart from reading it
        m = re.findall(r'^bool CheatCodelist::%s\(.*?^}\n' % name, t, re.M | re.S)
        if len(m) == 1: return m[0]
    sys.exit('FAIL: no reader in ' + p)
def run(d, name, f):
    first = f.split('\n', 1)[0]; call = 'c.parseFound(f, 0, record.size(), chosen)' if 'parseFound' in first else 'c.parseInternal(f, 0, 0%s)' % (', chosen' if 'selectedOnly' in first else '')
    f = f.replace('(u32)', '(uintptr_t)')            # its addresses have 32 bits there and 64 here
    (d / (name + '.cpp')).write_text(HEAD + f + MAIN.replace('CALL', call)); (d / 'record').write_bytes(record)
    subprocess.run(['clang++', '-std=c++17', '-O1', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I' + str(R / 'universal/include'), '-iquote', str(R / PROGRAMS[0] / 'arm9/source'), '-o', str(d / name), str(d / (name + '.cpp'))], check=True)
    r = subprocess.run([str(d / name), str(d / 'record')], capture_output=True, text=True); l = r.stdout.splitlines()
    if r.returncode: return next((x for x in r.stderr.splitlines() if 'ERROR' in x or 'runtime error' in x), l[-1] if l else 'stopped')[:200]
    want = [WHOLE, CHOSEN if 'chosen' in call else ALL, 'done']
    return None if l == want else 'read as\n   %s\nwanted\n   %s' % ('\n   '.join(l), '\n   '.join(want))
failed = 0
def say(ok, what):
    global failed
    failed |= not ok; print(('PASS: ' if ok else 'FAIL: ') + what)
with tempfile.TemporaryDirectory() as t:
    d = Path(t)
    for p in PROGRAMS:
        bad = run(d, p, cut_out(p)); say(not bad, '%s: a whole record, cut at each of %d lengths, spoilt 20000 times%s' % (p, len(record) - 1, '\n   ' + bad if bad else ''))
    f = cut_out(PROGRAMS[0]); old = 'fread(buffer,1,dataSize,aDat)!=dataSize || !cheatRecordWhole(buffer,dataSize)'
    if f.count(old) != 1: say(False, 'control: the check is not there once')
    else: bad = run(d, 'control', f.replace(old, 'fread(buffer,1,dataSize,aDat)!=dataSize')); say(bad and ('AddressSanitizer' in bad or bad.startswith('cut at')), 'control caught, no look at the record: %s' % bad)
print('RESULT:', 'FAIL' if failed else 'PASS'); sys.exit(1 if failed else 0)

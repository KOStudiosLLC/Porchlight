#!/usr/bin/env python3
"""Which game each slot is, kept (navGameIdentity.cpp), with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re, subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]; S = ROOT / 'romsel_dsimenutheme/arm9/source'; I = ROOT / 'romsel_dsimenutheme/arm9/include'
STUBS = r'''
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <unistd.h>
#include <nds/ndstypes.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
extern char gameTid[41][5]; extern u16 headerCRC[41]; extern int bnrRomType[41]; extern bool isHomebrew[41];
struct Settings { bool secondaryDevice = false; int game = 0; }; struct System { bool isRunFromSD() { return true; } };
Settings &ms(); System &sys(); char gamePreviewBucket(const char *); std::string navFileOpsTitle(int);
struct CIniFile { std::string path; CIniFile(const std::string &p) : path(p) {} std::string GetString(const char *, const char *, const char *); };
FILE *playedOpen(const char *, const char *); int playedAccess(const char *, int);
u32 navTicks(); u32 navTicksToUs(u32); namespace NavKeptNames { bool readDetails(); }
#define fopen playedOpen
#define access playedAccess
'''
G, R = 'navGameIdentity.cpp', 'navPageAheadRule.h'
variants = [('real', []),
    ('writes-unheard', [(G, 'if (!navGameMinds(path)) return;', 'if (path) return;')]),
    ('found-out-stays', [(G, ' list.cut(listed);', '')]),
    ('order-unheard', [(G, 'void navGameForget() { for (Known &k : known) k.set = false; }', 'void navGameForget() {}')]),
    ('list-read-once', [(G, '		list = {}; listRead = false; listed = 0;\n		packShut();', '')]),
    ('art-not-minded', [(R, '"/caseart", ', '')]),
    ('every-write-minded', [(R, '	return false;\n}\ninline bool navGameListWritten', '	return true;\n}\ninline bool navGameListWritten')]),
    ('one-answer-only', [(G, 'last = &known[slot];', 'last = known;')]),
    ('cover-asked-once', [(G, 'last->cover = 0;', '')]),
    ('record-asked-at-every-tile', [(G, 'if (const Said *s = recorded(id)) return s->title;', '')]), ('record-of-the-other-card', [(G, ' && s.second == ms().secondaryDevice', '')]), ('record-not-forgotten', [(G, 'for (Said &s : said) s.set = false;', '')]),
    ('covers-not-forgotten', [(G, 'memset(besides, 0, sizeof(besides)); memset(owns', 'memset(owns')]), ('originals-not-forgotten', [(G, ' memset(owns, 0, sizeof(owns));', '')]),
    ('originals-of-the-other-card', [(G, 'add(&card, 1); ', '')]),
    ('half-read-kept', [(G, 'last->set = navSlotReady[slot] && !guessed;', 'last->set = !guessed;')]),
    ('cover-beside-asked-while-it-moves', [(G, 'NavBeside::Cover), !navRowMoves());', 'NavBeside::Cover));')]), ('guess-kept', [(G, 'last->set = navSlotReady[slot] && !guessed;', 'last->set = navSlotReady[slot];')]), ('guess-untold', [(G, 'guessed = true; is = Is::Own;', 'is = Is::Own;')]),
    ('own-case-asked-while-it-moves', [(G, ' && what == Kept::Case && navRowMoves()) guessed = true;', ' && false) guessed = true;')]),
    ('what-is-known-not-looked-at', [(G, '	if (!ask) return -1;\n', ''), (G, '	for (const u32 a : besides) if', '	if (!ask) return -1;\n	for (const u32 a : besides) if')]),
    ('english-never', [(G, 'if (english > 0) inEnglish(out);', '')]), ('english-whatever-is-wished', [(G, 'return there > 0 && original ? lies(key, what, ask) == 0 : there;', 'return there;')]),
    ('what-is-there-once-is-not-shown', [(G, 'return there > 0 && original ? lies(key, what, ask) == 0 : there;', 'return original ? 0 : there;')]), ('english-asked-while-it-moves', [(G, 'last->sum), !moves);', 'last->sum), true);')]),
    ('english-asked-every-time', [(G, 'last->version |= bit;', '')]), ('english-guess-untold', [(G, 'if (english < 0) guessed = true;', 'if (english < 0) ;')]), ('english-not-minded', [(R, '"/en", ', '')]),
    ('english-words', [(G, 'if (!out[0] || !drawnTwice(what)) return out;', 'if (!out[0]) return out;')]), ('both-of-one', [(G, ' && lies(plain, what, true) > 0) return true;', ') return true;')]),
    ('a-step-asks-the-card', [(G, 'if (lies(name, Kept::Cover, false)) return true;', 'if (lies(name, Kept::Cover, true)) return true;')]), ('a-step-asks-who-it-is', [(G, '	for (const bool apart : {false, true}) {', '	navGameKey(slot, Kept::Cover);\n	for (const bool apart : {false, true}) {')]),
    ('a-copys-own-cover-forgotten', [(G, 'for (const bool apart : {false, true}) {', 'for (const bool apart : {false}) {')]), ('a-step-forgets-the-wish', [(G, ' || NavArtwork::original(gameTid[slot], headerCRC[slot])) return false;', ') return false;')]),
    ('icon-read-while-it-moves', [(G, '(!record || namesAnother(id, record->title, title))', '!record')]),
    ('names-one-side-only', [(G, 'if (asks(from - k * way)) return from - k * way; ', '')]),
    ('guess-for-everything', [(G, 'know(slot, what == Kept::Case);', 'know(slot, true);')]), ('asks-while-it-moves', [(G, 'know(slot, what == Kept::Case);', 'know(slot);')])]
# The files themselves carry the ID without "en/": whoever compares it asks for it that way. (Two places did not, and every English box was refused.)
def bare(text): return re.findall(r'memcmp\(h(?:eader)?\s*\+\s*8,(?!\s*NavGameIdentity::keptId\()[^)]*\)', text)
readers = {f: (S / f).read_text() for f in ('gameCase.cpp', 'homeEnding.cpp', 'gameCover.cpp')}
for f, text in readers.items():
    assert 'keptId(' in text and not bare(text), (f, bare(text))
    assert bare(text.replace('NavGameIdentity::keptId(', '(')), f
print('PASS every reader of a box compares its ID without the language; caught where it does not')
with tempfile.TemporaryDirectory(prefix='kept-') as tmp:
    for name, changes in variants:
        work = Path(tmp) / name; (work / 'common').mkdir(parents=True); (work / 'stubs.h').write_text(STUBS); (work / 'nds').mkdir(); (work / 'nds/ndstypes.h').write_text('#pragma once\n#include <cstdint>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;\n')
        for h in ('gamePreview.h', 'iconTitle.h', 'navTrace.h', 'navKeptNames.h', 'ndsheaderbanner.h', 'common/inifile.h', 'common/systemdetails.h', 'common/twlmenusettings.h'):
            (work / h).write_text('#pragma once\n#include "%sstubs.h"\n' % ('../' if '/' in h else ''))
        for d, f in ((S, G), (S, R), (S, 'navGameKey.h'), (I, 'navGameIdentity.h'), (I, 'navFacts.h'), (I, 'navBeside.h'), (S, 'navArtwork.h'), (S, 'navKeptNames.h'), (S, 'ownBox.h')):
            text = (d / f).read_text()
            for file, old, new in changes:
                if file == f: assert text.count(old) == 1, (name, old, text.count(old)); text = text.replace(old, new)
            (work / f).write_text(text)
        subprocess.run(['c++', '-std=c++20', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wno-unused', '-I' + str(work),
            str(ROOT / 'tools/host-tests/nav_game_kept_test.cpp'), str(work / G), '-o', str(work / 'check')], check=True)
        r = subprocess.run([str(work / 'check')], capture_output=True, text=True)
        if not changes: print(r.stdout, end=''); assert r.returncode == 0, r.stderr
        else: assert r.returncode != 0 and 'ssertion' in r.stderr, (name, r.stdout, r.stderr); print('PASS caught negative control:', name)

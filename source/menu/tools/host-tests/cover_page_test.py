#!/usr/bin/env python3
"""The large cover's page (pages/coverPage.cpp): the small cover, whole or not yet, the one ring round what is seen above, the way in and out, its room, no memory, B. ASan + UBSan; then faults are planted, and each has to be found."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent; TOP = HERE.parents[1]; SRC = TOP / 'romsel_dsimenutheme/arm9/source'
FAULTS = [('	draw(to);\n	for (int y', '	for (int y'), ('if (!has) *d =', 'if (false) *d ='), ('else if (colorTable) *d =', 'else if (false) *d ='), ('ring(is, false); is', 'is'), ('is = next; ring(is, true);', 'is = next;'), ('if (due && store) {', 'if (due) {'),
          ('if (pic.anew) whole();', ''), ('if (v.scale <= v.fitScale()) laid = Rect();', 'if (false) laid = Rect();'), ('laid = next = is = Rect();', ''), ('pic.is = Picture::Goes; else giveBack();', 'giveBack(); else giveBack();'), ('if (by == TilePage::Away) { giveBack(); return; }', 'if (by == TilePage::Away) return;'),
          ('if (coverWaits == this) coverWaits = nullptr;', ''), ('{ if (!by) return; pic.is', '{ pic.is'), ('(pic.room[k] + 1) & ~1', 'pic.room[k]'), ('due = false; next = laid;', 'next = laid; is = next;'), ('if (fresh & KEY_B) leaving = true;', ''), ('due = false; draw(store); pic.anew = true;', 'due = false; draw(store);'), ('due = false; draw(store);', 'draw(store);'), ('reader.sample(pad);', ''),
          ('const bool pale = light(most) > 400;', 'const bool pale = false;'), ('{ pic.is = Picture::Stands; anew = true; }', 'anew = true;'), ('< 0) { giveBack(); delete[] to; return false; }', '< 0) { giveBack(); return false; }'), ('< 0) { giveBack(); delete[] to; return false; }', '< 0) { delete[] to; return false; }'), ('!TilePage::turning() && can(side)', 'can(side)'), ('ahead[side].got == 4) { turn(side); shown(); }', 'false) { turn(side); shown(); }'),
          ('if (has || !store || !can(side)) return;', 'if (!store || !can(side)) return;'), ('forget(ahead[!first]);', 'coverForget();'), ('side = first; take();', 'side = !first; take();'), ('if (a.of != key) {', 'if (a.of.empty()) {'),
          ('ends(a, -1);\n		else if', 'a.got = 4;\n		else if'), ('void ends(Small &a, int got) { if (a.file) fclose(a.file);', 'void ends(Small &a, int got) {')]
keys = (SRC / 'navInput.h').read_text(); a = keys.index('struct NavReaderMoves')
STUBS = {'navInput.h': keys[a:keys.index('\n};', keys.index('struct NavReaderButtons')) + 3] + '\ninline int enterCriticalSection() { return 0; } inline void leaveCriticalSection(int) {}', 'gameCase.h': '#include <cstdio>\nFILE *gameCaseFaceFile(const char *key, bool back); const uint16_t *gameCaseFace(const char *, bool);', 'gameCaseDrawn.h': 'namespace GameCaseDrawn { inline bool is(const char *k) { return *k == 126; } }', '../common/tonccpy.h': '#include <cstring>\ninline void tonccpy(void *a, const void *b, unsigned n) { memcpy(a, b, n); }', 'sound.h': 'struct Snd { void updateStream() {} }; inline Snd &snd() { static Snd s; return s; }', 'language.h': '#include <string>\nextern std::string STR_BACK;', 'graphics/themeLook.h': '#include "tileLook.h"\nconst TileKept *themeLook();',
         'graphics/tilePageMenu.h': 'extern void (*volatile tilePageAlso)();',
         'graphics/draw2d.h': '#include <cstring>\n#define KEY_B 2\nu32 *d2RoomAt(int); int d2RoomTake(int, int *); void d2RoomBack(int, int); void d2OwnPicture(int, int, int); u16 *d2BaseRowsAt();'}
def run(d, a='', b=''):
    d.mkdir(); (d / 'source/pages').mkdir(parents=True); (d / 'source/graphics').mkdir(); (d / 'common').mkdir()
    for f in ('pages/coverPage.h', 'pages/coverPage.cpp', 'pages/pageWords.h', 'penWindow.h', 'gameCoverView.h'):
        t = (SRC / f).read_text()
        if a and f == 'pages/coverPage.cpp':
            if t.count(a) != 1: return f'its place is there {t.count(a)} times'
            t = t.replace(a, b)
        (d / 'source' / f).write_text(t)
    for f, t in STUBS.items(): (d / 'source' / f).write_text('#pragma once\n' + t + '\n')
    c = subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-O1', '-g', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-misleading-indentation', *(['-w'] if a else ['-Werror']), '-fsanitize=address,undefined', '-I', d, '-I', HERE / 'tile_page', '-I', TOP / 'universal/include', HERE / 'cover_page/test.cpp', '-o', d / 'exe'], capture_output=True, text=True)
    if c.returncode: return 'it does not build: ' + c.stderr[-3000:]
    r = subprocess.run([d / 'exe'], capture_output=True, text=True, timeout=300)
    return r.returncode, ((r.stdout.strip().splitlines() or [''])[-1] + ' ' + ' '.join(x for x in r.stderr.splitlines() if 'ERROR' in x or 'runtime error' in x))[:200]
with tempfile.TemporaryDirectory() as t:
    r = run(Path(t) / 'as it is'); print('as it is:', r)
    if not isinstance(r, tuple) or r[0]: sys.exit(1)
    with ThreadPoolExecutor(3) as p: all_ = list(p.map(lambda n: run(Path(t) / f'fault{n}', *FAULTS[n]), range(len(FAULTS))))
    bad = 0
    for n, r in enumerate(all_):
        ok = isinstance(r, tuple) and (r[0] or (sys.platform == 'darwin' and 'giveBack(); delete[] to;' in FAULTS[n][0] and r[1].startswith('ok'))); bad += not ok;      # (that one only loses memory: a Mac's compiler has nothing that sees it)
        print(f'fault {n} {"noticed" if ok else "NOT FOUND"}: {r[1] if isinstance(r, tuple) else r} | {FAULTS[n][0][:60]}')
    if bad: sys.exit(1)
    print(f'{len(FAULTS)} planted faults, all found')

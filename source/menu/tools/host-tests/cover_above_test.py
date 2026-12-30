#!/usr/bin/env python3
"""The large cover above its page (pages/coverAbove.cpp): what stood there stays until the first look is whole, then exactly the scan, both screens turned in one refresh, any key at any time, little memory, spoiled
files, a changed copy's, an English one, a program's own (a PNG); everything given back. Random runs, ASan + UBSan; then faults are planted, and each must be noticed."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent; TOP = HERE.parents[1]; SRC = TOP / 'romsel_dsimenutheme/arm9/source'
keys = (SRC / 'navInput.h').read_text(); a = keys.index('struct NavReaderMoves'); READER = keys[a:keys.index('\n};', keys.index('struct NavReaderButtons')) + 3]
A, B, H = 'pages/coverAbove.cpp', 'pages/coverPage.cpp', 'pages/coverPage.h'
FAULTS = [
    (A, 'if (!next.holds(view)) view = old;', ''), (A, '&& next.holds(next.view) && page.can(asked)', '&& page.can(asked)'), (A, 'page.turn(side); page.part(next.view);', 'page.part(next.view);'), (A, 'if (gamePreviewOwnsTopScreen()) gamePreviewTick();', ''),
    (A, 'if (page) page->shown();', ''), (A, 'NavGameIdentity::keptId(key.c_str())', 'key.c_str()'), (A, 'ManualTiles::seen(dots + has / 2, (to - has) / 2, colorTable);', ''), (A, 'if (now != OwnBox::Now::Busy && now != OwnBox::Now::Done) { error = Damaged; return; }', ''), (A, '!(none && instead(other, W * H * 2))', 'true'), (A, 'other.space < need', 'false'), (A, 'brings && all.width && all.holds(all.view)', 'brings && all.has'), (B, 'if (const u16 *const box = gameCaseFace(key.c_str(), back))', 'if (const u16 *const box = nullptr)'), (A, 'if (brings) gameCasePausePaint(true);', ''), (A, 'return up || !goesOn;', 'return false;'), (A, 'space = other.space;', 'space = need;'), (A, 'space = all - used;', 'space = bytes;'), (A, 'if (stands) gamePreviewReleaseHeld();', 'gamePreviewReleaseHeld();'), (A, 'under = stands && ', 'under = '), (A, 'side = !side; error = scan[side].error = nullptr;', ''), (A, 'other.ends(); other.none = true;', 'other.none = true;'), (A, '~Scan() { ends(); }', ''), (A, 'if (lent) navRingReturnArt();', ''), (A, 'put(&page, [&](u16 *out) { tonccpy(out, look.picture.get(), Dots * 2); });', ''), (A, 'if (stands) gamePreviewReleaseHeld(); ', ''), (A, 'gamePreviewExitHold(0);', ''), (A, 'if (each) each();', ''), (B, 'reader.previous = pad & ~fresh; ', ''), (H, 'flips ? 0 : -1', '-1'),
    (A, 'file = nullptr; error = nullptr; picture.reset();', 'file = nullptr; picture.reset();'),
    (A, 'ManualTiles::seen(dots, width * many, colorTable);', ''), (A, 'ManualTiles::seen(dots + has / 2, n / 2, colorTable);', ''), (A, 'fseek(all.file, 32, SEEK_SET);', ''), (A, 'const bool goesOn = gamePreviewOwnsTopScreen();', 'const bool goesOn = true;'),
    (A, "goesOver(nullptr, look.picture.get(), stood.get()); tex().drawTopImage(stood.get());", ''), (A, 'gameCasePausePaint(false);', ''), (A, 'if (!error && look.ready()) {', 'if (!error && look.row > 60) {'), (A, 'left() < bytes + Keep', 'false'),
    (B, "for (Small &a : ahead) forget(a);", 'forget(ahead[0]);'), (B, 'const Small &a = ahead[side];', 'const Small &a = ahead[0];'), (B, 'draw(store); pic.anew = true;', 'draw(store);'), (B, 'else if (colorTable) *d =', 'else if (false) *d ='),
]
STUBS = {
    'source/gameCase.h': '#include <cstdio>\nFILE *gameCaseFaceFile(const char *key, bool back); const uint16_t *gameCaseFace(const char *, bool); const uint16_t *gameCaseFace(const char *, bool); void gameCasePausePaint(bool);', 'source/gameCover.h': '#include <string>\nvoid gameCoverTakes(bool); void gameCoverPath(char *, size_t, const std::string &, bool);', 'source/fileBrowse.h': '#define CURPOS 7',
    'source/gameCaseDrawn.h': '#include "ownBox.h"\nnamespace GameCaseDrawn { inline bool is(const char *k) { return *k == 126; } OwnBox::From from(int); }',
    'source/ownBox.h': '#include <nds/ndstypes.h>\nnamespace OwnBox { enum class Side : u8 { Front, Back }; struct From { int slot; }; enum class Now { Busy, Done, Broken, NoRoom }; struct Reader { Reader(); ~Reader(); bool look(const From &); bool size(Side, int &, int &, bool &); void whole(u16 *, bool); Now lines(int); size_t share(size_t) const; int side = 0, row = 0; bool half = false; u16 *to = nullptr; }; }', 'source/gamePreview.h': 'void gamePreviewReleaseHeld(); bool gamePreviewClipUp(); bool gamePreviewOwnsTopScreen(); void gamePreviewTick(); void gamePreviewRelease(bool, bool); void gamePreviewExitHold(unsigned);',
    'source/gameSfx.h': 'void gameSfxService(); void gameSfxRelease();', 'source/manualTiles.h': '#include <cstdint>\n#define SCAN_NO_MEMORY_TEXT "Not enough memory."\nnamespace ManualTiles { inline void seen(uint16_t *d, uint32_t n, const uint16_t *f) { if (f) for (uint32_t i = 0; i < n; ++i) d[i] = f[d[i] & 0x7fff] | (d[i] & 0x8000); } }',
    'source/navInput.h': READER,
    'source/navRing.h': 'u8 *navRingBorrowArt(u32, u32 *); void navRingReturnArt();', 'source/navTrace.h': 'bool navTrace();', 'source/navCatalogue.h': 'void navLogNote(const char *);', 'source/sound.h': 'struct Snd { void updateStream(); }; Snd &snd();', 'source/language.h': '#include <string>\nextern std::string STR_BACK;',
    'source/graphics/themeLook.h': '#include "tileLook.h"\nconst TileKept *themeLook();', 'source/graphics/tilePageMenu.h': 'extern void (*volatile tilePageAlso)();',
    'source/graphics/draw2d.h': 'u32 *d2RoomAt(int); int d2RoomTake(int, int *); void d2RoomBack(int, int); void d2OwnPicture(int, int, int); u16 *d2BaseRowsAt();',
    'source/graphics/ThemeTextures.h': 'struct ThemeTextures { static u16 *bgSubShadow(); static void queueBgSubCommit(); static u32 beginCompose(); static void endCompose(u32, int, int, bool); static void drawTopImage(const u16 *); }; inline ThemeTextures &tex() { static ThemeTextures t; return t; }',
    'common/tonccpy.h': '#include <cstring>\ninline void tonccpy(void *a, const void *b, unsigned n) { memcpy(a, b, n); }', 'common/twlmenusettings.h': 'struct Settings { bool secondaryDevice = false; }; Settings &ms();',
    'malloc.h': 'struct mallinfo { int fordblks, uordblks; }; struct mallinfo mallinfo();',
    'nds.h': '#include <nds/ndstypes.h>\n#include <cstring>\nint vcount();\n#define REG_VCOUNT vcount()\nenum { KEY_A = 1, KEY_B = 2, KEY_RIGHT = 16, KEY_LEFT = 32, KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048, KEY_TOUCH = 4096 };\ninline int enterCriticalSection() { return 0; } inline void leaveCriticalSection(int) {}',
}
def run(d, fault=None):
    (d / 'source/pages').mkdir(parents=True); (d / 'source/graphics').mkdir(); (d / 'common').mkdir(); (d / 'sd:/_nds/TWiLightMenu/coverart').mkdir(parents=True); (d / 'sd:/_nds/TWiLightMenu/en/coverart').mkdir(parents=True)
    for f in ('pages/coverPage.h', B, 'pages/coverAbove.h', A, 'pages/pageWords.h', 'pages/pageLoop.h', 'penWindow.h', 'gameCoverView.h', 'coverPaint.h', 'graphics/clipOnto.h', 'previewMotion.h'):
        t = (SRC / f).read_text()
        if fault and f == fault[0]:
            if t.count(fault[1]) != 1: return f'its place is there {t.count(fault[1])} times'
            t = t.replace(fault[1], fault[2])
        (d / 'source' / f).write_text(t)
    for f, t in STUBS.items(): (d / f).write_text('#pragma once\n' + t + '\n')
    c = subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-O1', '-g', '-w', f'-DRUNS={200 if fault else 300}', '-fsanitize=address,undefined', '-fno-sanitize=pointer-overflow', '-I', d, '-I', HERE / 'tile_page', '-I', TOP / 'universal/include', '-I', TOP / 'romsel_dsimenutheme/arm9/include', HERE / 'cover_above/test.cpp', '-o', d / 'exe'], capture_output=True, text=True)
    if c.returncode: return 'it does not build: ' + c.stderr[-3000:]
    try: r = subprocess.run([d / 'exe'], capture_output=True, text=True, timeout=240, cwd=d)
    except subprocess.TimeoutExpired: return 1, 'it never ends'
    return r.returncode, (' / '.join(r.stdout.strip().splitlines()[-2:]) + ' ' + ' '.join(x for x in r.stderr.splitlines() if 'ERROR' in x or 'runtime error' in x))[:330]
with tempfile.TemporaryDirectory() as t:
    r = run(Path(t) / 'as it is'); print('as it is:', *(r if isinstance(r, tuple) else [r]))
    if not isinstance(r, tuple) or r[0]: sys.exit(1)
    with ThreadPoolExecutor(3) as p: all_ = list(p.map(lambda n: run(Path(t) / f'fault{n}', FAULTS[n]), range(len(FAULTS))))
    bad = 0
    for n, r in enumerate(all_):
        ok = isinstance(r, tuple) and r[0]; bad += not ok; print(f'fault {n} {"noticed" if ok else "NOT FOUND"}: {r[1] if isinstance(r, tuple) else r} | {FAULTS[n][1][:60]}')
    if bad: sys.exit(1)
    print(f'{len(FAULTS)} planted faults, all found')

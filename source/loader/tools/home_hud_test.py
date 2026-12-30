#!/usr/bin/env python3
"""Run the actual hud.c, hud7.c's rule and the pill's pictures on this computer against a modelled console memory.

  home_hud_test.py <the menu's universal/include folder>

Checked: the sprite pictures are the ones mkart.cpp makes from the menu's hudPillArt.h, and every picture the pill can show is
the menu's compose() dot by dot; hudCore.h is the menu's, byte for byte; a press runs the whole way (in, held, out) and every
word of the game's is back after each frame, also those the game wrote while the pill was up; a game that leaves no room gets
nothing; one that uses the line interrupt, keeps interrupts closed over the blank's end or writes its sprites late gets the pill
another way or not at all, as home_hud.h and hud.c say; Home's request takes the pill away at once; the stub is given back at the end."""
from pathlib import Path
import ctypes as C, filecmp, random, subprocess, sys, tempfile
root = Path(__file__).resolve().parents[1]; menu = Path(sys.argv[1])
src = root / 'retail/homehud/source'; inc = root / 'retail/common/include'
assert filecmp.cmp(menu / 'common/hudCore.h', inc / 'hudCore.h', shallow=False), 'hudCore.h is not the menu\'s'
HOST = r'''
#include <stdint.h>
#include <string.h>
uint8_t mIo[0x2000], mPal[0x800], mOam[0x800], mA[0x40000], mB[0x20000], mLink[0x1000];
uintptr_t hw(uint32_t a) {
  switch (a >> 24) { case 4: return (uintptr_t)mIo + (a & 0x1FFF); case 5: return (uintptr_t)mPal + (a & 0x7FF); case 7: return (uintptr_t)mOam + (a & 0x7FF);
    case 6: return a & 0x200000 ? (uintptr_t)mB + (a & 0x1FFFF) : (uintptr_t)mA + (a & 0x3FFFF); default: return (uintptr_t)mLink + (a & 0xFFF); } }
void hsvDcInvalidateLine(const volatile void *p) { (void)p; }
void hsvDcCleanLine(const volatile void *p) { (void)p; }
#define HW(a) hw((uint32_t)(a))
#define HUD_HOST 1
#include <stdbool.h>
int mWaits; static bool waits(const uint32_t *sp) { (void)sp; return mWaits; }
#include "hud.c"
void tStep(void) { hsvHud(0); }
void tDraw(uint16_t *out, int fill, int value, int kind, int stepAge, int dir) {   /* 32x64, as compose() lays it */
  static HudState H; HudLaneFrame f; memset(&f, 0, sizeof f); f.fill = fill; f.value = (uint16_t)value; f.key = (uint16_t)kind; f.stepAge = (uint16_t)stepAge; f.stepDir = (int8_t)dir;
  draw(&H, &f); memset(out, 0, 32 * 64 * 2); const uint32_t *t = H.tile;
  for (int p = 0; p < 4; p++) for (int r = 0; r < 4; r++) for (int c = 0; c < kPieceWide[p]; c++, t += 8) for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
    const unsigned i = t[y] >> (4 * x) & 15u; if (i) out[(kPieceY[p] + r * 8 + y) * 32 + 4 + kPieceX[p] + c * 8 + x] = H.colour[i - 1] | 0x8000; } }
void tColours(uint16_t *c) { c[0] = HUD_BG; c[1] = HUD_INK; c[2] = HUD_ACCENT; }
uint32_t tSize(void) { return sizeof(HudState); }
void *tState(void) { return &hud; }
int tLook(void) { return (int)look(&hud); }
void tNumbers(uint32_t *o) { o[0] = hud.on; o[1] = hud.in; o[2] = hud.shown; o[3] = hud.ends; o[4] = hud.engine; for (int i = 0; i < NO_COUNT; i++) o[5 + i] = hud.skipped[i]; o[16] = hud.opened; o[17] = hud.lateOpen; o[18] = hud.lateShut; }
void tNewGame(void) { memset(&hud, 0, sizeof hud); }
void tPress(int v, int l, int select) { volatile HsvHud *m = (volatile HsvHud *)(mLink + HSV_HUD_OFFSET); hsvHudPress(m, (unsigned)v, (unsigned)l, (unsigned)select); m->seq++; ((HsvLink *)mLink)->a7.phase = HSV_A7_REQUEST; }
void tLevels(int v, int l) { volatile HsvHud *m = (volatile HsvHud *)(mLink + HSV_HUD_OFFSET); m->volume = (uint8_t)v; m->light = (uint8_t)l; }
'''
ART = r'''
#include "common/hudPillArt.h"
extern "C" void tCompose(uint16_t *f, int fill, int mute, int kind, int ripple, int dir, uint16_t bg, uint16_t ink, uint16_t accent) {
  hudPill::compose(f, fill, mute, kind, ripple, dir, bg, ink | 0x8000, accent | 0x8000, true, HUD_VOLUME_MAX); }
'''
with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    subprocess.run(['c++', '-std=c++17', '-I', str(menu), str(root / 'tools/home-hud/mkart.cpp'), '-o', str(d / 'mkart')], check=True)
    assert subprocess.run([str(d / 'mkart')], check=True, capture_output=True).stdout == (src / 'hud_art.h').read_bytes(), 'hud_art.h is not mkart.cpp\'s'
    (d / 'host.c').write_text(HOST); (d / 'art.cpp').write_text(ART)
    san = [] if '--plain' in sys.argv else ['-fsanitize=undefined', '-fno-sanitize-recover=all']
    subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', *san, '-fPIC', '-c', '-I', str(src), '-I', str(inc), str(d / 'host.c'), '-o', str(d / 'host.o')], check=True)
    subprocess.run(['c++', '-std=c++17', '-O1', '-fPIC', '-c', '-I', str(menu), str(d / 'art.cpp'), '-o', str(d / 'art.o')], check=True)
    subprocess.run(['c++', '-shared', *san, str(d / 'host.o'), str(d / 'art.o'), '-o', str(d / 'hud.dylib')], check=True)
    L = C.CDLL(str(d / 'hud.dylib'))
    def area(name, n): return (C.c_uint8 * n).in_dll(L, name)
    io, pal, oam, objA, objB, link = area('mIo', 0x2000), area('mPal', 0x800), area('mOam', 0x800), area('mA', 0x40000), area('mB', 0x20000), area('mLink', 0x1000)
    def w16(m, a, v): m[a] = v & 255; m[a + 1] = v >> 8 & 255
    def w32(m, a, v): w16(m, a, v & 0xFFFF); w16(m, a + 2, v >> 16)
    def r16(m, a): return m[a] | m[a + 1] << 8
    def r32(m, a): return r16(m, a) | r16(m, a + 2) << 16
    # every picture
    A = (C.c_uint16 * 2048)(); B = (C.c_uint16 * 2048)(); col = (C.c_uint16 * 3)(); L.tColours(col); n = 0
    for kind, top in ((1, 31), (2, 4)):
        for value in range(top + 1):
            for fill in sorted({max(0, min(top * 256, value * 256 + o)) for o in (-256, -255, -131, -77, -8, -1, 0, 1, 7, 100, 255)}):
                for age, dirn in ((200, 1), (0, 1), (3, 1), (6, 1), (10, 1), (0, -1), (5, -1), (9, -1)):
                    L.tDraw(A, fill, value, kind, age, dirn)
                    q = fill * 31 // 4 if kind == 2 else fill
                    L.tCompose(B, q, kind == 1 and value == 0, kind, age + 2 if age <= 10 else 0, dirn, col[0], col[1], col[2])
                    assert bytes(A) == bytes(B), ('picture', kind, value, fill, age, dirn); n += 1
    # the whole way, over made-up games
    num = (C.c_uint32 * 19)()
    def numbers(): L.tNumbers(num); return list(num)
    LINE, STAT, IE, IF = 6, 4, 0x210, 0x214
    def step(line):
        w16(io, LINE, line)
        stub((4 if r16(io, STAT) >> 8 == line and r16(io, STAT) & 0x20 and r32(io, IE) & 4 else 0) | (1 if line == 192 else 1 << 18))
    def stub(flags):                                                                     # card_engine_header.s homeVector
        global visits
        phase = r32(link, 12); w32(io, IF, flags)
        if phase == 1 or phase >> 31 and flags & phase: L.tStep(); visits += 1
        w32(io, IF, 0)
    def pressed(): return r32(link, 12) != 0
    def ask(seq): w32(link, 4, seq); w32(link, 12, 1)                                    # Home, as ce7 does
    rnd = random.Random(5); runs = frames = visits = 0; wait = C.c_int.in_dll(L, 'mWaits')
    for game in range(400):
        for m in (io, pal, oam, objA, objB, link): C.memset(m, 0, len(m))
        second = rnd.random() < .5; e = 0x1000 if second else 0; o0 = 0x400 if second else 0; mem = objB if second else objA
        w32(link, 0xD00, 100 + game)                                                     # a press is never the one before
        for m in (pal, oam): m[:] = rnd.randbytes(len(m))
        mem[:] = rnd.randbytes(len(mem))
        w16(io, 0x304, 0x0203 | (0 if second else 0x8000)); shift = rnd.randrange(4 if not second else 3); flat = rnd.random() < .7
        w32(io, e, 0x11000 | (0x10 | shift << 20 if flat else 0) | 0x80000000)
        if second: io[0x243] = 0x84
        else: io[0x240] = 0x82; io[0x241] = 0x8A
        few = rnd.choice((0, 5, 40, 100))
        for i in range(128):
            a = o0 + i * 8
            if i >= few: w16(oam, a, 0x200)
            else: w16(oam, a, rnd.randrange(256) | rnd.choice((0, 0x4000, 0x8000)) | rnd.choice((0, 0x2000)))
            w16(oam, a + 2, rnd.randrange(512) | rnd.randrange(4) << 14); w16(oam, a + 4, rnd.randrange(1024) | rnd.randrange(4) << 10 | rnd.randrange(12) << 12)
        w16(io, STAT, rnd.choice((0x18, 0x5508))); w32(io, IE, 1 | 1 << 18); was = (r16(io, STAT), r32(io, IE))
        L.tLevels(16, 2); before = numbers(); shown = 0; ended = 0; idle = rnd.choice((0, 150, 170, 999)); go = rnd.choice((0, 50, 65, 999))
        L.tPress(17, 2, 0); wait.value = 0
        side = lambda: [bytes(m) for m in (pal, oam, objA, objB)]
        want = side(); mine = 3 if second else 2
        for f in range(260):
            wait.value = 0; up = numbers()[1]; step(100)
            for line in range(142, 190, 12):                                             # the game waits from a row on, or never
                wait.value = line >= idle; step(line)
                if line >= idle: assert side() == want and not numbers()[1], 'not out while the game waits'
                else: assert numbers()[1] == up
            step(192)
            assert side() == want and not numbers()[1], 'the game\'s words are not back'
            if rnd.random() < .5:                                                        # the game writes its own things in the blank
                for _ in range(20): k = rnd.randrange(len(mem) - 4) & ~3; w32(mem, k, rnd.getrandbits(32))
            want = side()
            if not pressed(): ended = f; break
            for line in (47, 53, 59, 65):                                                # in where it waits from 59 on, or at 65
                wait.value = line >= go; step(line)
                if line < max(59, min(go, 65)): assert side() == want
            frames += 1
            if not numbers()[1]: assert side() == want; continue
            shown += 1; now = side(); assert now != want
            new = [i for i in range(128) if now[1][o0 + i * 8:o0 + i * 8 + 6] != want[1][o0 + i * 8:o0 + i * 8 + 6]]
            assert len(new) <= 4 and now[1][:o0] + now[1][o0 + 0x400:] == want[1][:o0] + want[1][o0 + 0x400:]
            if rnd.random() < .3:                                                        # and while it is up: what it writes stays
                at = [k for k in range(0, len(mem), 32) if now[mine][k:k + 32] != want[mine][k:k + 32]]
                k = rnd.choice(at); mem[k:k + 32] = bytes(32); own = bytearray(want[mine]); own[k:k + 32] = bytes(32); want[mine] = bytes(own)
        after = numbers()
        assert ended and not after[0] and (r16(io, STAT), r32(io, IE)) == was, ('the end', game, ended, hex(r16(io, STAT)), hex(r32(io, IE)))
        if go == idle == 999: assert not shown and sum(after[5:16]) == sum(before[5:16]), 'a pill over a game that never waits'
        elif shown: assert 96 - (shown + sum(after[5:16]) - sum(before[5:16])) == 0, (game, shown, after, before, ended, go, idle)
        runs += shown > 0
    # games with less room in time. One frame: the calls at these lines, in order; what stands at the end of the picture
    TM = lambda n: 0x100 + 4 * n
    def plain(stat, ie):
        for m in (io, pal, oam, objA, objB, link): C.memset(m, 0, len(m))
        for i in range(128): w16(oam, i * 8, 0x200)
        w16(io, 0x304, 0x8203); w32(io, 0, 0x11010); io[0x240] = 0x82; w16(io, STAT, stat); w32(io, IE, ie); L.tLevels(3, 2)
        w32(link, 0xD00, rnd.randrange(1000, 1 << 30)); L.tPress(4, 2, 0)
    def call(line, flags=0): w16(io, LINE, line); stub(flags | 1 << 18)
    def late(): n = numbers(); return n[2], n[5 + 8], n[5 + 9], n[5 + 10]                # shown, NO_LATE, NO_MATCH, NO_MOVING
    # it goes in at 59 where the game waits, else at 65; after a frame without an interrupt in time from 47 on, and back step by step
    plain(0, 1); wait.value = 0; at = lambda: r16(io, STAT) >> 8
    call(192, 1); assert at() == 59; wait.value = 1; call(59, 4); assert at() == 142
    call(142, 4); call(192, 1); assert at() == 59; wait.value = 0; call(60, 4); assert at() == 65 and not numbers()[1]; call(66, 4); assert numbers()[1] and at() == 142
    for line in (142, 154, 166): assert at() == line; call(line, 4); assert numbers()[1]
    wait.value = 1; assert at() == 178; call(178, 4); assert not numbers()[1]; wait.value = 0
    call(192, 1); assert at() == 59; call(69, 4); assert not numbers()[1]; call(192, 1); assert at() == 47
    for line in (47, 53, 59): assert at() == line; call(line, 4); assert not numbers()[1]
    assert at() == 65; call(65, 4); assert numbers()[1]; wait.value = 1; call(178, 4); call(192, 1); assert at() == 53; call(53, 4); assert numbers()[1]; call(178, 4); call(192, 1); assert at() == 59
    # it never waits, two frames in a row: the pill gives way, one look a frame, and comes back when it has waited in eight; the next time in 32
    def frame(idle):                                                                     # was the pill up in it, and how many looks
        call(192, 1); up = looks = was = 0
        while at() > was: was = at(); wait.value = idle and was >= 142; looks += 1; call(was, 4); up |= numbers()[1]
        wait.value = 0; return up, looks
    wait.value = 0; call(59, 4); call(65, 4); assert numbers()[1]; assert frame(0)[0]
    for back in (8, 32):
        for k in range(5): assert frame(0) == (0, 1)
        for k in range(back): assert frame(1) == (0, 1), (back, k)
        for k in range(3): assert frame(1)[0], (back, k)
        assert frame(0)[0] and frame(0)[0]
    ask(78); call(193); wait.value = 1
    # it uses the line interrupt: a timer that stands still is ours, once a frame, and stopped again
    for match in (0, 188, 192):
        plain(match << 8 | 0x28, 5); w16(io, TM(3) + 2, 0xC1); w32(io, IE, 5 | 8 << 3); a = late()
        for f in range(40):
            call(192, 1); assert r16(io, STAT) == match << 8 | 0x28 and r16(io, TM(2) + 2) == 0xC1 and r32(io, IE) == 5 | 8 << 3 | 8 << 2
            assert 0 <= (65536 - r16(io, TM(2))) * 64 - 130 * 2130 <= 2130 + 128, r16(io, TM(2))
            call(59, 8 << 2); assert numbers()[1] == (f > 0)
        while pressed(): call(192, 1); call(59, 8 << 2)
        b = late(); assert b[0] - a[0] == 96 and b[1:] == a[1:], (a, b)
        assert r16(io, STAT) == match << 8 | 0x28 and not r16(io, TM(2) + 2) and r32(io, IE) == 5 | 8 << 3
    plain(0x28, 5 | 0xF << 3); a = late(); call(192, 1); assert late()[2] == a[2] + 1 and not pressed() and r32(io, IE) == 5 | 0xF << 3      # no timer either
    # interrupts closed over the blank's end: in while the picture runs, but not where line interrupts are counted on, nor too late
    for stat, ie, line, shows in ((0, 1, 59, 1), (0, 1, 68, 1), (0, 1, 69, 0), (0x10, 3, 61, 0), (0x10, 3, 250, 1), (0x10, 3, 257, 1), (0x10, 1, 61, 1), (70 << 8 | 0x20, 5, 61, 0), (70 << 8 | 0x20, 5, 251, 1), (30 << 8 | 0x20, 5, 61, 1)):
        plain(stat, ie); call(100); a = late()
        for f in range(10): call(192, 1); call(line, 0x7C)                               # ours, the line's or a timer's, taken only now
        b = late(); assert b[0] - a[0] == (9 if shows else 0) and b[1] - a[1] == (0 if shows else 9 if line == 69 else 10), (stat, ie, line, a, b)
        ask(77); call(193)
    # no interrupt at all between the blank's start and the next: counted
    plain(0, 1); call(192, 1); call(61); a = late()
    for f in range(5): call(192, 5)
    assert late()[1] - a[1] == 4 and not numbers()[1], (a, late())
    for f in range(70): call(192, 5); call(100)
    assert not pressed() and r32(io, IE) == 1
    # it writes its sprites after we have looked: nothing more for this press, a new chance at the next
    for again in range(2):
        plain(0, 1); a = late(); call(192, 1); call(61, 4); call(192, 1); call(61, 4); assert numbers()[1]
        w16(oam, 40, 77); call(192, 1); assert not numbers()[1]; call(61, 4); assert not numbers()[1] and late()[3] == a[3] + 1 and r16(oam, 40) == 77; ask(79); call(193)
    # two calls a frame, whatever else the game takes; and if it takes our interrupt away, the next press brings the pill back
    plain(0, 1); calls = visits
    for f in range(40):
        call(192, 1)
        for line in range(200, 262, 7): call(line)
        call(59, 4); call(60); call(142, 4); call(160)
        if f == 5: calls = visits
    assert visits - calls == 2 * 34 and not numbers()[1], visits - calls
    w16(io, STAT, 0); w32(io, IE, 1)
    for f in range(3): call(192, 1); call(59); assert not numbers()[1]
    L.tPress(5, 2, 0); call(20); call(59, 4); assert numbers()[1]; call(142, 4); ask(85); call(193); assert r32(io, IE) == 1
    # it switches our line interrupt off in every frame and keeps the line bits: the press ends by itself within ten frames, and
    # the game's line, and its own bit in IE, are as they were
    for ie in (1, 5):
        L.tNewGame(); plain(0x4D88, ie)
        for f in range(12): call(192, 1); w16(io, STAT, r16(io, STAT) & ~0x20); call(20); call(100)
        assert not pressed() and r16(io, STAT) & 0xFFA0 == 0x4D80 and r32(io, IE) == ie, (pressed(), hex(r16(io, STAT)), r32(io, IE))
    # its masks keep sprites out of a part of the screen: let through on the pill's rows, and only there
    def masked(inside, outside, sprites=()):
        L.tNewGame(); plain(0, 1); w32(io, 0, 0x19010 | 0x6000); w16(io, 0x48, inside); w16(io, 0x4A, outside)
        for i, y in enumerate(sprites): w16(oam, i * 8, y); w16(oam, i * 8 + 2, 100)                   # 8x8 each
        call(192, 1); call(61, 4); assert not numbers()[1]
    M = lambda: (r16(io, 0x48), r16(io, 0x4A)); at67 = lambda: call(67, 4 if r16(io, STAT) >> 8 == 67 else 1); shut = (0x3F3F, 0x322F); opened = (0x3F3F, 0x323F); wait.value = 0
    for _ in range(3): masked(0x3F3F, 0x322F, (40, 165)); ask(80); call(193)
    wait.value = 1
    masked(0x3F3F, 0x322F, (40, 165)); w0 = M(); assert r16(io, STAT) == 141 << 8 | 0x20; call(141, 4); assert M() == w0 and r16(io, STAT) == 142 << 8 | 0x20         # the rehearsal
    for f in range(5):
        call(192, 1); assert M() == w0; call(61, 4); assert numbers()[1] and M() == opened
        call(100, 1); assert M() == opened; call(141 + f, 4); assert M() == w0
    assert numbers()[16:] == [5, 0, 0]
    call(192, 1); call(61, 4); w16(io, 0x4A, 0x323B); call(141, 4); assert M() == (0x3F3F, 0x323B)   # what the game set stays
    call(192, 1); call(61, 4); w16(io, 0x4A, 0x1021 | 0x10); call(100, 1); ask(80); call(110); assert M()[0] == 0x3F3F and not numbers()[1]
    for own, room in (((40, 150), 1), ((40, 149), 1), ((40, 148), 0), ((59, 170), 1), ((60, 170), 0), ((100,), 0), ((75,), 0), ((140,), 0), ((), 1)):   # an 8 row sprite at y ends at y + 8
        masked(0x3F3F, 0x322F, own); at67(); call(141, 4); call(192, 1); call(61, 4); assert numbers()[1] == room, (own, room)
        assert M() == (opened if room and own[:1] != (59,) else shut); at67(); assert M() == (opened if room else shut); ask(81); call(193); assert M() == shut
    masked(0x3F3F, 0x322F, (59,)); call(67, 4); call(141, 4); free = bytes(oam)                                     # too late: none of it in that frame, four times and never again
    for k in range(1, 5): call(192, 1); call(61, 4); assert numbers()[1] and bytes(oam) != free; call(76, 4); assert numbers()[16:] == [0, k, 0] and bytes(oam) == free and M() == shut
    call(192, 1); call(61, 4); assert not numbers()[1] and numbers()[9] == 1; ask(82); call(193)
    masked(0x3F3F, 0x322F, (155,)); call(141, 4); call(192, 1); call(61, 4); call(156, 4)
    assert numbers()[16:] == [1, 0, 1] and M() == shut; call(192, 1); call(61, 4); assert not numbers()[1]; ask(83); call(193)
    masked(0x3F3F, 0x322F); call(141, 4); w32(io, 0xB4, 0x04000048); w32(io, 0xB8, 0x90000001); call(192, 1); call(61, 4); assert not numbers()[1]; ask(84); call(193)
    # Home asks while the pill is up: gone at once, the request untouched
    for m in (io, pal, oam, objA, objB, link): C.memset(m, 0, len(m))
    for i in range(128): w16(oam, i * 8, 0x200)
    w16(io, 0x304, 0x8203); w32(io, 0, 0x11010); io[0x240] = 0x82; L.tLevels(3, 2); w32(link, 0xD00, 900); L.tPress(4, 2, 0)
    empty = bytes(objA); step(192); step(61); step(192); step(61); assert numbers()[1] and bytes(objA) != empty
    ask(9); step(62); assert not numbers()[1] and not numbers()[0] and bytes(objA) == empty and pressed()
    # which level a press was for
    m = C.cast(C.addressof(link) + 0xD00, C.POINTER(C.c_uint8))
    for was, now, sel, want in (((5, 2), (6, 2), 0, (1, 1)), ((5, 2), (4, 2), 0, (1, 255)), ((5, 2), (5, 3), 4, (2, 1)), ((31, 2), (31, 2), 0, (1, 1)), ((0, 2), (0, 2), 0, (1, 255)), ((7, 4), (7, 4), 4, (2, 1)), ((7, 0), (7, 0), 4, (2, 255))):
        L.tLevels(*was); L.tPress(*now, sel); assert (m[4], m[5]) == want, (was, now, sel, m[4], m[5])
    print('PASS hud.c: %d pictures equal the menu\'s dot by dot; 400 made-up games, pill up in %d of them, %d frames, every word back; line interrupt, closed, late and masked games; Home first; seven kinds of press' % (n, runs, frames))

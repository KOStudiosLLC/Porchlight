#!/usr/bin/env python3
"""The level pill over the beads (retail/beadsound/pill9.c), run on this computer against a modelled video memory.

  home_pill_test.py <the menu's universal/include folder>

Random presses of volume and brightness, pictures that are missed, the beam anywhere, and now and then the scene's picture that stands for
Home: at every picture the pill is where hudCore.h, the menu's own, has it, and every dot is the menu's compose(). Before the picture stands it
has slid out, and a press from then on comes in after it. Nothing but its own places is written: sprites 0 to 3, colour 0 of the lines, its tiles, its words."""
from pathlib import Path
import ctypes as C, random, subprocess, sys, tempfile
root = Path(__file__).resolve().parents[1]; menu = Path(sys.argv[1]); inc = root / 'retail/common/include'
HOST = r'''
#include <stdint.h>
#include <string.h>
uint8_t mIo[0x2000], mPal[0x800], mOam[0x800], mF[0x4000], mB[0x20000], mMain[0x8000], mItcm[0x6000];
uintptr_t hw(uint32_t a) {
  switch (a >> 24) { case 1: return (uintptr_t)mItcm + (a & 0x1FFF); case 2: return (uintptr_t)mMain + (a & 0x7FFF); case 4: return (uintptr_t)mIo + (a & 0x1FFF); case 5: return (uintptr_t)mPal + (a & 0x7FF);
    case 7: return (uintptr_t)mOam + (a & 0x7FF); default: return a & 0x400000 ? (uintptr_t)mF + (a & 0x3FFF) : (uintptr_t)mB + (a & 0x1FFFF); } }
#define HW(a) hw((uint32_t)(a))
#include "pill9.c"
void tStart(void) { memset(mMain, 0, sizeof mMain); ((WaitPlayer *)hw(WAIT_CODE))->part = WAIT_IN_FIRST; }
void tPart(int p) { ((WaitPlayer *)hw(WAIT_CODE))->part = (uint32_t)p; }
void tPress(int volume, int light, int select) { volatile HsvHud *m = (volatile HsvHud *)hw(PILL_PRESS); hsvHudPress(m, (unsigned)volume, (unsigned)light, (unsigned)select); }
void tLevels(int volume, int light) { volatile HsvHud *m = (volatile HsvHud *)hw(PILL_PRESS); m->volume = (uint8_t)volume; m->light = (uint8_t)light; }
void tCall(int left, uint32_t count, int line) { *(uint16_t *)hw(0x04000006) = (uint16_t)line; pill9(left, count << 22); }
void tLook(const uint16_t *six) { memcpy(((Voice *)hw(VOICE_AT))->look, six, 12); }
/* the menu's core, given the same presses */
static HudCore H;
void tCore(int volume, int light) { HudEvent e; hudInit(&H, 1000, HUD_OWNER_HOME, HUD_REPLY_NOTICE);
  hudEvLevel(&e, HUD_EV_VOLUME, volume, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET; hudPost(&H, &e, 1000);
  hudEvLevel(&e, HUD_EV_BRIGHTNESS, light, HUD_BRIGHTNESS_MAX, 0)->flags = HUD_EVF_QUIET; hudPost(&H, &e, 1000); }
void tCorePress(uint32_t now) { const volatile HsvHud *m = (const volatile HsvHud *)hw(PILL_PRESS); HudEvent e; const int l = m->kind == HSV_HUD_LIGHT;
  hudPost(&H, hudEvLevel(&e, l ? HUD_EV_BRIGHTNESS : HUD_EV_VOLUME, l ? m->light : m->volume, l ? HUD_BRIGHTNESS_MAX : HUD_VOLUME_MAX, m->dir), now); }
void tCoreTick(uint32_t now, int32_t *o) { const HudLaneFrame *f = &hudTick(&H, now)->lane[HUD_LANE_LEVEL];
  o[0] = f->pose; o[1] = f->x + f->dx; o[2] = f->y + f->dy; o[3] = f->fill; o[4] = f->key; o[5] = f->value; o[6] = f->stepAge; o[7] = f->stepDir; }
'''
ART = r'''
#include "common/hudPillArt.h"
extern "C" void tLookOf(uint16_t *six, uint16_t bg, uint16_t ink, uint16_t accent) { const hudPill::Look l = hudPill::look(bg, ink, accent); std::memcpy(six, &l, 12); }
extern "C" void tCompose(uint16_t *f, int fill, int mute, int kind, int ripple, int dir, uint16_t bg, uint16_t ink, uint16_t accent) {
  hudPill::compose(f, fill, mute, kind, ripple, dir, bg, ink | 0x8000, accent | 0x8000, true, HUD_VOLUME_MAX); }
'''
with tempfile.TemporaryDirectory() as d:
    d = Path(d); (d / 'host.c').write_text(HOST); (d / 'art.cpp').write_text(ART)
    subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Wno-int-to-pointer-cast', '-Wno-unused-function', '-fsanitize=undefined', '-fno-sanitize-recover=all', '-fPIC', '-c',
                    '-I', str(root / 'retail/beadsound'), str(d / 'host.c'), '-o', str(d / 'host.o')], check=True)
    subprocess.run(['c++', '-std=c++17', '-O1', '-fPIC', '-c', '-I', str(menu), str(d / 'art.cpp'), '-o', str(d / 'art.o')], check=True)
    subprocess.run(['c++', '-shared', '-fsanitize=undefined', str(d / 'host.o'), str(d / 'art.o'), '-o', str(d / 'pill.dylib')], check=True)
    L = C.CDLL(str(d / 'pill.dylib')); area = lambda name, n: (C.c_uint8 * n).in_dll(L, name)
    pal, oam, F, B = area('mPal', 0x800), area('mOam', 0x800), area('mF', 0x4000), area('mB', 0x20000)
    r16 = lambda m, a: m[a] | m[a + 1] << 8
    col = (0x7379, 0x2108, 0x2108); six = (C.c_uint16 * 6)(); art = {}
    def dots(o):                                   # the menu's picture of this moment: {(x, y): colour}, of the sprite's 24 by 64
        fill, key, value, age, dirn = o[3:8]; q = fill * 31 // 4 if key == 2 else fill; k = (q, key == 1 and value == 0, key, age + 2 if age <= 10 else 0, dirn)
        if k not in art:
            f = (C.c_uint16 * 2048)(); L.tCompose(f, k[0], int(k[1]), k[2], k[3], k[4], col[0], col[1], col[2])
            art[k] = {(x - 5, y - 1): f[y * 32 + x] & 0x7FFF for y in range(64) for x in range(32) if f[y * 32 + x] & 0x8000}     # the body begins at column 5, row 1
        return art[k]
    def screen(o): return {(x + o[1], y + o[2]): c for (x, y), c in dots(o).items() if x + o[1] >= 0} if o[0] > 0 else {}
    def sprites():
        s = {}
        for i in range(3, -1, -1):
            a, b, c = (r16(oam, i * 8 + k) for k in (0, 2, 4))
            if a & 0x300 == 0x200: continue
            assert a & 0xFF00 == 0xA000 and b >> 14 == (1 if i > 1 else 2) and not b & 0x3E00
            w, X, Y = 1 if i > 1 else 2, (b & 0x1FF) - (512 if b & 0x100 else 0), a & 255
            for y in range(32):
                for x in range(w * 8):
                    v = F[(c & 1023) * 32 + (y >> 3) * w * 64 + (x >> 3) * 64 + (y & 7) * 8 + (x & 7)]
                    if v and X + x >= 0: assert not v & 15; s[X + x, Y + y] = r16(pal, 0x200 + v * 2) & 0x7FFF
        return s
    rnd = random.Random(7); pictures = seen = held = stood = 0; o = (C.c_int32 * 8)()
    for start in range(200):
        for m in (pal, oam, F, B): m[:] = rnd.randbytes(len(m))
        for i in range(128): oam[i * 8:i * 8 + 2] = b'\0\2'
        vol, light = rnd.randrange(32), rnd.randrange(5); L.tStart(); L.tLevels(vol, light); col = (0x7379, 0x2108, 0x2108) if start % 4 == 0 else tuple(rnd.randrange(0x8000) for _ in range(3)); art.clear(); L.tLookOf(six, *col); start % 4 and L.tLook(six); L.tPart(1); L.tCall(99, 5, 200); L.tPart(2)
        clean = [bytes(m) for m in (pal, oam, F, B)]; count = rnd.randrange(1024); now = 1000; core = False; late = False; shown = {}; waits = None; beam = -9
        quiet = rnd.choice((8, 25, 60, 130)); stands = rnd.randrange(30, 200); early = rnd.choice((3, 4, 7, 12, 30)); known = stands - early; after = stands + rnd.choice((0, 0, 3))      # known so many pictures before; and it may stand later than said
        for n in range(320):
            step = 1 if rnd.random() < .85 else rnd.randrange(1, 5); count = (count + step) & 1023; left = stands - n if known <= n <= after else 99
            if rnd.randrange(quiet) == 0 or n == 3:
                was = (vol, light); select = rnd.random() < .5; up = rnd.choice((-1, 1))
                if select: light = max(0, min(4, light + up))
                else: vol = max(0, min(31, vol + up * rnd.randrange(1, 3)))
                if was == (vol, light) and (select and light in (1, 2, 3) or not select and vol not in (0, 31)): continue
                L.tPress(vol, light, select); press = True
                if not core: core = True; L.tCore(*was); now = 1000; step = 1
            else: press = False
            line = rnd.choice((193, 200, 230, 262, 0, 40, 69, 75, 100, 141, 150)); before = shown
            L.tCall(left, count, line); pictures += 1; shown = sprites(); beam = n if 70 <= line < 143 else beam
            if not core: assert [bytes(m) for m in (pal, oam, F, B)] == clean, 'something was written before the first press'; continue
            now += step
            if left > 9 and waits is None:
                for k in range(step - 1): L.tCoreTick(now - step + 1 + k, o)
                if press: L.tCorePress(now)
                L.tCoreTick(now, o); want = screen(o); x0 = min((x for x, y in shown), default=0)
            else:                                          # it goes, from where it is; the presses wait; none is there when the picture stands
                waits = waits or press
                if left <= 1: assert not shown, ('it would stand there', start, n, left); stood += n == after
                elif left <= 9 and shown and before and shown != before and beam < n - 1: assert max(x for x, y in shown) <= max(x for x, y in before), 'it comes back in'
                if left > 9:                               # the scene goes on: what has waited comes in, from outside, with the levels of now
                    if n == after + 1: first = n; came = 0
                    if waits and n < after + 4: came += bool(shown); assert n < after + 3 or came or step > 1, ('a press was lost', start, n)
                    if n >= after + 40 or not waits: break
                continue
            if shown != want:                              # only where the beam was, once, and then nothing has changed at all
                assert 70 <= line < 143 and not late, ('picture', start, n, line, list(o)); late = True; held += 1
            else: late = False
            seen += bool(shown)
        # nothing else was touched
        assert bytes(oam)[32:] == clean[1][32:], 'a sprite of the scene\'s'
        for i in range(0x800):
            if not (0x200 <= i < 0x400 and (i & 0x1F) < 2): assert pal[i] == clean[0][i], 'a colour of the scene\'s'
        assert bytes(F)[:0x2000] == clean[2][:0x2000] and bytes(F)[0x2600:] == clean[2][0x2600:], 'sprite memory of the scene\'s'
        assert bytes(B)[:0x1D800] == clean[3][:0x1D800] and bytes(B)[0x1D900:] == clean[3][0x1D900:], 'block B'
    assert seen > 5000 and stood > 100
    print(f'PASS pill9.c: {pictures} pictures in 200 starts, the pill in {seen} of them, where the menu\'s core has it and dot by dot the menu\'s; gone when the picture stood in {stood}; {held} left as they were for the beam; nothing else written')

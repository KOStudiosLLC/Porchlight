#!/usr/bin/env python3
"""Run the actual hud.c, hud7.c's rule and the pill's pictures on this computer against a modelled console memory.

  home_hud_test.py <the menu's universal/include folder> [--plain] [games]

Checked: hud_art.h and hud_rows.h are the ones mkart.cpp makes from the menu's hudPillArt.h, and every picture the pill can show is
the menu's compose() dot by dot; hudCore.h is the menu's, byte for byte; a press runs the whole way (in, held, out) over made-up
games of every kind (either engine, any use of the blocks of picture memory, tiles or bitmaps, windows, a list that is full, sprites
off, dark and white, a block of dots shown, interrupts closed for long, their own use of the line interrupt), and in every picture
the pill is there as the console would show it: read back out of the sprite list, the numbers in it, the mapping of the blocks and the
colours; and at the start of every blank each word of the game's is as the game left it, also what it wrote while the pill was up;
Home's request takes the pill away; the interrupts are the game's own again at the end."""
from pathlib import Path
import ctypes as C, filecmp, os, random, subprocess, sys, tempfile
root = Path(__file__).resolve().parents[1]; menu = Path(sys.argv[1]); games = next((int(a) for a in sys.argv[2:] if a.isdigit()), 400)
src = root / 'retail/homehud/source'; inc = root / 'retail/common/include'
assert filecmp.cmp(menu / 'common/hudCore.h', inc / 'hudCore.h', shallow=False), 'hudCore.h is not the menu\'s'
HOST = r'''
#include <stdint.h>
#include <string.h>
uint8_t mIo[0x2000], mPal[0x800], mOam[0x800], mV[0xA4000], mLink[0x1000], mNone[0x20000];
int mWild;                                                                                  /* sprite memory that no block lies behind was asked for */
static const uint32_t kAt[9] = {0, 0x20000, 0x40000, 0x60000, 0x80000, 0x90000, 0x94000, 0x98000, 0xA0000}, kLong[9] = {0x20000, 0x20000, 0x20000, 0x20000, 0x10000, 0x4000, 0x4000, 0x8000, 0x4000};
static uint8_t *obj(int e, uint32_t o) {                                                     /* as the console maps it (GBATEK), the lowest block first */
  for (int b = 0; b < 9; b++) { if (b == 7) continue; const uint8_t c = mIo[0x240 + b + (b == 8)]; const int m = c & (b < 2 || b == 8 ? 3 : 7), s = c >> 3 & 3; uint32_t base;
    if (!(c & 0x80)) continue;
    if (!e) { o &= 0x3FFFF; if (m != 2 || b == 2 || b == 3 || b == 8) continue; base = b < 2 ? 0x20000u * (s & 1) : b == 4 ? 0 : 0x4000u * (s & 1) + 0x10000u * (s >> 1);
      if (b == 5 || b == 6) { if (o - base < 0x4000) return mV + kAt[b] + (o - base); if (o - base - 0x8000 < 0x4000) return mV + kAt[b] + (o - base - 0x8000); continue; } }
    else { o &= 0x1FFFF; if (!((b == 3 && m == 4) || (b == 8 && m == 2))) continue; base = 0; if (b == 8) return mV + kAt[8] + (o & 0x3FFF); }
    if (o - base < kLong[b]) return mV + kAt[b] + (o - base); }
  return 0; }
uintptr_t hw(uint32_t a) {
  switch (a >> 24) { case 4: return (uintptr_t)mIo + (a & 0x1FFF); case 5: return (uintptr_t)mPal + (a & 0x7FF); case 7: return (uintptr_t)mOam + (a & 0x7FF);
    case 6: if (a >= 0x06800000u) return (uintptr_t)mV + (a - 0x06800000u); { uint8_t *p = obj(a >> 21 & 1, a & 0x1FFFFF); if (p) return (uintptr_t)p; mWild++; return (uintptr_t)mNone; }
    default: return (uintptr_t)mLink + (a & 0xFFF); } }
void hsvDcInvalidateLine(const volatile void *p) { (void)p; }
void hsvDcCleanLine(const volatile void *p) { (void)p; }
#define HW(a) hw((uint32_t)(a))
#define HUD_HOST 1
#include <stdbool.h>
#include "hud.c"
void tStep(void) { hsvHud(0); }
void tDraw(uint16_t *out, int fill, int value, int kind, int stepAge, int dir) {   /* 32x64, as compose() lays it */
  static HudState H; HudLaneFrame f; memset(&f, 0, sizeof f); f.fill = fill; f.value = (uint16_t)value; f.key = (uint16_t)kind; f.stepAge = (uint16_t)stepAge; f.stepDir = (int8_t)dir;
  draw(&H, &f); memset(out, 0, 32 * 64 * 2);
  for (int y = 0; y < 64; y++) for (int x = 0; x < 24; x++) { const unsigned i = haRow[H.line[y]][x >> 3] >> (4 * (x & 7)) & 15u; if (i && x + 4 < 32) out[y * 32 + 4 + x] = H.colour[i]; } }
void tLook(const uint16_t *six) { memcpy((void *)HW(HSV_HUD_LOOK), six, 12); }
void tPlain(uint32_t *three) { static const uint32_t plain[3] = HUD_LOOK_PLAIN; memcpy(three, plain, 12); }
int16_t tY; void tNumbers(uint32_t *o) { tY = hud.y; o[0] = hud.on; o[1] = hud.in; o[2] = hud.shown; o[3] = hud.ends; o[4] = hud.spot.kind; o[5] = hud.must; o[6] = hud.pose; o[7] = hud.kept; for (int i = 0; i < NO_COUNT; i++) o[8 + i] = hud.skipped[i]; }
void tNewGame(void) { memset(&hud, 0, sizeof hud); mWild = 0; }
void tPress(int v, int l, int select) { volatile HsvHud *m = (volatile HsvHud *)(mLink + HSV_HUD_OFFSET); hsvHudPress(m, (unsigned)v, (unsigned)l, (unsigned)select); ((HsvLink *)mLink)->a7.phase = HSV_A7_REQUEST; }
/* Where its dots lie while the game's own are kept: they stay there from picture to picture, in memory that the game shows nothing with (hud.c release) */
int tHeld(uint32_t *o) { int n = 0; if (hud.holds) for (unsigned p = 0; p < hud.held.pieces; p++) { const unsigned k = PIECE(&hud.held) + p; const uint8_t *a = (uint8_t *)hw(direct(&hud.held, p)); const int flat = hud.held.flat || hud.held.kind;
    for (unsigned r = 0; r < kPiece[k].high; r++) { const uint32_t bytes = kPiece[k].wide * (hud.held.kind ? 128 : 32); o[n++] = (uint32_t)(a - mV) + r * (flat ? bytes : 1024); o[n++] = bytes; } } return n; }
/* What the console shows of the sprites there: is every dot of the pill to be seen? 0: yes; else what is wrong */
static int kW[4][4] = {{8,16,32,64},{16,32,32,64},{8,8,16,32},{8,8,8,8}}, kH[4][4] = {{8,16,32,64},{8,8,16,32},{16,32,32,64},{8,8,8,8}};
int tSee(int *dots) {
  const int e = mIo[0x305] & 0x80 ? 0 : 1; const uint32_t d = *(uint32_t *)(mIo + 0x1000 * e), out = *(uint16_t *)(mIo + 0x1000 * e + 0x4A); const uint16_t *pal = (uint16_t *)(mPal + 0x400 * e + 0x200);
  const uint16_t *list = (uint16_t *)(mOam + 0x400 * e); int bad = 0; *dots = 0;
  if ((d >> 16 & (e ? 1 : 3)) == 2) {                                                        /* a block's dots */
    const uint16_t *b = (uint16_t *)(mV + 0x20000 * (d >> 18 & 3));
    for (int y = 0; y < 64; y++) for (int x = 0; x < 24; x++) { const unsigned i = haRow[hud.line[y]][x >> 3] >> (4 * (x & 7)) & 15u; const int X = hud.x + x, Y = hud.y + y; if (i && X >= 0) { ++*dots; bad += b[Y * 256 + X] != hud.colour[i]; } }
    return bad; }
  if ((d >> 16 & 3) != 1 || (d & 0x80) || !(d & 0x1000)) return 100000;
  static uint8_t win[192][256]; static uint32_t top[192][256]; memset(win, 0, sizeof win); memset(top, 0, sizeof top);
  for (int n = 0; n < 128; n++) { const uint16_t *a = list + 4 * n; if ((a[0] & 0x300) == 0x200) continue; const int sh = a[0] >> 14, sz = a[1] >> 14, w = kW[sh][sz], h = kH[sh][sz], mode = a[0] >> 10 & 3, deep = a[0] >> 13 & 1, t = a[2] & 1023, turned = a[0] >> 8 & 1;
    int X = a[1] & 511, Y = a[0] & 255; if (X >= 256) X -= 512;
    if (turned) continue;                                                                    /* (none of the made-up ones is turned where the pill is) */
    for (int y = 0; y < h; y++) { const int sy = (Y + y) & 255; if (sy < 70 || sy > 145) continue;
      for (int x = 0; x < w; x++) { const int sx = X + x, fx = a[1] & 0x1000 ? w - 1 - x : x, fy = a[1] & 0x2000 ? h - 1 - y : y; uint32_t c = 0; if (sx < 0 || sx > 40) continue;
        if (mode == 3) { const uint32_t at = d & 0x40 ? (uint32_t)t * (d & 0x400000 && !e ? 256 : 128) + 2 * (fy * w + fx) : d & 0x20 ? (t & 31) * 16 + (t & 0x3E0) * 128 + 2 * (fy * 256 + fx) : (t & 15) * 16 + (t & 0x3F0) * 128 + 2 * (fy * 128 + fx);
          const uint8_t *p = obj(e, at); if (p && (*(uint16_t *)p & 0x8000)) c = 0x10000u | *(uint16_t *)p; }
        else { const uint32_t cell = (fy >> 3) * (d & 0x10 ? (w >> 3) << deep : 32) + ((fx >> 3) << deep), at = (d & 0x10 ? (uint32_t)t << (d >> 20 & 3) : (uint32_t)(deep ? t & ~1 : t)) * 32 + cell * 32 + (deep ? (fy & 7) * 8 + (fx & 7) : (fy & 7) * 4 + ((fx & 7) >> 1));
          const uint8_t *p = obj(e, at); unsigned i = p ? *p : 0; if (!deep) i = fx & 1 ? i >> 4 : i & 15; if (i) c = 0x10000u | pal[deep ? i : (a[2] >> 12) * 16 + i]; if (i && mode == 2) { win[sy][sx] = 1; c = 0; } }
        const uint32_t prio = a[2] >> 10 & 3; if (c && (!top[sy][sx] || (top[sy][sx] >> 24) > prio)) top[sy][sx] = c | prio << 24; } } }
  for (int y = 0; y < 64; y++) for (int x = 0; x < 24; x++) { const unsigned i = haRow[hud.line[y]][x >> 3] >> (4 * (x & 7)) & 15u; const int X = hud.x + x, Y = hud.y + y; if (!i || X < 0) continue;
    ++*dots; bad += (top[Y][X] & 0xFFFF) != hud.colour[i];
    if (d >> 13 & 7) bad += !((d & 0x8000) && win[Y][X] ? out >> 8 & 16 : out & 16) ? 10000 : 0; }        /* (windows 0 and 1 of the made-up games are nowhere) */
  return bad; }
#include "hud7.c"
/* the chip and what ce7 does with it in a picture (homeGuestPowerFrame) */
static int chip[2], chipReads; static int tRead(uint8_t r) { chipReads++; return chip[r & 1]; }
int tCe7(int v, int l, int cause, int select) {
  volatile HsvLink *k = (volatile HsvLink *)mLink; volatile HsvHud *m = (volatile HsvHud *)(mLink + HSV_HUD_OFFSET); const uint32_t was = m->seq;
  chip[0] = v; chip[1] = l; chipReads = 0; *(volatile uint16_t *)hw(0x04000130) = select ? 0x3FB : 0x3FF;
  unsigned c = k->a7p.powerCooldown; if (c) k->a7p.powerCooldown = (uint8_t)--c;
  m->pictures = m->pictures + 1;
  if (cause || c || select) hsvHud7(tRead, (unsigned)cause);          /* homeGuestPowerFrame */
  return (m->seq != was ? 0x1000 | m->kind << 8 | (m->dir & 3) << 4 | (m->kind == HSV_HUD_LIGHT ? m->light : 0) : 0) | chipReads << 16 | (m->kind == HSV_HUD_VOLUME ? m->volume << 24 : 0); }
void tLevels(int v, int l) { volatile HsvHud *m = (volatile HsvHud *)(mLink + HSV_HUD_OFFSET); m->volume = (uint8_t)v; m->light = (uint8_t)l; }
'''
ART = r'''
#include "common/hudPillArt.h"
extern "C" void tLookOf(uint16_t *six, uint16_t bg, uint16_t ink, uint16_t accent) { const hudPill::Look l = hudPill::look(bg, ink, accent); std::memcpy(six, &l, 12); }
extern "C" void tCompose(uint16_t *f, int fill, int mute, int kind, int ripple, int dir, uint16_t bg, uint16_t ink, uint16_t accent) {
  hudPill::compose(f, fill, mute, kind, ripple, dir, bg, ink | 0x8000, accent | 0x8000, true, HUD_VOLUME_MAX); }
'''
with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    subprocess.run(['c++', '-std=c++17', '-I', str(menu), str(root / 'tools/home-hud/mkart.cpp'), '-o', str(d / 'mkart')], check=True)
    for name, how in (('hud_art.h', []), ('hud_rows.h', ['rows'])): assert subprocess.run([str(d / 'mkart'), *how], check=True, capture_output=True).stdout == (src / name).read_bytes(), name + ' is not mkart.cpp\'s'
    (d / 'host.c').write_text(HOST); (d / 'art.cpp').write_text(ART)
    san = [] if '--plain' in sys.argv else ['-fsanitize=undefined', '-fno-sanitize-recover=all']
    subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', *san, '-fPIC', '-c', '-I', str(src), '-I', str(inc), str(d / 'host.c'), '-o', str(d / 'host.o')], check=True)
    subprocess.run(['c++', '-std=c++17', '-O1', '-fPIC', '-c', '-I', str(menu), str(d / 'art.cpp'), '-o', str(d / 'art.o')], check=True)
    subprocess.run(['c++', '-shared', *san, str(d / 'host.o'), str(d / 'art.o'), '-o', str(d / 'hud.dylib')], check=True)
    L = C.CDLL(str(d / 'hud.dylib'))
    def area(name, n): return (C.c_uint8 * n).in_dll(L, name)
    io, pal, oam, vram, link = area('mIo', 0x2000), area('mPal', 0x800), area('mOam', 0x800), area('mV', 0xA4000), area('mLink', 0x1000)
    def w16(m, a, v): m[a] = v & 255; m[a + 1] = v >> 8 & 255
    def w32(m, a, v): w16(m, a, v & 0xFFFF); w16(m, a + 2, v >> 16)
    def r16(m, a): return m[a] | m[a + 1] << 8
    def r32(m, a): return r16(m, a) | r16(m, a + 2) << 16
    # every picture
    A = (C.c_uint16 * 2048)(); B = (C.c_uint16 * 2048)(); n = 0; six = (C.c_uint16 * 6)(); plain = (C.c_uint16 * 6)(); L.tPlain(plain); L.tLookOf(six, 0x7379, 0x2108, 0x2108)
    assert [c & 0x7FFF for c in six] == list(plain), 'HUD_LOOK_PLAIN is not what the menu would say of those three'
    any_ = random.Random(3)
    for col in [(0x7379, 0x2108, 0x2108), (0, 0x7FFF, 0x481F), (0x7FFF, 0, 0x001F)] + [tuple(any_.randrange(0x8000) for _ in range(3)) for _ in range(5)]:
        L.tLookOf(six, *col); L.tLook(six)
        for kind, top in ((1, 31), (2, 4)):
            for value in range(top + 1):
                for fill in sorted({max(0, min(top * 256, value * 256 + o)) for o in (-256, -255, -131, -77, -8, -1, 0, 1, 7, 100, 255)}):
                    for age, dirn in ((200, 1), (0, 1), (3, 1), (6, 1), (10, 1), (0, -1), (5, -1), (9, -1)):
                        L.tDraw(A, fill, value, kind, age, dirn)
                        q = fill * 31 // 4 if kind == 2 else fill
                        L.tCompose(B, q, kind == 1 and value == 0, kind, age + 2 if age <= 10 else 0, dirn, col[0], col[1], col[2])
                        assert bytes(A) == bytes(B), ('picture', kind, value, fill, age, dirn); n += 1
    drawn = n
    # the whole way, over made-up games
    num = (C.c_uint32 * 16)(); dots = C.c_int(); wild = C.c_int.in_dll(L, 'mWild')
    def numbers(): L.tNumbers(num); return list(num)                                     # on, in, shown, ends, kind, must, pose, kept, skipped[8]
    STAT, IE, IF = 4, 0x210, 0x214; TM = lambda n: 0x100 + 4 * n
    rnd = random.Random(int(os.environ.get("SEED", 5))); mem = (pal, oam, vram); everything = lambda: [bytes(m) for m in mem] + [bytes(io)]
    OURS = [(STAT, 2), (IE, 4), (IF, 4), (6, 2)] + [(TM(n), 4) for n in range(4)]        # what the pill's own interrupt takes: compared at the end only
    def without(b): b = bytearray(b); [b.__setitem__(slice(a, a + n), bytes(n)) for a, n in OURS]; return bytes(b)
    class Console:
        """rows, interrupts and the stub (card_engine_header.s homeVector); the game writes in hooks[row] and has its interrupts closed in the rows `closed`"""
        def __init__(self, storm=False): self.storm = storm; self.pending = 0; self.due = [0] * 4; self.calls = 0
        def stub(self, flags):
            phase = r32(link, 12); w32(io, IF, flags); v, st = r16(io, 6), r16(io, STAT)
            if phase == 1 or phase >> 31 and (flags & phase or 0 <= v + 1 - (st >> 8) < 16): L.tStep(); self.calls += 1
            w32(io, IF, 0)
        def row(self, v, closed, hook):
            w16(io, 6, v); st = r16(io, STAT)
            if v == 192: w32(link, 0xD10, r32(link, 0xD10) + 1); self.pending |= 1
            if st & 0x20 and (st >> 8 | (st & 0x80) << 1) == v: self.pending |= 4
            for n in range(4):
                if r16(io, TM(n) + 2) != 0xC1: self.due[n] = 0; continue
                self.due[n] = self.due[n] or (65536 - r16(io, TM(n))) * 64; self.due[n] -= 2130
                if self.due[n] <= 0: self.pending |= 8 << n; self.due[n] = 0
            if hook: hook()
            if self.storm:                                                               # one interrupt after the other: now and then it is on its way to the game's handler when ours comes, and that takes ours too
                if self.pending & 4 and rnd.random() < .4: self.pending &= ~4
                self.pending |= 1 << 21
            if not closed and self.pending & r32(io, IE): f = self.pending & r32(io, IE); self.pending = 0; self.stub(f)
        def picture(self, hooks={}, closed=(), after=lambda v: None):
            for v in list(range(192, 263)) + list(range(192)): self.row(v, v in closed, hooks.get(v)); after(v)
    def pressed(): return r32(link, 12) != 0
    def ask(seq): w32(link, 4, seq); w32(link, 12, 1)                                    # Home, as ce7 does
    TEX, OBJ, BGM, LCD = 3, 2, 1, 0
    def game(second, flat, bitmaps):
        """memory full of noise, a list of up to 128 sprites in a part of the engine's memory; -> what stands where"""
        for m in (io, pal, oam, vram, link): C.memset(m, 0, len(m))
        for m in mem: m[:] = rnd.randbytes(len(m))
        for k in range(1, len(pal), 2): pal[k] &= 0x7F                                       # no game sets a colour's highest bit
        w16(io, 0x130, 0x3FF); L.tNewGame(); w32(link, 0xD00, rnd.randrange(100, 1 << 30)); L.tLevels(16, 2); e = 0x1000 if second else 0
        w16(io, 0x304, 0x0203 | (0 if second else 0x8000)); shift = rnd.randrange(3 if second else 4)
        w32(io, 0, 0x10100); w32(io, 0x1000, 0x10100)                                        # one layer each
        w32(io, e, 0x11100 | (0x10 | shift << 20 if flat else 0) | (0x40 if bitmaps else 0) | 0x80000000)
        if second: io[0x243] = 0x84 if rnd.random() < .6 else 0x80; io[0x249] = 0x82 if io[0x243] == 0x80 else 0x83
        else:
            how = rnd.randrange(4); io[0x240], io[0x241] = ((0x82, 0x8A), (0x82, 0x83), (0x83, 0x83), (0x83, 0x83))[how]
            io[0x244], io[0x245], io[0x246] = ((0x81, 0x84, 0x84), (0x81, 0x85, 0x83), (0x82, 0x81, 0x83), (0x81, 0x82, 0x81))[how]
        few = rnd.choice((0, 3, 40, 100, 124, 128)); room = 32 if flat else 20; o0 = 0x400 if second else 0
        for i in range(128):
            a = o0 + i * 8; y = rnd.choice((rnd.randrange(150, 184), rnd.randrange(60), rnd.randrange(70, 140))) if i % 9 else rnd.randrange(70, 130)
            w16(oam, a, 0x200 if i >= few else y | rnd.choice((0, 0x4000, 0x8000)) | (0x2000 if rnd.random() < .1 else 0)); w16(oam, a + 2, (rnd.randrange(256) if i >= few or not 70 <= y < 140 or rnd.random() < .5 else rnd.randrange(30)) | rnd.randrange(3) << 14)
            w16(oam, a + 4, rnd.randrange(32 * room if not flat else 1024) % 1000 | rnd.randrange(4) << 10 | rnd.randrange(12) << 12)
        w16(io, STAT, 8); w32(io, IE, 1 | 1 << 18); return e, o0, few
    homes = [0, 0]; calm = [0, 0]
    dead = set()
    def any_at(rnd): return rnd.choice((rnd.randrange(192), rnd.randrange(199, 263)))
    def play(g, kind, pictures=130, home=None):                                          # home: after so many pictures of the pill somebody asks for Home, in that row
        e, o0, few = g; c = Console(kind == 'storm'); up = []; press = rnd.randrange(2, 5); own = {}; closed = set()
        was = None; seen = []; writes = rnd.random() < .5
        if kind == 'closed': closed = set(range(rnd.randrange(200, 249), rnd.randrange(251, 263))) | set(range(rnd.randrange(40)))
        if kind == 'line': w16(io, STAT, 0x28 | rnd.choice((0, 100, 150, 188)) << 8); w32(io, IE, 5 | 1 << 18)
        if kind == 'storm': w32(io, IE, 1 | 1 << 18 | 1 << 21)
        if kind == 'list': own[rnd.choice((252, 5, 40, 61, 70))] = lambda: oam.__setitem__(slice(o0, o0 + 0x400), shadow[0])
        dead.clear(); shut = {}                                                                        # kind 'shut': black or white, then the screen off, on again (at any row, by one field of the word or by all of it), and up
        if kind == 'shut':
            t = press + rnd.randrange(8, 60); how = rnd.choice((0x80, 0x30000)); way = rnd.choice((0x4000, 0x8000)); whole = rnd.random() < .4; to = [r32(io, e)]
            def light(v): w16(io, e + 0x6C, v); w16(mine[3], e + 0x6C, v)
            def off():
                for m in (io, mine[3]): w32(m, e, r32(m, e) | 0x80 if how == 0x80 else r32(m, e) & ~0x30000)
            def on():
                for m in (io, mine[3]): w32(m, e, to[0] if whole and m is io else r32(m, e) & ~0x80 | (0 if r32(m, e) & 0x30000 else 0x10000))
            any_row = lambda: rnd.choice((rnd.randrange(192), rnd.randrange(193, 263)))
            shut = {t: (194, lambda: light(way | 8)), t + 1: (194, lambda: light(way | 16)), t + 3: (rnd.choice((rnd.randrange(56), rnd.randrange(142, 192), rnd.randrange(193, 263))), off), t + 3 + rnd.randrange(1, 12): (any_row(), on)}; dead.update(range(t + 3, max(shut) + 2) if how == 0x30000 and way == 0x8000 else ()); shut[max(shut) + 2] = (194, lambda: light(0))      # (dead: switched off under black it is white, and not touched)
        shadow = [bytes(oam[o0:o0 + 0x400])]; stat = (r16(io, STAT), r32(io, IE)); mine = [bytearray(b) for b in everything()]; mine[3] = bytearray(without(mine[3])); held = (C.c_uint32 * 200)()
        def write(m, k, v): w32(mem[m], k, v); w32(mine[m], k, v)
        def compare():
            now = everything(); now[3] = without(now[3]); want = list(mine); q = L.tHeld(held)
            if not (r16(want[3], e + 0x50) & 0xC0 and r16(want[3], e + 0x50) & 0x3F) or not r16(want[3], e + 0x50) & 0x3FC0: now[3] = now[3][:e + 0x54] + bytes(2) + now[3][e + 0x56:]   # the one word that is not put back: nobody can read it, and it counts for nothing here (hud.c calm; dark)
            if kind == 'shut' and r16(want[3], e + 0x6C) & 31 == 16:                         # under a screen that is all black it is switched on for good
                a = bytearray(now[3]); b = bytearray(want[3]); [w32(m, e, r32(m, e) & ~0x30080) for m in (a, b)]; now[3] = bytes(a); want[3] = bytes(b)
            if q: a = bytearray(now[2]); [a.__setitem__(slice(held[i], held[i] + held[i + 1]), want[2][held[i]:held[i] + held[i + 1]]) for i in range(0, q, 2)]; now[2] = a
            for a, b, m in zip(now, want, ('colours', 'list', 'memory', 'words')): assert bytes(a) == bytes(b), ('not back', kind, f, m, [(hex(k), a[k], b[k]) for k in range(len(a)) if a[k] != b[k]][:8])
        def blank():                                                                     # the first thing the game does after line 192: all of it is its own again
            compare()
            if writes and rnd.random() < .5:
                for _ in range(20): write(2, rnd.randrange(len(vram) - 4) & ~3, rnd.getrandbits(32))
                for _ in range(3): write(0, rnd.randrange(len(pal) - 4) & ~3, rnd.getrandbits(32) & 0x7FFF7FFF)
                if few > 3: i = rnd.randrange(few); write(1, o0 + i * 8, r32(oam, o0 + i * 8) & 0xFFFFFF00 | rnd.randrange(150, 184)); shadow[0] = bytes(mine[1][o0:o0 + 0x400])
        def after(v):
            if v == 80: n = numbers(); up.append(bool(n[1])); seen.append(L.tSee(C.byref(dots)) if n[1] else -1)
            if v == 80 and kind == 'faded' and n[1]:                                     # the game's picture is as dark as it has it (by the one way or by the other, never both), and the pill is not
                bright, blend, was_, out, ins = r16(io, e + 0x6C), r16(io, e + 0x50), r16(mine[3], e + 0x6C), r16(io, e + 0x4A), r16(io, e + 0x48); win = r32(io, e) >> 13 & 7; calm[1] += 1
                if bright == was_: assert not blend & 0xC0, ('faded twice', hex(bright), hex(blend))
                else:
                    assert not bright >> 14 and blend & 0xEF == (0x80 if was_ >> 14 == 1 else 0xC0) | 0x2F and r16(io, e + 0x54) == was_ & 31, ('the fade', hex(was_), hex(bright), hex(blend), r16(io, e + 0x54))
                    assert (not win or out & 0x20) and all(ins >> 8 * k & 0x20 for k in (0, 1) if win >> k & 1), ('a window without the fade', win, hex(ins), hex(out))
                    assert not blend & 0x10 or (win & 4 and not out >> 8 & 0x20), ('the pill fades with it', hex(blend), win, hex(out)); calm[0] += 1
        f = -1
        while f + 1 < pictures:
            f += 1; hooks = dict(own); hooks[198] = blank
            if kind in ('mode', 'word', 'dark', 'nosprites') and rnd.random() < .3:              # the game changes a field of its display word, or writes all of it
                def mode(m, v): w32(m, e, r32(m, e) & ~0xF000F | 0x10000 | v)
                def word(v): w32(mine[3], e, r32(mine[3], e) & ~7 | v); w32(io, e, r32(mine[3], e))
                v = rnd.choice((0, 3, 5)); row = rnd.choice((2, 40, 57, 90, 105, 160, 191, 210, 240))
                if row not in hooks: hooks[row] = (lambda: word(v)) if kind == 'word' and not e else (lambda: (mode(io, v), mode(mine[3], v)))
            if kind in ('dark', 'white', 'nosprites') and not home and rnd.random() < .15:                    # or switches one layer on or off, a single bit: while ours is on too that leaves no trace
                row, bit, on = rnd.choice((2, 20, 40, 160, 180, 191, 210, 240)), 0x100 << rnd.randrange(5), rnd.random() < .6
                def layer(m): w32(m, e, r32(m, e) | bit if on else r32(m, e) & ~bit)
                if row not in hooks: hooks[row] = lambda layer=layer: (layer(io), layer(mine[3])); homes[1] += 1
            if kind == 'dark block' and f == press + 40:                                     # and goes over to its layers, as Nintendo's library does it: the mode and the block's number, all the rest stays
                def over():
                    for m in (io, mine[3]): w32(m, 0, r32(m, 0) & ~0xF000F | 0x10000)
                hooks[any_at(rnd)] = over
            if f in shut: hooks[shut[f][0]] = shut[f][1]
            if f == press: hooks[30] = lambda: L.tPress(17, 2, 0)
            if home and len(up) and sum(up) == home[0] and home[1] not in hooks: hooks[home[1]] = lambda: ask(1)
            c.picture(hooks, closed, after)
            if f > press + 3 and not pressed(): break
            if home and r32(link, 4):
                asked = f; c.picture({198: compare}, closed)                             # and it is over with the next blank: nothing of the pill in the game's state, Home's request stands
                assert not numbers()[0] and not L.tHeld(held) and r32(link, 12) == 1 and (r16(io, STAT), r32(io, IE)) == stat and not any(r16(io, TM(n) + 2) for n in range(4)), ('Home', kind, home, numbers(), hex(r32(link, 12)), hex(r16(io, STAT)), hex(r32(io, IE)))
                homes[0] += 1; return None
            if f == pictures - 1 and f > press and pressed(): pictures += 1; assert pictures < 1200, 'it waits for ever'      # it waits for a picture that takes it, and gives up in the end
        compare(); assert not L.tHeld(held), ('held at the end', kind, 'pictures', f, 'press', press, 'shown', [k for k in range(len(up)) if up[k]][:1], sum(up), numbers(), pressed())
        assert not pressed() and (r16(io, STAT), r32(io, IE)) == stat and not any(r16(io, TM(n) + 2) for n in range(4)), ('the end', kind, hex(r16(io, STAT)), hex(r32(io, IE)))
        return up, seen
    runs = frames = 0; none = {}
    for n in range(games):
        second = rnd.random() < .5; flat = rnd.random() < .7; kind = rnd.choice(('plain', 'plain', 'closed', 'line', 'list', 'dark', 'white', 'off', 'faded', 'windows', 'blend', 'block', 'bitmaps', 'nosprites', 'faded', 'shut', 'shut', 'nomemory', 'nomemory', 'dark block', 'dark block', 'mode', 'word', 'storm'))
        g = game(second, flat, kind == 'bitmaps'); e, o0, few = g; at = e
        if kind == 'dark': w16(io, e + 0x6C, 0x8010)
        if kind == 'white': w16(io, e + 0x6C, 0x4010)
        if kind == 'off': w32(io, e, r32(io, e) | 0x80)
        if kind == 'faded': w16(io, e + 0x6C, rnd.choice((0x4000, 0x8000)) | rnd.randrange(1, 15))
        if kind == 'windows' or kind == 'faded' and rnd.random() < .5: w32(io, e, r32(io, e) | rnd.choice((0x2000, 0x6000))); w16(io, e + 0x48, rnd.getrandbits(16) & 0x3F3F); w16(io, e + 0x4A, rnd.choice((0x3F2F, 0x003F, 0x0000, 0x1021)))
        if kind == 'blend': w16(io, e + 0x50, rnd.choice((0x50, 0x90, 0xD0, 0x2F50))); w16(io, e + 0x54, rnd.randrange(17))
        if kind == 'nosprites': w32(io, e, r32(io, e) & ~0x1000)
        if kind == 'nomemory':                                                               # sprites on, and no memory for them: every block switched off, or left open
            for b in ((0x243, 0x249) if second else (0x240, 0x241, 0x244, 0x245, 0x246)): io[b] = rnd.choice((0x80, 0x80, 0)) if b not in (0x240, 0x241, 0x243) else 0x80
        if kind == 'block': second = False; w16(io, 0x304, 0x8203); io[0x240] = 0x80; w32(io, 0, 0x20100)
        if kind == 'dark block': second = False; w16(io, 0x304, 0x8203); io[0x240], io[0x241], io[0x244] = 0x83, 0x80, 0x82; w32(io, 0, 0x20100 | rnd.choice((0, 0x1000)))      # a block that is not one to be shown: black
        up, seen = play(g if 'block' not in kind else (0, 0, g[2]), kind)
        if not any(up): k = max(range(8), key=lambda k: numbers()[8 + k]); none.setdefault((kind, k), []).append(n); continue
        a = up.index(True); b = len(up) - up[::-1].index(True); gap = [k for k in range(a, b) if not up[k]]; bad = [(k, seen[k]) for k in range(a, b) if seen[k] > 0]
        bad = [(k, v) for k, v in bad if (v % 10000 + v // 10000 > 24 or seen[k + 1] > 0) and not (kind == 'list' and k == a) and not (kind == 'word' and seen[k + 1] <= 0)]      # (the game has written a word or two just there: found out by the next picture; or it sends its list in the middle of the picture: known from the first one on)
        if kind == 'off': bad = [(k, v) for k, v in bad if v != 100000]
        if kind in ('nosprites', 'dark', 'white', 'shut', 'dark block') and (gap or b - a < 95) and (numbers()[13] or (kind == 'dark block' and numbers()[12])): none.setdefault((kind, 'all its memory full of sprites, switched on meanwhile'), []).append(n); continue
        gap = [g for g in gap if g not in dead]
        assert b - a >= 95 and not gap and not bad and not wild.value, ('the pill', n, kind, 'engine', int(second), 'flat', flat, a, b, 'gone in', gap[:9], 'wrong', bad[:9], 'spot', numbers(), wild.value)
        runs += 1; frames += b - a
    for n in range(games):
        kind = rnd.choice(('plain', 'closed', 'line', 'list', 'windows', 'blend', 'bitmaps', 'dark', 'block')); g = game(rnd.random() < .5 and kind != 'block', rnd.random() < .7, kind == 'bitmaps'); e = g[0]
        if kind == 'dark': w16(io, e + 0x6C, 0x8010)
        if kind == 'block': w16(io, 0x304, 0x8203); io[0x240] = 0x80; w32(io, 0, 0x20100); g = (0, 0, g[2])
        if kind == 'blend': w16(io, e + 0x50, 0x50)
        play(g, kind, home=(rnd.randrange(1, 95), rnd.choice((3, 50, 57, 100, 147, 150, 191, 193, 220, 226, 249, 251, 258))))
    # the brightness's pill leaves as the volume's does, SELECT held or not; the press that gets to the brightness's end moves it
    def held(light, until):
        g = game(False, True, False); e = g[0]; c = Console(); on = []; ys = []; f = 0
        w16(io, 0x130, 0x3FB)
        while f < 400:
            f += 1
            if f == until: w16(io, 0x130, 0x3FF)
            c.picture({30: lambda: L.tPress(16, 4, 1) if light else L.tPress(17, 2, 0)} if f == 3 else {}, after=lambda v: (on.append(bool(numbers()[1])), ys.append(C.c_int16.in_dll(L, 'tY').value)) if v == 80 else None)
            if f > 6 and not pressed(): break
        return on.count(True), {y for k, y in enumerate(ys) if on[k]}
    base = held(True, 1); long = held(True, 200); loud = held(False, 200)
    assert 95 <= base[0] <= 110 and abs(long[0] - base[0]) <= 2 and abs(loud[0] - base[0]) <= 2, ('SELECT held', base, long, loud)
    assert len(base[1]) == 3 and max(base[1]) - min(base[1]) == 2 and len(loud[1]) == 1, ('the bump at the end', base, loud)
    print('PASS hud.c: the pill of the brightness leaves as that of the volume does (%d pictures, SELECT held %d, volume %d), and the press that gets to its end bumps' % (base[0], long[0], loud[0]))
    # which level a press was for
    m = C.cast(C.addressof(link) + 0xD00, C.POINTER(C.c_uint8))
    for was, now, sel, want in (((5, 2), (6, 2), 0, (1, 1)), ((5, 2), (4, 2), 0, (1, 255)), ((5, 2), (5, 3), 4, (2, 1)), ((31, 2), (31, 2), 0, (1, 1)), ((0, 2), (0, 2), 0, (1, 255)), ((7, 4), (7, 4), 4, (2, 1)), ((7, 0), (7, 0), 4, (2, 255))):
        L.tLevels(*was); L.tPress(*now, sel); assert (m[4], m[5]) == want, (was, now, sel, m[4], m[5])
    # hud7.c with a chip that moves the level `lag` pictures after it has said that the button was pressed (0: with it), down to a
    # button that is held. Shown is each level once, the one that moved, with its way; the bump only at an end, and only once
    def chip(start, presses, lag, end=140, deaf=()):       # presses: {picture: (light?, step)}
        C.memset(link, 0, len(link)); L.tLevels(*start); now = list(start); due = []; said = []; cost = 0
        for f in range(end):
            for d in [d for d in due if d[0] <= f]: now[d[1]] = d[2]; due.remove(d)
            hit = presses.get(f)
            if hit:
                k, by = hit; at = [d[2] for d in due if d[1] == k][-1:] or [now[k]]; to = max(0, min((31, 4)[k], at[0] + by))
                if lag: due.append((f + lag, k, to))
                else: now[k] = to
            r = L.tCe7(*((-1, -1) if f in deaf else now), 0x40 if hit else 0, int(bool(hit) and hit[0])); cost += r >> 16 & 255
            if r & 0x1000: said.append((f, r >> 8 & 15, (r >> 4 & 3 ^ 2) - 2, r & 15 if r >> 8 & 15 == 2 else r >> 24 & 255))
        return said, cost
    for lag in (0, 1, 2, 5):
        g = {10: (1, -1), 40: (1, -1), 70: (1, 1), 100: (0, -5)}
        assert chip((20, 3), g, lag)[0] == [(10 + lag, 2, -1, 2), (40 + lag, 2, -1, 1), (70 + lag, 2, 1, 2), (100 + lag, 1, -1, 15)], (lag, chip((20, 3), g, lag))
        assert chip((31, 4), {10: (1, 1), 60: (0, 5)}, lag)[0] == [(15, 2, 1, 4), (65, 1, 1, 31)]                                   # against the end: once, when it was read six times
        assert chip((0, 0), {10: (1, -1), 60: (0, -5)}, lag)[0] == [(15, 2, -1, 0), (65, 1, -1, 0)]
        assert chip((31, 4), {10: (1, -1)}, lag)[0] == [(10 + lag, 2, -1, 3)]                                                      # away from it: no bump before
        held = chip((31, 2), {f: (0, -5) for f in range(10, 40, 3)}, lag)[0]; assert held[-1][3] == 0 and all(a[2] == -1 for a in held), held      # held down: the last level is the one that stands
        assert [a[3] for a in held][:5] == [26, 21, 16, 11, 6]
    assert chip((20, 2), {10: (1, 1)}, 20)[0] == [(30, 2, 1, 3)]                                                                     # with room both ways it is waited for longer
    assert chip((20, 3), {10: (1, -1)}, 0) == ([(10, 2, -1, 2)], 2) and chip((20, 3), {10: (0, -5)}, 0) == ([(10, 1, -1, 15)], 1)      # and a chip that does it at once is read as often as before
    assert chip((20, 3), {10: (1, -1)}, 0, deaf=(10, 11))[0] == [(12, 2, -1, 2)] and chip((20, 4), {10: (1, 1)}, 0, deaf=range(200))[0] == []
    # a chip that says nothing of the brightness: SELECT is held around the button, and the level alone tells of it
    def silent(start, presses, held, end=160):             # presses: {picture: step}; held: [(from, to)]
        C.memset(link, 0, len(link)); L.tLevels(*start); now = list(start); said = []; reads = 0
        for f in range(end):
            if f in presses: now[1] = max(0, min(4, now[1] + presses[f]))
            r = L.tCe7(*now, 0, int(any(a <= f < b for a, b in held))); reads += r >> 16 & 255
            if r & 0x1000: said.append((f, r >> 8 & 15, (r >> 4 & 3 ^ 2) - 2, r & 15))
        return said, reads
    got = silent((20, 3), {20: -1, 50: -1, 80: 1}, [(10, 30), (45, 51), (70, 100)])[0]
    assert [a[1:] for a in got] == [(2, -1, 2), (2, -1, 1), (2, 1, 2)] and all(0 <= a[0] - f <= 1 for a, f in zip(got, (20, 50, 80))), got
    assert silent((20, 3), {52: -1}, [(40, 50)])[0][0][1:] == (2, -1, 2)                                                              # SELECT let go before the level moved
    assert silent((20, 3), {}, []) == ([], 0)                                                                                         # and nothing is asked of the chip where nobody holds SELECT
    print('PASS hud7.c: the brightness of a chip that says nothing of it')
    print('PASS hud7.c: levels that move with the press and up to 5 pictures behind it, a held button, the ends, a chip that does not answer')
    assert len(none.get(('dark block', 'all its memory full of sprites, switched on meanwhile'), [])) < games // 12 + 3, none
    assert calm[0] > calm[1] * .6, ('pictures of a fade in which the pill does not fade', calm)
    print('PASS hud.c: a fade of the game leaves the pill alone in %d of %d pictures' % tuple(calm))
    print('PASS hud.c: %d pictures equal the menu\'s dot by dot; %d made-up games, the pill in every picture of %d of them, %d pictures, every word back; none in %s; Home asked for under %d pills, and nothing of them left with the next blank; seven kinds of press' % (drawn, games, runs, frames, {k: len(v) for k, v in none.items()}, homes[0]))

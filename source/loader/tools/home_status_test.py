#!/usr/bin/env python3
"""Run the actual statusServe and powerServe (homeGuestService.c) against a modelled power chip, clock and screen line.

  home_status_test.py

Checked: when the two samples are taken and published, that a failed or busy read publishes nothing, that a tap, a hold and
the flag register are answered as before, and the volume button end to end: presses go into the chip, and the shared
hgaVolumeEnds (homeGuestInput.h, the menu's side) must name exactly those that were at an end of the volume or the backlight.
"""
from pathlib import Path
import subprocess, tempfile
root = Path(__file__).resolve().parents[1]
s = (root / 'retail/cardenginei/arm7/source/homeGuestService.c').read_text()
code = s[s.index('static void statusServe('):s.index('/* ARM9 waits for the Home exit key')]
def one(t, a, b):
    assert t.count(a) == 1, (a, t.count(a))
    return t.replace(a, b)
# the flag register clears where a 1 is written
code = one(one(code, '*if2 = 1u << 6;', '*if2 &= ~(1u << 6);'), '(volatile u32*)0x0400021C', '&if2Reg')
prefix = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "home_supervisor.h"
#include "homeGuestInput.h"
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static HsvLink link;
static unsigned line, i2cCnt, rtcCr, if2Reg, cause, volume, backlight, pmReads, rtcReads, offs;
static int failReg = -1;
static jmp_buf off;
#define REG_VCOUNT ((u16)line)
#define HGS_I2CCNT i2cCnt
#define HGS_RTC_CR8 rtcCr
#define HGS_RTC_CS 4u
#define HGS_RTC_READ_TIME_AND_DATE 0x65
#define HGS_RTC_READ_STATUS1 0x61
static int hgsPmRead(u8 r) { ++pmReads; if (r == failReg) return -1;
  if (r == 0x10) { const unsigned c = cause; cause = 0; return (int)c; }   /* reading clears it */
  return r == 0x20 ? 0x8F : r == 0x40 ? (int)volume : r == 0x41 ? (int)backlight : -1; }
static void rtcTransaction(u8 *c, u32 n, u8 *o, u32 m) { (void)n; ++rtcReads; for (u32 i = 0; i < m; i++) o[i] = (u8)(*c + i); }
static void homeGuestPowerOff(void) { ++offs; longjmp(off, 1); }
static void swiDelay(int n) { (void)n; }
'''
main = r'''
static volatile HomeGuestStatus *const st = &link.status;
static void pass(unsigned at) { line = at; powerServe(&link); statusServe(&link, false); powerServe(&link); }
static void frame(void) { pass(5); pass(120); pass(250); }                /* three passes, one of them after the wrap */
static void start(void) { memset(&link, 0, sizeof link); line = 200; i2cCnt = rtcCr = if2Reg = cause = pmReads = rtcReads = offs = 0;
  failReg = -1; volume = 31; backlight = 4; link.a7p.powerPollFrame = 0xFFFFFFFFu; statusServe(&link, true); }
static void raise(unsigned c) { cause |= c; if2Reg |= 1u << 6; }
static void press(int bright, int dir) {                                 /* the console's own answer to the button, then its flag */
  unsigned *l = bright ? &backlight : &volume; const int top = bright ? 4 : 31, to = (int)*l + dir;
  if (to >= 0 && to <= top) *l = (unsigned)to; raise(0x40); }
int main(void) {
  /* The first pass: both samples at once. Then the chip every 8 frames, the clock every 60, each published whole. */
  start(); CHECK(st->samples == 1 && st->rtcSamples == 1 && !(st->seq & 1) && st->volume == 31 && st->brightness == 4 && st->battery == 0x8F);
  for (unsigned f = 1; f <= 600; f++) { frame(); CHECK(link.a7p.statusFrames == f && !(st->seq & 1)); CHECK(st->rtcSamples == 1 + f / 60);
    CHECK(st->samples == 1 + f / 8 + f / 60 - f / 120); }
  /* A failed or busy chip publishes nothing; a clock the game is using is skipped and counted. */
  for (int r = 0; r < 3; r++) { start(); failReg = (int[]){0x20, 0x40, 0x41}[r]; for (int f = 0; f < 16; f++) frame(); CHECK(st->samples == 1); }
  start(); i2cCnt = 0x80; for (int f = 0; f < 16; f++) frame(); CHECK(st->samples == 1 && pmReads == 3);
  start(); rtcCr = 4; for (int f = 0; f < 60; f++) frame(); CHECK(st->rtcSkipped == 1 && st->rtcSamples == 1 && rtcReads == 2);
  /* The flag: read once a frame unless raised, at once when raised; a tap is told once, a hold switches off. */
  start(); link.a7p.statusFrames = 1; pass(60); pmReads = 0; pass(70); pass(80); CHECK(!pmReads);
  raise(1); pass(90); CHECK(link.keys.powerTaps == 1 && !if2Reg && !(link.keys.seq & 1)); pass(95); CHECK(link.keys.powerTaps == 1);
  raise(2); if (!setjmp(off)) { pass(96); CHECK(0); } CHECK(offs == 1 && link.a7p.powerOff);
  failReg = 0x10; { const unsigned n = st->volumePresses; raise(0x40); pass(97); CHECK(st->volumePresses == n && if2Reg); failReg = -1; pass(98); CHECK(st->volumePresses == n + 64); }
  /* A tap and the volume button in one read: both told. */
  start(); raise(0x41); pass(60); CHECK(link.keys.powerTaps == 1 && st->volumePresses == 64);
  /* End to end: random presses of volume and backlight, each at any moment, told to the menu's rule sample by sample. */
  srand(11); unsigned long presses = 0, atEnd = 0;
  for (int visit = 0; visit < 400; visit++) {
    start(); HomeGuestVolume v; memset(&v, 0, sizeof v); unsigned told = 0, want = 0, last = 0; int bright = 0, dir = 1;
    for (int f = 0; f < 40; f++) { frame(); hgaVolumeEnds(&v, (const HomeGuestStatus *)st); }     /* past the visit's first samples */
    last = v.ends;
    for (int n = 0; n < 40; n++) {
      if (rand() % 4 == 0) bright ^= 1;
      if (rand() % 9 == 0) dir = -dir;
      const unsigned was = bright ? backlight : volume; const int when = rand() % 3;
      for (int f = 0, gap = 26 + rand() % 20; f < gap; f++) {              /* the longest wait is three samples */
        for (int p = 0; p < 3; p++) { if (!f && p == when) press(bright, dir); pass((unsigned[]){5, 120, 250}[p]); }
        const unsigned e = hgaVolumeEnds(&v, (const HomeGuestStatus *)st); told += (e - last) & 15u; last = e; }
      ++presses; if ((bright ? backlight : volume) == was) { ++want; ++atEnd; }
      CHECK(told == want);
    }
  }
  CHECK(atEnd > 1000 && presses - atEnd > 1000);
  printf("PASS actual statusServe/powerServe: cadence, whole samples, busy and failed reads, tap, hold; %lu presses, %lu at an end, each told once\n", presses, atEnd);
}
'''
variants = {'real': code,
  'volume-not-counted': one(code, '& 0x40u)', '& 0u)'),
  'other-bit': one(code, '& 0x40u)', '& 0x20u)'),
  'count-before-a-failed-read': one(one(code, '\tif (cause < 0) return;\n', ''), '*if2 &= ~(1u << 6);', 'if (cause < 0) return; *if2 &= ~(1u << 6);'),
  'every-pass-a-frame': one(code, 'if (v >= was)', 'if (v > was + 300)'),
  'chip-sampled-late': one(code, '!(f & 7)', '!(f & 31)')}
with tempfile.TemporaryDirectory() as d:
    for name, body in variants.items():
        f = Path(d) / (name + '.c'); f.write_text(prefix + body + main); exe = Path(d) / name
        subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        '-I' + str(root / 'retail/common/include'), str(f), '-o', str(exe)], check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
        if name == 'real': assert r.returncode == 0, r.stderr
        else: assert r.returncode != 0 and 'FAIL ' in r.stderr, (name, r.stdout, r.stderr)
        print(name, r.returncode, (r.stdout + r.stderr).strip())

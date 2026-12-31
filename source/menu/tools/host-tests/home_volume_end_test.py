#!/usr/bin/env python3
"""Home hears a volume press at an end of the scale (homeGuestInput.h hgaVolumeEnds): presses that move a level, a level
that is seen before its press, the ends, the count's wrap, a second visit of a kept Home, and a loader that does not count."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = '''#include <assert.h>
#include <stddef.h>
#include "homeGuestInput.h"
static HomeGuestVolume v; static HomeGuestStatus s;
/* Looks: vertical blanks without a new sample (the press may be told in the first), and one with a new sample. */
static unsigned look1(unsigned presses) { s.volumePresses = presses; return hgaVolumeEnds(&v, &s); }
static unsigned look(unsigned presses) { for (unsigned i = 0; i < HGA_LEVEL_WAIT; i++) look1(presses); return look1(presses); }
static unsigned sample(unsigned vol, unsigned bright) { s.seq += 2; s.samples++; s.volume = vol; s.brightness = bright; return hgaVolumeEnds(&v, &s); }
static unsigned at(unsigned presses, unsigned vol, unsigned bright) { look(presses); return sample(vol, bright); }
int main(void) {
  _Static_assert(offsetof(HomeGuestStatus, volumePresses) == 28 && sizeof(HomeGuestStatus) == 32, "the line is as it was");
  assert(at(0, 30, 2) == 0 && at(64, 30, 2) == 0);    /* Home opens; a press the chip kept from the game says nothing */
  assert(at(128, 31, 2) == 0);                        /* up: moved */
  assert(at(192, 31, 2) == 1);                        /* up again: the end */
  assert(sample(31, 2) == 1 && look(192) == 1);       /* no press, no answer */
  assert(at(256, 31, 2) == 2);
  assert(sample(30, 2) == 2 && at(320, 30, 2) == 2);  /* the level comes first, its press after: not an end */
  assert(look(384) == 2 && look(384) == 2);           /* pressed after the sample was taken: its levels are too old to judge by */
  assert(sample(29, 2) == 2);                         /* the next one says it had moved */
  s.volumePresses = 448; assert(sample(29, 2) == 2);  /* press and sample since the last look: which came first is not known */
  assert(look(448) == 2 && sample(28, 2) == 2);       /* it was the sample: the press moved the level after all */
  s.volumePresses = 512; assert(sample(28, 2) == 2 && look(512) == 2 && sample(28, 2) == 3);                   /* the same, and it was an end */
  assert(at(576, 28, 3) == 3 && at(640, 28, 4) == 3 && at(704, 28, 4) == 4);                 /* SELECT: the backlight and its end */
  look(768); s.rtcSamples++; assert(sample(28, 4) == 4 && sample(27, 4) == 4);                         /* a sample with the clock may have old levels */
  look(832); s.rtcSkipped++; assert(sample(27, 4) == 4 && sample(27, 4) == 5);                         /* an end told one sample later */
  for (unsigned i = 1; i <= 13; i++) at(832 + 64 * i, 27, 4);
  assert(v.ends == 2);                                /* modulo 16, as the menu's word has it */
  v.begun = 0; assert(look(1664) == 2 && at(1728, 12, 1) == 2 && at(1792, 12, 1) == 2);      /* the next visit: the count stays */
  assert(at(1856, 13, 1) == 2 && at(1920, 13, 1) == 3);                                      /* moved, then an end */
  look1(1984); look1(1984); assert(sample(13, 3) == 3 && look(1984) == 3 && sample(13, 2) == 3);     /* told before the chip has moved it */
  look1(2048); look1(2048); assert(sample(13, 2) == 3 && look(2048) == 3 && sample(13, 2) == 4);     /* the same, and it was an end */
  for (unsigned i = 0; i < 40; i++) assert(at(2048, i & 31, 4) == 4);                        /* an older loader never counts */
  return 0;
}'''
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d); (d / 't.c').write_text(SRC)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-I', str(ROOT / 'universal/home_guest/include'), '-o', d / 't', d / 't.c'], check=True)
    subprocess.run([d / 't'], check=True)
print('home volume end: ok')

#!/usr/bin/env python3
"""The launch voice's routine for the second processor (universal/home_guest/runtime/hgVoice7.c as shipped) before plain memory for the sound registers:
an order is taken once and only whole, the held game's channels are silent before the mixer is heard, the click and the voice ring as ordered. Three controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2] / 'universal/home_guest'; body = (R / 'runtime/hgVoice7.c').read_text(); head = (R / 'include/hgVoice7.h').read_text()
TEST = r'''
#include <stdio.h>
#include <string.h>
static int bad; static void is(int ok, const char *what) { if (!ok) { printf("wrong: %s\n", what); bad++; } }
static uint32_t at(uint32_t a) { return *(uint32_t *)(io + (a & 0xFFFF)); }
static void held(void) { memset(io, 0, sizeof io); for (int i = 0; i < 16; i++) { REG32(0x04000400 + i * 16) = 0xA8000040; REG32(0x04000408 + i * 16) = 0x1234FC00; } REG16(0x04000500) = 0x807F; REG16(0x04000508) = 0x8080; REG16(0x04004700) = 0x8000; REG16(0x04000304) = 2; }
static void give(uint32_t what) { hgVoice7Order.what = what; hgVoice7Order.voice = (HgChannel7){0xD040007F, 0x02FE0000, 0xFD08, 1000}; hgVoice7Order.click = (HgChannel7){0xD040007F, 0x02B00000, 0xFE00, 200}; hgVoice7Order.sum = hgVoice7Sum(&hgVoice7Order); }
int main(void) {
	static uint8_t before[sizeof io];
	held(); memcpy(before, io, sizeof io); memset(&hgVoice7Order, 0xA5, sizeof hgVoice7Order); hgVoice7(); is(!memcmp(before, io, sizeof io), "touched without an order");
	give(HG_VOICE7_GOES); hgVoice7Order.sum ^= 4; hgVoice7(); is(!memcmp(before, io, sizeof io), "an order that is not whole");
	give(HG_VOICE7_GOES); hgVoice7();
	for (int i = 0; i < 16; i++) if (i != 3 && i != 4) is(!at(0x04000400 + i * 16) && !at(0x04000408 + i * 16), "a held channel is left");
	is(at(0x04000430) == 0xD040007F && at(0x04000434) == 0x02FE0000 && at(0x04000438) == 0xFD08 && at(0x0400043C) == 1000, "the voice");
	is(at(0x04000440) == 0xD040007F && at(0x04000444) == 0x02B00000 && at(0x0400044C) == 200, "the click");
	is(REG16(0x04000500) == 0x807F && REG16(0x04000508) == 0 && REG16(0x04000304) == 3 && REG16(0x04004700) == 0x8008, "mixer, captures, power or route");
	is(firstHeard == 0, "the held channels were heard");
	REG32(0x04000430) = 0; memcpy(before, io, sizeof io); hgVoice7(); is(!memcmp(before, io, sizeof io), "taken twice");      // (the voice is over)
	give(HG_VOICE7_ENDS); hgVoice7(); for (int i = 0; i < 16; i++) is(!at(0x04000400 + i * 16), "rings on after the end");
	is(REG16(0x04004700) == 0x8000 && REG16(0x04000304) == 2 && REG16(0x04000500) == 0, "Home's own sounds again");
	printf("voice7: %s\n", bad ? "FAIL" : "ok"); return bad != 0;
}
'''
# Written words go through set(), which looks whether the mixer is on, routed to the speaker, and a held channel still runs.
IO = r'''
static uint8_t io[0x10000]; static int firstHeard;
#define REG16(a) (*(volatile uint16_t *)(io + ((a) & 0xFFFF)))
#define REG32(a) (*(volatile uint32_t *)(io + ((a) & 0xFFFF)))
static void look(void) { if ((REG16(0x04000304) & 1) && (REG16(0x04000500) & 0x8000)) for (int i = 0; i < 16; i++) if (REG32(0x04000400 + i * 16) == 0xA8000040) firstHeard++; }
'''
def once(t, a, b): assert t.count(a) == 1, (t.count(a), a); return t.replace(a, b)
def run(t):
    t = once(t, '#include "hgVoice7.h"\n', head.replace('#pragma once\n', '') + IO)
    for a in ('#define REG16(a)   (*(volatile uint16_t *)(a))\n', '#define REG32(a)   (*(volatile uint32_t *)(a))\n'): t = once(t, a, '')
    i = t.index('void hgVoice7(void)\n{'); t = t[:i] + t[i:].replace(';\n', '; look();\n').replace('return; look();', '{ look(); return; }')      # looked at after every line
    t = t.replace('const uint32_t what = o->what; look();', 'const uint32_t what = o->what;').replace('&hgVoice7Order; look();', '&hgVoice7Order;')
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 't.c').write_text(t + TEST); subprocess.run(['cc', '-std=gnu11', '-O1', '-w', '-fsanitize=undefined', str(d / 't.c'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
q = run(body); print(q.stdout.strip()[-1500:])
if q.returncode: sys.exit('voice7_test: FAIL')
for a, b, what in ((' || hgVoice7Sum(o) != o->sum', '', 'an order that is not whole is taken'),
                   ('	SOUNDCNT = 0;\n	POWER |= 1u;', '	POWER |= 1u;', 'the mixer wakes with the held notes in it'),
                   ('	o->what = 0;\n', '', 'the order is taken again and again')):
    if not run(once(body, a, b)).returncode: sys.exit('the control passed: ' + what)
    print('control (%s) fails, as it must' % what)
print('voice7_test: all right')

#!/usr/bin/env python3
"""hb_pause_test.py <new folder>
A homebrew program that asks to be told before it is held (README.md, "For homebrew"): the tap on POWER is kept until it says it is ready, or for so many
pictures, and it is told when the visit is over. tapFrame of bootloaderi3/resident/brew7.c itself, once for each picture."""
from pathlib import Path
import re, subprocess, sys
root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
brew = (root / 'retail/bootloaderi3/resident/brew7.c').read_text()
body = re.search(r'static void tapFrame\(void\) \{\n.*?\n\}\n', brew, re.S).group(0)
assert 'HSV_LINK_BASE' not in brew      # that is the supervisor's page where KPR_PART is not set: a homebrew program's memory
pictures = re.search(r'#define PAUSE_PICTURES .*\n', brew).group(0)
code = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef uint8_t u8; typedef uint32_t u32;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { HSV_LINK_MAGIC = 77, HSV_A9_IN_SESSION = 3 };
typedef struct { u8 powerPending, powerAllowed, pending; } HsvA7Private;
typedef struct { struct { u32 magic; } a7; struct { u32 phase; } a9; HsvA7Private a7p; } HsvLink;
static HsvLink link_; static volatile u32 words_[2];
#define KPR_LINK (&link_)
static volatile u32* volatile brewPause;
static struct { u8 tap; } work;
''' + pictures + body + r'''
#define P link_.a7p
/* The keeper, behind tapFrame in each picture: it takes the tap. True: Home is asked for. */
static int picture(void) { tapFrame(); const int asked = P.powerPending; P.powerPending = 0; if (asked) P.pending = 1; return asked; }
static void over(void) { P.pending = 0; link_.a9.phase = 0; }
int main(void) {
	link_.a7.magic = HSV_LINK_MAGIC; P.powerAllowed = 1;
	P.powerPending = 1; CHECK(picture() == 1); over();                              /* a program that does not ask: at once, as ever */
	brewPause = words_;
	for (int i = 0; i < 9; ++i) CHECK(!picture() && !words_[0]);                    /* nothing without a tap */
	P.powerPending = 2;                                                             /* (and the second of two stays one) */
	for (int i = 0; i < 4; ++i) CHECK(!picture() && words_[0]);
	words_[1] = 1; CHECK(picture() == 2);
	for (int i = 0; i < 3; ++i) CHECK(!picture() && words_[0]);                /* on its way */
	P.pending = 0; link_.a9.phase = HSV_A9_IN_SESSION; CHECK(!picture() && words_[0]);
	P.powerPending = 1; CHECK(picture() == 1);                                      /* once more while it is ready: no wait */
	over(); CHECK(!picture() && !words_[0]);
	P.powerPending = 1; CHECK(picture() == 1 && words_[0]); over(); picture(); words_[1] = 0;   /* again before it has seen the 0: still ready, and told */
	P.powerPending = 1; int n = 1; while (!picture()) CHECK(++n < 100);             /* it does not look: Home comes all the same */
	CHECK(n == PAUSE_PICTURES); over(); picture();
	P.powerPending = 1; for (n = 1; !picture(); ++n) CHECK(n < 100);
	CHECK(n == PAUSE_PICTURES); over(); picture();                                  /* the whole time again */
	P.powerPending = 1; CHECK(!picture()); P.powerAllowed = 0; CHECK(!picture() && !words_[0]);  /* the lid went down: no tap any more */
	P.powerAllowed = 1; CHECK(!picture() && !words_[0]);
	puts("PASS a program is told before it is held, and after");
}
'''
c = out / 'hb_pause.c'; c.write_text(code)
subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-fsanitize=address', '-o', str(out / 'hb_pause'), str(c)], check=True)
subprocess.run([str(out / 'hb_pause')], check=True)

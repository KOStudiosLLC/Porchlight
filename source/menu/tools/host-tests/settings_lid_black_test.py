#!/usr/bin/env python3
"""The Settings app's lid sleep: the page fades to black, not white, whatever the
theme (ports the menu's lid fix fdd8f4aaa + b654bb30b into settings/arm9).

The Settings app's customSleep() (settings/arm9/source/main.cpp) had the same bug
the menu did before 2026-09-23: the page faded to whatever the theme says (the
non-saturn themes fade to white) and then powerOff/powerOn(PM_BACKLIGHT_*) that
never reached the DSi backlight - so with the lid shut the DSi panel stayed lit
and white (owner's DSi XL). The fix: customSleep sets fadeSleep, which makes the
VBlank fade go dark whatever the theme; the backlights are left alone (a shut lid
is the faded black page, not a white one).

Builds the console's own Settings functions on the host, cut byte-for-byte from
the tree's sources, with only the hardware around them stubbed, and drives the
lid through every theme. Checks:
  dark   while the lid is shut the page reaches a darkened (black) state and
         stays dark until it opens, on every theme - never a lit white page;
  wake   after the lid opens the page is back at full brightness (level 0),
         cleanly, with no white or black flash.
A white fade already running when the lid shuts goes on to black (the positive
"fade->white" states assert the shut stretch still reaches dark).
A negative control rebuilds the same rig with the fix reverted (the VBlank
fade's fadeDark drops its fadeSleep term, so the lid goes back to fading to
white for the non-saturn themes); that build must FAIL 'dark' on every
non-saturn theme while saturn (theme 4, already dark) still passes.

The brightness registers (level 0..31, 0 = lit, and the two direction bits 14:15:
1 = toward white, 2 = toward black) are read back the way the menu's lid rig
reads them (hardware-validated on the test DSi).

Run:  tools/host-tests/settings_lid_black_test.py   (prints PASS / FAIL + exit)
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True   # no __pycache__ in the tree

ROOT = Path(__file__).resolve().parents[2]
GFX = ROOT / 'settings/arm9/source/graphics/graphics.cpp'
MAIN = ROOT / 'settings/arm9/source/main.cpp'


def function(text, signature):
    start = text.index(signature)
    begin = text.index('{', start)
    depth = 0
    for i in range(begin, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
    raise AssertionError('Unterminated function: ' + signature)


def mutate(text, old, new, count=1):
    found = text.count(old)
    if found != count:
        raise AssertionError('mutation target found %d times, expected %d: %r' % (found, count, old[:80]))
    return text.replace(old, new)


def cut():
    g = GFX.read_text()
    m = MAIN.read_text()
    p = {}
    # SetBrightness, with its hardware store redirected to the model registers.
    p['setb'] = mutate(
        function(g, 'void SetBrightness(u8 screen, s8 bright) {'),
        '*(vu16*)(0x0400006C + (0x1000 * screen)) = bright + mode;',
        '(screen ? REG_MASTER_BRIGHT_SUB : REG_MASTER_BRIGHT) = bright + mode;')
    p['faded'] = function(g, 'bool screenFadedIn(void) {') + '\n' + function(g, 'bool screenFadedOut(void) {')
    p['clear'] = function(g, 'void ClearBrightness(void) {')
    p['vb'] = function(g, 'void vBlankHandler()')
    p['lidbl'] = function(m, 'static void lidBacklights(bool on) {')
    p['sleep'] = function(m, 'void customSleep() {')
    return p


# The one real line the negative control reverts: the lid's fade stops darkening.
FADE_DARK = 'const bool fadeDark = currentTheme == 4 || fadeSleep || fadeNight;'
FADE_DARK_OLD = 'const bool fadeDark = currentTheme == 4;'


TEMPLATE = r'''
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef volatile uint16_t vu16;

// ---- model hardware (the registers SetBrightness writes, plus the lid key) ----
volatile u16 REG_MASTER_BRIGHT = 0, REG_MASTER_BRIGHT_SUB = 0;   // level 0..31 (0 = lit), mode bits 14:15
enum { FIFO_USER_01 = 1, IRQ_VBLANK = 1, IRQ_VCOUNT = 4 };
const u32 KEY_LID = 1u << 6;
static u32 vblankCount = 0;
static u32 lidOpensAt = 0x7FFFFFFFu;                            // vblank the lid releases
u32 keysHeld() { return vblankCount < lidOpensAt ? KEY_LID : 0; }
void scanKeys() {}
static long soundOut = -1, soundIn = -1;                        // FIFO fade-out / fade-in vblank
void fifoSendValue32(u32 which, u32 value) {
    if (which == FIFO_USER_01) { if (value == 1) soundOut = (long)vblankCount; if (value == 2) soundIn = (long)vblankCount; }
}
void mmPause() {}
void mmResume() {}
void irqDisable(u32) {}
void irqEnable(u32) {}
bool pagePaperOn() { return false; }          // the page is open: the paper it came out of is over (pagePaper.h)
bool pagePaperFade(int) { return false; }
void settingsHudVBlank() {}   // the level pill's step: not this test's screen
bool moreOn() { return false; }
void moreBlank() {}   // the pages of wide tiles have a screen of their own

// ---- real Settings globals (the rig's copies) ----
int currentTheme = 0;
bool currentMacroMode = false;
bool fadeType = false;
bool fadeSleep = false, fadeNight = false;   // fadeNight: out into the updates program (settingsgui.cpp, toProgram)
int screenBrightness = 0;
bool lcdSwapped = false, invertedColors = false, noWhiteFade = false;

// ---- real Settings code (cut from the tree, byte for byte) ----
void swiWaitForVBlank(void);   // defined below (the rig's one vblank); ClearBrightness calls it
%%SETB%%
%%FADED%%
%%CLEAR%%
%%LIDBL%%
%%VB%%
// The console's real sleep (common/lidSleep.h; lid_sleep_test.py has its two halves): 0 stays awake, 1 stops, 2 refused.
static int realSleep = 0; static bool lightBeforePage = false, lightsOut = false;
struct Ms { int lidSleep = 1; } msObj; Ms &ms() { return msObj; }
struct LidSleep { bool slept; u8 why, power, stops; bool cardGone; };
bool isDSiMode() { return true; }
bool sdFound() { return true; }
bool lidSleepTry(int setting, LidSleep *);
void lidSleepLights();
void lidSleepNote(const LidSleep *) {}
%%SLEEP%%

// ---- the rig ----
struct VbRec { u32 vb; int subLevel, mainLevel; int subMode, mainMode; };
static std::vector<VbRec> recs;
static void vblank() {
    vblankCount++;
    vBlankHandler();
    recs.push_back({vblankCount, REG_MASTER_BRIGHT_SUB & 31, REG_MASTER_BRIGHT & 31,
                    (REG_MASTER_BRIGHT_SUB >> 14) & 3, (REG_MASTER_BRIGHT >> 14) & 3});
}
void swiWaitForVBlank() { vblank(); }
bool lidSleepTry(int setting, LidSleep *s) {
    if (!realSleep || !setting || s->why) return false;
    vblank(); vblank();
    if (realSleep == 2) { for (int i = 0; i < 6; i++) vblank(); s->why = 5; return false; }
    lightsOut = true;
    lidOpensAt = vblankCount;   // its clock stands until the hinge opens
    for (int i = 0; i < 6; i++) vblank();
    return s->slept = true;
}
void lidSleepLights() { lightsOut = false; if (recs.back().mainLevel != 0) lightBeforePage = true; }

// A black page = deep in the toward-black direction (the menu's isBlack, the test DSi-validated).
// A lit white page = deep in the toward-white direction (the bug, the test DSi 2026-09-23).
static bool isBlack(const VbRec &r) { return r.mainMode == 2 && r.mainLevel > 24; }
static bool isWhite(const VbRec &r) { return r.mainMode == 1 && r.mainLevel > 24; }

int main(int argc, char **argv) {
    int theme = argc > 1 ? atoi(argv[1]) : 0;
    int preFading = argc > 2 ? atoi(argv[2]) : 0;
    realSleep = argc > 3 ? atoi(argv[3]) : 0;
    currentTheme = theme;
    currentMacroMode = false; lcdSwapped = false;
    // The page is at rest, fully lit (screenBrightness 0 = lit, faded in, level 0).
    screenBrightness = 0; fadeType = true; fadeSleep = false;
    REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;

    // Settle the page for a few vblanks; optionally start a fade out (to white) so
    // the lid interrupts a white fade already in progress.
    for (int i = 0; i < 5; i++) swiWaitForVBlank();
    if (preFading) { fadeType = false; for (int i = 0; i < 8; i++) swiWaitForVBlank(); }

    u32 closedAt = vblankCount;
    lidOpensAt = closedAt + 40;            // hold the lid 40 vblanks, then release
    customSleep();
    for (int i = 0; i < 3; i++) swiWaitForVBlank();   // let the wake settle

    // dark: while shut (closedAt < vb < lidOpensAt) the page reaches black and
    // never shows a lit white page; once black it does not climb back toward light.
    bool reachedBlack = false, darkOK = true;
    for (const VbRec &r : recs) {
        if (r.vb <= closedAt || (long)r.vb >= (long)lidOpensAt) continue;
        if (isWhite(r)) { darkOK = false; break; }            // the bug: lit white while shut
        if (isBlack(r)) reachedBlack = true;
        else if (reachedBlack && r.mainLevel > 24) { darkOK = false; break; }  // back toward light
    }
    if (!reachedBlack) darkOK = false;

    // wake: the frames strictly after the last (black hold) frame are the page at
    // full brightness (level 0). Level 0 is lit whatever the direction bit, so the
    // mode is irrelevant here - a white or black flash would show as level != 0.
    bool wakeOK = true;
    for (const VbRec &r : recs) {
        if ((long)r.vb <= (long)lidOpensAt + (realSleep == 1 ? 6 : 0)) continue;   // (a stopped console: dark for a tenth of a second more)
        if (r.mainLevel != 0) { wakeOK = false; break; }
    }

    if (lightBeforePage || lightsOut) { printf("FAIL the light before the page, or never\n"); return 1; }
    if (soundOut < 0 || soundIn < 0 || soundOut > (long)closedAt + 1 || soundIn < (long)lidOpensAt - 1) {
        printf("FAIL sound not held (out=%ld in=%ld closed=%u open=%u)\n",
               soundOut, soundIn, closedAt, lidOpensAt);
        return 1;
    }

    printf("RESULT theme=%d preFading=%d dark=%d wake=%d\n",
           theme, preFading, (int)darkOK, (int)wakeOK);
    // The wake check only applies to the at-rest page (a white fade in progress
    // legitimately resumes at its own level, not 0).
    return (darkOK && (preFading || wakeOK)) ? 0 : 1;
}
'''


def build_run(theme, preFading, mut=None, label='settings-lid', way=0):
    p = cut()
    cpp = TEMPLATE
    for k, v in (('SETB', p['setb']), ('FADED', p['faded']), ('CLEAR', p['clear']),
                 ('LIDBL', p['lidbl']), ('VB', p['vb']), ('SLEEP', p['sleep'])):
        cpp = cpp.replace('%%' + k + '%%', v)
    if mut:
        cpp = mutate(cpp, mut[0], mut[1])
    SAN = ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-w']
    with tempfile.TemporaryDirectory(prefix=label + '-') as d:
        d = Path(d)
        cp = d / 'test.cpp'
        cp.write_text(cpp)
        exe = d / 'test'
        r = subprocess.run(['clang++', '-std=c++17', *SAN, str(cp), '-o', str(exe)],
                           capture_output=True, text=True)
        if r.returncode:
            return False, 'build failed:\n' + r.stderr
        r = subprocess.run([str(exe), str(theme), str(preFading), str(way)], capture_output=True, text=True)
        return r.returncode == 0, r.stdout + r.stderr


def parse(out):
    for line in out.splitlines():
        if line.startswith('RESULT '):
            t = dict(tok.split('=') for tok in line.split()[1:])
            return int(t['dark']), int(t['wake'])
    return None, None


def main():
    # 1. Positive: on every theme the shut lid reaches/holds dark and wakes cleanly.
    for theme in (0, 1, 2, 3, 4):
        ok, out = build_run(theme, 0, label='sl-dark-%d' % theme)
        dark, wake = parse(out)
        if not ok or not (dark and wake):
            sys.exit('FAIL: theme %d lid sleep did not reach/hold dark or wake cleanly\n%s' % (theme, out))
    # A white fade already running when the lid shuts goes on to black (theme 0,1).
    for theme in (0, 1):
        ok, out = build_run(theme, 1, label='sl-white-in-progress-%d' % theme)
        dark, _ = parse(out)
        if not ok or not dark:
            sys.exit('FAIL: theme %d a white fade in progress did not go on to black when the lid shut\n%s'
                     % (theme, out))

    # The console that really stops, and a sleep refused after its screens went off.
    for way in (1, 2):
        for theme in (0, 1, 2, 3, 4):
            ok, out = build_run(theme, 0, label='sl-sleep-%d' % theme, way=way)
            if not ok or parse(out) != (1, 1):
                sys.exit('FAIL: theme %d, real sleep way %d\n%s' % (theme, way, out))

    # 2. Negative control: revert the fix (the lid fades to white again for the
    #    non-saturn themes). Those themes must now FAIL 'dark'; saturn must not.
    #    (The rig exits 1 when 'dark' fails - that is the expected result here;
    #    only a build failure or a missing RESULT is a test failure.)
    mut = (FADE_DARK, FADE_DARK_OLD)
    for theme in (0, 1, 2, 3):
        ok, out = build_run(theme, 0, mut=mut, label='sl-white-%d' % theme)
        if 'build failed:' in out:
            sys.exit('FAIL: the negative control could not build on theme %d\n%s' % (theme, out))
        dark, _ = parse(out)
        if dark is None:
            sys.exit('FAIL: the negative control produced no RESULT on theme %d\n%s' % (theme, out))
        if dark:
            sys.exit('FAIL: the negative control (a fade to white while shut) was NOT caught by '
                     '"dark" on theme %d - the test cannot catch the bug\n%s' % (theme, out))
    ok, out = build_run(4, 0, mut=mut, label='sl-white-4')
    if 'build failed:' in out:
        sys.exit('FAIL: the negative control could not build on saturn (theme 4)\n%s' % out)
    dark, _ = parse(out)
    if not dark:
        sys.exit('FAIL: the negative control regressed saturn (theme 4), which already faded to black\n%s' % out)

    print('PASS: Settings lid sleep fades to black on all 5 themes, stays dark while shut, '
          'wakes to full brightness; a white fade in progress goes on to black; reverting the '
          'fix fails "dark" on every non-saturn theme (ASan/UBSan)')


if __name__ == '__main__':
    main()

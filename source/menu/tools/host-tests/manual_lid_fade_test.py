#!/usr/bin/env python3
"""The manual under a shut lid: the page goes black as it stands and comes back whole.

The title's bar has ten colours of its own, put in at the top of every picture and taken out again below the bar. Checks,
with the manual's own vBlankHandler(), belowTopBar(), SetBrightness() and customSleep(), cut from the sources:
  title   in every picture the bar has its own colours, and the page below it has the page's;
  dark    never toward white under a shut lid, in neither part of the picture, and black is reached;
  light   after a sleep a whole picture was shown before the lights come on; without one they are not touched.
Each for a console that stays awake, one that stops and one whose stop is refused; each check has a build that must fail.

Run:  tools/host-tests/manual_lid_fade_test.py   (PASS / FAIL + exit)
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
GFX = (ROOT / 'manual/arm9/source/graphics/graphics.cpp').read_text()
MAIN = (ROOT / 'manual/arm9/source/main.cpp').read_text()


def function(text, signature):
    start = text.index(signature)
    depth = 0
    for i in range(text.index('{', start), len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
    raise AssertionError('Unterminated function: ' + signature)


def swap(text, old, new):
    if text.count(old) != 1:
        raise AssertionError('found %d times, expected once: %r' % (text.count(old), old[:80]))
    return text.replace(old, new)


REAL = '\n'.join([
    swap(function(GFX, 'void SetBrightness(u8 screen, s8 bright) {'),
         '*(vu16*)(0x0400006C + (0x1000 * screen)) = bright + mode;', 'bright_[screen] = bright + mode;'),
    function(GFX, 'void vBlankHandler() {'), function(GFX, 'static void belowTopBar() {'), function(MAIN, 'void customSleep() {')])

RIG = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef uint64_t u64;
u16 bright_[2], BG_PALETTE[256], BG_PALETTE_SUB[256], pagePal[256], topBarPal[10], first; u32 REG_DISPCNT; u16 REG_BLDCNT;
enum { DISPLAY_BG2_ACTIVE = 1 << 10, PAGE_BLEND = 0x3F5F, REG_VCOUNT = 20, BarRows = 20, REG_DISPSTAT = 0, DISP_IN_HBLANK = 2 };   // the line below the bar: nothing to wait for
 const u32 KEY_LID = 1u << 7;
bool fadeType = true, fadeSleep = false, controlTopBright = true, controlBottomBright = true, invertedColors = false, noWhiteFade = false;
bool updatePalMidFrame = true, leaveTopBarIntact = false; int screenBrightness = 0;
bool pagePaperOn() { return false; } bool pagePaperFade(int) { return false; }   // the page stands: the paper is over
u16 pagePaperFirst(u16 c) { return c; } u16 pagePaperFirstSub(u16 c) { return c; }
void tonccpy(void *to, const void *from, size_t n) { memcpy(to, from, n); }
struct Ms { bool macroMode = false; int lidSleep = 1; } settings_; Ms &ms() { return settings_; }
struct LidSleep { bool slept; u8 why, power, stops; bool cardGone; u64 again; };
static int way; static long now, opens = 1L << 30; static bool shut, lightsOut, touched, black, whole; static const char *bad;
bool isDSiMode() { return true; } bool sdFound() { return true; } void scanKeys() {} u32 keysHeld() { return now < opens ? KEY_LID : 0; }
void swiWaitForVBlank(); bool lidSleepTry(int, LidSleep *); void lidSleepLights(); void lidSleepNote(const LidSleep *) {}
REAL_CODE
static void look(bool below) {   // one part of the picture: the title's bar, or what is below it
    const bool own = !memcmp(BG_PALETTE + 0xF6, topBarPal, 20), pages = !memcmp(BG_PALETTE + 0xF6, pagePal + 0xF6, 20);
    if (below ? !pages : !own) bad = "title";
    for (u16 b : bright_) if (shut && (b & 31) && b >> 14 != 2) bad = "dark";
    if (shut && (bright_[0] & 31) == 31 && bright_[0] >> 14 == 2) black = true;
}
void swiWaitForVBlank() {   // the picture that is running ends, the next one begins
    static bool fromTop = false;
    whole = fromTop && !(bright_[0] & 31) && !(bright_[1] & 31);
    now++; vBlankHandler(); fromTop = !(bright_[0] & 31); look(false); belowTopBar(); look(true);
}
bool lidSleepTry(int setting, LidSleep *s) {
    if (!way || !setting || s->why) return false;
    if (way == 2) { for (int i = 0; i < 6; i++) swiWaitForVBlank(); s->why = 5; return false; }
    lightsOut = true; opens = now;
    for (int i = 0; i < 6; i++) swiWaitForVBlank();
    shut = false; return s->slept = true;
}
void lidSleepLights() { touched = true; lightsOut = false; if (!whole) bad = "light"; }
int main(int, char **v) {
    way = atoi(v[1]); leaveTopBarIntact = atoi(v[2]);
    for (int i = 0; i < 256; i++) pagePal[i] = 0x1000 + i;
    for (int i = 0; i < 10; i++) topBarPal[i] = 0x7000 + i;
    BG_PALETTE[0] = first = pagePal[0];
    for (int i = 0; i < 3; i++) swiWaitForVBlank();
    shut = true; if (way != 1) opens = now + 80;
    customSleep(); shut = false;
    for (int i = 0; i < 3; i++) { swiWaitForVBlank(); if ((bright_[0] | bright_[1]) & 31) bad = "wake"; }
    if (!black) bad = "dark";
    if (lightsOut || touched != (way == 1)) bad = "light";
    if (fadeSleep || !fadeType) bad = "wake";
    printf("%s\n", bad ? bad : "ok"); return bad != nullptr;
}
'''


def run(code):
    out = []
    with tempfile.TemporaryDirectory(prefix='manual-lid-') as d:
        src, exe = Path(d) / 'rig.cpp', Path(d) / 'rig'
        src.write_text(RIG.replace('REAL_CODE', code))
        subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-fsanitize=address,undefined', '-o', str(exe), str(src)], check=True)
        for way in '012':
            for intact in '01':
                r = subprocess.run([str(exe), way, intact], capture_output=True, text=True)
                out.append((r.stdout.strip() or 'crash: ' + r.stderr[-300:]))
    return out


failed = False
got = run(REAL)
print('manual, lid shut (awake, stops, refused; bar free, bar kept):', ' '.join(got))
failed |= set(got) != {'ok'}
for want, old, new in (
        ('title', '\t} else if (pagePaperFade(screenBrightness)) {', '\t\treturn;\n\t} else if (pagePaperFade(screenBrightness)) {'),
        ('dark', 'if (leaveTopBarIntact && !fadeSleep) {', 'if (leaveTopBarIntact) {'),
        ('light', '\t\tswiWaitForVBlank();   // a whole page is on the screens before their light is\n', '')):
    got = run(swap(REAL, old, new))
    print('  caught without its line: %-6s %s' % (want, ' '.join(got)))
    failed |= want not in got
print('RESULT:', 'FAIL' if failed else 'PASS')
sys.exit(failed)

#!/usr/bin/env python3
"""The menu ARM7 after a press of the volume button (arm7/source/main.c volumeEndService and the brightness block, their own text): a chip
that moves the level with the press or some blanks after it, SELECT watched or not. Each move is told once, with the level it has moved to;
a press at an end is counted once; nothing is counted for a press that moved something."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]
code = (ROOT / 'romsel_dsimenutheme/arm7/source/main.c').read_text()
def between(a, b):
    i = code.index(a); return code[i:code.index(b, i)]
service = between('#define LevelWait', 'static volatile u32 s_volumePresses') + between('static void volumeEndService(', '// The lid is open again')
block = between('        if (!i2cBricked && isDSiMode() && (reportBacklightLevelChange || s_levelWait', '#if MENU_POWER_TAP_REPLY')
SRC = '''#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "common/brightnessReport.h"
typedef uint32_t u32; typedef uint8_t u8;
enum { FIFO_USER_03 = 3, FIFO_USER_04 = 4, I2CREGPM_VOL = 0x40 };
#define VOL_OFF 0
#define VOL_MASK 31u
#define VOLEND_OFF 8
#define VOLEND_MASK (15u << 8)
static u32 status, s_volumePresses, arm7Vblanks; static u8 vol, light; static const bool i2cBricked = false; static bool isDSiMode(void) { return true; }
static u8 powerChipRead(int r) { return r == 0x41 ? light : vol; }
static unsigned told, toldLevel, buttons, volumes;
static void fifoSendValue32(int c, u32 v) {
    if (c == FIFO_USER_04) { if (v & BRIGHTNESS_REPORT_PRESSED) buttons++; if (v & BRIGHTNESS_REPORT_CHANGED) { told++; toldLevel = v & 255; } }
    else volumes = (v & VOL_MASK) >> VOL_OFF; }
SERVICE
#define NEED(c) do { if (!(c)) { printf("FAIL line %d: late %d watched %d: told %u level %u buttons %u ends %u volume %u\\n", __LINE__, late, watched, told, toldLevel, buttons, ends(), volumes); exit(1); } } while (0)
static unsigned ends(void) { return (status & VOLEND_MASK) >> VOLEND_OFF; }
static u32 seen; static u8 volumeAtPress, backlightAtPress, currentBacklightLevel; static bool reportBacklightLevelChange;
static void blank(void) {
    const bool initialBrightnessReport = false;
    volumeEndService(&seen, &volumeAtPress, &backlightAtPress);
    if (!(arm7Vblanks & 7)) { status = (status & ~VOL_MASK) | vol; fifoSendValue32(FIFO_USER_03, status); }
BLOCK
    arm7Vblanks++; }
static void press(int late, int dv, int db, int rest) {
    s_volumePresses++;
    for (int i = 0; i < rest; i++) { if (i == late) { vol += dv; light += db; } blank(); } }
int main(void) {
    for (int late = 0; late < 6; late++) for (int watched = 0; watched < 2; watched++) for (int phase = 0; phase < 8; phase++) {
        status = told = buttons = volumes = 0; arm7Vblanks = phase; s_volumePresses = seen = 0; s_levelWait = 0;
        vol = volumeAtPress = 20; light = backlightAtPress = currentBacklightLevel = 2; reportBacklightLevelChange = watched;
        for (int i = 0; i < 20; i++) blank();
        NEED(!told && !buttons && !ends());
        press(late, 0, 1, 30); NEED(told == 1 && toldLevel == 3 && buttons == 1 && !ends());
        press(late, 0, 1, 12); NEED(told == 2 && toldLevel == 4 && !ends());
        press(late, 0, 0, 30); NEED(told == 2 && ends() == 1);
        press(late, 0, 0, 30); NEED(told == 2 && ends() == 2 && buttons == 4);
        press(late, 0, -1, 30); NEED(told == 3 && toldLevel == 3 && ends() == 2);
        press(late, 1, 0, late + 1); NEED(volumes == 21); for (int i = 0; i < 30; i++) blank(); NEED(told == 3 && ends() == 2);
        vol = 31; volumeAtPress = 30; press(late, 0, 0, 1); for (int i = 0; i < 30; i++) blank();
        press(late, 0, 0, 30); NEED(ends() == 3 && volumes == 31);
    }
    puts("ok"); return 0; }'''
def run(service):
    with tempfile.TemporaryDirectory() as d:
        d = pathlib.Path(d); (d / 't.c').write_text(SRC.replace('SERVICE', service).replace('BLOCK', block))
        subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wno-unused', '-fsanitize=address,undefined', '-I', str(ROOT / 'universal/include'), '-o', d / 't', d / 't.c'], check=True)
        r = subprocess.run([d / 't'], capture_output=True, text=True); return r.returncode, r.stdout.strip()
rc, out = run(service)
if rc: sys.exit('FAIL: ' + out)
bad = service.replace('#define LevelWait 6', '#define LevelWait 1')
assert bad != service
rc, _ = run(bad)
if not rc: sys.exit('FAIL: the old way, one look right after the press, is not caught')
print('level press: ok (levels that move with the press and up to 5 blanks after it; the one early look is caught)')

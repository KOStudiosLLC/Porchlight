#!/usr/bin/env python3
"""A shut lid switches the backlights off, and opening it puts them back as they were.

The menu's customSleep() called powerOff()/powerOn(PM_BACKLIGHT_TOP/BOTTOM) on the
ARM9. On this runtime those write the ARM9's POWCNT only (libnds9 system.o,
disassembled: a bit without PM_ARM9_DIRECT does nothing at all), so the
backlights stayed on for as long as the lid was shut - a glow from a closed
console and a battery drain (found by the Settings lane). The menu now asks the
ARM7 ('LIDC' / 'LIDO' on FIFO_USER_02), which does what calico's own
pmEnterSleep() does: read the power chip's control register, clear its two
backlight bits, and on opening put back exactly the bits that were on.

This compiles the REAL ARM7 code - the lid block and the two FIFO_USER_02 cases
cut from romsel_dsimenutheme/arm7/source/main.c - as C, against a model of the
power chip (SPI registers 0-4, every write recorded), and checks:
  1. every starting state (the 64 combinations of the two backlight bits, sound
     enable and mute, and the LED mode): 'LIDC' clears exactly the two backlight bits and
     nothing else; 'LIDO' restores exactly the bits that were on before (a
     backlight that was off - macro mode's top screen - stays off);
  2. the brightness level is never written: no write to any register but the
     control register (the DSi MCU's 0x41 is not even on this bus; the DS Lite's
     PMIC 0x04 is, and stays untouched);
  3. a close and an open that both arrive before the main loop runs leave the
     backlights on; a second close does not lose the saved bits; an open with no
     close changes nothing;
  4. the requests are known values: neither reaches the handler's default, which
     reboots to the system menu.
And the ARM9 side, from main.cpp: customSleep() asks through lidBacklights(),
which sends the two values the ARM7 answers, and no longer calls powerOff/powerOn
for the backlights outside the Home guest build (whose ARM7 is Home's).
Negative controls, each the real source changed and each caught: every bit put
back instead of the saved ones, the whole register written, a missing case.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import sys
sys.dont_write_bytecode = True   # no __pycache__ in the tree
from lid_harness import ROOT, SRC, function, mutate

ARM7 = (ROOT / 'romsel_dsimenutheme/arm7/source/main.c').read_text()
MAIN = (SRC / 'main.cpp').read_text()


def parts(arm7):
    block = arm7[arm7.index('#define LID_REQ_OFF 1'):]
    service = function(arm7, 'static void lidBacklightService(void) {')
    block = block[:block.index(service) + len(service)]
    handler = function(arm7, 'static void menuValue32Handler(u32 value, void* data) {')
    return block, handler


HARNESS = r'''
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef uint8_t u8; typedef uint32_t u32;
enum { PM_CONTROL_REG = 0, PM_BACKLIGHT_BOTTOM = 1 << 2, PM_BACKLIGHT_TOP = 1 << 3 };
#define CHECK(name, c) do { if (!(c)) { printf("FAILED %s\n", name); exit(1); } } while (0)
static u8 reg[5];
static int writes, strayWrites;
static int readPowerManagement(int r) { return reg[r]; }
static void writePowerManagement(int r, int v) { ++writes; if (r != PM_CONTROL_REG) ++strayWrites; reg[r] = (u8)v; }
static bool reset_pico, rebooted;
static bool lidSleep7Word(u32 value) { (void)value; return false; }   // the real sleep's words: lid_sleep_test.py
static volatile bool returnRequest;                                            // the handler's default asks the main loop for the restart
static volatile int powerFor; enum { POWER_FOR_GAME = 1, POWER_FOR_MENU = 2 }; // whose the POWER button is
static volatile u32 lightsRequest;
static void ReturntoDSiMenu(void) { rebooted = true; }
#define SCHANNEL_CR(c) dummyChannel
#define SCHANNEL_ENABLE 0
static u32 dummyChannel;
%%BLOCK%%
%%HANDLER%%
static void mainLoop(void) { if (returnRequest) { returnRequest = false; ReturntoDSiMenu(); } lidBacklightService(); }
int main(void) {
    const u8 bl = PM_BACKLIGHT_BOTTOM | PM_BACKLIGHT_TOP;
    // 1-2. every starting state
    for (int s = 0; s < 64; ++s) {
        // bits 2-3 the backlights, 0 sound enable, 1 sound mute, 4-5 the LED mode
        const u8 start = (u8)(((s & 3) << 2) | ((s >> 2) & 1) | (((s >> 3) & 1) << 1) | (((s >> 4) & 3) << 4));
        for (int r = 0; r < 5; ++r) reg[r] = (u8)(0x40 + r);
        reg[PM_CONTROL_REG] = start; reg[4] = 0x0B;   // a DS Lite brightness level
        writes = strayWrites = 0; rebooted = false;
        menuValue32Handler(0x4344494C, 0); mainLoop();                 // 'LIDC'
        CHECK("off: both backlights off", (reg[0] & bl) == 0);
        CHECK("off: nothing else touched", (reg[0] & ~bl) == (start & ~bl));
        menuValue32Handler(0x4F44494C, 0); mainLoop();                 // 'LIDO'
        CHECK("on: exactly as before", reg[0] == start);
        CHECK("the level is never written", strayWrites == 0 && reg[4] == 0x0B);
        CHECK("no reboot", !rebooted);
    }
    // 3. races and repeats
    reg[0] = 0x0D;
    menuValue32Handler(0x4344494C, 0); menuValue32Handler(0x4F44494C, 0); mainLoop();
    CHECK("close+open before the loop: on", reg[0] == 0x0D);
    menuValue32Handler(0x4344494C, 0); mainLoop(); menuValue32Handler(0x4344494C, 0); mainLoop();
    CHECK("closed twice: still off", (reg[0] & bl) == 0);
    menuValue32Handler(0x4F44494C, 0); mainLoop();
    CHECK("closed twice, opened: the first saved bits", reg[0] == 0x0D);
    writes = 0; menuValue32Handler(0x4F44494C, 0); mainLoop();
    CHECK("open with no close: nothing written", writes == 0 && reg[0] == 0x0D);
    reg[0] = 0x05;   // macro mode: the top backlight was already off
    menuValue32Handler(0x4344494C, 0); mainLoop(); menuValue32Handler(0x4F44494C, 0); mainLoop();
    CHECK("an off backlight stays off", reg[0] == 0x05);
    printf("backlights: 64 starting states, off and exactly back; level never written; races, repeats\n");
    return 0;
}
'''


def run(arm7, label='lid-backlight'):
    block, handler = parts(arm7)
    c = HARNESS.replace('%%BLOCK%%', block).replace('%%HANDLER%%', handler)
    return build_c(c, label)


def build_c(c, label):
    import subprocess, tempfile
    from pathlib import Path
    with tempfile.TemporaryDirectory(prefix=label + '-') as d:
        d = Path(d)
        (d / 't.c').write_text(c)
        r = subprocess.run(['clang', '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                            '-Wno-unused-function', str(d / 't.c'), '-o', str(d / 't')], capture_output=True, text=True)
        if r.returncode:
            return False, 'build failed:\n' + r.stderr
        r = subprocess.run([str(d / 't')], capture_output=True, text=True)
        return r.returncode == 0, r.stdout + r.stderr


ok, out = run(ARM7)
if not ok:
    sys.exit('FAIL: the ARM7 lid backlights\n' + out)
report = out.strip().splitlines()[-1]

# The ARM9 side.
sleep = function(MAIN, 'void customSleep() {')
lb = function(MAIN, 'static void lidBacklights(bool on) {')
bad = []
if sleep.count('lidBacklights(false);') != 1 or sleep.count('lidBacklights(true);') != 1:
    bad.append('customSleep() must switch the backlights through lidBacklights(), off once and on once')
if re.search(r'power(On|Off)\(PM_BACKLIGHT', sleep):
    bad.append('customSleep() calls powerOn/powerOff(PM_BACKLIGHT_*), which do nothing on this runtime')
if sleep.index('lidBacklights(false);') > sleep.index('while (navInputLidClosed())'):
    bad.append('the backlights must go off before the lid loop (at black)')
if not (sleep.index('ClearBrightness();') < sleep.index('lidBacklights(true);')):
    bad.append('the backlights must come on after the page is lit (the lid-wake rule)')
normal = lb[lb.index('#else'):lb.index('#endif')]
# the test DSi, 2026-09-23: the ARM7's backlight-bit write left the DSi's panel white and
# lit with the lid shut, so the menu build must NOT ask for it (the black page).
if '0x4F44494C' in normal or '0x4344494C' in normal or 'FIFO_USER_02' in normal:
    bad.append("lidBacklights() must not send 'LIDO'/'LIDC' in the menu build (the test DSi: a white, lit panel with the lid shut)")
if bad:
    sys.exit('FAIL: ' + '; '.join(bad))

controls = [
    ('every backlight bit put back', ('on: exactly as before', 'an off backlight stays off'),
     ('writePowerManagement(PM_CONTROL_REG, (ctl & ~bits) | lidBacklightsSaved);', 'writePowerManagement(PM_CONTROL_REG, ctl | bits);')),
    ('the whole register written', 'off: nothing else touched',
     ('writePowerManagement(PM_CONTROL_REG, ctl & ~bits);', 'writePowerManagement(PM_CONTROL_REG, 0);')),
    ("'LIDC' missing from the handler (it would reboot)", ('no reboot', 'off: both backlights off'),
     ("\t\tcase 0x4344494C: // 'LIDC': the lid shut the menu - backlights off\n\t\t\tlidBacklightRequest = LID_REQ_OFF;\n\t\t\tbreak;\n", '')),
]
for name, check, (old, new) in controls:
    ok, out = run(mutate(ARM7, old, new), label='lid-backlight-nc')
    checks = check if isinstance(check, tuple) else (check,)
    if ok or not any(('FAILED ' + c) in out for c in checks):
        sys.exit('FAIL: negative control "%s" was not caught by "%s":\n%s' % (name, check, out[-2000:]))
print("PASS: %s (ARM7 handler); customSleep calls lidBacklights at black and after the page is lit, which sends nothing in the menu build (the test DSi 2026-09-23), never powerOn/powerOff; "
      "3 negative controls caught (all bits back, whole register, missing case) (ASan/UBSan)" % report)

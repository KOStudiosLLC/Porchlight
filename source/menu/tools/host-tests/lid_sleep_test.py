#!/usr/bin/env python3
"""The lid's real sleep (universal/include/common/lidSleep.h): both processors' own files run against each other.

universal/lidSleep/arm7/lidSleep7.c and universal/lidSleep/arm9/lidSleep9.c are compiled as they are, in one program, with a
model around them: one clock for both processors, the power chip, the screens' switch, the lid with its interrupt mark, and a
stop that ends by an opening only. The lid is opened at every millisecond of the way down and between any two register
accesses of the stop itself. Checked every time: the console never stays stopped with the lid open; it stops only with screens
and lights off; the lights never come on over dark screens; the power chip's word comes back bit for bit; every refusal
(radio, POWER held, a light that stays on, a console that does not stop, a processor that is silent) ends with everything as
before; the Wi-Fi chip is switched away; a lost opening is ended by a button; a night of jitters is no fault; and the note on
the card, over several starts. Negative controls: the real files changed, each caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import re
import subprocess
import sys
import tempfile
sys.dont_write_bytecode = True   # no __pycache__ in the tree
from lid_harness import ROOT, mutate

SEVEN = (ROOT / 'universal/lidSleep/arm7/lidSleep7.c').read_text()
NINE = (ROOT / 'universal/lidSleep/arm9/lidSleep9.c').read_text()

NDS = r'''#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
time_t lidTime(time_t *);
#define time lidTime
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32;
void step();
struct Reg { u32 v = 0; operator u32() { step(); return v; } Reg &operator=(u32 n) { step(); v = n; return *this; }
	Reg &operator|=(u32 n) { v |= n; step(); return *this; } Reg &operator&=(u32 n) { v &= n; step(); return *this; } };
struct Mark { u32 v = 0; operator u32() { step(); return v; } Mark &operator=(u32 n) { step(); v &= ~n; return *this; } };
struct Wl { operator u32(); }; extern Wl REG_GPIO_WL;
#define GPIO_WL_MITSUMI (1u << 8)
extern Reg REG_IME, REG_IE, REG_IE2, REG_RCNT_EXT, REG_POWCNT, REG_KEYCNT; extern Mark REG_IF;
#define IRQ_HINGE (1u << 22)
#define IRQ_KEYPAD (1u << 12)
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEYCNT_IRQ_ENABLE = 1 << 14, KEYCNT_IRQ_OR = 0 };
enum GpioWlModule { GpioWlModule_Atheros, GpioWlModule_Mitsumi }; void gpioSetWlModule(GpioWlModule);
enum McuPwrBtnState { McuPwrBtnState_Normal, McuPwrBtnState_Begin }; McuPwrBtnState mcuGetPwrBtnState();
enum RtcRegister { RtcReg_Time = 3 }; void rtcReadRegister(RtcRegister, void *, size_t);
#define RCNT_EXT_HINGE (1u << 7)
#define POWCNT_LCD 1u
enum { PMIC_CTRL_SOUND_ENABLE = 1, PMIC_CTRL_LCD_BL_BOTTOM = 4, PMIC_CTRL_LCD_BL_TOP = 8, PMIC_CTRL_LED_BLINK_SLOW = 16, PMIC_CTRL_LED_MASK = 48 };
enum { PmicReg_Control = 0, I2C_PM = 0x4A, McuReg_IrqFlags = 0x10, McuReg_BatteryState = 0x20, MCU_IRQ_PWRBTN_RESET = 1, MCU_IRQ_PWRBTN_SHUTDOWN = 2, MCU_IRQ_BATTERY_EMPTY = 16 };
void mcuIssueShutdown();
typedef int PxiChannel; typedef u32 ArmIrqState;
u8 pmicReadRegister(int); void pmicWriteRegister(int, u8);
void spiLock(); void spiUnlock(); void i2cLock(); void i2cUnlock();
u32 armIrqLockByPsr(); void armIrqUnlockByPsr(u32);
void svcSleep(); void rtcSyncTime(); void threadSleep(u32); u64 tickGetCount(); inline u32 ticksFromUsec(u32 u) { return u; }
void pxiSend(int, u32); void pxiSetHandler(int, void (*)(void *, u32), void *);
int enterCriticalSection(); void leaveCriticalSection(int);
'''

HARNESS = r'''
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <stdlib.h>
#include "seven.c"
#include "nine.c"
Reg REG_IME, REG_IE, REG_IE2, REG_RCNT_EXT, REG_POWCNT, REG_KEYCNT; Mark REG_IF;

// ---- One clock, one processor at a time ----
static u64 now_ = 0; static int turn = 9; static u64 due[2]; static bool gone7 = false, over = false;
static std::mutex m; static std::condition_variable cv;
static thread_local int me = 9;
static std::vector<std::pair<u64, bool>> script;   // when, shut?
static long stepAt = -1, steps = 0; static bool inStop = false;
static std::string trail; static u8 chip = 0x0D; static u8 stuck = 0; static u64 stood = 0, wrong = 0, darkLit = 0; static u64 stops_ = 0;
static bool mute = false, neverStops = false, stuckForEver = false, nineDead = false; static int locks = 0; static u32 psr = 0; static u64 clockRead = 0;
#define FAIL(...) do { printf("FAILED " __VA_ARGS__); printf("  [%s]\n", trail.c_str()); fflush(stdout); _Exit(1); } while (0)
static bool deaf = false, pressed = false; static u64 heldUntil = 0; static GpioWlModule module_ = GpioWlModule_Atheros;   // the radio has been on
Wl REG_GPIO_WL; Wl::operator u32() { step(); return module_ == GpioWlModule_Mitsumi ? GPIO_WL_MITSUMI : 0; }
static u64 synced = 0, syncedAt = 0;   // the ARM9's time of day stands with the console until the ARM7 has read the clock chip again
time_t lidTime(time_t *) { return 1798240204 + (synced + tickGetCount() - syncedAt) / 1000000; }
static bool shut() { return REG_RCNT_EXT.v & RCNT_EXT_HINGE; }
static void lid(bool s) { if (shut() && !s && !deaf) REG_IF.v |= IRQ_HINGE; REG_RCNT_EXT.v = s ? RCNT_EXT_HINGE : 0; }
static void events() { while (!script.empty() && script[0].first <= now_) { lid(script[0].second); script.erase(script.begin()); } }
void step() { if (inStop && stepAt >= 0 && steps++ == stepAt) lid(false); }
static void look() { if ((chip & 12) && !(REG_POWCNT.v & 1)) darkLit = darkLit ? darkLit : now_ + 1; else darkLit = 0; }
static void handOver(u64 until) {
	std::unique_lock<std::mutex> l(m);
	due[me == 7] = until;
	const int other = (me == 7) ? 9 : 7;
	const bool otherLives = other == 9 ? !over : !gone7;
	if (otherLives && due[other == 7] <= until) { turn = other; now_ = std::max(now_, due[other == 7]); events(); cv.notify_all(); cv.wait(l, [] { return turn == me; }); }
	else { now_ = std::max(now_, until); events(); }
	const u64 was = now_; now_ = std::max(was, until); events();
	if ((chip & 12) && !(REG_POWCNT.v & 1)) { if (darkLit && now_ + 1 - darkLit > 2500 && !nineDead && !stuck && !mute) FAIL("lights over dark screens for %llu us\n", (unsigned long long)(now_ + 1 - darkLit)); }
}
void threadSleep(u32 us) { if (locks || psr) FAIL("slept inside a lock\n"); handOver(now_ + us); }
u64 tickGetCount() { return now_ - stood; }   // the timers stand still with the console
u8 pmicReadRegister(int r) { if (r) FAIL("other register\n"); if (!locks) FAIL("no bus lock\n"); step(); return chip; }
void pmicWriteRegister(int r, u8 v) { if (r) FAIL("other register\n"); if (!locks) FAIL("no bus lock\n"); chip = v | (chip & stuck); char t[8]; snprintf(t, 8, "p%02X ", chip); trail += t; look(); }
void spiLock() { ++locks; } void spiUnlock() { --locks; } void i2cLock() { ++locks; } void i2cUnlock() { --locks; }
u32 armIrqLockByPsr() { psr = 1; inStop = true; steps = 0; return 0; } void armIrqUnlockByPsr(u32) { psr = 0; inStop = false; if (REG_IME.v != 1 || REG_IE.v != 0x55 || REG_IE2.v != 0x66 || REG_KEYCNT.v != 0xC30C) FAIL("interrupts not put back\n"); if (REG_IF.v & IRQ_KEYPAD) FAIL("the press left for the four buttons' reset\n"); }
int enterCriticalSection() { return 0; } void leaveCriticalSection(int) { trail += REG_POWCNT.v & 1 ? "s1 " : "s0 "; look(); }
void rtcReadRegister(RtcRegister r, void *to, size_t n) {   // bit by bit, a third of a millisecond, without letting go
	if (r != RtcReg_Time || n != 3) FAIL("other clock register\n"); if (psr || locks) FAIL("clock read inside a lock\n");
	now_ += 300; events(); const u32 s = now_ / 1000000; const u8 t[3] = {u8(s / 3600 % 24), u8(s / 60 % 60), u8(s % 60)}; memcpy(to, t, 3);
}
void gpioSetWlModule(GpioWlModule to) { if (psr || locks) FAIL("Wi-Fi chip switched inside a lock\n"); if (module_ != to) { module_ = to; threadSleep(5000); } }
McuPwrBtnState mcuGetPwrBtnState() { return now_ < heldUntil ? McuPwrBtnState_Begin : McuPwrBtnState_Normal; }
void rtcSyncTime() { if (psr || locks) FAIL("clock read inside a lock\n"); ++clockRead; synced = now_; syncedAt = tickGetCount(); }
void svcSleep() {
	if (REG_IE.v & ~(IRQ_HINGE | IRQ_KEYPAD) || !(REG_IE.v & IRQ_HINGE) || REG_IE2.v || REG_IME.v != 1) FAIL("stopped with other interrupts\n");
	if (module_ != GpioWlModule_Mitsumi) FAIL("stopped with the DSi's own Wi-Fi chip selected\n");
	if (now_ < heldUntil) FAIL("stopped while POWER is held\n");
	if (chip & 13) FAIL("stopped with light or amplifier on: %02X\n", chip);
	if (REG_POWCNT.v & 1) FAIL("stopped with the screens on\n");
	step(); trail += "z "; if (++stops_ > 1000) FAIL("a thousand stops\n");
	if (neverStops || REG_IF.v & IRQ_HINGE) return;
	if (!shut()) FAIL("stopped for ever with the lid open\n");
	while (!script.empty()) {
		const auto e = script[0]; script.erase(script.begin());
		const u64 at = std::max(now_, e.first); stood += at - now_; now_ = at; lid(e.second);
		if (REG_IF.v & IRQ_HINGE) return;
		if (deaf && !shut() && REG_IE.v & IRQ_KEYPAD && REG_KEYCNT.v == 0x400F) { stood += 2000000; now_ += 2000000; pressed = true; REG_IF.v |= IRQ_KEYPAD; return; }   // two seconds later: A
	}
	stuckForEver = true; FAIL("nobody opened it (script)\n");
}
static void (*handler)(void *, u32);
void pxiSetHandler(int c, void (*h)(void *, u32), void *) { if (c != 29) FAIL("channel\n"); handler = h; }
void pxiSend(int c, u32 w) { if (c != 29 || w >> 26) FAIL("word %08X\n", w); if (mute && lidSleepKind(w) == LidSleepAwake) return; if (psr) FAIL("sent inside the stop\n"); if (handler) handler(0, w); }
void fifoSendValue32(int c, u32 w) { if (c != FIFO_USER_02) FAIL("channel\n"); lidSleep7Word(w); }

static unsigned why7 = 0; static u64 radioUntil = 0; static bool cardGone = false; static int asked7 = 0;
static int answersAfter = 0, asks = 0; static u8 kept = 0;
static bool answers() { return ++asks > answersAfter; }
u8 my_i2cReadRegister(u8 device, u8 reg) { if (device == I2C_PM && reg == McuReg_BatteryState && locks) return stood ? 0x0B : 0x0F; if (device != I2C_PM || reg != McuReg_IrqFlags || !locks) FAIL("other chip register\n"); const u8 k = kept; kept = 0; return k; }
void mcuIssueShutdown() { printf("OFF"); fflush(stdout); _Exit(0); }
static bool woken() { if (chip & 13) FAIL("light or sound before the page\n"); const bool gone = !lidSleep7Card(answers); if (kept) FAIL("a press left in the chip\n"); return gone; }
static void seven() {
	me = 7; { std::unique_lock<std::mutex> l(m); cv.wait(l, [] { return turn == 7; }); }
	while (!over) { if (radioUntil && now_ > radioUntil) why7 = 0; if (lidSleep7Asked()) { ++asked7; lidSleep7Service(why7, woken); } handOver(now_ + 16667); }
	std::unique_lock<std::mutex> l(m); gone7 = true; turn = 9; cv.notify_all();
}
static std::thread start() { REG_IME.v = 1; REG_IE.v = 0x55; REG_IE2.v = 0x66; REG_POWCNT.v = 0x820F; REG_KEYCNT.v = 0xC30C; due[1] = 0; return std::thread(seven); }
static void end(std::thread &t) { over = true; { std::unique_lock<std::mutex> l(m); turn = 7; cv.notify_all(); } t.join(); }

int main(int argc, char **argv) {
	const std::string what = argv[1]; const long a = argc > 2 ? atol(argv[2]) : 0, b = argc > 3 ? atol(argv[3]) : 0;
	LidSleep s = {}; std::thread t = start(); lid(true); const u64 night = 8ull * 3600 * 1000000;
	const u8 before = what == "word" ? (u8)a : 0x0D; chip = before;
	if (what == "note") {   // a = the setting, b: 0 = only ask, 1 = and sleep and wake, 2 = and refused, 4 = a button wakes it, 5 = open again at once, then a night, 6 = refused, a night, refused twice, 7 = open again at once, half a day later refused
		if (b == 3) why7 = LidSleepWhyRadio;
		const bool may = lidSleepMay((int)a, &s); printf("%d", may);
		if (b == 3) { if (s.why != LidSleepWhyRadio) FAIL("no reason\n"); end(t); return 0; }
		if (b == 7) {
			lid(false); lidSleepStop(&s); if (!s.slept || s.stops) FAIL("stopped\n"); lidSleepLights(); lidSleepNote(&s);
			LidSleep n = {}; threadSleep(1000000000); threadSleep(1000000000); lid(true); why7 = LidSleepWhyRadio; if (lidSleepTry((int)a, &n)) FAIL("slept with the radio on\n");
			end(t); return 0;
		}
		if (b == 6) {   // everyday use in one session: the radio on, then a night, then the radio on again, asked twice
			lidSleepLights();
			LidSleep n = {}; why7 = LidSleepWhyRadio; if (lidSleepTry((int)a, &n)) FAIL("slept with the radio on\n");
			why7 = 0; n = LidSleep{}; script = {{now_ + night, false}}; if (!lidSleepTry((int)a, &n)) FAIL("no sleep\n"); lidSleepLights(); lidSleepNote(&n);
			lid(true); why7 = LidSleepWhyRadio; for (int i = 0; i < 2; ++i) { n = LidSleep{}; if (lidSleepTry((int)a, &n)) FAIL("slept with the radio on\n"); }
			end(t); return 0;
		}
		if (b == 5) { lid(false); lidSleepStop(&s); if (!s.slept || s.stops) FAIL("stopped\n"); lidSleepLights(); lidSleepNote(&s); lid(true); lidSleepMay((int)a, &s); }
		if (b == 4) deaf = true;
		if (may && (b == 1 || b > 3)) { script = {{now_ + night, false}}; lidSleepStop(&s); lidSleepLights(); lidSleepNote(&s); }
		if (b == 1 || b > 3) { printf("%d", may && s.slept); end(t); return 0; }
		if (may && b == 2) { why7 = LidSleepWhyRadio; lidSleepStop(&s); lidSleepNote(&s); end(t); return 0; }
		printf("%d", lidSleepMay((int)a, &s)); end(t); return 0;
	}
	if (what == "again") {   // the radio on for five seconds yet: awake, asked every two, then asleep; the reason stands on the card meanwhile
		why7 = 0x200 | LidSleepWhyRadio; radioUntil = 5000000; script = {{night, false}}; s = LidSleep{}; char line[140] = "";
		while (!lidSleepTry(1, &s)) {
			threadSleep(16667);
			if (now_ > 4000000 && !line[0]) { FILE *f = fopen("sd:/_nds/TWiLightMenu/extras/lid-sleep.txt", "rb"); if (!f || !fgets(line, sizeof line, f)) FAIL("no reason on the card\n"); fclose(f); }
			if (now_ > 9000000) FAIL("not asked again\n");
		}
		if (strncmp(line, "no     0 00001 12-25 23:10:0", 28) || !strstr(line, "stayed awake: radio on (02) ")) FAIL("the card says %s\n", line);
		if (!s.slept || s.stops != 1 || stood < night - 9000000 || asked7 > 6) FAIL("slept %d stops %u, asked %d times\n", s.slept, s.stops, asked7);
		lidSleepLights(); lidSleepNote(&s); if (chip != before) FAIL("power word\n"); end(t); return 0;
	}
	if (what == "held") {   // POWER held as the lid shuts, for three seconds: awake, asked again, then asleep
		heldUntil = 3000000; script = {{night, false}}; s = LidSleep{}; unsigned first = 0;
		while (!lidSleepTry(2, &s)) { if (!first) first = s.why; threadSleep(16667); if (now_ > 9000000) FAIL("not asked again\n"); }
		if (first != LidSleepWhyPower || !s.slept || s.stops != 1 || stood < night - 9000000) FAIL("why %u slept %d stops %u\n", first, s.slept, s.stops);
		lidSleepLights(); if (chip != before) FAIL("power word\n"); end(t); return 0;
	}
	bool sleeps = true; unsigned why = 0;
	if (what == "deaf") { deaf = true; script = {{night, false}}; }   // the lid's mark never comes
	if (what == "bag") { u64 w = 60000000; for (int i = 0; i < 40; ++i, w += 700000000) { script.push_back({w, false}); script.push_back({w + 200, true}); } script.push_back({w, false}); }   // open for a fifth of a millisecond, forty times
	if (what == "night" || what == "word") script = {{night, false}};
	if (what == "stale") { REG_IF.v = IRQ_HINGE; script = {{night, false}}; }
	if (what == "at") script = {{(u64)a * 250, false}};
	if (what == "between") { stepAt = a; script = {{night, false}}; }
	if (what == "flap") { u64 w = 60000; for (int i = 0; i < 40; ++i) { script.push_back({w, false}); w += 1000 * (u64)a; script.push_back({w, true}); w += 700000; } script.push_back({w, false}); }
	if (what == "radio") { why7 = why = LidSleepWhyRadio; sleeps = false; }
	if (what == "light") { stuck = (u8)a; why = LidSleepWhyLight; sleeps = false; }
	if (what == "returns") { neverStops = true; why = LidSleepWhyReturns; sleeps = false; }
	if (what == "card") { answersAfter = (int)a; cardGone = a >= 5; script = {{night, false}}; }
	if (what == "power") { kept = (u8)a; script = {{night, false}}; }
	if (what == "silent") { gone7 = true; why = LidSleepWhySilent; sleeps = false; }
	if (what == "mute") { mute = true; script = {{100000, false}}; why = LidSleepWhySilent; sleeps = false; }
	const bool ok = lidSleepStop(&s);
	if (ok != sleeps || s.slept != sleeps || s.why != why) FAIL("slept %d why %u, wanted %d %u\n", ok, s.why, sleeps, why);
	if (!(REG_POWCNT.v & 1) || REG_POWCNT.v != 0x820F) FAIL("screens %X\n", REG_POWCNT.v);
	if (ok) {
		if (chip & 13) FAIL("light or sound before the page stands\n");
		if (shut()) FAIL("back with the lid shut\n");
		if (clockRead != 1) FAIL("clock read %llu times\n", (unsigned long long)clockRead);
		if (s.power & 12) FAIL("lights read as on\n");
		if (s.cardGone != cardGone) FAIL("card\n");
		if (what == "dead9") {}
		const u64 from = now_;
		if (a == 1 && what == "night") { nineDead = true; threadSleep(1200000); if ((chip) != before) FAIL("no light without the word\n"); }
		else { lidSleepLights(); if (now_ - from > 20000) FAIL("lights after %llu us\n", (unsigned long long)(now_ - from)); }
	}
	if (chip != before) FAIL("power word %02X, was %02X\n", chip, before);
	if ((what == "night" || what == "word" || what == "stale" || what == "power" || what == "card") && (s.stops != 1 || stood < night - 1000000 || now_ - night > (what == "night" && a == 1 ? 1400000u : what == "card" ? 180000u : 130000u))) FAIL("stops %u stood %llu open to light %lld us\n", s.stops, (unsigned long long)stood, (long long)(now_ - night));
	if (what == "deaf" && (!pressed || s.stops != 1)) FAIL("the button did not end it\n");
	if (what == "bag" && s.stops != 41) FAIL("stops %u\n", s.stops);
	if (what == "between" && s.stops > 1) FAIL("stopped again\n");
	if (what == "between" && a < b && stood) FAIL("an opening just before the stop was lost: stood %llu\n", (unsigned long long)stood);
	if (what == "silent") { gone7 = false; }
	if (what == "mute" || what == "light" || what == "returns") { const u64 from = now_; if (lidSleepMay(2, &s) || now_ != from) FAIL("asked again after it went wrong\n"); }
	if (what == "between") printf("%ld ", steps);
	if (what == "silent") _Exit(0);
	end(t); return 0;
}
'''


def build(tmp, seven=SEVEN, nine=NINE):
    d = pathlib.Path(tempfile.mkdtemp(dir=tmp))
    for name, text in {'nds.h': NDS, 'common/legacyFifoCompat.h': '#pragma once\n#include <nds.h>\n#define FIFO_USER_02 24\nvoid fifoSendValue32(int, u32);\n',
                       'common/lidSleep.h': (ROOT / 'universal/include/common/lidSleep.h').read_text().replace('extern "C" {', 'extern "C++" {'),
                       'seven.c': seven, 'nine.c': nine, 'main.cpp': HARNESS, 'nds/ndstypes.h': '#include <nds.h>\n',
                       **{'calico/nds/' + n: '' for n in ('pm.h', 'arm7/gpio.h', 'arm7/i2c.h', 'arm7/mcu.h', 'arm7/pmic.h', 'arm7/rtc.h', 'arm7/spi.h')}}.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_text(text)
    subprocess.run(['c++', '-std=c++17', '-O1', '-g', '-w', '-fpermissive', '-fsanitize=address,undefined', '-DARM7', '-DARM9', '-I', str(d),
                    str(d / 'main.cpp'), '-o', str(d / 'test'), '-pthread'], check=True)
    return d


def run(d, *args, cwd=None):
    r = subprocess.run([str(d / 'test'), *map(str, args)], capture_output=True, text=True, timeout=60, cwd=cwd or d)
    return (r.returncode == 0 and 'FAILED' not in r.stdout), r.stdout + r.stderr


def everything(d):
    """The first thing that fails, or ''."""
    ways = [('night',), ('night', 1), ('stale',), ('card', 1), ('card', 4), ('card', 5), ('card', 99), ('power', 1), ('power', 9), ('held',), ('deaf',), ('bag',), ('radio',), ('returns',), ('silent',), ('mute',), ('light', 4), ('light', 8), ('light', 12)]
    ways += [('word', w) for w in range(0, 64) if w & 12]
    ways += [('at', q) for q in range(0, 900)]                 # every quarter of a millisecond, 225 ms: before, in and after the way down
    ways += [('between', k, 14) for k in range(0, 22)]         # between any two register accesses of the stop
    ways += [('flap', ms) for ms in (1, 5, 30, 90, 99)]
    for w in ways:
        ok, out = run(d, *w)
        if not ok:
            return '%s: %s' % (' '.join(map(str, w)), out.strip()[:300])
    return ''


def switched_off(d):
    for flags in (2, 16, 3):   # POWER held long on the shut console, an empty battery: off, whatever else is there
        r = subprocess.run([str(d / 'test'), 'power', str(flags)], capture_output=True, text=True, timeout=60)
        assert r.stdout == 'OFF', (flags, r.stdout)


def notes(d, tmp):
    def card(text=None):
        c = pathlib.Path(tempfile.mkdtemp(dir=tmp))
        (c / 'sd:/_nds/TWiLightMenu/extras').mkdir(parents=True)
        f = c / 'sd:/_nds/TWiLightMenu/extras/lid-sleep.txt'
        if text is not None:
            f.write_text(text)
        return c, f
    def lines(f):
        all_ = f.read_bytes()
        assert len(all_) % 128 == 0 and all(all_[k + 126:k + 128] == b'\r\n' for k in range(0, len(all_), 128)), all_
        return [all_[k:k + 126].decode().rstrip() for k in range(0, len(all_), 128)]
    slept = r'slept 8:00:0[01], lid; power 10 \(0C = lights\), wifi away, 1 stop, lit 1\d\d ms, battery 0F>0B'
    woke = lambda proven, count, how=slept: r'woke   %d %05d 12-25 23:10:04 ' % (proven, count) + how
    is_ = lambda pattern, line: re.fullmatch(pattern, line) is not None
    c, f = card()
    assert run(d, 'note', 0, 0, cwd=c)[1] == '00' and not f.exists(), 'LID_SLEEP = 0 sleeps or writes'
    assert run(d, 'note', 2, 1, cwd=c)[1] == '11' and not f.exists(), 'LID_SLEEP = 2 asks for a note'
    for n in (1, 2, 3):
        assert run(d, 'note', 1, 1, cwd=c)[1] == '11'
        assert len(lines(f)) == n and is_(woke(n, n), lines(f)[-1]), lines(f)
    three = f.read_bytes()
    assert run(d, 'note', 1, 0, cwd=c)[1] == '11'
    assert is_('asleep 3 00004 12-25 23:10:0[0-9] went to sleep, not back yet; battery 0F', lines(f)[3]) and f.read_bytes()[:384] == three, lines(f)
    four = f.read_bytes()
    assert run(d, 'note', 1, 1, cwd=c)[1] == '00' and f.read_bytes() == four, 'the fourth did not wake, and the next start tries again'
    assert run(d, 'note', 2, 1, cwd=c)[1] == '11', 'the setting does not overrule the note'
    f.write_bytes(three)
    assert run(d, 'note', 1, 3, cwd=c)[1] == '0' and f.read_bytes() == three, 'written before it may sleep'
    for proven, n in ((4, 4), (5, 5), (5, 6)):
        assert run(d, 'note', 1, 1, cwd=c)[1] == '11' and is_(woke(proven, n), lines(f)[-1]), lines(f)
    assert run(d, 'note', 1, 0, cwd=c)[1] == '11' and lines(f)[6].startswith('asleep 5 00007'), 'a proven console went to sleep without a word'
    assert run(d, 'note', 1, 1, cwd=c)[1] == '11', 'one sleep that never ended (an empty battery) sets a proven console back'
    assert lines(f)[6].startswith('asleep 5 00007') and is_(woke(5, 8), lines(f)[7]), 'what never came back is no longer on the card'
    for n in range(9, 36):
        assert run(d, 'note', 1, 1, cwd=c)[1] == '11'
    assert [int(l[9:14]) for l in lines(f)] == [33, 34, 35] + list(range(20, 33)), [l[:14] for l in lines(f)]
    c, f = card()
    assert run(d, 'note', 1, 2, cwd=c)[1] == '1' and len(lines(f)) == 1 and is_(r'no     0 00001 12-25 23:10:04 stayed awake: radio on \(00\)', lines(f)[0]), lines(f)
    assert run(d, 'note', 1, 4, cwd=c)[1] == '11' and is_(woke(1, 2, slept.replace('lid', 'button').replace('8:00:0[01]', '8:00:0[0-9]')), lines(f)[1]), lines(f)
    c, f = card()
    assert run(d, 'note', 1, 5, cwd=c)[1] == '11' and len(lines(f)) == 1 and lines(f)[0].startswith('woke   1 00001'), lines(f)   # a lid that only flaps takes no lines
    c, f = card()
    ok, out = run(d, 'note', 1, 6, cwd=c)
    seen = lines(f)
    assert ok and [l[:14] for l in seen] == ['no     0 00001', 'woke   1 00002', 'no     1 00003'] and all(l.endswith('stayed awake: radio on (00)') for l in (seen[0], seen[2])), out + str(seen)
    c, f = card()
    ok, out = run(d, 'note', 1, 7, cwd=c)
    assert ok and len(lines(f)) == 1 and lines(f)[0].startswith('no     0 00001 12-25 23:43:2'), 'a refusal with the time of an earlier opening: ' + out + str(lines(f))
    for bad in ('4294967295', '-1', '4294967294'):   # a refusal with a spoiled number, then a console that never wakes: sent to sleep once, not at every start
        c, f = card('%-126s\r\n' % ('no     0 %s 12-24 08:00:00 stayed awake: radio on (00)' % bad))
        asked = [run(d, 'note', 1, 0, cwd=c)[1] for _ in range(3)]
        assert asked == ['11', '00', '00'], 'a console that never woke is sent to sleep again and again: %s %s' % (bad, asked)
    c, f = card()
    ok, out = run(d, 'again', cwd=c)
    assert ok and len(lines(f)) == 2 and lines(f)[0].startswith('no     0 00001') and lines(f)[1].startswith('woke   1 00002'), out + str(lines(f))
    c, f = card('something else\n' * 40)             # not ours, or spoiled: gone over, line by line
    assert run(d, 'note', 1, 1, cwd=c)[1] == '11' and f.read_bytes().startswith(b'woke   1 00001')
    c = pathlib.Path(tempfile.mkdtemp(dir=tmp))      # nowhere to write
    assert run(d, 'note', 1, 1, cwd=c)[1] == '00', 'sleeps without being able to say so'


def main():
    with tempfile.TemporaryDirectory(prefix='lid-sleep-') as tmp:
        d = build(tmp)
        fault = everything(d)
        assert not fault, fault
        notes(d, tmp)
        switched_off(d)
        controls = {
            'the lid looked at before its old mark is cleared': dict(seven=mutate(mutate(SEVEN,
                "\t\tREG_IF = ENDS;           // the mark of an earlier opening. From here on an opening sets it again, and the stop ends at once.\n\t\tif (lidShut()) {",
                "\t\tif (lidShut()) { REG_IF = ENDS;"), '(no other change)', '', 0)),
            'the old mark not cleared': dict(seven=mutate(SEVEN, "\t\tREG_IF = ENDS;           // the mark", "\t\t// the mark")),
            "the DSi's own Wi-Fi chip left selected": dict(seven=mutate(SEVEN, "\tgpioSetWlModule(GpioWlModule_Mitsumi);\n", "")),
            'stopped while POWER is held': dict(seven=mutate(SEVEN, "if (!why && mcuGetPwrBtnState() == McuPwrBtnState_Begin) why = LidSleepWhyPower;", "")),
            'no button ends a stop': dict(seven=mutate(SEVEN, "#define ENDS (IRQ_HINGE | IRQ_KEYPAD)", "#define ENDS (IRQ_HINGE)")),
            'the buttons not put back': dict(seven=mutate(SEVEN, "\t\tREG_KEYCNT = keys;\n", "")),
            'jitters counted all night': dict(seven=mutate(SEVEN, "vain = open || lasted ?", "vain = open ?")),
            'lights before the screens': dict(seven=mutate(SEVEN, "\twaitFor(LID_SLEEP_LIT, 1000);", "\t//")),
            'every light bit put back': dict(seven=mutate(SEVEN, "\tsetControl(lit);\n\tsay(LidSleepLit", "\tsetControl(lit | LIGHTS);\n\tsay(LidSleepLit")),
            'the read-back not looked at': dict(seven=mutate(SEVEN, "if (!(*read & LIGHTS)) {", "if (true) {")),
            'screens left on': dict(nine=mutate(NINE, "\tscreens(false);\n", "")),
            'no bound for stops in vain': dict(seven=mutate(SEVEN, "if (vain >= LID_STOPS_IN_VAIN)", "if (false)")),
            'asked once only': dict(nine=mutate(NINE, "\tsleep->again = tickGetCount() + (u64)ticksFromUsec(1000) * LID_AGAIN_MS;\n", "\tsleep->again = ~(u64)0;\n")),
            'interrupts not put back': dict(seven=mutate(SEVEN, "\tREG_IE2 = ie2;\n", "")),
        }
        for name, how in controls.items():
            try:
                e = build(tmp, **how)
                (e / 'sd:/_nds/TWiLightMenu/extras').mkdir(parents=True)
                caught = everything(e) or run(e, 'again')[1]
            except subprocess.TimeoutExpired:
                caught = 'never ends'
            assert caught, 'negative control passed: ' + name
            print('  caught: %-52s %s' % (name, caught.split('\n')[0][:110]))
        for name, how in {
            'every closing takes a line, waking or not': dict(nine=mutate(NINE, "if (!note.open) ++note.count;\n\t\tnote.open = true;", "++note.count;\n\t\tnote.open = true;")),
            'what never came back is written over': dict(nine=mutate(NINE, "if (count <= note.count || count > 99999999) continue;", "if (count <= note.count || !strncmp(line, \"asleep\", 6)) continue;")),
            'the length taken before the clock was read again': dict(seven=mutate(SEVEN, "\t\trtcSyncTime();   // the clock stood still with everything else\n\t\tsay(LidSleepAwake, read, stops, 0, woken && woken());\n", "\t\tsay(LidSleepAwake, read, stops, 0, woken && woken());\n")),
            'a refusal told with an earlier sleep\'s step': dict(nine=mutate(NINE, "\tseen.dark = false;\n", "")),
            'a spoiled number taken for the newest': dict(nine=mutate(NINE, " || count > 99999999", "")),
            'the time of the line taken over': dict(nine=mutate(NINE, "\t\tat = time(NULL);\n\t\tif (!note.open) ++note.count;\n", "\t\tif (!note.open) { ++note.count; at = time(NULL); }\n")),
            'what woke it is not read': dict(seven=mutate(SEVEN, "const u32 by = REG_IF;", "const u32 by = 0;")),
            'the chip said to be away, unread': dict(seven=mutate(mutate(SEVEN, "\tgpioSetWlModule(GpioWlModule_Mitsumi);\n", ""), "more = REG_GPIO_WL & GPIO_WL_MITSUMI ? LidSleepWifiAway : 0;", "more = 0;")),
        }.items():
            try:
                notes(build(tmp, **how), tmp)
            except AssertionError as e:
                print('  caught: %-52s %s' % (name, str(e).split('\n')[0][:110]))
            else:
                raise AssertionError('negative control passed: ' + name)
    print('lid sleep: PASS')


if __name__ == '__main__':
    main()
